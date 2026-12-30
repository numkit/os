// src/fs_space.cpp
//
// Mounted filesystem capacity and directory usage commands:
// df (disks), du.

#include "os_internal.hpp"

#include <keel/arena.h>

#include <numkit/value/struct_ops.hpp>

namespace numkit::os {

namespace {

keel::u64 computeVfsDirSize(VirtualFS &vfs, keel::StringRef path)
{
    auto st = vfs.stat(path);
    if (!st)
        throw Error(keel::format("du: '{}' not found", path));
    if (st->kind != FileStat::Kind::Directory)
        return keel::as<keel::u64>(st->size > 0 ? st->size : 0);
    keel::u64 total = 0ULL;
    auto entries = vfs.listDir(path);
    for (const auto &e : entries) {
        if (e.name == "." || e.name == "..") continue;
        const keel::String child = keel::path_join(path, e.name.as_ref());
        total += computeVfsDirSize(vfs, child.as_ref());
    }
    return total;
}

} // namespace

Value df(sys::SystemProvider *sp, keel::Allocator *mr)
{
    keel::ArenaTemp scratch = keel::get_scratch(mr);
    auto mnts = detail::effectiveSys(sp).mounts(scratch.allocator());
    if (mnts.is_err())
        throw Error(keel::format("df: {}", keel::error_message(mnts.error())));
    if (mnts->empty())
        return structs::create(mr);
    Value arr = structs::createArray(mnts->size(), 1u, mr);
    for (keel::usize i = 0u; i < mnts->size(); ++i) {
        const auto &m = (*mnts)[i];
        auto &f = structs::arrayElemMut(arr, i);
        f.put(keel::String("device", mr), Value::fromString(m.device.as_ref(), mr));
        f.put(keel::String("mount", mr), Value::fromString(m.mount_point.as_ref(), mr));
        f.put(keel::String("fsType", mr), Value::fromString(m.fs_type.as_ref(), mr));
        f.put(keel::String("totalBytes", mr), Value::scalar(keel::as<keel::f64>(m.total_bytes), mr));
        f.put(keel::String("freeBytes", mr), Value::scalar(keel::as<keel::f64>(m.free_bytes), mr));
        f.put(keel::String("availableBytes", mr), Value::scalar(keel::as<keel::f64>(m.available_bytes), mr));
        f.put(keel::String("removable", mr), Value::logicalScalar(m.removable, mr));
        f.put(keel::String("readOnly", mr), Value::logicalScalar(m.read_only, mr));
    }
    return arr;
}

Value du(const Value &path, FsContext *fs, keel::Allocator *mr)
{
    const keel::String p = path.isUnset() ? keel::String::from(".", mr)
        : detail::requireTextArg(path, "du: path must be text", "du", "numkit:du:badArg");
    auto rp = detail::resolveUserPath(fs, nullptr, p.as_ref(), mr);
    if (!rp.fs)
        throw Error(keel::format("du: cannot resolve '{}'", p));
    if (rp.fs->name().as_ref() == "native") {
        auto sz = keel::fs_dir_size(rp.path.as_ref());
        if (sz.is_err())
            throw Error(keel::format("du: {}", keel::error_message(sz.error())));
        return Value::scalar(keel::as<keel::f64>(*sz), mr);
    }
    return Value::scalar(keel::as<keel::f64>(computeVfsDirSize(*rp.fs, rp.path.as_ref())), mr);
}

namespace detail {

void os_df(PluginContext *ctx, keel::MutArrayRef<Value> outs, keel::Allocator *mr)
{
    if (!outs.empty()) {
        outs[0] = df(ctxSys(ctx), mr);
        return;
    }
    keel::ArenaTemp scratch = keel::get_scratch(mr);
    auto mnts = effectiveSys(ctxSys(ctx)).mounts(scratch.allocator());
    if (mnts.is_err())
        throw Error(keel::format("df: {}", keel::error_message(mnts.error())));
    TableFormatter tbl(scratch.allocator());
    const keel::StringRef hdrs[6] = {"FILESYSTEM", "TYPE", "SIZE", "USED", "FREE", "MOUNT"};
    const bool align[6] = {false, false, true, true, true, false};
    tbl.setHeaders(hdrs, align);
    for (keel::usize i = 0u; i < mnts->size(); ++i) {
        const auto &m = (*mnts)[i];
        const keel::u64 used = (m.total_bytes >= m.free_bytes) ? (m.total_bytes - m.free_bytes) : 0ULL;
        const keel::String sz = formatBytesHuman(m.total_bytes, scratch.allocator());
        const keel::String us = formatBytesHuman(used, scratch.allocator());
        const keel::String fr = formatBytesHuman(m.available_bytes > 0ULL ? m.available_bytes : m.free_bytes, scratch.allocator());
        const keel::StringRef row[6] = {m.device.as_ref(), m.fs_type.as_ref(), sz.as_ref(), us.as_ref(), fr.as_ref(), m.mount_point.as_ref()};
        tbl.addRow(row);
    }
    if (ctx) ctx->outputText(tbl.render().as_ref());
}

void os_du(const Value &path, PluginContext *ctx, keel::MutArrayRef<Value> outs, keel::Allocator *mr)
{
    Value v = du(path, ctxFsMut(ctx), mr);
    if (!outs.empty()) {
        outs[0] = keel::move(v);
        return;
    }
    if (ctx) {
        const keel::u64 bytes = keel::as<keel::u64>(v.toScalar() >= 0.0 ? v.toScalar() : 0.0);
        const keel::String dispPath = path.isUnset() ? keel::String::from(".", mr) : path.toString();
        const keel::String line = keel::format_alloc(mr, "{:<12}  {}\n", formatBytesHuman(bytes, mr), dispPath);
        ctx->outputText(line.as_ref());
    }
}

} // namespace detail

} // namespace numkit::os
