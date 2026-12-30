// src/os_internal.hpp
//
// Internal shared helpers and PluginContext dispatch adapters for numkit/os.
#pragma once

#include <keel/array.h>
#include <keel/core.h>
#include <keel/format.h>
#include <keel/fs.h>
#include <keel/memory.h>
#include <keel/ref.h>
#include <keel/string.h>

#include <numkit/os.hpp>
#include <numkit/sys/fs_context.hpp>
#include <numkit/sys/plugin.hpp>
#include <numkit/sys/system_provider.hpp>
#include <numkit/value/error.hpp>
#include <numkit/value/value.hpp>

namespace numkit::os::detail {

inline bool isSep(char c) noexcept { return c == '/' || c == '\\'; }

inline const FsContext &effectiveFs(const FsContext *fs)
{
    return fs ? *fs : FsContext::defaultNative();
}

inline FsContext *ctxFsMut(PluginContext *ctx) noexcept
{
    return ctx ? ctx->fsContextMutPtr() : nullptr;
}

inline sys::SystemProvider &effectiveSys(sys::SystemProvider *sp) noexcept
{
    return sp ? *sp : defaultNativeSystemProvider();
}

inline sys::SystemProvider *ctxSys(PluginContext *ctx) noexcept
{
    return ctx ? ctx->systemProviderPtr() : nullptr;
}

inline Value charValue(keel::Allocator *mr, keel::StringRef s)
{
    if (s.empty())
        return Value::matrix(0u, 0u, ValueType::CHAR, mr);
    Value v = Value::matrix(1u, s.size(), ValueType::CHAR, mr);
    if (!s.empty())
        keel::mem_copy(v.dataMut<char>(), s.data(), s.size());
    return v;
}

inline keel::String requireTextArg(const Value &v, keel::StringRef msg,
                                   keel::StringRef fn, keel::StringRef id)
{
    if (!v.isText())
        throw Error(msg, 0, 0, fn, "", id);
    return v.toString();
}

inline keel::usize lastSepPos(keel::StringRef s) noexcept
{
    for (keel::usize i = s.size(); i > 0u; --i) {
        if (isSep(s[i - 1u]))
            return i - 1u;
    }
    return keel::kInvalidIndex;
}

inline bool hasWildcard(keel::StringRef s) noexcept
{
    for (keel::usize i = 0u; i < s.size(); ++i) {
        if (s[i] == '*' || s[i] == '?')
            return true;
    }
    return false;
}

bool globMatch(keel::StringRef pat, keel::StringRef text) noexcept;
keel::String expandHomePath(keel::StringRef raw, const FsContext *fs, keel::Allocator *mr);
FsContext::ResolvedPath resolveUserPath(const FsContext *fs, PluginContext *ctx,
                                        keel::StringRef raw, keel::Allocator *mr);
keel::String getActualCwd(const FsContext *fs, keel::Allocator *mr);
void emitFsStatus(keel::MutArrayRef<Value> outs, bool ok, keel::StringRef msg,
                  keel::StringRef msgid, keel::StringRef fnName, keel::Allocator *mr);
void rmdirRecursiveVfs(VirtualFS &vfs, keel::StringRef path);
keel::Array<DirEntry> listMatchingEntries(const Value &targetVal, const FsContext *fs,
                                          PluginContext *ctx, keel::Allocator *mr,
                                          FsContext::ResolvedPath &outRp);

// ── Console table & human-readable formatting ─────────────────────────────────
keel::String formatBytesHuman(keel::u64 bytes, keel::Allocator *mr = nullptr);
keel::String formatDurationMs(keel::u64 ms, keel::Allocator *mr = nullptr);

class TableFormatter
{
public:
    explicit TableFormatter(keel::Allocator *mr = nullptr);
    void setHeaders(keel::ArrayRef<keel::StringRef> headers, keel::ArrayRef<bool> rightAlign = {});
    void addRow(keel::ArrayRef<keel::StringRef> cells);
    [[nodiscard]] keel::String render() const;
    [[nodiscard]] bool empty() const noexcept { return rows_.empty(); }

private:
    keel::Allocator *mr_;
    keel::Array<keel::String> headers_;
    keel::Array<bool> rightAlign_;
    keel::Array<keel::Array<keel::String>> rows_;
};

// ── Builtin adapters for sys::entry* ──────────────────────────────────────────
Value os_filesep(keel::Allocator *mr);
Value os_pathsep(keel::Allocator *mr);
Value os_fullfile(keel::ArrayRef<Value> opts, keel::Allocator *mr);
Value os_tempdir(PluginContext *ctx, keel::Allocator *mr);
Value os_tempname(const Value &dir, PluginContext *ctx, keel::Allocator *mr);
Value os_genpath(const Value &dir, PluginContext *ctx, keel::Allocator *mr);

Value os_pwd(PluginContext *ctx, keel::Allocator *mr);
void os_cd(const Value &dir, PluginContext *ctx, keel::MutArrayRef<Value> outs, keel::Allocator *mr);
void os_dir(const Value &target, PluginContext *ctx, keel::MutArrayRef<Value> outs, keel::Allocator *mr);
void os_ls(const Value &target, PluginContext *ctx, keel::MutArrayRef<Value> outs, keel::Allocator *mr);
void os_stat(const Value &target, PluginContext *ctx, keel::MutArrayRef<Value> outs, keel::Allocator *mr);
Value os_isfile(const Value &path, PluginContext *ctx, keel::Allocator *mr);
Value os_isfolder(const Value &path, PluginContext *ctx, keel::Allocator *mr);

void os_mkdir(keel::ArrayRef<Value> opts, PluginContext *ctx, keel::MutArrayRef<Value> outs, keel::Allocator *mr);
void os_rmdir(const Value &dir, keel::ArrayRef<Value> opts, PluginContext *ctx, keel::MutArrayRef<Value> outs, keel::Allocator *mr);
void os_copyfile(keel::ArrayRef<Value> opts, PluginContext *ctx, keel::MutArrayRef<Value> outs, keel::Allocator *mr);
void os_cp(keel::ArrayRef<Value> opts, PluginContext *ctx, keel::MutArrayRef<Value> outs, keel::Allocator *mr);
void os_movefile(keel::ArrayRef<Value> opts, PluginContext *ctx, keel::MutArrayRef<Value> outs, keel::Allocator *mr);
void os_mv(keel::ArrayRef<Value> opts, PluginContext *ctx, keel::MutArrayRef<Value> outs, keel::Allocator *mr);
void os_rm(const Value &target, keel::ArrayRef<Value> opts, PluginContext *ctx, keel::MutArrayRef<Value> outs, keel::Allocator *mr);
void os_touch(const Value &path, PluginContext *ctx, keel::MutArrayRef<Value> outs, keel::Allocator *mr);
void os_df(PluginContext *ctx, keel::MutArrayRef<Value> outs, keel::Allocator *mr);
void os_du(const Value &path, PluginContext *ctx, keel::MutArrayRef<Value> outs, keel::Allocator *mr);

void os_type(const Value &filename, PluginContext *ctx, keel::MutArrayRef<Value> outs, keel::Allocator *mr);
void os_writefile(const Value &filename, const Value &content, PluginContext *ctx, keel::MutArrayRef<Value> outs, keel::Allocator *mr);
void os_head(const Value &filename, const Value &lines, PluginContext *ctx, keel::MutArrayRef<Value> outs, keel::Allocator *mr);
void os_tail(const Value &filename, const Value &lines, PluginContext *ctx, keel::MutArrayRef<Value> outs, keel::Allocator *mr);
void os_grep(const Value &pattern, const Value &target, PluginContext *ctx, keel::MutArrayRef<Value> outs, keel::Allocator *mr);
void os_findfiles(const Value &root, const Value &pattern, PluginContext *ctx, keel::MutArrayRef<Value> outs, keel::Allocator *mr);
void os_sha256sum(const Value &filename, PluginContext *ctx, keel::MutArrayRef<Value> outs, keel::Allocator *mr);
void os_crc32sum(const Value &filename, PluginContext *ctx, keel::MutArrayRef<Value> outs, keel::Allocator *mr);

void os_uname(const Value &flag, PluginContext *ctx, keel::MutArrayRef<Value> outs, keel::Allocator *mr);
void os_sysinfo(PluginContext *ctx, keel::MutArrayRef<Value> outs, keel::Allocator *mr);
void os_hostname(PluginContext *ctx, keel::MutArrayRef<Value> outs, keel::Allocator *mr);
void os_uptime(PluginContext *ctx, keel::MutArrayRef<Value> outs, keel::Allocator *mr);
Value os_uptimems(PluginContext *ctx, keel::Allocator *mr);
Value os_cputemp(PluginContext *ctx, keel::Allocator *mr);
void os_lscpu(PluginContext *ctx, keel::MutArrayRef<Value> outs, keel::Allocator *mr);
void os_mem(PluginContext *ctx, keel::MutArrayRef<Value> outs, keel::Allocator *mr);
void os_power(PluginContext *ctx, keel::MutArrayRef<Value> outs, keel::Allocator *mr);
void os_env(PluginContext *ctx, keel::MutArrayRef<Value> outs, keel::Allocator *mr);
void os_ps(PluginContext *ctx, keel::MutArrayRef<Value> outs, keel::Allocator *mr);
void os_kill(const Value &pid, const Value &force, PluginContext *ctx, keel::MutArrayRef<Value> outs, keel::Allocator *mr);

void os_lspci(PluginContext *ctx, keel::MutArrayRef<Value> outs, keel::Allocator *mr);
void os_lsusb(PluginContext *ctx, keel::MutArrayRef<Value> outs, keel::Allocator *mr);
void os_lsgpu(PluginContext *ctx, keel::MutArrayRef<Value> outs, keel::Allocator *mr);
void os_lsdrv(PluginContext *ctx, keel::MutArrayRef<Value> outs, keel::Allocator *mr);
void os_dmesg(PluginContext *ctx, keel::MutArrayRef<Value> outs, keel::Allocator *mr);
void os_ifconfig(PluginContext *ctx, keel::MutArrayRef<Value> outs, keel::Allocator *mr);
void os_netstat(PluginContext *ctx, keel::MutArrayRef<Value> outs, keel::Allocator *mr);
void os_nslookup(const Value &host, PluginContext *ctx, keel::MutArrayRef<Value> outs, keel::Allocator *mr);
void os_ping(const Value &host, const Value &count, const Value &timeoutMs, PluginContext *ctx, keel::MutArrayRef<Value> outs, keel::Allocator *mr);

} // namespace numkit::os::detail
