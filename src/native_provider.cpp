// src/native_provider.cpp
//
// Default NativeSystemProvider backed by keel::* and keel::hwinfo::*.

#include "os_internal.hpp"

#include <keel/env.h>
#include <keel/fs.h>
#include <keel/hwinfo.h>
#include <keel/process.h>
#include <keel/sysinfo.h>

namespace numkit::os {

namespace {

class NativeSystemProvider final : public sys::SystemProvider
{
public:
    keel::String name() const override { return keel::String::from("native"); }

    sys::SysOverview overview(keel::Allocator *alloc) override
    {
        keel::Allocator *a = alloc ? alloc : keel::default_allocator();
        sys::SysOverview out{};
        out.osName = keel::String::from(keel::sys_os_name(), a);
        out.osVersion = keel::sys_os_version(a);
        out.arch = keel::String::from(keel::sys_cpu_arch(), a);
        if (auto h = keel::sys_hostname(a); h.is_ok()) {
            out.hostname = keel::move(*h);
        } else {
            out.hostname = keel::String::from("localhost", a);
        }
        out.cpuBrand = keel::sys_cpu_brand(a);
        out.locale = keel::sys_locale(a);
        out.uptimeMs = keel::sys_uptime_ms();
        out.totalRamBytes = keel::sys_total_ram_bytes();
        out.availableRamBytes = keel::sys_available_ram_bytes();
        out.pageSize = keel::sys_page_size();
        return out;
    }

    keel::Result<keel::Array<keel::MountInfo>> mounts(keel::Allocator *alloc) override
    {
        return keel::fs_list_mounts(alloc);
    }

    keel::Result<keel::Array<keel::ProcessEntry>> processes(keel::Allocator *alloc) override
    {
        return keel::process_list(alloc);
    }

    keel::Error killProcess(keel::u64 pid, bool force) noexcept override
    {
        return keel::process_kill(pid, force);
    }

    keel::Result<keel::Array<sys::PciDevice>> pciDevices(keel::Allocator *alloc) override
    {
        keel::Allocator *a = alloc ? alloc : keel::default_allocator();
        auto res = keel::hwinfo::pci_devices(a);
        if (res.is_err()) return res.error();
        keel::Array<sys::PciDevice> out(a);
        out.reserve(res->size());
        for (keel::usize i = 0u; i < res->size(); ++i) {
            auto &src = (*res)[i];
            sys::PciDevice d{};
            d.domain = src.domain;
            d.bus = src.bus;
            d.device = src.device;
            d.function = src.function;
            d.vendorId = src.vendor_id;
            d.deviceId = src.device_id;
            d.classCode = src.class_code;
            d.subclass = src.subclass;
            d.progIf = src.prog_if;
            d.name = keel::move(src.name);
            d.driver = keel::move(src.driver);
            out.push_back(keel::move(d));
        }
        return out;
    }

    keel::Result<keel::Array<sys::UsbDevice>> usbDevices(keel::Allocator *alloc) override
    {
        keel::Allocator *a = alloc ? alloc : keel::default_allocator();
        auto res = keel::hwinfo::usb_devices(a);
        if (res.is_err()) return res.error();
        keel::Array<sys::UsbDevice> out(a);
        out.reserve(res->size());
        for (keel::usize i = 0u; i < res->size(); ++i) {
            auto &src = (*res)[i];
            sys::UsbDevice d{};
            d.bus = src.bus;
            d.port = src.port;
            d.address = src.address;
            d.vendorId = src.vendor_id;
            d.productId = src.product_id;
            d.deviceClass = src.device_class;
            d.speedMbps = src.speed_mbps;
            d.manufacturer = keel::move(src.manufacturer);
            d.product = keel::move(src.product);
            out.push_back(keel::move(d));
        }
        return out;
    }

    keel::Result<keel::Array<sys::GpuAdapter>> gpuAdapters(keel::Allocator *alloc) override
    {
        keel::Allocator *a = alloc ? alloc : keel::default_allocator();
        auto res = keel::hwinfo::gpu_adapters(a);
        if (res.is_err()) return res.error();
        keel::Array<sys::GpuAdapter> out(a);
        out.reserve(res->size());
        for (keel::usize i = 0u; i < res->size(); ++i) {
            auto &src = (*res)[i];
            sys::GpuAdapter g{};
            g.name = keel::move(src.name);
            g.driver = keel::move(src.driver);
            g.vendorId = src.vendor_id;
            g.deviceId = src.device_id;
            g.vramBytes = src.vram_bytes;
            out.push_back(keel::move(g));
        }
        return out;
    }

    keel::Result<keel::Array<sys::KernelModule>> kernelModules(keel::Allocator *alloc) override
    {
        keel::Allocator *a = alloc ? alloc : keel::default_allocator();
        auto res = keel::hwinfo::kernel_modules(a);
        if (res.is_err()) return res.error();
        keel::Array<sys::KernelModule> out(a);
        out.reserve(res->size());
        for (keel::usize i = 0u; i < res->size(); ++i) {
            auto &src = (*res)[i];
            sys::KernelModule m{};
            m.name = keel::move(src.name);
            m.path = keel::move(src.path);
            m.baseAddress = src.base_address;
            m.sizeBytes = src.size_bytes;
            m.refCount = src.ref_count;
            out.push_back(keel::move(m));
        }
        return out;
    }

    keel::Result<keel::String> kernelLog(keel::Allocator *alloc) override
    {
        return keel::hwinfo::kernel_log(alloc);
    }

    keel::Result<keel::Array<sys::NetInterface>> netInterfaces(keel::Allocator *alloc) override
    {
        keel::Allocator *a = alloc ? alloc : keel::default_allocator();
        auto res = keel::hwinfo::net_interfaces(a);
        if (res.is_err()) return res.error();
        keel::Array<sys::NetInterface> out(a);
        out.reserve(res->size());
        for (keel::usize i = 0u; i < res->size(); ++i) {
            auto &src = (*res)[i];
            sys::NetInterface nic{};
            nic.name = keel::move(src.name);
            nic.ipv4 = keel::move(src.ipv4);
            nic.netmask = keel::move(src.netmask);
            nic.ipv6 = keel::move(src.ipv6);
            nic.gateway = keel::move(src.gateway);
            nic.mac = keel::move(src.mac);
            nic.mtu = src.mtu;
            nic.up = src.up;
            nic.loopback = src.loopback;
            nic.rxBytes = src.rx_bytes;
            nic.txBytes = src.tx_bytes;
            out.push_back(keel::move(nic));
        }
        return out;
    }

    keel::Result<keel::Array<sys::NetSocket>> netSockets(keel::Allocator *alloc) override
    {
        keel::Allocator *a = alloc ? alloc : keel::default_allocator();
        auto res = keel::hwinfo::net_sockets(a);
        if (res.is_err()) return res.error();
        keel::Array<sys::NetSocket> out(a);
        out.reserve(res->size());
        for (keel::usize i = 0u; i < res->size(); ++i) {
            auto &src = (*res)[i];
            sys::NetSocket s{};
            s.protocol = keel::move(src.protocol);
            s.localAddr = keel::move(src.local_addr);
            s.localPort = src.local_port;
            s.remoteAddr = keel::move(src.remote_addr);
            s.remotePort = src.remote_port;
            s.state = keel::move(src.state);
            s.pid = src.pid;
            out.push_back(keel::move(s));
        }
        return out;
    }

    keel::Result<keel::Array<keel::String>> resolveDns(keel::StringRef host, keel::Allocator *alloc) override
    {
        return keel::hwinfo::net_resolve_dns(host, alloc);
    }

    keel::Result<sys::PingResult> ping(keel::StringRef host, keel::u32 count,
                                       keel::u32 timeoutMs, keel::Allocator *alloc) override
    {
        keel::Allocator *a = alloc ? alloc : keel::default_allocator();
        auto res = keel::hwinfo::net_ping(host, count, timeoutMs, a);
        if (res.is_err()) return res.error();
        sys::PingResult p{};
        p.host = keel::move(res->host);
        p.resolvedIp = keel::move(res->resolved_ip);
        p.transmitted = res->transmitted;
        p.received = res->received;
        p.rttMs = keel::move(res->rtt_ms);
        p.minMs = res->min_ms;
        p.avgMs = res->avg_ms;
        p.maxMs = res->max_ms;
        return p;
    }
};

} // namespace

sys::SystemProvider &defaultNativeSystemProvider() noexcept
{
    static NativeSystemProvider s_provider;
    return s_provider;
}

} // namespace numkit::os
