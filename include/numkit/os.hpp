/// @file os.hpp
/// @defgroup group_os Operating System, Virtual Filesystem, Hardware, and Network Primitives
/// @brief Pure L1 cross-platform filesystem, process, hardware bus, and network diagnostics module.
#pragma once

#include <keel/core.h>
#include <keel/function_ref.h>
#include <keel/memory.h>
#include <keel/ref.h>
#include <keel/string.h>

#include <numkit/sys/fs_context.hpp>
#include <numkit/sys/system_provider.hpp>
#include <numkit/value/value.hpp>
#include <numkit/value/value_out.hpp>

#ifndef NUMKIT_OS_API
#  if defined(_WIN32) || defined(__CYGWIN__)
#    if defined(NUMKIT_OS_EXPORTS)
#      define NUMKIT_OS_API __declspec(dllexport)
#    elif defined(NUMKIT_OS_STATIC)
#      define NUMKIT_OS_API
#    else
#      define NUMKIT_OS_API __declspec(dllimport)
#    endif
#  else
#    if defined(__GNUC__) && __GNUC__ >= 4
#      define NUMKIT_OS_API __attribute__((visibility("default")))
#    else
#      define NUMKIT_OS_API
#    endif
#  endif
#endif

namespace numkit {
class PluginContext;
} // namespace numkit

namespace numkit::os {

/// @addtogroup group_os
/// @{

/// @brief Register all OS, path, filesystem, process, hardware, and network builtins into \p ctx (idempotent).
NUMKIT_OS_API void install(PluginContext &ctx);

/// @brief Shared default native SystemProvider backed by `keel::*` and `keel::hwinfo::*`.
[[nodiscard]] NUMKIT_OS_API sys::SystemProvider &defaultNativeSystemProvider() noexcept;

// ── Paths & Temp Locations ────────────────────────────────────────────────────

[[nodiscard]] NUMKIT_OS_API Value filesep(keel::Allocator *mr = nullptr);
[[nodiscard]] NUMKIT_OS_API Value pathsep(keel::Allocator *mr = nullptr);
[[nodiscard]] NUMKIT_OS_API Value fullfile(keel::ArrayRef<keel::String> parts, keel::Allocator *mr = nullptr);
[[nodiscard]] NUMKIT_OS_API Value fullfile(keel::ArrayRef<keel::StringRef> parts, keel::Allocator *mr = nullptr);
[[nodiscard]] NUMKIT_OS_API Value fullfile(keel::ArrayRef<Value> opts, keel::Allocator *mr = nullptr);

NUMKIT_OS_API void fileparts(const Value &path, keel::MutArrayRef<Value> outs, keel::Allocator *mr = nullptr);
NUMKIT_OS_API void fileparts(keel::StringRef path, keel::MutArrayRef<Value> outs, keel::Allocator *mr = nullptr);
[[nodiscard]] inline Value fileparts(const Value &path, keel::Allocator *mr = nullptr) {
    Value out; fileparts(path, keel::MutArrayRef<Value>(&out, 1u), mr); return out;
}
[[nodiscard]] inline Value fileparts(keel::StringRef path, keel::Allocator *mr = nullptr) {
    Value out; fileparts(path, keel::MutArrayRef<Value>(&out, 1u), mr); return out;
}
template <keel::usize N> requires (N >= 1u && N <= 3u)
[[nodiscard]] inline ValueOut<N> fileparts(const Value &path, keel::Allocator *mr = nullptr) {
    Value buf[N]; fileparts(path, keel::MutArrayRef<Value>(buf, N), mr); return moveValueOut<N>(buf);
}
template <keel::usize N> requires (N >= 1u && N <= 3u)
[[nodiscard]] inline ValueOut<N> fileparts(keel::StringRef path, keel::Allocator *mr = nullptr) {
    Value buf[N]; fileparts(path, keel::MutArrayRef<Value>(buf, N), mr); return moveValueOut<N>(buf);
}

[[nodiscard]] NUMKIT_OS_API Value tempdir(FsContext *fs = nullptr, keel::Allocator *mr = nullptr);
[[nodiscard]] NUMKIT_OS_API Value tempname(FsContext *fs = nullptr, keel::Allocator *mr = nullptr);
[[nodiscard]] NUMKIT_OS_API Value tempname(const Value &dir, FsContext *fs = nullptr, keel::Allocator *mr = nullptr);
[[nodiscard]] NUMKIT_OS_API Value genpath(keel::StringRef dir, FsContext *fs = nullptr, keel::Allocator *mr = nullptr);

// ── Navigation, Listing & Metadata ────────────────────────────────────────────

[[nodiscard]] NUMKIT_OS_API Value pwd(FsContext *fs = nullptr, keel::Allocator *mr = nullptr);
[[nodiscard]] NUMKIT_OS_API Value cd(const Value &dir = Value(), FsContext *fs = nullptr, keel::Allocator *mr = nullptr);
[[nodiscard]] NUMKIT_OS_API Value dir(const Value &target = Value(), FsContext *fs = nullptr, keel::Allocator *mr = nullptr);
[[nodiscard]] NUMKIT_OS_API Value ls(const Value &target = Value(), FsContext *fs = nullptr, keel::Allocator *mr = nullptr);
[[nodiscard]] NUMKIT_OS_API Value stat(const Value &target, FsContext *fs = nullptr, keel::Allocator *mr = nullptr);
[[nodiscard]] NUMKIT_OS_API Value isfile(const Value &path, FsContext *fs = nullptr, keel::Allocator *mr = nullptr);
[[nodiscard]] NUMKIT_OS_API Value isfolder(const Value &path, FsContext *fs = nullptr, keel::Allocator *mr = nullptr);

// ── Filesystem Mutations & Volume Space ───────────────────────────────────────

NUMKIT_OS_API void mkdir(const Value &first, const Value &second, FsContext *fs, keel::MutArrayRef<Value> outs, keel::Allocator *mr = nullptr);
[[nodiscard]] inline Value mkdir(const Value &first, const Value &second = Value(), FsContext *fs = nullptr, keel::Allocator *mr = nullptr) {
    Value out; mkdir(first, second, fs, keel::MutArrayRef<Value>(&out, 1u), mr); return out;
}
template <keel::usize N> requires (N >= 1u && N <= 3u)
[[nodiscard]] inline ValueOut<N> mkdir(const Value &first, const Value &second = Value(), FsContext *fs = nullptr, keel::Allocator *mr = nullptr) {
    Value buf[N]; mkdir(first, second, fs, keel::MutArrayRef<Value>(buf, N), mr); return moveValueOut<N>(buf);
}

NUMKIT_OS_API void rmdir(const Value &dir, keel::ArrayRef<Value> opts, FsContext *fs, keel::MutArrayRef<Value> outs, keel::Allocator *mr = nullptr);
[[nodiscard]] inline Value rmdir(const Value &dir, keel::ArrayRef<Value> opts = {}, FsContext *fs = nullptr, keel::Allocator *mr = nullptr) {
    Value out; rmdir(dir, opts, fs, keel::MutArrayRef<Value>(&out, 1u), mr); return out;
}
template <keel::usize N> requires (N >= 1u && N <= 3u)
[[nodiscard]] inline ValueOut<N> rmdir(const Value &dir, keel::ArrayRef<Value> opts = {}, FsContext *fs = nullptr, keel::Allocator *mr = nullptr) {
    Value buf[N]; rmdir(dir, opts, fs, keel::MutArrayRef<Value>(buf, N), mr); return moveValueOut<N>(buf);
}

NUMKIT_OS_API void copyfile(const Value &src, const Value &dst, keel::ArrayRef<Value> opts, FsContext *fs, keel::MutArrayRef<Value> outs, keel::Allocator *mr = nullptr);
[[nodiscard]] inline Value copyfile(const Value &src, const Value &dst, keel::ArrayRef<Value> opts = {}, FsContext *fs = nullptr, keel::Allocator *mr = nullptr) {
    Value out; copyfile(src, dst, opts, fs, keel::MutArrayRef<Value>(&out, 1u), mr); return out;
}

NUMKIT_OS_API void movefile(const Value &src, const Value &dst, keel::ArrayRef<Value> opts, FsContext *fs, keel::MutArrayRef<Value> outs, keel::Allocator *mr = nullptr);
[[nodiscard]] inline Value movefile(const Value &src, const Value &dst, keel::ArrayRef<Value> opts = {}, FsContext *fs = nullptr, keel::Allocator *mr = nullptr) {
    Value out; movefile(src, dst, opts, fs, keel::MutArrayRef<Value>(&out, 1u), mr); return out;
}

NUMKIT_OS_API void rm(const Value &target, keel::ArrayRef<Value> opts, FsContext *fs, keel::MutArrayRef<Value> outs, keel::Allocator *mr = nullptr);
[[nodiscard]] inline Value rm(const Value &target, keel::ArrayRef<Value> opts = {}, FsContext *fs = nullptr, keel::Allocator *mr = nullptr) {
    Value out; rm(target, opts, fs, keel::MutArrayRef<Value>(&out, 1u), mr); return out;
}

[[nodiscard]] NUMKIT_OS_API Value touch(const Value &path, FsContext *fs = nullptr, keel::Allocator *mr = nullptr);
[[nodiscard]] NUMKIT_OS_API Value df(sys::SystemProvider *sp = nullptr, keel::Allocator *mr = nullptr);
[[nodiscard]] NUMKIT_OS_API Value du(const Value &path = Value(), FsContext *fs = nullptr, keel::Allocator *mr = nullptr);

// ── File Viewing, Search & Checksums ──────────────────────────────────────────

NUMKIT_OS_API void type(keel::StringRef filename, keel::FunctionRef<void(keel::StringRef)> out, FsContext *fs = nullptr, keel::Allocator *mr = nullptr);
[[nodiscard]] NUMKIT_OS_API Value writefile(const Value &filename, const Value &content, FsContext *fs = nullptr, keel::Allocator *mr = nullptr);
[[nodiscard]] NUMKIT_OS_API Value head(const Value &filename, const Value &lines = Value(), FsContext *fs = nullptr, keel::Allocator *mr = nullptr);
[[nodiscard]] NUMKIT_OS_API Value tail(const Value &filename, const Value &lines = Value(), FsContext *fs = nullptr, keel::Allocator *mr = nullptr);
[[nodiscard]] NUMKIT_OS_API Value grep(const Value &pattern, const Value &target = Value(), FsContext *fs = nullptr, keel::Allocator *mr = nullptr);
[[nodiscard]] NUMKIT_OS_API Value findfiles(const Value &root = Value(), const Value &pattern = Value(), FsContext *fs = nullptr, keel::Allocator *mr = nullptr);
[[nodiscard]] NUMKIT_OS_API Value sha256sum(const Value &filename, FsContext *fs = nullptr, keel::Allocator *mr = nullptr);
[[nodiscard]] NUMKIT_OS_API Value crc32sum(const Value &filename, FsContext *fs = nullptr, keel::Allocator *mr = nullptr);

// ── System, CPU, Memory, Power, Environment & Processes ───────────────────────

NUMKIT_OS_API void uname(const Value &flag, sys::SystemProvider *sp, keel::MutArrayRef<Value> outs, keel::Allocator *mr = nullptr);
[[nodiscard]] inline Value uname(const Value &flag, sys::SystemProvider *sp = nullptr, keel::Allocator *mr = nullptr) {
    Value out; uname(flag, sp, keel::MutArrayRef<Value>(&out, 1u), mr); return out;
}
[[nodiscard]] inline Value uname(sys::SystemProvider *sp = nullptr, keel::Allocator *mr = nullptr) {
    Value out; uname(Value(), sp, keel::MutArrayRef<Value>(&out, 1u), mr); return out;
}
template <keel::usize N> requires (N >= 1u && N <= 2u)
[[nodiscard]] inline ValueOut<N> uname(const Value &flag = Value(), sys::SystemProvider *sp = nullptr, keel::Allocator *mr = nullptr) {
    Value buf[N]; uname(flag, sp, keel::MutArrayRef<Value>(buf, N), mr); return moveValueOut<N>(buf);
}

[[nodiscard]] NUMKIT_OS_API Value sysinfo(sys::SystemProvider *sp = nullptr, keel::Allocator *mr = nullptr);
[[nodiscard]] NUMKIT_OS_API Value hostname(sys::SystemProvider *sp = nullptr, keel::Allocator *mr = nullptr);
[[nodiscard]] NUMKIT_OS_API Value uptime(sys::SystemProvider *sp = nullptr, keel::Allocator *mr = nullptr);
[[nodiscard]] NUMKIT_OS_API Value uptimems(sys::SystemProvider *sp = nullptr, keel::Allocator *mr = nullptr);
[[nodiscard]] NUMKIT_OS_API Value cputemp(sys::SystemProvider *sp = nullptr, keel::Allocator *mr = nullptr);
[[nodiscard]] NUMKIT_OS_API Value lscpu(sys::SystemProvider *sp = nullptr, keel::Allocator *mr = nullptr);
[[nodiscard]] NUMKIT_OS_API Value mem(sys::SystemProvider *sp = nullptr, keel::Allocator *mr = nullptr);
[[nodiscard]] NUMKIT_OS_API Value power(sys::SystemProvider *sp = nullptr, keel::Allocator *mr = nullptr);
[[nodiscard]] NUMKIT_OS_API Value env(sys::SystemProvider *sp = nullptr, keel::Allocator *mr = nullptr);
[[nodiscard]] NUMKIT_OS_API Value ps(sys::SystemProvider *sp = nullptr, keel::Allocator *mr = nullptr);
[[nodiscard]] NUMKIT_OS_API Value kill(const Value &pid, const Value &force = Value(), sys::SystemProvider *sp = nullptr, keel::Allocator *mr = nullptr);

// ── Hardware Buses, Drivers, Kernel Log & Network Diagnostics ─────────────────

[[nodiscard]] NUMKIT_OS_API Value lspci(sys::SystemProvider *sp = nullptr, keel::Allocator *mr = nullptr);
[[nodiscard]] NUMKIT_OS_API Value lsusb(sys::SystemProvider *sp = nullptr, keel::Allocator *mr = nullptr);
[[nodiscard]] NUMKIT_OS_API Value lsgpu(sys::SystemProvider *sp = nullptr, keel::Allocator *mr = nullptr);
[[nodiscard]] NUMKIT_OS_API Value lsdrv(sys::SystemProvider *sp = nullptr, keel::Allocator *mr = nullptr);
[[nodiscard]] NUMKIT_OS_API Value dmesg(sys::SystemProvider *sp = nullptr, keel::Allocator *mr = nullptr);
[[nodiscard]] NUMKIT_OS_API Value ifconfig(sys::SystemProvider *sp = nullptr, keel::Allocator *mr = nullptr);
[[nodiscard]] NUMKIT_OS_API Value netstat(sys::SystemProvider *sp = nullptr, keel::Allocator *mr = nullptr);
[[nodiscard]] NUMKIT_OS_API Value nslookup(const Value &host, sys::SystemProvider *sp = nullptr, keel::Allocator *mr = nullptr);
[[nodiscard]] NUMKIT_OS_API Value ping(const Value &host, const Value &count = Value(), const Value &timeoutMs = Value(), sys::SystemProvider *sp = nullptr, keel::Allocator *mr = nullptr);

/// @}

} // namespace numkit::os
