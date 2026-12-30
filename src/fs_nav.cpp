// src/fs_nav.cpp
//
// Filesystem navigation, wildcard listing, and metadata queries:
// pwd, cd, dir, ls, stat, isfile, isfolder.

#include "os_internal.hpp"

#include <keel/algo.h>
#include <keel/arena.h>
#include <keel/calendar.h>
#include <keel/exception.h>

#include <numkit/value/cell_ops.hpp>
#include <numkit/value/string_ops.hpp>
#include <numkit/value/struct_ops.hpp>

namespace numkit::os {

namespace detail {

bool globMatch(keel::StringRef pat, keel::StringRef text) noexcept
{
    keel::usize pi = 0u;
    keel::usize ti = 0u;
    keel::usize starPi = keel::kInvalidIndex;
    keel::usize starTi = 0u;
    while (ti < text.size()) {
        if (pi < pat.size() && (pat[pi] == '?' || pat[pi] == text[ti])) {
            ++pi;
            ++ti;
        } else if (pi < pat.size() && pat[pi] == '*') {
            starPi = pi++;
            starTi = ti;
        } else if (starPi != keel::kInvalidIndex) {
            pi = starPi + 1u;
            ti = ++starTi;
        } else {
            return false;
        }
    }
    while (pi < pat.size() && pat[pi] == '*')
        ++pi;
    return pi == pat.size();
}

keel::String expandHomePath(keel::StringRef raw, const FsContext *fs, keel::Allocator *mr)
{
    keel::Allocator *a = mr ? mr : keel::default_allocator();
    if (raw.empty() || raw[0] != '~' || (raw.size() > 1u && !isSep(raw[1])))
        return keel::String::from(raw, a);

    keel::String home(a);
    if (fs) {
        try {
            auto probe = fs->resolvePath(".");
            if (probe.fs && probe.fs->name().as_ref() != "native") {
                if (probe.fs->exists("/data"))
                    home = keel::String::from("/data", a);
                else
                    home = keel::String::from("/", a);
            }
        } catch (...) {
        }
    }
    if (home.empty()) {
        if (auto h = keel::fs_home_dir(a); h.is_ok())
            home = keel::move(*h);
    }
    if (home.empty())
        return keel::String::from(raw, a);
    if (raw.size() == 1u)
        return home;
    return keel::path_join(home.as_ref(), raw.substr(2u), a);
}

FsContext::ResolvedPath resolveUserPath(const FsContext *fs, PluginContext *ctx,
                                        keel::StringRef raw, keel::Allocator *mr)
{
    keel::ArenaTemp scratch = keel::get_scratch(mr);
    const keel::String expanded = expandHomePath(raw, fs ? fs : (ctx ? ctx->fsContextPtr() : nullptr), scratch.allocator());
    if (ctx)
        return ctx->resolvePath(expanded.as_ref());
    return effectiveFs(fs).resolvePath(expanded.as_ref());
}

keel::String getActualCwd(const FsContext *fs, keel::Allocator *mr)
{
    keel::String c(mr);
    if (fs) {
        c = fs->cwd().clone(mr);
        if (c.empty()) {
            try {
                auto rp = fs->resolvePath(".");
                if (rp.fs) c = rp.fs->cwd().clone(mr);
            } catch (...) {
            }
        }
        if (c.empty()) {
            if (auto *nat = fs->findVirtualFS("native"))
                c = nat->cwd().clone(mr);
        }
    }
    if (c.empty()) {
        if (auto *nat = FsContext::defaultNative().findVirtualFS("native"))
            c = nat->cwd().clone(mr);
    }
    return c;
}

keel::Array<DirEntry> listMatchingEntries(const Value &targetVal, const FsContext *fs,
                                          PluginContext *ctx, keel::Allocator *mr,
                                          FsContext::ResolvedPath &outRp)
{
    keel::ArenaTemp scratch = keel::get_scratch(mr);
    const keel::String rawTarget = targetVal.isUnset()
        ? keel::String(".", scratch.allocator())
        : targetVal.toString();
    const keel::String target = expandHomePath(
        rawTarget.as_ref(), fs ? fs : (ctx ? ctx->fsContextPtr() : nullptr), scratch.allocator());

    keel::Array<DirEntry> entries(mr);
    if (hasWildcard(target.as_ref())) {
        const keel::usize sep = lastSepPos(target.as_ref());
        const keel::StringRef dirPart = (sep == keel::kInvalidIndex)
            ? keel::StringRef(".")
            : (sep == 0u ? keel::StringRef("/") : target.as_ref().substr(0u, sep));
        const keel::StringRef patPart = (sep == keel::kInvalidIndex)
            ? target.as_ref()
            : target.as_ref().substr(sep + 1u);
        outRp = resolveUserPath(fs, ctx, dirPart, mr);
        if (!outRp.fs)
            throw Error(keel::format("dir: cannot resolve '{}'", target));
        auto all = outRp.fs->listDir(outRp.path);
        for (auto &e : all) {
            if ((e.name == "." || e.name == "..") && (patPart.empty() || patPart[0] != '.'))
                continue;
            if (globMatch(patPart, e.name.as_ref()))
                entries.push_back(keel::move(e));
        }
        keel::sort(entries.begin(), entries.end(),
                   [](const DirEntry &a, const DirEntry &b) { return a.name < b.name; });
    } else {
        outRp = resolveUserPath(fs, ctx, target.as_ref(), mr);
        if (!outRp.fs)
            throw Error(keel::format("dir: cannot resolve '{}'", target));
        auto st = outRp.fs->stat(outRp.path);
        if (st && st->kind == FileStat::Kind::File) {
            DirEntry e;
            const keel::StringRef pv = outRp.path.as_ref();
            const keel::usize sep = lastSepPos(pv);
            e.name = keel::String((sep == keel::kInvalidIndex) ? pv : pv.substr(sep + 1u), mr);
            e.isDirectory = false;
            outRp.path = keel::String::from(keel::path_dirname(pv), mr);
            entries.push_back(keel::move(e));
        } else {
            entries = outRp.fs->listDir(outRp.path);
            keel::sort(entries.begin(), entries.end(),
                       [](const DirEntry &a, const DirEntry &b) {
                           if (a.isDirectory != b.isDirectory) return a.isDirectory > b.isDirectory;
                           return a.name < b.name;
                       });
        }
    }
    return entries;
}

} // namespace detail

namespace {

Value checkFsKind(const Value &arg, const FsContext *fs, FileStat::Kind want, keel::Allocator *mr)
{
    const FsContext &fsc = detail::effectiveFs(fs);
    auto checkOne = [&](keel::StringRef p) -> bool {
        try {
            keel::ArenaTemp scratch = keel::get_scratch(mr);
            const keel::String exp = detail::expandHomePath(p, &fsc, scratch.allocator());
            auto rp = fsc.resolvePath(exp.as_ref());
            if (!rp.fs) return false;
            auto st = rp.fs->stat(rp.path);
            return st && st->kind == want;
        } catch (...) {
            return false;
        }
    };

    if (arg.type() == ValueType::STRING) {
        Value res = Value::matrix(arg.dims().rows(), arg.dims().cols(), ValueType::LOGICAL, mr);
        for (keel::usize i = 0u; i < arg.numel(); ++i)
            res.logicalSpanMut().data()[i] = checkOne(strings::elemRef(arg, i)) ? 1u : 0u;
        return res;
    }
    if (arg.isText())
        return Value::logicalScalar(checkOne(arg.toString().as_ref()), mr);
    if (arg.isCell()) {
        Value res = Value::matrix(arg.dims().rows(), arg.dims().cols(), ValueType::LOGICAL, mr);
        for (keel::usize i = 0u; i < arg.numel(); ++i)
            res.logicalSpanMut().data()[i] = checkOne(cells::at(arg, i).toString().as_ref()) ? 1u : 0u;
        return res;
    }
    return Value::logicalScalar(false, mr);
}

Value buildDirStructArray(const keel::Array<DirEntry> &entries, const FsContext::ResolvedPath &rp,
                          keel::Allocator *mr)
{
    if (entries.empty())
        return structs::create(mr);
    Value arr = structs::createArray(entries.size(), 1u, mr);
    for (keel::usize i = 0u; i < entries.size(); ++i) {
        auto &fields = structs::arrayElemMut(arr, i);
        fields.put(keel::String("name", mr), Value::fromString(entries[i].name, mr));
        fields.put(keel::String("folder", mr), Value::fromString(rp.path, mr));
        fields.put(keel::String("isdir", mr), Value::logicalScalar(entries[i].isDirectory, mr));
        const keel::String full = keel::path_join(rp.path.as_ref(), entries[i].name.as_ref(), mr);
        fields.put(keel::String("path", mr), Value::fromString(full.as_ref(), mr));
        auto est = rp.fs ? rp.fs->stat(full.as_ref()) : keel::kNullOpt;
        fields.put(keel::String("bytes", mr), Value::scalar(est ? keel::as<keel::f64>(est->size) : 0.0, mr));
        fields.put(keel::String("datenum", mr), Value::scalar(est ? keel::as<keel::f64>(est->mtime) : 0.0, mr));
        fields.put(keel::String("date", mr), Value::fromString("", mr));
    }
    return arr;
}

} // namespace

Value pwd(FsContext *fs, keel::Allocator *mr)
{
    const keel::String c = detail::getActualCwd(fs, mr);
    return Value::fromString(c.as_ref(), mr);
}

Value cd(const Value &dirVal, FsContext *fs, keel::Allocator *mr)
{
    if (dirVal.isUnset())
        return pwd(fs, mr);
    if (!dirVal.isText())
        throw Error("cd: directory must be a string");
    const keel::String target = dirVal.toString();
    auto rp = detail::resolveUserPath(fs, nullptr, target.as_ref(), mr);
    if (!rp.fs)
        throw Error(keel::format("cd: cannot resolve '{}'", target));
    auto st = rp.fs->stat(rp.path);
    if (!st || st->kind != FileStat::Kind::Directory)
        throw Error(keel::format("cd: not a directory: {}", target));
    const keel::String prev = detail::getActualCwd(fs, mr);
    if (fs)
        fs->setCwd(rp.path);
    return Value::fromString(prev.as_ref(), mr);
}

Value dir(const Value &target, FsContext *fs, keel::Allocator *mr)
{
    FsContext::ResolvedPath rp;
    auto entries = detail::listMatchingEntries(target, fs, nullptr, mr, rp);
    return buildDirStructArray(entries, rp, mr);
}

Value ls(const Value &target, FsContext *fs, keel::Allocator *mr)
{
    FsContext::ResolvedPath rp;
    auto entries = detail::listMatchingEntries(target, fs, nullptr, mr, rp);
    keel::String out(mr);
    for (keel::usize i = 0u; i < entries.size(); ++i) {
        if (i > 0u) out.append("  ");
        out.append(entries[i].name);
    }
    return Value::fromString(out.as_ref(), mr);
}

Value stat(const Value &target, FsContext *fs, keel::Allocator *mr)
{
    const keel::String p = detail::requireTextArg(
        target, "stat: requires a path string", "stat", "numkit:stat:badArg");
    auto rp = detail::resolveUserPath(fs, nullptr, p.as_ref(), mr);
    if (!rp.fs)
        throw Error(keel::format("stat: cannot resolve '{}'", p));
    auto st = rp.fs->stat(rp.path);
    if (!st)
        throw Error(keel::format("stat: '{}' not found", p));

    const bool isDir = (st->kind == FileStat::Kind::Directory);
    const bool isFile = (st->kind == FileStat::Kind::File);
    const keel::StringRef kindStr = isDir ? "directory" : (isFile ? "file" : "other");

    Value res = structs::create(mr);
    auto &f = structs::fieldsMut(res);
    f.put(keel::String("name", mr), Value::fromString(keel::path_basename(rp.path.as_ref()), mr));
    f.put(keel::String("path", mr), Value::fromString(rp.path.as_ref(), mr));
    f.put(keel::String("kind", mr), Value::fromString(kindStr, mr));
    f.put(keel::String("bytes", mr), Value::scalar(keel::as<keel::f64>(st->size), mr));
    f.put(keel::String("isdir", mr), Value::logicalScalar(isDir, mr));
    f.put(keel::String("isfile", mr), Value::logicalScalar(isFile, mr));
    f.put(keel::String("mtime", mr), Value::scalar(keel::as<keel::f64>(st->mtime), mr));
    f.put(keel::String("mtimeNs", mr), Value::scalar(keel::as<keel::f64>(st->mtimeNs), mr));
    return res;
}

Value isfile(const Value &path, FsContext *fs, keel::Allocator *mr)
{
    return checkFsKind(path, fs, FileStat::Kind::File, mr);
}

Value isfolder(const Value &path, FsContext *fs, keel::Allocator *mr)
{
    return checkFsKind(path, fs, FileStat::Kind::Directory, mr);
}

namespace detail {

Value os_pwd(PluginContext *ctx, keel::Allocator *mr)
{
    return pwd(ctxFsMut(ctx), mr);
}

void os_cd(const Value &dirVal, PluginContext *ctx, keel::MutArrayRef<Value> outs, keel::Allocator *mr)
{
    if (dirVal.isUnset() && outs.empty()) {
        keel::String c = getActualCwd(ctxFsMut(ctx), mr);
        c.push_back('\n');
        if (ctx) ctx->outputText(c.as_ref());
        return;
    }
    if (!dirVal.isUnset() && !dirVal.isText())
        throw Error("cd: directory must be a string");
    if (!dirVal.isUnset()) {
        const keel::String raw = dirVal.toString();
        auto rp = resolveUserPath(ctxFsMut(ctx), ctx, raw.as_ref(), mr);
        if (!rp.fs)
            throw Error(keel::format("cd: cannot resolve '{}'", raw));
        auto st = rp.fs->stat(rp.path);
        if (!st || st->kind != FileStat::Kind::Directory)
            throw Error(keel::format("cd: not a directory: {}", raw));
        const keel::String prev = getActualCwd(ctxFsMut(ctx), mr);
        if (auto *fsc = ctxFsMut(ctx))
            fsc->setCwd(rp.path);
        if (!outs.empty())
            outs[0] = Value::fromString(prev.as_ref(), mr);
        return;
    }
    if (!outs.empty())
        outs[0] = pwd(ctxFsMut(ctx), mr);
}

void os_dir(const Value &targetVal, PluginContext *ctx, keel::MutArrayRef<Value> outs, keel::Allocator *mr)
{
    FsContext::ResolvedPath rp;
    auto entries = listMatchingEntries(targetVal, ctxFsMut(ctx), ctx, mr, rp);
    if (!outs.empty()) {
        outs[0] = buildDirStructArray(entries, rp, mr);
        return;
    }
    keel::String out(mr);
    for (const auto &e : entries) {
        out.append(e.name);
        if (e.isDirectory) out.push_back('/');
        out.push_back('\n');
    }
    if (ctx) ctx->outputText(out.as_ref());
}

void os_ls(const Value &targetVal, PluginContext *ctx, keel::MutArrayRef<Value> outs, keel::Allocator *mr)
{
    FsContext::ResolvedPath rp;
    auto entries = listMatchingEntries(targetVal, ctxFsMut(ctx), ctx, mr, rp);
    keel::String out(mr);
    if (outs.empty()) {
        for (const auto &e : entries) {
            out.append(e.name);
            if (e.isDirectory) out.push_back('/');
            out.push_back('\n');
        }
        if (ctx) ctx->outputText(out.as_ref());
    } else {
        for (keel::usize i = 0u; i < entries.size(); ++i) {
            if (i > 0u) out.append("  ");
            out.append(entries[i].name);
        }
        outs[0] = Value::fromString(out.as_ref(), mr);
    }
}

void os_stat(const Value &target, PluginContext *ctx, keel::MutArrayRef<Value> outs, keel::Allocator *mr)
{
    const keel::String p = requireTextArg(target, "stat: requires a path string", "stat", "numkit:stat:badArg");
    auto rp = resolveUserPath(ctxFsMut(ctx), ctx, p.as_ref(), mr);
    if (!rp.fs)
        throw Error(keel::format("stat: cannot resolve '{}'", p));
    auto st = rp.fs->stat(rp.path);
    if (!st)
        throw Error(keel::format("stat: '{}' not found", p));
    if (!outs.empty()) {
        outs[0] = stat(Value::fromString(rp.path.as_ref(), mr), ctxFsMut(ctx), mr);
        return;
    }
    if (ctx) {
        const keel::StringRef kindStr = (st->kind == FileStat::Kind::Directory) ? "directory"
                                      : ((st->kind == FileStat::Kind::File) ? "file" : "other");
        const keel::String szStr = formatBytesHuman(keel::as<keel::u64>(st->size > 0 ? st->size : 0), mr);
        const keel::String txt = keel::format_alloc(
            mr, "  Path: {}\n  Type: {}\n  Size: {} ({} B)\n  MTime: {} s\n",
            rp.path, kindStr, szStr, st->size, st->mtime);
        ctx->outputText(txt.as_ref());
    }
}

Value os_isfile(const Value &path, PluginContext *ctx, keel::Allocator *mr) { return isfile(path, ctxFsMut(ctx), mr); }
Value os_isfolder(const Value &path, PluginContext *ctx, keel::Allocator *mr) { return isfolder(path, ctxFsMut(ctx), mr); }

} // namespace detail

} // namespace numkit::os
