// src/text_search_hash.cpp
//
// File viewing, regular-expression grep, file discovery, and streaming checksums:
// type, head, tail, grep, findfiles, sha256sum, crc32sum.

#include "os_internal.hpp"

#include <keel/arena.h>
#include <keel/crypto/digest.h>
#include <keel/exception.h>
#include <keel/regex.h>

#include <numkit/value/argcheck.hpp>
#include <numkit/value/cell_ops.hpp>
#include <numkit/value/struct_ops.hpp>

namespace numkit::os {

namespace {

keel::String readVfsText(const FsContext *fs, PluginContext *ctx, keel::StringRef userPath,
                         keel::StringRef fnName, keel::Allocator *mr)
{
    auto rp = detail::resolveUserPath(fs, ctx, userPath, mr);
    if (!rp.fs)
        throw Error(keel::format("{}: cannot resolve '{}'", fnName, userPath));
    try {
        return rp.fs->readFile(rp.path.as_ref());
    } catch (const keel::Exception &e) {
        throw Error(keel::format("{}: {}", fnName, e.what()));
    }
}

keel::Array<keel::StringRef> splitTextLines(keel::StringRef content, keel::Allocator *alloc)
{
    keel::Array<keel::StringRef> out(alloc);
    if (content.empty())
        return out;
    keel::usize pos = 0u;
    while (pos < content.size()) {
        const keel::usize nl = content.find('\n', pos);
        const keel::usize end = (nl == keel::kInvalidIndex) ? content.size() : nl;
        keel::StringRef line = content.substr(pos, end - pos);
        if (!line.empty() && line.back() == '\r')
            line.remove_suffix(1u);
        out.push_back(line);
        if (nl == keel::kInvalidIndex)
            break;
        pos = nl + 1u;
    }
    return out;
}

keel::usize parseLineCount(const Value &linesVal, keel::StringRef fnName)
{
    if (linesVal.isUnset())
        return 10u;
    if (linesVal.isText()) {
        const keel::String s = linesVal.toString();
        auto parsed = keel::parse_u64(s.as_ref().trim());
        if (parsed.is_err())
            throw Error(keel::format("{}: line count must be a non-negative integer", fnName));
        return keel::as<keel::usize>(*parsed);
    }
    const keel::f64 d = argcheck::expectedReal(linesVal, 2, "lines", fnName);
    argcheck::expectedNonNegative(d, 2, "lines", fnName);
    const keel::i32 n = argcheck::expectedInteger(d, 2, "lines", fnName);
    return keel::as<keel::usize>(n);
}

struct GrepHit
{
    keel::String file;
    keel::usize line = 0;
    keel::String text;
};

void grepSingleFile(VirtualFS &vfs, keel::StringRef filePath, const keel::regex::Regex &rx,
                    keel::Array<GrepHit> &hits, keel::Allocator *mr)
{
    keel::String content;
    try {
        content = vfs.readFile(filePath);
    } catch (...) {
        return;
    }
    // Skip obvious binary files containing NUL bytes in the first 512 bytes.
    const keel::usize probeN = content.size() < 512u ? content.size() : 512u;
    for (keel::usize i = 0u; i < probeN; ++i) {
        if (content[i] == '\0') return;
    }
    keel::ArenaTemp scratch = keel::get_scratch(mr);
    const auto lines = splitTextLines(content.as_ref(), scratch.allocator());
    for (keel::usize i = 0u; i < lines.size(); ++i) {
        if (rx.find(lines[i]).has_value()) {
            hits.push_back(GrepHit{
                keel::String::from(filePath, mr),
                i + 1u,
                keel::String::from(lines[i], mr),
            });
        }
    }
}

void grepWalkVfs(VirtualFS &vfs, keel::StringRef path, const keel::regex::Regex &rx,
                 keel::Array<GrepHit> &hits, keel::Allocator *mr)
{
    auto st = vfs.stat(path);
    if (!st) return;
    if (st->kind == FileStat::Kind::File) {
        grepSingleFile(vfs, path, rx, hits, mr);
        return;
    }
    if (st->kind != FileStat::Kind::Directory)
        return;
    auto entries = vfs.listDir(path);
    for (const auto &e : entries) {
        if (e.name.empty() || e.name == "." || e.name == ".." || e.name == ".git")
            continue;
        const keel::String child = keel::path_join(path, e.name.as_ref(), mr);
        if (e.isDirectory)
            grepWalkVfs(vfs, child.as_ref(), rx, hits, mr);
        else
            grepSingleFile(vfs, child.as_ref(), rx, hits, mr);
    }
}

void findWalkVfs(VirtualFS &vfs, keel::StringRef dirPath, keel::StringRef globPat,
                 keel::Array<keel::String> &matches, keel::Allocator *mr)
{
    keel::Array<DirEntry> entries;
    try {
        entries = vfs.listDir(dirPath);
    } catch (...) {
        return;
    }
    for (const auto &e : entries) {
        if (e.name.empty() || e.name == "." || e.name == "..")
            continue;
        const keel::String child = keel::path_join(dirPath, e.name.as_ref(), mr);
        if (!e.isDirectory) {
            if (globPat.empty() || detail::globMatch(globPat, e.name.as_ref()))
                matches.push_back(child.clone(mr));
        } else {
            if (!globPat.empty() && detail::globMatch(globPat, e.name.as_ref()))
                matches.push_back(child.clone(mr));
            findWalkVfs(vfs, child.as_ref(), globPat, matches, mr);
        }
    }
}

keel::u32 updateCrc32(keel::u32 crc, keel::ArrayRef<keel::u8> data) noexcept
{
    keel::u32 c = ~crc;
    for (keel::usize i = 0u; i < data.size(); ++i) {
        c ^= keel::as<keel::u32>(data[i]);
        for (keel::u32 bit = 0u; bit < 8u; ++bit)
            c = (c >> 1u) ^ (0xEDB88320u & (0u - (c & 1u)));
    }
    return ~c;
}

} // namespace

void type(keel::StringRef filename, keel::FunctionRef<void(keel::StringRef)> out,
          FsContext *fs, keel::Allocator *mr)
{
    const keel::String content = readVfsText(fs, nullptr, filename, "type", mr);
    out(content.as_ref());
    if (content.empty() || content.back() != '\n')
        out("\n");
}

Value writefile(const Value &filename, const Value &content, FsContext *fs, keel::Allocator *mr)
{
    const keel::String fname = detail::requireTextArg(filename, "writefile: filename must be text", "writefile", "numkit:writefile:badPath");
    const keel::String body = detail::requireTextArg(content, "writefile: content must be text", "writefile", "numkit:writefile:badContent");
    auto rp = detail::resolveUserPath(fs, nullptr, fname.as_ref(), mr);
    if (!rp.fs)
        throw Error(keel::format("writefile: cannot resolve '{}'", fname));
    try {
        rp.fs->writeFile(rp.path.as_ref(), body.as_ref());
    } catch (const keel::Exception &e) {
        throw Error(keel::format("writefile: {}", e.what()));
    }
    return Value::logicalScalar(true, mr);
}

Value head(const Value &filename, const Value &linesVal, FsContext *fs, keel::Allocator *mr)
{
    const keel::String fname = detail::requireTextArg(filename, "head: requires a filename", "head", "numkit:head:badArg");
    const keel::usize nLines = parseLineCount(linesVal, "head");
    const keel::String content = readVfsText(fs, nullptr, fname.as_ref(), "head", mr);
    keel::ArenaTemp scratch = keel::get_scratch(mr);
    const auto all = splitTextLines(content.as_ref(), scratch.allocator());
    const keel::usize take = (nLines < all.size()) ? nLines : all.size();
    keel::String out(mr);
    for (keel::usize i = 0u; i < take; ++i) {
        out.append(all[i]);
        out.push_back('\n');
    }
    return detail::charValue(mr, out.as_ref());
}

Value tail(const Value &filename, const Value &linesVal, FsContext *fs, keel::Allocator *mr)
{
    const keel::String fname = detail::requireTextArg(filename, "tail: requires a filename", "tail", "numkit:tail:badArg");
    const keel::usize nLines = parseLineCount(linesVal, "tail");
    const keel::String content = readVfsText(fs, nullptr, fname.as_ref(), "tail", mr);
    keel::ArenaTemp scratch = keel::get_scratch(mr);
    const auto all = splitTextLines(content.as_ref(), scratch.allocator());
    const keel::usize start = (nLines < all.size()) ? (all.size() - nLines) : 0u;
    keel::String out(mr);
    for (keel::usize i = start; i < all.size(); ++i) {
        out.append(all[i]);
        out.push_back('\n');
    }
    return detail::charValue(mr, out.as_ref());
}

Value grep(const Value &pattern, const Value &target, FsContext *fs, keel::Allocator *mr)
{
    const keel::String pat = detail::requireTextArg(pattern, "grep: pattern must be text", "grep", "numkit:grep:badPattern");
    auto compiled = keel::regex::Regex::compile(pat.as_ref());
    if (compiled.is_err())
        throw Error(keel::format("grep: invalid regex '{}'", pat));

    const keel::String tgt = target.isUnset() ? keel::String::from(".", mr)
        : detail::requireTextArg(target, "grep: target path must be text", "grep", "numkit:grep:badTarget");

    keel::ArenaTemp scratch = keel::get_scratch(mr);
    keel::Array<GrepHit> hits(scratch.allocator());

    if (detail::hasWildcard(tgt.as_ref())) {
        FsContext::ResolvedPath rp;
        auto entries = detail::listMatchingEntries(target, fs, nullptr, scratch.allocator(), rp);
        for (const auto &e : entries) {
            const keel::String full = keel::path_join(rp.path.as_ref(), e.name.as_ref(), scratch.allocator());
            grepWalkVfs(*rp.fs, full.as_ref(), *compiled, hits, scratch.allocator());
        }
    } else {
        auto rp = detail::resolveUserPath(fs, nullptr, tgt.as_ref(), scratch.allocator());
        if (!rp.fs || !rp.fs->exists(rp.path.as_ref()))
            throw Error(keel::format("grep: '{}' not found", tgt));
        grepWalkVfs(*rp.fs, rp.path.as_ref(), *compiled, hits, scratch.allocator());
    }

    if (hits.empty())
        return structs::create(mr);
    Value arr = structs::createArray(hits.size(), 1u, mr);
    for (keel::usize i = 0u; i < hits.size(); ++i) {
        auto &f = structs::arrayElemMut(arr, i);
        f.put(keel::String("file", mr), Value::fromString(hits[i].file.as_ref(), mr));
        f.put(keel::String("line", mr), Value::scalar(keel::as<keel::f64>(hits[i].line), mr));
        f.put(keel::String("text", mr), Value::fromString(hits[i].text.as_ref(), mr));
    }
    return arr;
}

Value findfiles(const Value &root, const Value &pattern, FsContext *fs, keel::Allocator *mr)
{
    keel::String rootStr = keel::String::from(".", mr);
    keel::String patStr(mr);
    if (!root.isUnset() && pattern.isUnset()) {
        keel::String arg = detail::requireTextArg(root, "findfiles: argument must be text", "findfiles", "numkit:findfiles:badArg");
        if (detail::hasWildcard(arg.as_ref()))
            patStr = keel::move(arg);
        else
            rootStr = keel::move(arg);
    } else {
        if (!root.isUnset())
            rootStr = detail::requireTextArg(root, "findfiles: root must be text", "findfiles", "numkit:findfiles:badRoot");
        if (!pattern.isUnset())
            patStr = detail::requireTextArg(pattern, "findfiles: pattern must be text", "findfiles", "numkit:findfiles:badPattern");
    }

    auto rp = detail::resolveUserPath(fs, nullptr, rootStr.as_ref(), mr);
    if (!rp.fs || !rp.fs->exists(rp.path.as_ref()))
        throw Error(keel::format("findfiles: '{}' not found", rootStr));

    keel::ArenaTemp scratch = keel::get_scratch(mr);
    keel::Array<keel::String> matches(scratch.allocator());
    findWalkVfs(*rp.fs, rp.path.as_ref(), patStr.as_ref(), matches, scratch.allocator());

    Value out = cells::create(matches.size(), matches.empty() ? 0u : 1u, mr);
    for (keel::usize i = 0u; i < matches.size(); ++i)
        cells::atMut(out, i) = detail::charValue(mr, matches[i].as_ref());
    return out;
}

Value sha256sum(const Value &filename, FsContext *fs, keel::Allocator *mr)
{
    const keel::String fname = detail::requireTextArg(filename, "sha256sum: requires a filename", "sha256sum", "numkit:sha256sum:badArg");
    auto rp = detail::resolveUserPath(fs, nullptr, fname.as_ref(), mr);
    if (!rp.fs)
        throw Error(keel::format("sha256sum: cannot resolve '{}'", fname));
    keel::UniquePtr<keel::ByteReader> reader;
    try {
        reader = rp.fs->openRead(rp.path.as_ref());
    } catch (const keel::Exception &e) {
        throw Error(keel::format("sha256sum: {}", e.what()));
    }
    keel::crypto::Sha256 hasher;
    keel::u8 chunk[16384];
    keel::u64 offset = 0ULL;
    const keel::u64 total = reader->size();
    while (offset < total) {
        auto n = reader->read_at(offset, keel::MutArrayRef<keel::u8>(chunk, sizeof(chunk)));
        if (n.is_err())
            throw Error(keel::format("sha256sum: {}", keel::error_message(n.error())));
        if (*n == 0u) break;
        hasher.update(keel::ArrayRef<keel::u8>(chunk, *n));
        offset += keel::as<keel::u64>(*n);
    }
    const auto digest = hasher.finalize();
    static constexpr char kHex[] = "0123456789abcdef";
    char hex[64];
    for (keel::usize i = 0u; i < 32u; ++i) {
        hex[i * 2u] = kHex[(digest[i] >> 4u) & 0x0Fu];
        hex[i * 2u + 1u] = kHex[digest[i] & 0x0Fu];
    }
    return detail::charValue(mr, keel::StringRef(hex, 64u));
}

Value crc32sum(const Value &filename, FsContext *fs, keel::Allocator *mr)
{
    const keel::String fname = detail::requireTextArg(filename, "crc32sum: requires a filename", "crc32sum", "numkit:crc32sum:badArg");
    auto rp = detail::resolveUserPath(fs, nullptr, fname.as_ref(), mr);
    if (!rp.fs)
        throw Error(keel::format("crc32sum: cannot resolve '{}'", fname));
    keel::UniquePtr<keel::ByteReader> reader;
    try {
        reader = rp.fs->openRead(rp.path.as_ref());
    } catch (const keel::Exception &e) {
        throw Error(keel::format("crc32sum: {}", e.what()));
    }
    keel::u32 crc = 0u;
    keel::u8 chunk[16384];
    keel::u64 offset = 0ULL;
    const keel::u64 total = reader->size();
    while (offset < total) {
        auto n = reader->read_at(offset, keel::MutArrayRef<keel::u8>(chunk, sizeof(chunk)));
        if (n.is_err())
            throw Error(keel::format("crc32sum: {}", keel::error_message(n.error())));
        if (*n == 0u) break;
        crc = updateCrc32(crc, keel::ArrayRef<keel::u8>(chunk, *n));
        offset += keel::as<keel::u64>(*n);
    }
    const keel::String hex = keel::format_alloc(mr, "{:08x}", crc);
    return detail::charValue(mr, hex.as_ref());
}

namespace detail {

void os_type(const Value &filename, PluginContext *ctx, keel::MutArrayRef<Value> outs, keel::Allocator *mr)
{
    const keel::String fname = requireTextArg(filename, "type: requires a filename string", "type", "nk:type:nargin");
    const keel::String content = readVfsText(ctxFsMut(ctx), ctx, fname.as_ref(), "type", mr);
    if (!outs.empty()) {
        outs[0] = charValue(mr, content.as_ref());
        return;
    }
    if (ctx) {
        ctx->outputText(content.as_ref());
        if (content.empty() || content.back() != '\n')
            ctx->outputText("\n");
    }
}

void os_writefile(const Value &filename, const Value &content, PluginContext *ctx, keel::MutArrayRef<Value> outs, keel::Allocator *mr)
{
    const keel::String fname = requireTextArg(filename, "writefile: filename must be text", "writefile", "numkit:writefile:badPath");
    const keel::String body = requireTextArg(content, "writefile: content must be text", "writefile", "numkit:writefile:badContent");
    auto rp = resolveUserPath(ctxFsMut(ctx), ctx, fname.as_ref(), mr);
    if (!rp.fs)
        throw Error(keel::format("writefile: cannot resolve '{}'", fname));
    try {
        rp.fs->writeFile(rp.path.as_ref(), body.as_ref());
    } catch (const keel::Exception &e) {
        throw Error(keel::format("writefile: {}", e.what()));
    }
    if (!outs.empty())
        outs[0] = Value::logicalScalar(true, mr);
}

void os_head(const Value &filename, const Value &linesVal, PluginContext *ctx, keel::MutArrayRef<Value> outs, keel::Allocator *mr)
{
    const keel::String fname = requireTextArg(filename, "head: requires a filename", "head", "numkit:head:badArg");
    auto rp = resolveUserPath(ctxFsMut(ctx), ctx, fname.as_ref(), mr);
    if (!rp.fs) throw Error(keel::format("head: cannot resolve '{}'", fname));
    Value v = head(Value::fromString(rp.path.as_ref(), mr), linesVal, ctxFsMut(ctx), mr);
    if (!outs.empty()) outs[0] = keel::move(v);
    else if (ctx) ctx->outputText(v.toString().as_ref());
}

void os_tail(const Value &filename, const Value &linesVal, PluginContext *ctx, keel::MutArrayRef<Value> outs, keel::Allocator *mr)
{
    const keel::String fname = requireTextArg(filename, "tail: requires a filename", "tail", "numkit:tail:badArg");
    auto rp = resolveUserPath(ctxFsMut(ctx), ctx, fname.as_ref(), mr);
    if (!rp.fs) throw Error(keel::format("tail: cannot resolve '{}'", fname));
    Value v = tail(Value::fromString(rp.path.as_ref(), mr), linesVal, ctxFsMut(ctx), mr);
    if (!outs.empty()) outs[0] = keel::move(v);
    else if (ctx) ctx->outputText(v.toString().as_ref());
}

void os_grep(const Value &pattern, const Value &target, PluginContext *ctx, keel::MutArrayRef<Value> outs, keel::Allocator *mr)
{
    Value v = grep(pattern, target, ctxFsMut(ctx), mr);
    if (!outs.empty()) {
        outs[0] = keel::move(v);
        return;
    }
    if (!ctx) return;
    if (!v.isStruct() || v.numel() == 0u || structs::arrayElem(v, 0u).empty()) return;
    keel::String out(mr);
    const keel::usize n = v.numel();
    for (keel::usize i = 0u; i < n; ++i) {
        const auto &el = structs::arrayElem(v, i);
        const Value *f = el.get("file");
        const Value *l = el.get("line");
        const Value *t = el.get("text");
        if (f && l && t)
            out.append(keel::format_alloc(mr, "{}:{}: {}\n", f->toString(), keel::as<keel::u64>(l->toScalar()), t->toString()));
    }
    ctx->outputText(out.as_ref());
}

void os_findfiles(const Value &root, const Value &pattern, PluginContext *ctx, keel::MutArrayRef<Value> outs, keel::Allocator *mr)
{
    Value v = findfiles(root, pattern, ctxFsMut(ctx), mr);
    if (!outs.empty()) {
        outs[0] = keel::move(v);
        return;
    }
    if (!ctx) return;
    keel::String out(mr);
    for (keel::usize i = 0u; i < v.numel(); ++i) {
        out.append(cells::at(v, i).toString());
        out.push_back('\n');
    }
    ctx->outputText(out.as_ref());
}

void os_sha256sum(const Value &filename, PluginContext *ctx, keel::MutArrayRef<Value> outs, keel::Allocator *mr)
{
    Value v = sha256sum(filename, ctxFsMut(ctx), mr);
    if (!outs.empty()) outs[0] = keel::move(v);
    else if (ctx) ctx->outputText(keel::format_alloc(mr, "{}  {}\n", v.toString(), filename.toString()).as_ref());
}

void os_crc32sum(const Value &filename, PluginContext *ctx, keel::MutArrayRef<Value> outs, keel::Allocator *mr)
{
    Value v = crc32sum(filename, ctxFsMut(ctx), mr);
    if (!outs.empty()) outs[0] = keel::move(v);
    else if (ctx) ctx->outputText(keel::format_alloc(mr, "{}  {}\n", v.toString(), filename.toString()).as_ref());
}

} // namespace detail

} // namespace numkit::os
