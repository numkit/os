// src/paths.cpp
//
// Cross-platform path manipulation & temporary path generation:
// filesep, pathsep, fullfile, fileparts, tempdir, tempname, genpath.

#include "os_internal.hpp"

#include <keel/arena.h>
#include <keel/atomic.h>
#include <keel/exception.h>
#include <keel/number.h>
#include <keel/process.h>
#include <keel/random.h>
#include <keel/time.h>

#include <numkit/value/cell_ops.hpp>
#include <numkit/value/string_ops.hpp>

namespace numkit::os {

namespace {

constexpr char kNativeSep = keel::fs_native_sep();

keel::StringRef ltrimSep(keel::StringRef s) noexcept
{
    keel::usize start = 0u;
    while (start < s.size() && detail::isSep(s[start])) ++start;
    return s.substr(start);
}

keel::String joinPathParts(keel::ArrayRef<keel::StringRef> parts, keel::Allocator *mr)
{
    char sep = kNativeSep;
    for (keel::StringRef p : parts) {
        if (p.find('/') != keel::kInvalidIndex && p.find('\\') == keel::kInvalidIndex) {
            sep = '/';
            break;
        }
    }
    keel::String out(mr);
    for (keel::StringRef p : parts) {
        if (p.empty()) continue;
        if (out.empty()) {
            out.assign(p);
            continue;
        }
        while (!out.empty() && detail::isSep(out.back()))
            out.pop_back();
        out.push_back(sep);
        out.append(ltrimSep(p));
    }
    return out;
}

template <typename PartT>
Value fullfileImpl(keel::ArrayRef<PartT> parts, keel::Allocator *mr)
{
    if (parts.empty())
        return Value::matrix(0u, 0u, ValueType::CHAR, mr);
    keel::ArenaTemp scratch = keel::get_scratch(mr);
    keel::Array<keel::StringRef> refs(scratch.allocator());
    refs.reserve(parts.size());
    for (const auto &p : parts) refs.push_back(keel::StringRef(p));
    const keel::String joined = joinPathParts(refs.as_ref(), scratch.allocator());
    return detail::charValue(mr, joined.as_ref());
}

void splitFileparts(keel::StringRef path, keel::StringRef &folder,
                    keel::StringRef &name, keel::StringRef &ext) noexcept
{
    const keel::usize lastSep = detail::lastSepPos(path);
    keel::StringRef base;
    if (lastSep == keel::kInvalidIndex) {
        folder = "";
        base = path;
    } else {
        folder = (lastSep == 0u) ? path.substr(0u, 1u) : path.substr(0u, lastSep);
        base = path.substr(lastSep + 1u);
    }
    name = base;
    ext = {};
    if (!base.empty()) {
        const keel::usize dot = base.rfind('.');
        if (dot != keel::kInvalidIndex && dot > 0u) {
            name = base.substr(0u, dot);
            ext = base.substr(dot);
        }
    }
}

void genpathCollect(const FsContext &fs, keel::StringRef dir, keel::String &out)
{
    if (!out.empty())
        out.push_back(';');
    out.append(dir);
    try {
        auto rp = fs.resolvePath(dir);
        if (!rp.fs) return;
        auto entries = rp.fs->listDir(rp.path);
        for (const auto &e : entries) {
            if (!e.isDirectory || e.name.empty()) continue;
            if (e.name[0] == '@' || e.name[0] == '+' || e.name[0] == '.' || e.name == "private")
                continue;
            keel::String sub(dir);
            sub.push_back('/');
            sub.append(e.name);
            genpathCollect(fs, sub.as_ref(), out);
        }
    } catch (...) {
    }
}

} // namespace

Value filesep(keel::Allocator *mr)
{
    const char sep[1] = {kNativeSep};
    return detail::charValue(mr, keel::StringRef(sep, 1u));
}

Value pathsep(keel::Allocator *mr)
{
    const char sep[1] = {keel::fs_path_list_sep()};
    return Value::fromString(keel::StringRef(sep, 1u), mr);
}

Value fullfile(keel::ArrayRef<keel::String> parts, keel::Allocator *mr) { return fullfileImpl(parts, mr); }
Value fullfile(keel::ArrayRef<keel::StringRef> parts, keel::Allocator *mr) { return fullfileImpl(parts, mr); }
Value fullfile(keel::ArrayRef<Value> opts, keel::Allocator *mr) { return detail::os_fullfile(opts, mr); }

void fileparts(keel::StringRef path, keel::MutArrayRef<Value> outs, keel::Allocator *mr)
{
    keel::StringRef folder, name, ext;
    splitFileparts(path, folder, name, ext);
    if (!outs.empty()) outs[0] = detail::charValue(mr, folder);
    if (outs.size() > 1u) outs[1] = detail::charValue(mr, name);
    if (outs.size() > 2u) outs[2] = detail::charValue(mr, ext);
}

void fileparts(const Value &path, keel::MutArrayRef<Value> outs, keel::Allocator *mr)
{
    if (path.type() == ValueType::STRING) {
        if (path.numel() == 1u) {
            keel::StringRef folder, name, ext;
            splitFileparts(strings::elemRef(path, 0u), folder, name, ext);
            if (!outs.empty()) outs[0] = strings::scalar(folder, mr);
            if (outs.size() > 1u) outs[1] = strings::scalar(name, mr);
            if (outs.size() > 2u) outs[2] = strings::scalar(ext, mr);
            return;
        }
        const auto &d = path.dims();
        Value outF = strings::array(d.rows(), d.cols(), mr);
        Value outN = (outs.size() > 1u) ? strings::array(d.rows(), d.cols(), mr) : Value();
        Value outE = (outs.size() > 2u) ? strings::array(d.rows(), d.cols(), mr) : Value();
        for (keel::usize i = 0u; i < path.numel(); ++i) {
            keel::StringRef folder, name, ext;
            splitFileparts(strings::elemRef(path, i), folder, name, ext);
            strings::elemSet(outF, i, folder);
            if (outs.size() > 1u) strings::elemSet(outN, i, name);
            if (outs.size() > 2u) strings::elemSet(outE, i, ext);
        }
        if (!outs.empty()) outs[0] = keel::move(outF);
        if (outs.size() > 1u) outs[1] = keel::move(outN);
        if (outs.size() > 2u) outs[2] = keel::move(outE);
        return;
    }
    const keel::String s = detail::requireTextArg(
        path, "fileparts: requires a string path", "fileparts", "nk:fileparts:nargin");
    fileparts(s.as_ref(), outs, mr);
}

Value tempdir(FsContext *fs, keel::Allocator *mr)
{
    const FsContext &fsc = detail::effectiveFs(fs);
    keel::String td(mr);
    FsContext::ResolvedPath resolved{};
    try {
        resolved = fsc.resolvePath(".");
    } catch (const keel::Exception &e) {
        throw Error(e.what());
    }
    if (resolved.fs) {
        try { td = resolved.fs->tempArea(); } catch (...) { td.clear(); }
    }
    if (td.empty()) {
        auto p = keel::fs_temp_dir(mr);
        if (p.is_ok()) td.assign(p->as_ref());
    }
    if (!td.empty() && !detail::isSep(td.back()))
        td.push_back(kNativeSep);
    return detail::charValue(mr, td.as_ref());
}

Value tempname(const Value &dir, FsContext *fs, keel::Allocator *mr)
{
    static keel::Atomic<keel::u64> counter{0u};
    const keel::u64 n = counter.fetch_add(1u, keel::MemoryOrder::Relaxed);
    const keel::u64 pid = keel::process_id();
    const keel::u64 ns = keel::monotonic_ns();

    static thread_local keel::random::Xoshiro256PlusPlus rng = []() {
        auto r = keel::random::Xoshiro256PlusPlus::from_os();
        if (r.is_ok()) return r.value();
        return keel::random::Xoshiro256PlusPlus(
            keel::as<keel::u64>(keel::wall_clock_ns()) ^ (keel::process_id() * 0x9E3779B97F4A7C15ULL));
    }();
    const keel::u64 r = rng.next_u64();

    keel::String out;
    if (!dir.isUnset()) {
        if (!dir.isText())
            throw Error("tempname: directory argument must be text", 0, 0, "tempname", "", "numkit:tempname:badDir");
        out = dir.toString();
        if (!out.empty() && !detail::isSep(out.back()))
            out.push_back(kNativeSep);
    }
    if (out.empty())
        out = tempdir(fs, mr).toString();
    char hexBuf[32];
    out.append("tp");
    out.append(keel::format_u64_to(pid, 16, false, hexBuf));
    out.push_back('_');
    out.append(keel::format_u64_to(ns, 16, false, hexBuf));
    out.push_back('_');
    out.append(keel::format_u64_to(r, 16, false, hexBuf));
    out.push_back('_');
    out.append(keel::format_u64_to(n, 16, false, hexBuf));
    return detail::charValue(mr, out.as_ref());
}

Value tempname(FsContext *fs, keel::Allocator *mr) { return tempname(Value(), fs, mr); }

Value genpath(keel::StringRef dir, FsContext *fs, keel::Allocator *mr)
{
    const FsContext &fsc = detail::effectiveFs(fs);
    keel::String result(mr);
    genpathCollect(fsc, dir, result);
    return Value::fromString(result.as_ref(), mr);
}

namespace detail {

Value os_filesep(keel::Allocator *mr) { return filesep(mr); }
Value os_pathsep(keel::Allocator *mr) { return pathsep(mr); }

Value os_fullfile(keel::ArrayRef<Value> opts, keel::Allocator *mr)
{
    if (opts.empty())
        return Value::matrix(0u, 0u, ValueType::CHAR, mr);

    bool anyString = false;
    bool anyCell = false;
    keel::usize outRows = 1u;
    keel::usize outCols = 1u;
    bool hasShape = false;

    for (const auto &a : opts) {
        if (a.type() == ValueType::STRING) {
            anyString = true;
            if (a.numel() > 1u) {
                if (hasShape && (a.dims().rows() != outRows || a.dims().cols() != outCols))
                    throw Error("fullfile: incompatible input dimensions", 0, 0, "fullfile", "", "nk:fullfile:badDim");
                outRows = a.dims().rows();
                outCols = a.dims().cols();
                hasShape = true;
            }
        } else if (a.isCell()) {
            anyCell = true;
            if (a.numel() == 0u)
                return cells::create(a.dims().rows(), a.dims().cols(), mr);
            if (hasShape && (a.dims().rows() != outRows || a.dims().cols() != outCols))
                throw Error("fullfile: incompatible cell dimensions", 0, 0, "fullfile", "", "nk:fullfile:badDim");
            outRows = a.dims().rows();
            outCols = a.dims().cols();
            hasShape = true;
        } else if (!a.isText()) {
            throw Error("fullfile: all arguments must be strings or cell arrays of strings",
                        0, 0, "fullfile", "", "nk:fullfile:badArg");
        }
    }

    keel::ArenaTemp scratch = keel::get_scratch(mr);
    const keel::usize nOut = outRows * outCols;
    auto buildAt = [&](keel::usize idx) -> keel::String {
        keel::Array<keel::String> owned(scratch.allocator());
        keel::Array<keel::StringRef> refs(scratch.allocator());
        owned.reserve(opts.size());
        refs.reserve(opts.size());
        for (const auto &a : opts) {
            if (a.isCell()) {
                const Value &el = (a.numel() == 1u) ? cells::at(a, 0u) : cells::at(a, idx);
                if (!el.isText())
                    throw Error("fullfile: cell elements must be text", 0, 0, "fullfile", "", "nk:fullfile:badArg");
                owned.push_back(el.toString());
            } else if (a.type() == ValueType::STRING && a.numel() > 1u) {
                owned.push_back(keel::String::from(strings::elemRef(a, idx), scratch.allocator()));
            } else {
                owned.push_back(a.toString());
            }
            refs.push_back(owned.back().as_ref());
        }
        return joinPathParts(refs.as_ref(), scratch.allocator());
    };

    if (!anyCell && !anyString)
        return charValue(mr, buildAt(0u).as_ref());
    if (!anyCell && anyString && nOut == 1u)
        return strings::scalar(buildAt(0u).as_ref(), mr);
    if (anyString) {
        Value out = strings::array(outRows, outCols, mr);
        for (keel::usize i = 0u; i < nOut; ++i)
            strings::elemSet(out, i, buildAt(i).as_ref());
        return out;
    }
    Value out = cells::create(outRows, outCols, mr);
    for (keel::usize i = 0u; i < nOut; ++i)
        cells::atMut(out, i) = charValue(mr, buildAt(i).as_ref());
    return out;
}

Value os_tempdir(PluginContext *ctx, keel::Allocator *mr) { return tempdir(ctxFsMut(ctx), mr); }
Value os_tempname(const Value &dir, PluginContext *ctx, keel::Allocator *mr) { return tempname(dir, ctxFsMut(ctx), mr); }
Value os_genpath(const Value &dirVal, PluginContext *ctx, keel::Allocator *mr)
{
    const keel::String root = requireTextArg(
        dirVal, "genpath: requires a string directory name", "genpath", "nk:genpath:nargin");
    return genpath(root.as_ref(), ctxFsMut(ctx), mr);
}

} // namespace detail

} // namespace numkit::os
