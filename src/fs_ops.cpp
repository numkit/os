// src/fs_ops.cpp
//
// Filesystem mutations:
// mkdir, rmdir, copyfile (cp), movefile (mv), rm, touch.

#include "os_internal.hpp"

#include <keel/arena.h>
#include <keel/exception.h>

#include <numkit/value/argcheck.hpp>

namespace numkit::os {

namespace detail {

void emitFsStatus(keel::MutArrayRef<Value> outs, bool ok, keel::StringRef msg,
                  keel::StringRef msgid, keel::StringRef fnName, keel::Allocator *mr)
{
    if (outs.empty()) {
        if (!ok)
            throw Error(keel::format("{}: {}", fnName, msg));
        return;
    }
    outs[0] = Value::logicalScalar(ok, mr);
    if (outs.size() > 1u)
        outs[1] = Value::fromString(msg, mr);
    if (outs.size() > 2u)
        outs[2] = Value::fromString(ok ? keel::StringRef("") : msgid, mr);
}

void rmdirRecursiveVfs(VirtualFS &vfs, keel::StringRef path)
{
    auto st = vfs.stat(path);
    if (!st || st->kind != FileStat::Kind::Directory)
        throw keel::Exception(keel::format("not a directory or absent: {}", path).c_str());
    auto entries = vfs.listDir(path);
    for (const auto &e : entries) {
        if (e.name == "." || e.name == "..")
            continue;
        keel::String child = keel::path_join(path, e.name.as_ref());
        if (e.isDirectory)
            rmdirRecursiveVfs(vfs, child.as_ref());
        else
            vfs.unlink(child.as_ref());
    }
    vfs.rmdir(path);
}

} // namespace detail

namespace {

keel::String resolveCopyMoveDst(VirtualFS &dstFs, keel::StringRef srcPath, keel::StringRef dstPath,
                                keel::Allocator *mr)
{
    auto dstSt = dstFs.stat(dstPath);
    if (dstSt && dstSt->kind == FileStat::Kind::Directory) {
        const keel::StringRef base = keel::path_basename(srcPath);
        if (!base.empty() && base != "." && base != "/")
            return keel::path_join(dstPath, base, mr);
    }
    return keel::String::from(dstPath, mr);
}

void copyAcrossVfs(VirtualFS &srcFs, keel::StringRef srcPath,
                   VirtualFS &dstFs, keel::StringRef dstPath, bool overwrite)
{
    if (&srcFs == &dstFs) {
        srcFs.copy(srcPath, dstPath, overwrite);
        return;
    }
    auto st = srcFs.stat(srcPath);
    if (!st)
        throw keel::Exception(keel::format("source '{}' not found", srcPath).c_str());
    if (!overwrite && dstFs.exists(dstPath))
        throw keel::Exception(keel::format("destination '{}' already exists", dstPath).c_str());
    if (st->kind == FileStat::Kind::Directory) {
        dstFs.mkdir(dstPath);
        auto entries = srcFs.listDir(srcPath);
        for (const auto &e : entries) {
            if (e.name == "." || e.name == "..") continue;
            const keel::String cs = keel::path_join(srcPath, e.name.as_ref());
            const keel::String cd = keel::path_join(dstPath, e.name.as_ref());
            copyAcrossVfs(srcFs, cs.as_ref(), dstFs, cd.as_ref(), overwrite);
        }
        return;
    }
    dstFs.writeFileBytes(dstPath, srcFs.readFileBytes(srcPath));
}

bool isUnixRmFlag(keel::StringRef s, bool &outForce) noexcept
{
    if (s == "--force") { outForce = true; return true; }
    if (s == "--recursive") return true;
    if (s.size() < 2u || s[0] != '-' || s[1] == '-') return false;
    for (keel::usize i = 1u; i < s.size(); ++i) {
        const char c = s[i];
        if (c == 'f') outForce = true;
        else if (c != 'r' && c != 'R' && c != 'd') return false;
    }
    return true;
}

bool isUnixCpMvFlag(keel::StringRef s, bool isMove) noexcept
{
    if (s == "--force") return true;
    if (!isMove && s == "--recursive") return true;
    if (s.size() < 2u || s[0] != '-' || s[1] == '-') return false;
    for (keel::usize i = 1u; i < s.size(); ++i) {
        const char c = s[i];
        if (c == 'f') continue;
        if (!isMove && (c == 'r' || c == 'R' || c == 'a')) continue;
        return false;
    }
    return true;
}

void moveSingleResolved(VirtualFS &srcFs, keel::StringRef srcPath,
                        VirtualFS &dstFs, keel::StringRef dstPath, keel::Allocator *mr)
{
    const keel::String effDst = resolveCopyMoveDst(dstFs, srcPath, dstPath, mr);
    if (&srcFs == &dstFs) {
        srcFs.move(srcPath, effDst.as_ref());
    } else {
        copyAcrossVfs(srcFs, srcPath, dstFs, effDst.as_ref(), true);
        auto st = srcFs.stat(srcPath);
        if (st && st->kind == FileStat::Kind::Directory)
            detail::rmdirRecursiveVfs(srcFs, srcPath);
        else
            srcFs.unlink(srcPath);
    }
}

void copyOrMoveSource(const Value &srcVal, VirtualFS &dstFs, keel::StringRef dstPath,
                      bool isMove, FsContext *fs, PluginContext *ctx, keel::Allocator *mr)
{
    const keel::String s = srcVal.toString();
    if (detail::hasWildcard(s.as_ref())) {
        FsContext::ResolvedPath srp;
        auto matches = detail::listMatchingEntries(srcVal, fs, ctx, mr, srp);
        if (matches.empty())
            throw keel::Exception(keel::format("no matches for '{}'", s).c_str());
        const auto dstSt = dstFs.stat(dstPath);
        const bool dstIsDir = dstSt && dstSt->kind == FileStat::Kind::Directory;
        if (matches.size() > 1u && !dstIsDir)
            throw keel::Exception(keel::format("target '{}' is not a directory", dstPath).c_str());
        for (const auto &e : matches) {
            const keel::String fullSrc = keel::path_join(srp.path.as_ref(), e.name.as_ref(), mr);
            const keel::String fullDst = dstIsDir
                ? keel::path_join(dstPath, e.name.as_ref(), mr)
                : keel::String::from(dstPath, mr);
            if (isMove)
                moveSingleResolved(*srp.fs, fullSrc.as_ref(), dstFs, fullDst.as_ref(), mr);
            else
                copyAcrossVfs(*srp.fs, fullSrc.as_ref(), dstFs, fullDst.as_ref(), true);
        }
        return;
    }

    auto srp = detail::resolveUserPath(fs, ctx, s.as_ref(), mr);
    if (!srp.fs)
        throw keel::Exception(keel::format("cannot resolve '{}'", s).c_str());
    if (isMove) {
        moveSingleResolved(*srp.fs, srp.path.as_ref(), dstFs, dstPath, mr);
    } else {
        const keel::String effDst = resolveCopyMoveDst(dstFs, srp.path.as_ref(), dstPath, mr);
        copyAcrossVfs(*srp.fs, srp.path.as_ref(), dstFs, effDst.as_ref(), true);
    }
}

void runCopyOrMoveCommand(keel::ArrayRef<Value> args, bool isMove, bool allowUnixFlags,
                          keel::StringRef fnName, keel::StringRef errId,
                          FsContext *fs, PluginContext *ctx,
                          keel::MutArrayRef<Value> outs, keel::Allocator *mr)
{
    keel::ArenaTemp scratch = keel::get_scratch(mr);
    keel::Array<const Value *> operands(scratch.allocator());
    for (keel::usize i = 0u; i < args.size(); ++i) {
        if (!args[i].isText())
            throw Error(keel::format("{}: arguments must be text", fnName), 0, 0, fnName, "", errId);
        const keel::String tok = args[i].toString();
        if (allowUnixFlags && isUnixCpMvFlag(tok.as_ref(), isMove))
            continue;
        operands.push_back(&args[i]);
    }
    if (!allowUnixFlags && operands.size() == 3u && operands[2]->toString().equals_ignore_ascii_case("f"))
        operands.pop_back();
    if (!allowUnixFlags && operands.size() != 2u)
        argcheck::checkNargin(args.size(), 2u, 3u, fnName);
    if (operands.size() < 2u)
        throw Error(keel::format("{}: expected source and destination", fnName), 0, 0, fnName, "", errId);

    const keel::String dstStr = operands.back()->toString();
    auto drp = detail::resolveUserPath(fs, ctx, dstStr.as_ref(), mr);
    if (!drp.fs)
        throw Error(keel::format("{}: cannot resolve '{}'", fnName, dstStr));

    bool ok = true;
    keel::String msg(mr);
    try {
        if (operands.size() > 2u) {
            const auto dstSt = drp.fs->stat(drp.path.as_ref());
            if (!dstSt || dstSt->kind != FileStat::Kind::Directory)
                throw keel::Exception(keel::format("target '{}' is not a directory", dstStr).c_str());
        }
        for (keel::usize i = 0u; i + 1u < operands.size(); ++i)
            copyOrMoveSource(*operands[i], *drp.fs, drp.path.as_ref(), isMove, fs, ctx, mr);
    } catch (const keel::Exception &e) {
        ok = false;
        msg.assign(e.what());
    }
    detail::emitFsStatus(outs, ok, msg.as_ref(), errId, fnName, mr);
}

} // namespace

void mkdir(const Value &first, const Value &second, FsContext *fs,
           keel::MutArrayRef<Value> outs, keel::Allocator *mr)
{
    if (!first.isText())
        throw Error("mkdir requires a directory name");
    keel::String p = first.toString();
    if ((p == "-p" || p == "--parents") && !second.isUnset()) {
        if (!second.isText())
            throw Error("mkdir: folder name must be a string");
        p = second.toString();
    } else if (!second.isUnset()) {
        if (!second.isText())
            throw Error("mkdir: folder name must be a string");
        const keel::String name = second.toString();
        if (name != "-p" && name != "--parents") {
            if (!p.empty() && !detail::isSep(p.back()))
                p.push_back('/');
            p.append(name);
        }
    }
    auto rp = detail::resolveUserPath(fs, nullptr, p.as_ref(), mr);
    if (!rp.fs)
        throw Error(keel::format("mkdir: cannot resolve '{}'", p));
    bool ok = true;
    keel::String msg(mr);
    try {
        rp.fs->mkdir(rp.path);
    } catch (const keel::Exception &e) {
        ok = false;
        msg.assign(e.what());
    }
    detail::emitFsStatus(outs, ok, msg.as_ref(), "nk:mkdir:failed", "mkdir", mr);
}

void rmdir(const Value &dirVal, keel::ArrayRef<Value> opts, FsContext *fs,
           keel::MutArrayRef<Value> outs, keel::Allocator *mr)
{
    argcheck::checkNargin(1u + opts.size(), 1u, 2u, "rmdir");
    if (!dirVal.isText())
        throw Error("rmdir requires a directory name");
    bool recursive = false;
    if (!opts.empty()) {
        if (!opts[0].isText() || !opts[0].toString().equals_ignore_ascii_case("s"))
            throw Error("rmdir: second argument must be 's'");
        recursive = true;
    }
    const keel::String p = dirVal.toString();
    auto rp = detail::resolveUserPath(fs, nullptr, p.as_ref(), mr);
    if (!rp.fs)
        throw Error(keel::format("rmdir: cannot resolve '{}'", p));
    bool ok = true;
    keel::String msg(mr);
    try {
        if (recursive)
            detail::rmdirRecursiveVfs(*rp.fs, rp.path.as_ref());
        else
            rp.fs->rmdir(rp.path);
    } catch (const keel::Exception &e) {
        ok = false;
        msg.assign(e.what());
    }
    detail::emitFsStatus(outs, ok, msg.as_ref(), "nk:rmdir:failed", "rmdir", mr);
}

void copyfile(const Value &src, const Value &dst, keel::ArrayRef<Value> opts,
              FsContext *fs, keel::MutArrayRef<Value> outs, keel::Allocator *mr)
{
    keel::ArenaTemp scratch = keel::get_scratch(mr);
    keel::Array<Value> all(scratch.allocator());
    all.reserve(2u + opts.size());
    all.push_back(src);
    all.push_back(dst);
    for (keel::usize i = 0u; i < opts.size(); ++i) all.push_back(opts[i]);
    runCopyOrMoveCommand(all.as_ref(), false, false, "copyfile", "numkit:copyfile:failed", fs, nullptr, outs, mr);
}

void movefile(const Value &src, const Value &dst, keel::ArrayRef<Value> opts,
              FsContext *fs, keel::MutArrayRef<Value> outs, keel::Allocator *mr)
{
    keel::ArenaTemp scratch = keel::get_scratch(mr);
    keel::Array<Value> all(scratch.allocator());
    all.reserve(2u + opts.size());
    all.push_back(src);
    all.push_back(dst);
    for (keel::usize i = 0u; i < opts.size(); ++i) all.push_back(opts[i]);
    runCopyOrMoveCommand(all.as_ref(), true, false, "movefile", "numkit:movefile:failed", fs, nullptr, outs, mr);
}

void rm(const Value &target, keel::ArrayRef<Value> opts, FsContext *fs,
        keel::MutArrayRef<Value> outs, keel::Allocator *mr)
{
    keel::ArenaTemp scratch = keel::get_scratch(mr);
    keel::Array<const Value *> targets(scratch.allocator());
    bool force = false;

    auto classifyArg = [&](const Value &v) {
        if (!v.isText())
            throw Error("rm: arguments must be text", 0, 0, "rm", "", "numkit:rm:badArg");
        const keel::String s = v.toString();
        if (!isUnixRmFlag(s.as_ref(), force))
            targets.push_back(&v);
    };
    classifyArg(target);
    for (keel::usize i = 0u; i < opts.size(); ++i)
        classifyArg(opts[i]);

    if (targets.empty())
        throw Error("rm: missing path operand", 0, 0, "rm", "", "numkit:rm:missingPath");

    bool ok = true;
    keel::String msg(mr);
    try {
        for (keel::usize t = 0u; t < targets.size(); ++t) {
            const Value &tv = *targets[t];
            const keel::String p = tv.toString();
            if (detail::hasWildcard(p.as_ref())) {
                FsContext::ResolvedPath rp;
                auto matches = detail::listMatchingEntries(tv, fs, nullptr, mr, rp);
                if (matches.empty() && !force)
                    throw keel::Exception(keel::format("no matches for '{}'", p).c_str());
                for (const auto &e : matches) {
                    const keel::String full = keel::path_join(rp.path.as_ref(), e.name.as_ref(), mr);
                    if (e.isDirectory) detail::rmdirRecursiveVfs(*rp.fs, full.as_ref());
                    else rp.fs->unlink(full.as_ref());
                }
            } else {
                auto rp = detail::resolveUserPath(fs, nullptr, p.as_ref(), mr);
                if (!rp.fs)
                    throw keel::Exception(keel::format("cannot resolve '{}'", p).c_str());
                auto st = rp.fs->stat(rp.path.as_ref());
                if (!st) {
                    if (!force)
                        throw keel::Exception(keel::format("'{}' not found", p).c_str());
                } else if (st->kind == FileStat::Kind::Directory) {
                    detail::rmdirRecursiveVfs(*rp.fs, rp.path.as_ref());
                } else {
                    rp.fs->unlink(rp.path.as_ref());
                }
            }
        }
    } catch (const keel::Exception &e) {
        ok = false;
        msg.assign(e.what());
    }
    detail::emitFsStatus(outs, ok, msg.as_ref(), "numkit:rm:failed", "rm", mr);
}

Value touch(const Value &path, FsContext *fs, keel::Allocator *mr)
{
    const keel::String p = detail::requireTextArg(path, "touch: path must be text", "touch", "numkit:touch:badArg");
    auto rp = detail::resolveUserPath(fs, nullptr, p.as_ref(), mr);
    if (!rp.fs)
        throw Error(keel::format("touch: cannot resolve '{}'", p));
    try {
        rp.fs->touch(rp.path.as_ref());
    } catch (const keel::Exception &e) {
        throw Error(keel::format("touch: {}", e.what()));
    }
    return Value::logicalScalar(true, mr);
}

namespace detail {

void os_mkdir(keel::ArrayRef<Value> opts, PluginContext *ctx, keel::MutArrayRef<Value> outs, keel::Allocator *mr)
{
    bool hasParentsFlag = false;
    keel::ArenaTemp scratch = keel::get_scratch(mr);
    keel::Array<const Value *> dirs(scratch.allocator());
    for (keel::usize i = 0u; i < opts.size(); ++i) {
        if (!opts[i].isText())
            throw Error("mkdir requires a directory name");
        const keel::String s = opts[i].toString();
        if (s == "-p" || s == "--parents") {
            hasParentsFlag = true;
            continue;
        }
        dirs.push_back(&opts[i]);
    }
    if (dirs.empty())
        throw Error("mkdir: missing directory operand");
    if (!hasParentsFlag && dirs.size() <= 2u) {
        mkdir(*dirs[0], dirs.size() == 2u ? *dirs[1] : Value(), ctxFsMut(ctx), outs, mr);
        return;
    }
    if (!hasParentsFlag && dirs.size() > 2u)
        argcheck::checkNargin(opts.size(), 1u, 2u, "mkdir");
    for (keel::usize i = 0u; i < dirs.size(); ++i)
        mkdir(*dirs[i], Value(), ctxFsMut(ctx), (i + 1u == dirs.size()) ? outs : keel::MutArrayRef<Value>{}, mr);
}

void os_rmdir(const Value &dirVal, keel::ArrayRef<Value> opts, PluginContext *ctx, keel::MutArrayRef<Value> outs, keel::Allocator *mr)
{
    rmdir(dirVal, opts, ctxFsMut(ctx), outs, mr);
}

void os_copyfile(keel::ArrayRef<Value> opts, PluginContext *ctx, keel::MutArrayRef<Value> outs, keel::Allocator *mr)
{
    runCopyOrMoveCommand(opts, false, false, "copyfile", "numkit:copyfile:failed", ctxFsMut(ctx), ctx, outs, mr);
}

void os_cp(keel::ArrayRef<Value> opts, PluginContext *ctx, keel::MutArrayRef<Value> outs, keel::Allocator *mr)
{
    runCopyOrMoveCommand(opts, false, true, "cp", "numkit:cp:failed", ctxFsMut(ctx), ctx, outs, mr);
}

void os_movefile(keel::ArrayRef<Value> opts, PluginContext *ctx, keel::MutArrayRef<Value> outs, keel::Allocator *mr)
{
    runCopyOrMoveCommand(opts, true, false, "movefile", "numkit:movefile:failed", ctxFsMut(ctx), ctx, outs, mr);
}

void os_mv(keel::ArrayRef<Value> opts, PluginContext *ctx, keel::MutArrayRef<Value> outs, keel::Allocator *mr)
{
    runCopyOrMoveCommand(opts, true, true, "mv", "numkit:mv:failed", ctxFsMut(ctx), ctx, outs, mr);
}

void os_rm(const Value &target, keel::ArrayRef<Value> opts, PluginContext *ctx, keel::MutArrayRef<Value> outs, keel::Allocator *mr)
{
    rm(target, opts, ctxFsMut(ctx), outs, mr);
}

void os_touch(const Value &path, PluginContext *ctx, keel::MutArrayRef<Value> outs, keel::Allocator *mr)
{
    Value v = touch(path, ctxFsMut(ctx), mr);
    if (!outs.empty()) outs[0] = keel::move(v);
}

} // namespace detail

} // namespace numkit::os
