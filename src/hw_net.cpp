// src/hw_net.cpp
//
// Hardware buses, kernel modules, kernel log, and network diagnostics:
// lspci, lsusb, lsgpu, lsdrv, dmesg, ifconfig, netstat, nslookup, ping.

#include "os_internal.hpp"

#include <keel/arena.h>
#include <keel/hwinfo.h>
#include <keel/number.h>

#include <numkit/value/argcheck.hpp>
#include <numkit/value/cell_ops.hpp>
#include <numkit/value/struct_ops.hpp>

namespace numkit::os {

namespace {

keel::u32 parsePositiveU32Arg(const Value &v, keel::u32 defVal, keel::i32 argIdx,
                              keel::StringRef argName, keel::StringRef fnName)
{
    if (v.isUnset()) return defVal;
    if (v.isText()) {
        const keel::String s = v.toString();
        auto p = keel::parse_u64(s.as_ref().trim());
        if (p.is_err() || *p == 0ULL || *p > 0xFFFFFFFFULL)
            throw Error(keel::format("{}: invalid {} '{}'", fnName, argName, s));
        return keel::as<keel::u32>(*p);
    }
    const keel::f64 d = argcheck::expectedReal(v, argIdx, argName, fnName);
    const keel::i32 n = argcheck::expectedPositiveInteger(d, argIdx, argName, fnName);
    return keel::as<keel::u32>(n);
}

} // namespace

Value lspci(sys::SystemProvider *sp, keel::Allocator *mr)
{
    keel::ArenaTemp scratch = keel::get_scratch(mr);
    auto devs = detail::effectiveSys(sp).pciDevices(scratch.allocator());
    if (devs.is_err())
        throw Error(keel::format("lspci: {}", keel::error_message(devs.error())));
    if (devs->empty())
        return structs::create(mr);
    Value arr = structs::createArray(devs->size(), 1u, mr);
    for (keel::usize i = 0u; i < devs->size(); ++i) {
        const auto &d = (*devs)[i];
        const keel::String bdf = keel::format_alloc(mr, "{:04x}:{:02x}:{:02x}.{:x}", d.domain, d.bus, d.device, d.function);
        auto &f = structs::arrayElemMut(arr, i);
        f.put(keel::String("bdf", mr), Value::fromString(bdf.as_ref(), mr));
        f.put(keel::String("vendorId", mr), Value::scalar(keel::as<keel::f64>(d.vendorId), mr));
        f.put(keel::String("deviceId", mr), Value::scalar(keel::as<keel::f64>(d.deviceId), mr));
        f.put(keel::String("classCode", mr), Value::scalar(keel::as<keel::f64>(d.classCode), mr));
        f.put(keel::String("subclass", mr), Value::scalar(keel::as<keel::f64>(d.subclass), mr));
        f.put(keel::String("className", mr), Value::fromString(keel::hwinfo::pci_class_name(d.classCode, d.subclass, d.progIf), mr));
        f.put(keel::String("name", mr), Value::fromString(d.name.as_ref(), mr));
        f.put(keel::String("driver", mr), Value::fromString(d.driver.as_ref(), mr));
    }
    return arr;
}

Value lsusb(sys::SystemProvider *sp, keel::Allocator *mr)
{
    keel::ArenaTemp scratch = keel::get_scratch(mr);
    auto devs = detail::effectiveSys(sp).usbDevices(scratch.allocator());
    if (devs.is_err())
        throw Error(keel::format("lsusb: {}", keel::error_message(devs.error())));
    if (devs->empty())
        return structs::create(mr);
    Value arr = structs::createArray(devs->size(), 1u, mr);
    for (keel::usize i = 0u; i < devs->size(); ++i) {
        const auto &d = (*devs)[i];
        auto &f = structs::arrayElemMut(arr, i);
        f.put(keel::String("bus", mr), Value::scalar(keel::as<keel::f64>(d.bus), mr));
        f.put(keel::String("port", mr), Value::scalar(keel::as<keel::f64>(d.port), mr));
        f.put(keel::String("address", mr), Value::scalar(keel::as<keel::f64>(d.address), mr));
        f.put(keel::String("vendorId", mr), Value::scalar(keel::as<keel::f64>(d.vendorId), mr));
        f.put(keel::String("productId", mr), Value::scalar(keel::as<keel::f64>(d.productId), mr));
        f.put(keel::String("speedMbps", mr), Value::scalar(keel::as<keel::f64>(d.speedMbps), mr));
        f.put(keel::String("manufacturer", mr), Value::fromString(d.manufacturer.as_ref(), mr));
        f.put(keel::String("product", mr), Value::fromString(d.product.as_ref(), mr));
    }
    return arr;
}

Value lsgpu(sys::SystemProvider *sp, keel::Allocator *mr)
{
    keel::ArenaTemp scratch = keel::get_scratch(mr);
    auto gpus = detail::effectiveSys(sp).gpuAdapters(scratch.allocator());
    if (gpus.is_err())
        throw Error(keel::format("lsgpu: {}", keel::error_message(gpus.error())));
    if (gpus->empty())
        return structs::create(mr);
    Value arr = structs::createArray(gpus->size(), 1u, mr);
    for (keel::usize i = 0u; i < gpus->size(); ++i) {
        const auto &g = (*gpus)[i];
        auto &f = structs::arrayElemMut(arr, i);
        f.put(keel::String("name", mr), Value::fromString(g.name.as_ref(), mr));
        f.put(keel::String("driver", mr), Value::fromString(g.driver.as_ref(), mr));
        f.put(keel::String("vendorId", mr), Value::scalar(keel::as<keel::f64>(g.vendorId), mr));
        f.put(keel::String("deviceId", mr), Value::scalar(keel::as<keel::f64>(g.deviceId), mr));
        f.put(keel::String("vramBytes", mr), Value::scalar(keel::as<keel::f64>(g.vramBytes), mr));
    }
    return arr;
}

Value lsdrv(sys::SystemProvider *sp, keel::Allocator *mr)
{
    keel::ArenaTemp scratch = keel::get_scratch(mr);
    auto mods = detail::effectiveSys(sp).kernelModules(scratch.allocator());
    if (mods.is_err())
        throw Error(keel::format("lsdrv: {}", keel::error_message(mods.error())));
    if (mods->empty())
        return structs::create(mr);
    Value arr = structs::createArray(mods->size(), 1u, mr);
    for (keel::usize i = 0u; i < mods->size(); ++i) {
        const auto &m = (*mods)[i];
        auto &f = structs::arrayElemMut(arr, i);
        f.put(keel::String("name", mr), Value::fromString(m.name.as_ref(), mr));
        f.put(keel::String("path", mr), Value::fromString(m.path.as_ref(), mr));
        f.put(keel::String("baseAddress", mr), Value::scalar(keel::as<keel::f64>(m.baseAddress), mr));
        f.put(keel::String("sizeBytes", mr), Value::scalar(keel::as<keel::f64>(m.sizeBytes), mr));
        f.put(keel::String("refCount", mr), Value::scalar(keel::as<keel::f64>(m.refCount), mr));
    }
    return arr;
}

Value dmesg(sys::SystemProvider *sp, keel::Allocator *mr)
{
    auto log = detail::effectiveSys(sp).kernelLog(mr);
    if (log.is_err())
        return detail::charValue(mr, keel::format_alloc(mr, "[dmesg unavailable: {}]", keel::error_message(log.error())).as_ref());
    return detail::charValue(mr, log->as_ref());
}

Value ifconfig(sys::SystemProvider *sp, keel::Allocator *mr)
{
    keel::ArenaTemp scratch = keel::get_scratch(mr);
    auto nics = detail::effectiveSys(sp).netInterfaces(scratch.allocator());
    if (nics.is_err())
        throw Error(keel::format("ifconfig: {}", keel::error_message(nics.error())));
    if (nics->empty())
        return structs::create(mr);
    Value arr = structs::createArray(nics->size(), 1u, mr);
    for (keel::usize i = 0u; i < nics->size(); ++i) {
        const auto &n = (*nics)[i];
        auto &f = structs::arrayElemMut(arr, i);
        f.put(keel::String("name", mr), Value::fromString(n.name.as_ref(), mr));
        f.put(keel::String("ipv4", mr), Value::fromString(n.ipv4.as_ref(), mr));
        f.put(keel::String("netmask", mr), Value::fromString(n.netmask.as_ref(), mr));
        f.put(keel::String("ipv6", mr), Value::fromString(n.ipv6.as_ref(), mr));
        f.put(keel::String("gateway", mr), Value::fromString(n.gateway.as_ref(), mr));
        f.put(keel::String("mac", mr), Value::fromString(n.mac.as_ref(), mr));
        f.put(keel::String("mtu", mr), Value::scalar(keel::as<keel::f64>(n.mtu), mr));
        f.put(keel::String("up", mr), Value::logicalScalar(n.up, mr));
        f.put(keel::String("loopback", mr), Value::logicalScalar(n.loopback, mr));
        f.put(keel::String("rxBytes", mr), Value::scalar(keel::as<keel::f64>(n.rxBytes), mr));
        f.put(keel::String("txBytes", mr), Value::scalar(keel::as<keel::f64>(n.txBytes), mr));
    }
    return arr;
}

Value netstat(sys::SystemProvider *sp, keel::Allocator *mr)
{
    keel::ArenaTemp scratch = keel::get_scratch(mr);
    auto socks = detail::effectiveSys(sp).netSockets(scratch.allocator());
    if (socks.is_err())
        throw Error(keel::format("netstat: {}", keel::error_message(socks.error())));
    if (socks->empty())
        return structs::create(mr);
    Value arr = structs::createArray(socks->size(), 1u, mr);
    for (keel::usize i = 0u; i < socks->size(); ++i) {
        const auto &s = (*socks)[i];
        auto &f = structs::arrayElemMut(arr, i);
        f.put(keel::String("protocol", mr), Value::fromString(s.protocol.as_ref(), mr));
        f.put(keel::String("localAddr", mr), Value::fromString(s.localAddr.as_ref(), mr));
        f.put(keel::String("localPort", mr), Value::scalar(keel::as<keel::f64>(s.localPort), mr));
        f.put(keel::String("remoteAddr", mr), Value::fromString(s.remoteAddr.as_ref(), mr));
        f.put(keel::String("remotePort", mr), Value::scalar(keel::as<keel::f64>(s.remotePort), mr));
        f.put(keel::String("state", mr), Value::fromString(s.state.as_ref(), mr));
        f.put(keel::String("pid", mr), Value::scalar(keel::as<keel::f64>(s.pid), mr));
    }
    return arr;
}

Value nslookup(const Value &hostVal, sys::SystemProvider *sp, keel::Allocator *mr)
{
    const keel::String h = detail::requireTextArg(hostVal, "nslookup: host must be text", "nslookup", "numkit:nslookup:badHost");
    keel::ArenaTemp scratch = keel::get_scratch(mr);
    auto ips = detail::effectiveSys(sp).resolveDns(h.as_ref(), scratch.allocator());
    if (ips.is_err())
        throw Error(keel::format("nslookup('{}'): {}", h, keel::error_message(ips.error())));
    Value out = cells::create(ips->size(), ips->empty() ? 0u : 1u, mr);
    for (keel::usize i = 0u; i < ips->size(); ++i)
        cells::atMut(out, i) = detail::charValue(mr, (*ips)[i].as_ref());
    return out;
}

Value ping(const Value &hostVal, const Value &countVal, const Value &timeoutVal,
           sys::SystemProvider *sp, keel::Allocator *mr)
{
    const keel::String h = detail::requireTextArg(hostVal, "ping: host must be text", "ping", "numkit:ping:badHost");
    const keel::u32 cnt = parsePositiveU32Arg(countVal, 4u, 2, "count", "ping");
    const keel::u32 tmo = parsePositiveU32Arg(timeoutVal, 1000u, 3, "timeoutMs", "ping");

    keel::ArenaTemp scratch = keel::get_scratch(mr);
    auto rep = detail::effectiveSys(sp).ping(h.as_ref(), cnt, tmo, scratch.allocator());
    if (rep.is_err())
        throw Error(keel::format("ping('{}'): {}", h, keel::error_message(rep.error())));

    Value rtts = Value::matrix(1u, rep->rttMs.size(), ValueType::DOUBLE, mr);
    if (!rep->rttMs.empty())
        keel::mem_copy(rtts.dataMut<keel::f64>(), rep->rttMs.data(), rep->rttMs.size() * sizeof(keel::f64));
    const keel::f64 lossPct = (rep->transmitted > 0u)
        ? (100.0 * keel::as<keel::f64>(rep->transmitted - rep->received) / keel::as<keel::f64>(rep->transmitted))
        : 0.0;

    Value res = structs::create(mr);
    auto &f = structs::fieldsMut(res);
    f.put(keel::String("host", mr), Value::fromString(rep->host.as_ref(), mr));
    f.put(keel::String("resolvedIp", mr), Value::fromString(rep->resolvedIp.as_ref(), mr));
    f.put(keel::String("transmitted", mr), Value::scalar(keel::as<keel::f64>(rep->transmitted), mr));
    f.put(keel::String("received", mr), Value::scalar(keel::as<keel::f64>(rep->received), mr));
    f.put(keel::String("lossPct", mr), Value::scalar(lossPct, mr));
    f.put(keel::String("rttMs", mr), keel::move(rtts));
    f.put(keel::String("minMs", mr), Value::scalar(rep->minMs, mr));
    f.put(keel::String("avgMs", mr), Value::scalar(rep->avgMs, mr));
    f.put(keel::String("maxMs", mr), Value::scalar(rep->maxMs, mr));
    return res;
}

namespace detail {

void os_lspci(PluginContext *ctx, keel::MutArrayRef<Value> outs, keel::Allocator *mr)
{
    if (!outs.empty()) { outs[0] = lspci(ctxSys(ctx), mr); return; }
    if (!ctx) return;
    keel::ArenaTemp scratch = keel::get_scratch(mr);
    auto devs = effectiveSys(ctxSys(ctx)).pciDevices(scratch.allocator());
    if (devs.is_err()) throw Error(keel::format("lspci: {}", keel::error_message(devs.error())));
    TableFormatter tbl(scratch.allocator());
    const keel::StringRef hdrs[5] = {"BDF", "VID:DID", "CLASS", "DRIVER", "DEVICE"};
    tbl.setHeaders(hdrs);
    for (keel::usize i = 0u; i < devs->size(); ++i) {
        const auto &d = (*devs)[i];
        const keel::String bdf = keel::format_alloc(scratch.allocator(), "{:04x}:{:02x}:{:02x}.{:x}", d.domain, d.bus, d.device, d.function);
        const keel::String id = keel::format_alloc(scratch.allocator(), "{:04x}:{:04x}", d.vendorId, d.deviceId);
        const keel::StringRef cls = keel::hwinfo::pci_class_name(d.classCode, d.subclass, d.progIf);
        const keel::StringRef row[5] = {bdf.as_ref(), id.as_ref(), cls, d.driver.as_ref(), d.name.as_ref()};
        tbl.addRow(row);
    }
    ctx->outputText(tbl.render().as_ref());
}

void os_lsusb(PluginContext *ctx, keel::MutArrayRef<Value> outs, keel::Allocator *mr)
{
    if (!outs.empty()) { outs[0] = lsusb(ctxSys(ctx), mr); return; }
    if (!ctx) return;
    keel::ArenaTemp scratch = keel::get_scratch(mr);
    auto devs = effectiveSys(ctxSys(ctx)).usbDevices(scratch.allocator());
    if (devs.is_err()) throw Error(keel::format("lsusb: {}", keel::error_message(devs.error())));
    TableFormatter tbl(scratch.allocator());
    const keel::StringRef hdrs[5] = {"BUS:ADDR", "VID:PID", "SPEED", "MANUFACTURER", "PRODUCT"};
    tbl.setHeaders(hdrs);
    for (keel::usize i = 0u; i < devs->size(); ++i) {
        const auto &d = (*devs)[i];
        const keel::String loc = keel::format_alloc(scratch.allocator(), "{:03}:{:03}", d.bus, d.address);
        const keel::String id = keel::format_alloc(scratch.allocator(), "{:04x}:{:04x}", d.vendorId, d.productId);
        const keel::String spd = d.speedMbps > 0u ? keel::format_alloc(scratch.allocator(), "{} Mbps", d.speedMbps) : keel::String::from("-", scratch.allocator());
        const keel::StringRef row[5] = {loc.as_ref(), id.as_ref(), spd.as_ref(), d.manufacturer.as_ref(), d.product.as_ref()};
        tbl.addRow(row);
    }
    ctx->outputText(tbl.render().as_ref());
}

void os_lsgpu(PluginContext *ctx, keel::MutArrayRef<Value> outs, keel::Allocator *mr)
{
    if (!outs.empty()) { outs[0] = lsgpu(ctxSys(ctx), mr); return; }
    if (!ctx) return;
    keel::ArenaTemp scratch = keel::get_scratch(mr);
    auto gpus = effectiveSys(ctxSys(ctx)).gpuAdapters(scratch.allocator());
    if (gpus.is_err()) throw Error(keel::format("lsgpu: {}", keel::error_message(gpus.error())));
    TableFormatter tbl(scratch.allocator());
    const keel::StringRef hdrs[4] = {"VID:DID", "VRAM", "DRIVER", "ADAPTER"};
    const bool align[4] = {false, true, false, false};
    tbl.setHeaders(hdrs, align);
    for (keel::usize i = 0u; i < gpus->size(); ++i) {
        const auto &g = (*gpus)[i];
        const keel::String id = keel::format_alloc(scratch.allocator(), "{:04x}:{:04x}", g.vendorId, g.deviceId);
        const keel::String vr = g.vramBytes > 0ULL ? formatBytesHuman(g.vramBytes, scratch.allocator()) : keel::String::from("shared", scratch.allocator());
        const keel::StringRef row[4] = {id.as_ref(), vr.as_ref(), g.driver.as_ref(), g.name.as_ref()};
        tbl.addRow(row);
    }
    ctx->outputText(tbl.render().as_ref());
}

void os_lsdrv(PluginContext *ctx, keel::MutArrayRef<Value> outs, keel::Allocator *mr)
{
    if (!outs.empty()) { outs[0] = lsdrv(ctxSys(ctx), mr); return; }
    if (!ctx) return;
    keel::ArenaTemp scratch = keel::get_scratch(mr);
    auto mods = effectiveSys(ctxSys(ctx)).kernelModules(scratch.allocator());
    if (mods.is_err()) throw Error(keel::format("lsdrv: {}", keel::error_message(mods.error())));
    TableFormatter tbl(scratch.allocator());
    const keel::StringRef hdrs[4] = {"MODULE", "SIZE", "REFS", "PATH / DESCRIPTION"};
    const bool align[4] = {false, true, true, false};
    tbl.setHeaders(hdrs, align);
    for (keel::usize i = 0u; i < mods->size(); ++i) {
        const auto &m = (*mods)[i];
        const keel::String sz = m.sizeBytes > 0ULL ? formatBytesHuman(m.sizeBytes, scratch.allocator()) : keel::String::from("-", scratch.allocator());
        const keel::String rc = keel::format_alloc(scratch.allocator(), "{}", m.refCount);
        const keel::StringRef row[4] = {m.name.as_ref(), sz.as_ref(), rc.as_ref(), m.path.as_ref()};
        tbl.addRow(row);
    }
    ctx->outputText(tbl.render().as_ref());
}

void os_dmesg(PluginContext *ctx, keel::MutArrayRef<Value> outs, keel::Allocator *mr)
{
    Value v = dmesg(ctxSys(ctx), mr);
    if (!outs.empty()) outs[0] = keel::move(v);
    else if (ctx) {
        keel::String s = v.toString();
        if (s.empty() || s.back() != '\n') s.push_back('\n');
        ctx->outputText(s.as_ref());
    }
}

void os_ifconfig(PluginContext *ctx, keel::MutArrayRef<Value> outs, keel::Allocator *mr)
{
    if (!outs.empty()) { outs[0] = ifconfig(ctxSys(ctx), mr); return; }
    if (!ctx) return;
    keel::ArenaTemp scratch = keel::get_scratch(mr);
    auto nics = effectiveSys(ctxSys(ctx)).netInterfaces(scratch.allocator());
    if (nics.is_err()) throw Error(keel::format("ifconfig: {}", keel::error_message(nics.error())));
    TableFormatter tbl(scratch.allocator());
    const keel::StringRef hdrs[7] = {"INTERFACE", "STATE", "IPV4", "GATEWAY", "MAC", "RX", "TX"};
    const bool align[7] = {false, false, false, false, false, true, true};
    tbl.setHeaders(hdrs, align);
    for (keel::usize i = 0u; i < nics->size(); ++i) {
        const auto &n = (*nics)[i];
        const keel::StringRef st = n.up ? (n.loopback ? "UP,LO" : "UP") : "DOWN";
        const keel::String rx = formatBytesHuman(n.rxBytes, scratch.allocator());
        const keel::String tx = formatBytesHuman(n.txBytes, scratch.allocator());
        const keel::StringRef row[7] = {
            n.name.as_ref(), st,
            n.ipv4.empty() ? "-" : n.ipv4.as_ref(),
            n.gateway.empty() ? "-" : n.gateway.as_ref(),
            n.mac.empty() ? "-" : n.mac.as_ref(),
            rx.as_ref(), tx.as_ref()
        };
        tbl.addRow(row);
    }
    ctx->outputText(tbl.render().as_ref());
}

void os_netstat(PluginContext *ctx, keel::MutArrayRef<Value> outs, keel::Allocator *mr)
{
    if (!outs.empty()) { outs[0] = netstat(ctxSys(ctx), mr); return; }
    if (!ctx) return;
    keel::ArenaTemp scratch = keel::get_scratch(mr);
    auto socks = effectiveSys(ctxSys(ctx)).netSockets(scratch.allocator());
    if (socks.is_err()) throw Error(keel::format("netstat: {}", keel::error_message(socks.error())));
    TableFormatter tbl(scratch.allocator());
    const keel::StringRef hdrs[5] = {"PROTO", "LOCAL", "REMOTE", "STATE", "PID"};
    const bool align[5] = {false, false, false, false, true};
    tbl.setHeaders(hdrs, align);
    for (keel::usize i = 0u; i < socks->size(); ++i) {
        const auto &s = (*socks)[i];
        const keel::String loc = keel::format_alloc(scratch.allocator(), "{}:{}", s.localAddr, s.localPort);
        const keel::String rem = keel::format_alloc(scratch.allocator(), "{}:{}", s.remoteAddr, s.remotePort);
        const keel::String pid = keel::format_alloc(scratch.allocator(), "{}", s.pid);
        const keel::StringRef row[5] = {s.protocol.as_ref(), loc.as_ref(), rem.as_ref(), s.state.as_ref(), pid.as_ref()};
        tbl.addRow(row);
    }
    ctx->outputText(tbl.render().as_ref());
}

void os_nslookup(const Value &hostVal, PluginContext *ctx, keel::MutArrayRef<Value> outs, keel::Allocator *mr)
{
    Value v = nslookup(hostVal, ctxSys(ctx), mr);
    if (!outs.empty()) { outs[0] = keel::move(v); return; }
    if (!ctx) return;
    keel::String out(mr);
    for (keel::usize i = 0u; i < v.numel(); ++i) {
        out.append(cells::at(v, i).toString());
        out.push_back('\n');
    }
    ctx->outputText(out.as_ref());
}

void os_ping(const Value &hostVal, const Value &countVal, const Value &timeoutVal,
             PluginContext *ctx, keel::MutArrayRef<Value> outs, keel::Allocator *mr)
{
    Value v = ping(hostVal, countVal, timeoutVal, ctxSys(ctx), mr);
    if (!outs.empty()) { outs[0] = keel::move(v); return; }
    if (!ctx) return;
    const keel::String host = structs::field(v, "host").toString();
    const keel::String ip = structs::field(v, "resolvedIp").toString();
    const keel::u32 tx = keel::as<keel::u32>(structs::field(v, "transmitted").toScalar());
    const keel::u32 rx = keel::as<keel::u32>(structs::field(v, "received").toScalar());
    const keel::f64 loss = structs::field(v, "lossPct").toScalar();
    const keel::f64 mn = structs::field(v, "minMs").toScalar();
    const keel::f64 av = structs::field(v, "avgMs").toScalar();
    const keel::f64 mx = structs::field(v, "maxMs").toScalar();
    const Value &rtt = structs::field(v, "rttMs");
    keel::String out = keel::format_alloc(mr, "PING {} ({})\n", host, ip);
    for (keel::usize i = 0u; i < rtt.numel(); ++i)
        out.append(keel::format_alloc(mr, "  seq={} time={:.2f} ms\n", i + 1u, rtt.span<keel::f64>()[i]));
    out.append(keel::format_alloc(
        mr, "--- {} ping statistics: {} tx, {} rx, {:.0f}% loss, rtt min/avg/max = {:.2f}/{:.2f}/{:.2f} ms ---\n",
        host, tx, rx, loss, mn, av, mx));
    ctx->outputText(out.as_ref());
}

} // namespace detail

} // namespace numkit::os
