// src/sys_proc.cpp
//
// System identity, CPU/RAM/Power telemetry, environment, and process control:
// uname, hostname, uptime, lscpu, mem, power, env, ps, kill.

#include "os_internal.hpp"

#include <keel/arena.h>
#include <keel/number.h>
#include <keel/process.h>

#include <numkit/value/argcheck.hpp>
#include <numkit/value/struct_ops.hpp>

namespace numkit::os {

namespace {

keel::String describeSimdFlags(const keel::CpuFeatures &f, keel::Allocator *mr)
{
    keel::String out(mr);
    auto push = [&](bool on, keel::StringRef tag) {
        if (!on) return;
        if (!out.empty()) out.push_back(' ');
        out.append(tag);
    };
    push(f.x86.sse2, "SSE2");
    push(f.x86.sse4_2, "SSE4.2");
    push(f.x86.avx, "AVX");
    push(f.x86.avx2, "AVX2");
    push(f.x86.fma, "FMA");
    push(f.x86.avx512f, "AVX-512");
    push(f.arm.neon, "NEON");
    push(f.arm.fp16, "FP16");
    push(f.arm.dotprod, "DotProd");
    push(f.arm.sve, "SVE");
    push(f.arm.sme, "SME");
    push(f.riscv.v, "RVV");
    push(f.loongarch.lsx, "LSX");
    push(f.loongarch.lasx, "LASX");
    push(f.wasm.simd128, "WASM-SIMD128");
    if (out.empty())
        out = keel::String::from("scalar", mr);
    return out;
}

keel::u64 parsePidValue(const Value &v)
{
    if (v.isText()) {
        const keel::String s = v.toString();
        auto parsed = keel::parse_u64(s.as_ref().trim());
        if (parsed.is_err() || *parsed == 0ULL)
            throw Error(keel::format("kill: invalid PID '{}'", s));
        return *parsed;
    }
    const keel::f64 d = argcheck::expectedReal(v, 1, "pid", "kill");
    if (!keel::is_finite(d) || d < 1.0 || keel::as<keel::f64>(keel::as<keel::u64>(d)) != d)
        throw Error("kill: PID must be a positive integer");
    return keel::as<keel::u64>(d);
}

keel::String formatUnameLine(const sys::SysOverview &ov, keel::StringRef flag, keel::Allocator *mr)
{
    const keel::StringRef f = flag.trim();
    if (f == "-s" || f.equals_ignore_ascii_case("sysname"))
        return ov.osName.clone(mr);
    if (f == "-r" || f.equals_ignore_ascii_case("release"))
        return ov.osVersion.clone(mr);
    if (f == "-m" || f.equals_ignore_ascii_case("machine"))
        return ov.arch.clone(mr);
    if (f == "-n" || f.equals_ignore_ascii_case("nodename"))
        return ov.hostname.clone(mr);
    if (f == "-p" || f.equals_ignore_ascii_case("processor"))
        return ov.cpuBrand.clone(mr);
    if (!f.empty() && f != "-a" && !f.equals_ignore_ascii_case("all"))
        throw Error(keel::format("uname: unknown option '{}' (expected -a, -s, -r, -m, -n, -p)", f));

    keel::String line(mr);
    line.append(ov.osName.as_ref());
    if (!ov.osVersion.empty() && !line.as_ref().contains(ov.osVersion.as_ref())) {
        if (!line.empty()) line.push_back(' ');
        line.append(ov.osVersion.as_ref());
    }
    if (!ov.arch.empty() && !line.as_ref().contains(ov.arch.as_ref())) {
        if (!line.empty()) line.push_back(' ');
        line.append(ov.arch.as_ref());
    }
    if ((f == "-a" || f.equals_ignore_ascii_case("all"))
        && !ov.hostname.empty() && !line.as_ref().contains(ov.hostname.as_ref())) {
        line.append(keel::format_alloc(mr, " ({})", ov.hostname));
    }
    return line;
}

} // namespace

Value sysinfo(sys::SystemProvider *sp, keel::Allocator *mr)
{
    const auto ov = detail::effectiveSys(sp).overview(mr);
    Value res = structs::create(mr);
    auto &f = structs::fieldsMut(res);
    f.put(keel::String("sysname", mr), Value::fromString(ov.osName.as_ref(), mr));
    f.put(keel::String("release", mr), Value::fromString(ov.osVersion.as_ref(), mr));
    f.put(keel::String("machine", mr), Value::fromString(ov.arch.as_ref(), mr));
    f.put(keel::String("nodename", mr), Value::fromString(ov.hostname.as_ref(), mr));
    f.put(keel::String("cpuBrand", mr), Value::fromString(ov.cpuBrand.as_ref(), mr));
    f.put(keel::String("locale", mr), Value::fromString(ov.locale.as_ref(), mr));
    f.put(keel::String("uptimeMs", mr), Value::scalar(keel::as<keel::f64>(ov.uptimeMs), mr));
    f.put(keel::String("totalRamBytes", mr), Value::scalar(keel::as<keel::f64>(ov.totalRamBytes), mr));
    f.put(keel::String("availableRamBytes", mr), Value::scalar(keel::as<keel::f64>(ov.availableRamBytes), mr));
    f.put(keel::String("pageSize", mr), Value::scalar(keel::as<keel::f64>(ov.pageSize), mr));
    return res;
}

void uname(const Value &flagVal, sys::SystemProvider *sp, keel::MutArrayRef<Value> outs, keel::Allocator *mr)
{
    keel::String flagStr(mr);
    if (!flagVal.isUnset())
        flagStr = detail::requireTextArg(flagVal, "uname: flag must be text", "uname", "numkit:uname:badFlag");
    const auto ov = detail::effectiveSys(sp).overview(mr);
    const keel::String line = formatUnameLine(ov, flagStr.as_ref(), mr);
    if (!outs.empty())
        outs[0] = Value::fromString(line.as_ref(), mr);
    if (outs.size() > 1u)
        outs[1] = sysinfo(sp, mr);
}

Value hostname(sys::SystemProvider *sp, keel::Allocator *mr)
{
    const auto ov = detail::effectiveSys(sp).overview(mr);
    return detail::charValue(mr, ov.hostname.as_ref());
}

Value uptime(sys::SystemProvider *sp, keel::Allocator *mr)
{
    const auto ov = detail::effectiveSys(sp).overview(mr);
    return Value::scalar(keel::as<keel::f64>(ov.uptimeMs) / 1000.0, mr);
}

Value uptimems(sys::SystemProvider *sp, keel::Allocator *mr)
{
    const auto ov = detail::effectiveSys(sp).overview(mr);
    return Value::scalar(keel::as<keel::f64>(ov.uptimeMs), mr);
}

Value cputemp(sys::SystemProvider *sp, keel::Allocator *mr)
{
    const auto p = detail::effectiveSys(sp).powerInfo();
    if (!p.cpu_temp_c.has_value())
        return Value::matrix(0u, 0u, ValueType::DOUBLE, mr);
    return Value::scalar(keel::as<keel::f64>(*p.cpu_temp_c), mr);
}

Value lscpu(sys::SystemProvider *sp, keel::Allocator *mr)
{
    auto &sys = detail::effectiveSys(sp);
    const auto ov = sys.overview(mr);
    const auto topo = sys.cpuTopology();
    const auto feat = sys.cpuFeatures();
    const keel::String simd = describeSimdFlags(feat, mr);

    Value res = structs::create(mr);
    auto &f = structs::fieldsMut(res);
    f.put(keel::String("arch", mr), Value::fromString(ov.arch.as_ref(), mr));
    f.put(keel::String("brand", mr), Value::fromString(ov.cpuBrand.as_ref(), mr));
    f.put(keel::String("logicalCores", mr), Value::scalar(keel::as<keel::f64>(topo.logical_cores), mr));
    f.put(keel::String("physicalCores", mr), Value::scalar(keel::as<keel::f64>(topo.physical_cores), mr));
    f.put(keel::String("performanceCores", mr), Value::scalar(keel::as<keel::f64>(topo.performance_cores), mr));
    f.put(keel::String("efficiencyCores", mr), Value::scalar(keel::as<keel::f64>(topo.efficiency_cores), mr));
    f.put(keel::String("availableCores", mr), Value::scalar(keel::as<keel::f64>(topo.available_cores), mr));
    f.put(keel::String("packages", mr), Value::scalar(keel::as<keel::f64>(topo.packages), mr));
    f.put(keel::String("numaNodes", mr), Value::scalar(keel::as<keel::f64>(topo.numa_nodes), mr));
    f.put(keel::String("l1dBytes", mr), Value::scalar(keel::as<keel::f64>(topo.l1d_bytes), mr));
    f.put(keel::String("l2Bytes", mr), Value::scalar(keel::as<keel::f64>(topo.l2_bytes), mr));
    f.put(keel::String("l3Bytes", mr), Value::scalar(keel::as<keel::f64>(topo.l3_bytes), mr));
    f.put(keel::String("maxSimdBytes", mr), Value::scalar(keel::as<keel::f64>(feat.max_simd_bytes), mr));
    f.put(keel::String("simd", mr), Value::fromString(simd.as_ref(), mr));
    return res;
}

Value mem(sys::SystemProvider *sp, keel::Allocator *mr)
{
    const auto ov = detail::effectiveSys(sp).overview(mr);
    const keel::u64 used = (ov.totalRamBytes >= ov.availableRamBytes)
        ? (ov.totalRamBytes - ov.availableRamBytes) : 0ULL;
    const keel::u64 rss = keel::process_rss_bytes();

    constexpr keel::f64 kMib = 1048576.0;
    Value res = structs::create(mr);
    auto &f = structs::fieldsMut(res);
    f.put(keel::String("totalBytes", mr), Value::scalar(keel::as<keel::f64>(ov.totalRamBytes), mr));
    f.put(keel::String("availableBytes", mr), Value::scalar(keel::as<keel::f64>(ov.availableRamBytes), mr));
    f.put(keel::String("freeBytes", mr), Value::scalar(keel::as<keel::f64>(ov.availableRamBytes), mr));
    f.put(keel::String("usedBytes", mr), Value::scalar(keel::as<keel::f64>(used), mr));
    f.put(keel::String("totalMib", mr), Value::scalar(keel::as<keel::f64>(ov.totalRamBytes) / kMib, mr));
    f.put(keel::String("usedMib", mr), Value::scalar(keel::as<keel::f64>(used) / kMib, mr));
    f.put(keel::String("freeMib", mr), Value::scalar(keel::as<keel::f64>(ov.availableRamBytes) / kMib, mr));
    f.put(keel::String("pageSize", mr), Value::scalar(keel::as<keel::f64>(ov.pageSize), mr));
    f.put(keel::String("processRssBytes", mr), Value::scalar(keel::as<keel::f64>(rss), mr));
    return res;
}

Value power(sys::SystemProvider *sp, keel::Allocator *mr)
{
    const auto p = detail::effectiveSys(sp).powerInfo();
    Value res = structs::create(mr);
    auto &f = structs::fieldsMut(res);
    f.put(keel::String("acOnline", mr), Value::logicalScalar(p.ac_online, mr));
    f.put(keel::String("hasBattery", mr), Value::logicalScalar(p.has_battery, mr));
    f.put(keel::String("batteryPercent", mr), Value::scalar(keel::as<keel::f64>(p.battery_percent), mr));
    f.put(keel::String("cpuTempC", mr),
          Value::scalar(p.cpu_temp_c.has_value() ? keel::as<keel::f64>(*p.cpu_temp_c) : keel::kNaN, mr));
    return res;
}

Value env(sys::SystemProvider *sp, keel::Allocator *mr)
{
    keel::ArenaTemp scratch = keel::get_scratch(mr);
    auto vars = detail::effectiveSys(sp).envVars(scratch.allocator());
    if (vars.is_err())
        throw Error(keel::format("env: {}", keel::error_message(vars.error())));
    if (vars->empty())
        return structs::create(mr);
    Value arr = structs::createArray(vars->size(), 1u, mr);
    for (keel::usize i = 0u; i < vars->size(); ++i) {
        auto &f = structs::arrayElemMut(arr, i);
        f.put(keel::String("name", mr), Value::fromString((*vars)[i].name.as_ref(), mr));
        f.put(keel::String("value", mr), Value::fromString((*vars)[i].value.as_ref(), mr));
    }
    return arr;
}

Value ps(sys::SystemProvider *sp, keel::Allocator *mr)
{
    keel::ArenaTemp scratch = keel::get_scratch(mr);
    auto procs = detail::effectiveSys(sp).processes(scratch.allocator());
    if (procs.is_err())
        throw Error(keel::format("ps: {}", keel::error_message(procs.error())));
    if (procs->empty())
        return structs::create(mr);
    Value arr = structs::createArray(procs->size(), 1u, mr);
    for (keel::usize i = 0u; i < procs->size(); ++i) {
        const auto &p = (*procs)[i];
        auto &f = structs::arrayElemMut(arr, i);
        f.put(keel::String("pid", mr), Value::scalar(keel::as<keel::f64>(p.pid), mr));
        f.put(keel::String("ppid", mr), Value::scalar(keel::as<keel::f64>(p.parent_pid), mr));
        f.put(keel::String("name", mr), Value::fromString(p.name.as_ref(), mr));
        f.put(keel::String("rssBytes", mr), Value::scalar(keel::as<keel::f64>(p.rss_bytes), mr));
        f.put(keel::String("threads", mr), Value::scalar(keel::as<keel::f64>(p.thread_count), mr));
    }
    return arr;
}

Value kill(const Value &pidVal, const Value &forceVal, sys::SystemProvider *sp, keel::Allocator *mr)
{
    const keel::u64 pid = parsePidValue(pidVal);
    bool force = true;
    if (!forceVal.isUnset()) {
        if (forceVal.isLogical())
            force = forceVal.logicalSpan()[0] != 0u;
        else if (forceVal.isText()) {
            const keel::String s = forceVal.toString();
            force = (s == "-9" || s.as_ref().equals_ignore_ascii_case("kill") || s.as_ref().equals_ignore_ascii_case("force"));
        } else {
            force = forceVal.toScalar() != 0.0;
        }
    }
    const keel::Error err = detail::effectiveSys(sp).killProcess(pid, force);
    if (err.is_err())
        throw Error(keel::format("kill({}): {}", pid, keel::error_message(err)));
    return Value::logicalScalar(true, mr);
}

namespace detail {

void os_uname(const Value &flagVal, PluginContext *ctx, keel::MutArrayRef<Value> outs, keel::Allocator *mr)
{
    if (!outs.empty()) {
        uname(flagVal, ctxSys(ctx), outs, mr);
        return;
    }
    if (!ctx) return;
    keel::String flagStr(mr);
    if (!flagVal.isUnset())
        flagStr = requireTextArg(flagVal, "uname: flag must be text", "uname", "numkit:uname:badFlag");
    const auto ov = effectiveSys(ctxSys(ctx)).overview(mr);
    keel::String line = formatUnameLine(ov, flagStr.as_ref(), mr);
    line.push_back('\n');
    ctx->outputText(line.as_ref());
}

void os_sysinfo(PluginContext *ctx, keel::MutArrayRef<Value> outs, keel::Allocator *mr)
{
    if (!outs.empty()) {
        outs[0] = sysinfo(ctxSys(ctx), mr);
        return;
    }
    if (!ctx) return;
    const auto ov = effectiveSys(ctxSys(ctx)).overview(mr);
    const keel::String txt = keel::format_alloc(
        mr,
        "  OS:         {} {}\n"
        "  Arch:       {}\n"
        "  Hostname:   {}\n"
        "  CPU:        {}\n"
        "  Uptime:     {}\n"
        "  RAM:        {} / {}\n",
        ov.osName, ov.osVersion, ov.arch, ov.hostname, ov.cpuBrand,
        formatDurationMs(ov.uptimeMs, mr),
        formatBytesHuman(ov.availableRamBytes, mr), formatBytesHuman(ov.totalRamBytes, mr));
    ctx->outputText(txt.as_ref());
}

void os_hostname(PluginContext *ctx, keel::MutArrayRef<Value> outs, keel::Allocator *mr)
{
    Value v = hostname(ctxSys(ctx), mr);
    if (!outs.empty()) outs[0] = keel::move(v);
    else if (ctx) ctx->outputText(keel::format_alloc(mr, "{}\n", v.toString()).as_ref());
}

void os_uptime(PluginContext *ctx, keel::MutArrayRef<Value> outs, keel::Allocator *mr)
{
    const auto ov = effectiveSys(ctxSys(ctx)).overview(mr);
    if (!outs.empty()) {
        outs[0] = Value::scalar(keel::as<keel::f64>(ov.uptimeMs) / 1000.0, mr);
        return;
    }
    if (ctx)
        ctx->outputText(keel::format_alloc(mr, "up {}\n", formatDurationMs(ov.uptimeMs, mr)).as_ref());
}

Value os_uptimems(PluginContext *ctx, keel::Allocator *mr) { return uptimems(ctxSys(ctx), mr); }
Value os_cputemp(PluginContext *ctx, keel::Allocator *mr) { return cputemp(ctxSys(ctx), mr); }

void os_lscpu(PluginContext *ctx, keel::MutArrayRef<Value> outs, keel::Allocator *mr)
{
    if (!outs.empty()) { outs[0] = lscpu(ctxSys(ctx), mr); return; }
    if (!ctx) return;
    auto &sys = effectiveSys(ctxSys(ctx));
    const auto ov = sys.overview(mr);
    const auto t = sys.cpuTopology();
    const auto f = sys.cpuFeatures();
    const keel::String txt = keel::format_alloc(
        mr,
        "  Architecture:   {}\n"
        "  Model name:     {}\n"
        "  Cores:          {} physical / {} logical ({} P + {} E, {} packages)\n"
        "  Caches:         L1d {} | L2 {} | L3 {}\n"
        "  SIMD ({} B):    {}\n",
        ov.arch, ov.cpuBrand,
        t.physical_cores, t.logical_cores, t.performance_cores, t.efficiency_cores, t.packages,
        formatBytesHuman(t.l1d_bytes, mr), formatBytesHuman(t.l2_bytes, mr), formatBytesHuman(t.l3_bytes, mr),
        f.max_simd_bytes, describeSimdFlags(f, mr));
    ctx->outputText(txt.as_ref());
}

void os_mem(PluginContext *ctx, keel::MutArrayRef<Value> outs, keel::Allocator *mr)
{
    if (!outs.empty()) { outs[0] = mem(ctxSys(ctx), mr); return; }
    if (!ctx) return;
    const auto ov = effectiveSys(ctxSys(ctx)).overview(mr);
    const keel::u64 used = (ov.totalRamBytes >= ov.availableRamBytes) ? (ov.totalRamBytes - ov.availableRamBytes) : 0ULL;
    const keel::String txt = keel::format_alloc(
        mr, "  Total RAM:      {}\n  Used RAM:       {}\n  Available RAM:  {}\n  Process RSS:    {}\n",
        formatBytesHuman(ov.totalRamBytes, mr),
        formatBytesHuman(used, mr),
        formatBytesHuman(ov.availableRamBytes, mr),
        formatBytesHuman(keel::process_rss_bytes(), mr));
    ctx->outputText(txt.as_ref());
}

void os_power(PluginContext *ctx, keel::MutArrayRef<Value> outs, keel::Allocator *mr)
{
    if (!outs.empty()) { outs[0] = power(ctxSys(ctx), mr); return; }
    if (!ctx) return;
    const auto p = effectiveSys(ctxSys(ctx)).powerInfo();
    const keel::String batt = p.has_battery
        ? (p.battery_percent >= 0 ? keel::format_alloc(mr, "{}%", p.battery_percent) : keel::String::from("present", mr))
        : keel::String::from("none", mr);
    const keel::String temp = p.cpu_temp_c.has_value()
        ? keel::format_alloc(mr, "{} C", *p.cpu_temp_c)
        : keel::String::from("n/a", mr);
    ctx->outputText(keel::format_alloc(
        mr, "  AC Power:  {}\n  Battery:   {}\n  CPU Temp:  {}\n",
        p.ac_online ? "online" : "offline", batt, temp).as_ref());
}

void os_env(PluginContext *ctx, keel::MutArrayRef<Value> outs, keel::Allocator *mr)
{
    if (!outs.empty()) { outs[0] = env(ctxSys(ctx), mr); return; }
    if (!ctx) return;
    keel::ArenaTemp scratch = keel::get_scratch(mr);
    auto vars = effectiveSys(ctxSys(ctx)).envVars(scratch.allocator());
    if (vars.is_err())
        throw Error(keel::format("env: {}", keel::error_message(vars.error())));
    keel::String out(mr);
    for (keel::usize i = 0u; i < vars->size(); ++i)
        out.append(keel::format_alloc(scratch.allocator(), "{}={}\n", (*vars)[i].name, (*vars)[i].value));
    ctx->outputText(out.as_ref());
}

void os_ps(PluginContext *ctx, keel::MutArrayRef<Value> outs, keel::Allocator *mr)
{
    if (!outs.empty()) { outs[0] = ps(ctxSys(ctx), mr); return; }
    if (!ctx) return;
    keel::ArenaTemp scratch = keel::get_scratch(mr);
    auto procs = effectiveSys(ctxSys(ctx)).processes(scratch.allocator());
    if (procs.is_err())
        throw Error(keel::format("ps: {}", keel::error_message(procs.error())));
    TableFormatter tbl(scratch.allocator());
    const keel::StringRef hdrs[5] = {"PID", "PPID", "THREADS", "RSS", "NAME"};
    const bool align[5] = {true, true, true, true, false};
    tbl.setHeaders(hdrs, align);
    for (keel::usize i = 0u; i < procs->size(); ++i) {
        const auto &p = (*procs)[i];
        const keel::String pidS = keel::format_alloc(scratch.allocator(), "{}", p.pid);
        const keel::String ppidS = keel::format_alloc(scratch.allocator(), "{}", p.parent_pid);
        const keel::String thS = keel::format_alloc(scratch.allocator(), "{}", p.thread_count);
        const keel::String rssS = formatBytesHuman(p.rss_bytes, scratch.allocator());
        const keel::StringRef row[5] = {pidS.as_ref(), ppidS.as_ref(), thS.as_ref(), rssS.as_ref(), p.name.as_ref()};
        tbl.addRow(row);
    }
    ctx->outputText(tbl.render().as_ref());
}

void os_kill(const Value &pidVal, const Value &forceVal, PluginContext *ctx, keel::MutArrayRef<Value> outs, keel::Allocator *mr)
{
    Value v = kill(pidVal, forceVal, ctxSys(ctx), mr);
    if (!outs.empty()) outs[0] = keel::move(v);
}

} // namespace detail

} // namespace numkit::os
