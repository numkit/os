// src/module.cpp
//
// Idempotent registration table and help metadata for numkit/os.

#include <numkit/os.hpp>

#include "os_internal.hpp"

#include <numkit/sys/bind.hpp>

namespace numkit::os {

namespace {

using FilepartsFn = void (*)(const Value &, keel::MutArrayRef<Value>, keel::Allocator *);

constexpr BuiltinEntry kPathEntries[] = {
    sys::entry<"filesep", &detail::os_filesep>(),
    sys::entry<"pathsep", &detail::os_pathsep>(),
    sys::entry<"fullfile", &detail::os_fullfile, 0u>(),
    sys::entry<"fileparts", static_cast<FilepartsFn>(&fileparts), 1u, 3u>(),
    sys::entry<"tempdir", &detail::os_tempdir>(),
    sys::entry<"tempname", &detail::os_tempname, 0u>(),
    sys::entry<"genpath", &detail::os_genpath, 0u>(),
};

constexpr BuiltinEntry kFsBaseEntries[] = {
    sys::entry<"pwd", &detail::os_pwd>(),
    sys::entryMultiCtx<"cd", 0u, 1u, 1u, &detail::os_cd, true>(),
    sys::entryMultiCtx<"dir", 0u, 1u, 1u, &detail::os_dir, true>(),
    sys::entryMultiCtx<"ls", 0u, 1u, 1u, &detail::os_ls, true>(),
    sys::entryMultiOptsCtx<"mkdir", 1u, 0u, 3u, &detail::os_mkdir, true>(),
    sys::entryMultiOptsCtx<"rmdir", 1u, 1u, 3u, &detail::os_rmdir, true>(),
    sys::entry<"isfile", &detail::os_isfile>(),
    sys::entry<"isfolder", &detail::os_isfolder>(),
    sys::entryMultiCtx<"type", 1u, 1u, 1u, &detail::os_type, true>(),
};

constexpr BuiltinEntry kOsConsoleEntries[] = {
    sys::entryMultiCtx<"stat", 1u, 1u, 1u, &detail::os_stat, true>(),
    sys::entryMultiOptsCtx<"copyfile", 2u, 0u, 3u, &detail::os_copyfile, true>(),
    sys::entryMultiOptsCtx<"cp", 2u, 0u, 3u, &detail::os_cp, true>(),
    sys::entryMultiOptsCtx<"movefile", 2u, 0u, 3u, &detail::os_movefile, true>(),
    sys::entryMultiOptsCtx<"mv", 2u, 0u, 3u, &detail::os_mv, true>(),
    sys::entryMultiOptsCtx<"rm", 1u, 1u, 3u, &detail::os_rm, true>(),
    sys::entryMultiCtx<"touch", 1u, 1u, 1u, &detail::os_touch, true>(),
    sys::entryMultiCtx<"writefile", 2u, 2u, 1u, &detail::os_writefile, true>(),
    sys::entryMultiCtx<"df", 0u, 0u, 1u, &detail::os_df, true>(),
    sys::entryMultiCtx<"disks", 0u, 0u, 1u, &detail::os_df, true>(),
    sys::entryMultiCtx<"du", 0u, 1u, 1u, &detail::os_du, true>(),
    sys::entryMultiCtx<"fhead", 1u, 2u, 1u, &detail::os_head, true>(),
    sys::entryMultiCtx<"ftail", 1u, 2u, 1u, &detail::os_tail, true>(),
    sys::entryMultiCtx<"grep", 1u, 2u, 1u, &detail::os_grep, true>(),
    sys::entryMultiCtx<"findfiles", 0u, 2u, 1u, &detail::os_findfiles, true>(),
    sys::entryMultiCtx<"sha256sum", 1u, 1u, 1u, &detail::os_sha256sum, true>(),
    sys::entryMultiCtx<"crc32sum", 1u, 1u, 1u, &detail::os_crc32sum, true>(),
    sys::entryMultiCtx<"uname", 0u, 1u, 2u, &detail::os_uname, true>(),
    sys::entryMultiCtx<"sysinfo", 0u, 0u, 1u, &detail::os_sysinfo, true>(),
    sys::entryMultiCtx<"hostname", 0u, 0u, 1u, &detail::os_hostname, true>(),
    sys::entryMultiCtx<"uptime", 0u, 0u, 1u, &detail::os_uptime, true>(),
    sys::entry<"uptimems", &detail::os_uptimems>(),
    sys::entry<"cputemp", &detail::os_cputemp>(),
    sys::entryMultiCtx<"lscpu", 0u, 0u, 1u, &detail::os_lscpu, true>(),
    sys::entryMultiCtx<"mem", 0u, 0u, 1u, &detail::os_mem, true>(),
    sys::entryMultiCtx<"powerinfo", 0u, 0u, 1u, &detail::os_power, true>(),
    sys::entryMultiCtx<"env", 0u, 0u, 1u, &detail::os_env, true>(),
    sys::entryMultiCtx<"ps", 0u, 0u, 1u, &detail::os_ps, true>(),
    sys::entryMultiCtx<"kill", 1u, 2u, 1u, &detail::os_kill, true>(),
    sys::entryMultiCtx<"lspci", 0u, 0u, 1u, &detail::os_lspci, true>(),
    sys::entryMultiCtx<"lsusb", 0u, 0u, 1u, &detail::os_lsusb, true>(),
    sys::entryMultiCtx<"lsgpu", 0u, 0u, 1u, &detail::os_lsgpu, true>(),
    sys::entryMultiCtx<"lsdrv", 0u, 0u, 1u, &detail::os_lsdrv, true>(),
    sys::entryMultiCtx<"dmesg", 0u, 0u, 1u, &detail::os_dmesg, true>(),
    sys::entryMultiCtx<"ifconfig", 0u, 0u, 1u, &detail::os_ifconfig, true>(),
    sys::entryMultiCtx<"netstat", 0u, 0u, 1u, &detail::os_netstat, true>(),
    sys::entryMultiCtx<"nslookup", 1u, 1u, 1u, &detail::os_nslookup, true>(),
    sys::entryMultiCtx<"ping", 1u, 3u, 1u, &detail::os_ping, true>(),
};

constexpr PluginContext::HelpItem kOsHelp[] = {
    {"pwd", "pwd()", "Current working directory"},
    {"cd", "cd([DIR])", "Change or print working directory (supports ~)"},
    {"ls", "ls([PATH_OR_GLOB])", "List directory contents (supports * and ? wildcards)"},
    {"dir", "S = dir([PATH_OR_GLOB])", "Structured directory listing"},
    {"stat", "S = stat(PATH)", "File or directory metadata"},
    {"mkdir", "[OK, MSG] = mkdir([-p,] DIR)", "Create directory tree"},
    {"rmdir", "[OK, MSG] = rmdir(DIR, ['s'])", "Remove directory"},
    {"cp", "cp([-r|-f,] SRC_OR_GLOB..., DST)", "Copy files, globs, or directory trees"},
    {"mv", "mv([-f,] SRC_OR_GLOB..., DST)", "Move or rename files, globs, or directories"},
    {"rm", "rm([-rf,] PATH_OR_GLOB...)", "Remove files, directory trees, or glob matches"},
    {"touch", "touch(PATH)", "Create empty file or update mtime"},
    {"writefile", "writefile(FILE, TEXT)", "Write UTF-8 text string to file"},
    {"type", "type(FILE)", "Print file text"},
    {"fhead", "fhead(FILE, [LINES])", "First N lines of text file (default 10)"},
    {"ftail", "ftail(FILE, [LINES])", "Last N lines of text file (default 10)"},
    {"grep", "H = grep(REGEX, [PATH])", "Search regular expression across file or folder"},
    {"findfiles", "C = findfiles([ROOT, GLOB])", "Recursively find files matching glob"},
    {"sha256sum", "H = sha256sum(FILE)", "Streaming SHA-256 hex digest of file"},
    {"crc32sum", "H = crc32sum(FILE)", "Streaming CRC-32 hex digest of file"},
    {"df", "M = df() / disks()", "Mounted filesystems and free capacity"},
    {"du", "BYTES = du([PATH])", "Total bytes of file or directory tree"},
    {"uname", "[S, INFO] = uname([-a|-s|-r|-m|-n|-p])", "Operating system version string (and info struct)"},
    {"sysinfo", "INFO = sysinfo()", "Structured OS, CPU, RAM, and hostname overview"},
    {"uptime", "S = uptime() / MS = uptimems()", "System uptime in seconds or milliseconds"},
    {"cputemp", "T = cputemp()", "CPU temperature in Celsius ([] if unavailable)"},
    {"lscpu", "C = lscpu()", "CPU topology, caches, and SIMD capabilities"},
    {"mem", "M = mem()", "Physical RAM and process RSS"},
    {"powerinfo", "P = powerinfo()", "AC online, battery %, and CPU temperature"},
    {"ps", "P = ps()", "List running processes"},
    {"kill", "kill(PID)", "Terminate process by PID"},
    {"lspci", "D = lspci()", "Enumerate PCI/PCIe devices"},
    {"lsusb", "D = lsusb()", "Enumerate USB devices"},
    {"lsgpu", "G = lsgpu()", "Enumerate GPU / display adapters"},
    {"lsdrv", "M = lsdrv()", "Enumerate loaded kernel modules / drivers"},
    {"dmesg", "LOG = dmesg()", "Read kernel diagnostic ring buffer"},
    {"ifconfig", "N = ifconfig()", "List network interfaces, IPs, MACs, and traffic"},
    {"netstat", "S = netstat()", "List active TCP and UDP sockets"},
    {"nslookup", "IPS = nslookup(HOST)", "Resolve hostname via DNS"},
    {"ping", "R = ping(HOST, [COUNT, TIMEOUT_MS])", "ICMP echo probe with RTT vector"},
};

void registerMissingCoreEntries(PluginContext &ctx, keel::StringRef ns,
                                keel::ArrayRef<BuiltinEntry> entries)
{
    for (const auto &e : entries) {
        if (ctx.findExternal(e.name) == nullptr)
            ctx.registerCoreFunction(ns, e.name, e.fn, e.maxOut);
    }
}

} // namespace

void install(PluginContext &ctx)
{
    const bool firstInstall = (ctx.findExternal("os.lspci") == nullptr);
    if (firstInstall) {
        ctx.registerFunctions("os.paths", keel::ArrayRef<BuiltinEntry>(kPathEntries));
        ctx.registerFunctions("os", keel::ArrayRef<BuiltinEntry>(kOsConsoleEntries));
    }
    registerMissingCoreEntries(ctx, "os", keel::ArrayRef<BuiltinEntry>(kFsBaseEntries));

    if (firstInstall) {
        ctx.registerHelpTopic("os", "Operating system, filesystem, hardware, and network commands.",
                              false, keel::ArrayRef<PluginContext::HelpItem>(kOsHelp));
    }
}

} // namespace numkit::os
