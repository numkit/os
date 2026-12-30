// tests/cpp_api_test.cpp
//
// Direct C++ API and sandboxed VirtualFS + SystemProvider isolation tests for numkit/os.

#include <numkit/os.hpp>

#include <keel/hash_map.h>
#include <numkit/sys/lite_context.hpp>
#include <numkit/value/cell_ops.hpp>
#include <numkit/value/struct_ops.hpp>

#include <gtest/gtest.h>

namespace {

class MockSandboxFS final : public numkit::VirtualFS
{
public:
    MockSandboxFS()
    {
        dirs_.put(keel::String::from("/"), true);
        dirs_.put(keel::String::from("/data"), true);
    }

    keel::String name() const override { return keel::String::from("sandbox"); }

    keel::String readFile(keel::StringRef path) override
    {
        const keel::String norm = keel::path_normalize(path);
        if (const auto *v = files_.get(norm.as_ref()))
            return v->clone();
        throw keel::Exception("not found");
    }

    void writeFile(keel::StringRef path, keel::StringRef content) override
    {
        const keel::String norm = keel::path_normalize(path);
        files_.put(norm.clone(), keel::String::from(content));
    }

    bool exists(keel::StringRef path) override
    {
        const keel::String norm = keel::path_normalize(path);
        return dirs_.contains(norm.as_ref()) || files_.contains(norm.as_ref());
    }

    keel::Optional<numkit::FileStat> stat(keel::StringRef path) override
    {
        const keel::String norm = keel::path_normalize(path);
        if (dirs_.contains(norm.as_ref())) {
            numkit::FileStat st{};
            st.kind = numkit::FileStat::Kind::Directory;
            return st;
        }
        if (const auto *f = files_.get(norm.as_ref())) {
            numkit::FileStat st{};
            st.kind = numkit::FileStat::Kind::File;
            st.size = keel::as<keel::i64>(f->size());
            st.mtime = 1700000000LL;
            st.mtimeNs = 1700000000000000000LL;
            return st;
        }
        return keel::kNullOpt;
    }

    keel::Array<numkit::DirEntry> listDir(keel::StringRef path) override
    {
        const keel::String norm = keel::path_normalize(path);
        if (!dirs_.contains(norm.as_ref()))
            throw keel::Exception("not a dir");
        keel::Array<numkit::DirEntry> out;
        const keel::String pfx = (norm.as_ref() == "/") ? keel::String::from("/") : keel::format("{}/", norm);
        for (auto kv : dirs_) {
            if (kv.key.as_ref() == norm.as_ref() || !kv.key.as_ref().starts_with(pfx.as_ref())) continue;
            const keel::StringRef rem = kv.key.as_ref().substr(pfx.size());
            if (!rem.empty() && !rem.contains('/'))
                out.push_back(numkit::DirEntry{keel::String::from(rem), true});
        }
        for (auto kv : files_) {
            if (!kv.key.as_ref().starts_with(pfx.as_ref())) continue;
            const keel::StringRef rem = kv.key.as_ref().substr(pfx.size());
            if (!rem.empty() && !rem.contains('/'))
                out.push_back(numkit::DirEntry{keel::String::from(rem), false});
        }
        return out;
    }

    void mkdir(keel::StringRef path) override
    {
        const keel::String norm = keel::path_normalize(path);
        dirs_.put(norm.clone(), true);
    }

    void rmdir(keel::StringRef path) override
    {
        const keel::String norm = keel::path_normalize(path);
        dirs_.remove(norm.as_ref());
    }

    void unlink(keel::StringRef path) override
    {
        const keel::String norm = keel::path_normalize(path);
        files_.remove(norm.as_ref());
    }

    keel::String cwd() override { return keel::String::from("/data"); }

private:
    keel::HashMap<keel::String, bool> dirs_;
    keel::HashMap<keel::String, keel::String> files_;
};

class MockSystemProvider final : public numkit::sys::SystemProvider
{
public:
    keel::u64 killedPid = 0;

    keel::String name() const override { return keel::String::from("mock"); }

    numkit::sys::SysOverview overview(keel::Allocator *alloc) override
    {
        numkit::sys::SysOverview ov{};
        ov.osName = keel::String::from("cmdeck", alloc);
        ov.osVersion = keel::String::from("0.9", alloc);
        ov.arch = keel::String::from("x86_64", alloc);
        ov.hostname = keel::String::from("deck-node", alloc);
        ov.cpuBrand = keel::String::from("MockDeck CPU", alloc);
        ov.uptimeMs = 123000ULL;
        ov.totalRamBytes = 8ULL * 1024ULL * 1024ULL * 1024ULL;
        ov.availableRamBytes = 6ULL * 1024ULL * 1024ULL * 1024ULL;
        return ov;
    }

    keel::Result<keel::Array<keel::MountInfo>> mounts(keel::Allocator *alloc) override
    {
        keel::Array<keel::MountInfo> out(alloc);
        keel::MountInfo m{};
        m.device = keel::String::from("nvme0n1p2", alloc);
        m.mount_point = keel::String::from("/data", alloc);
        m.fs_type = keel::String::from("exfat", alloc);
        m.total_bytes = 64ULL << 30;
        m.free_bytes = 48ULL << 30;
        m.available_bytes = 48ULL << 30;
        out.push_back(keel::move(m));
        return out;
    }

    keel::Result<keel::Array<keel::ProcessEntry>> processes(keel::Allocator *alloc) override
    {
        keel::Array<keel::ProcessEntry> out(alloc);
        out.push_back(keel::ProcessEntry{101ULL, 1ULL, keel::String::from("worker.app", alloc), 4096ULL, 2u});
        return out;
    }

    keel::Error killProcess(keel::u64 pid, bool /*force*/) noexcept override
    {
        killedPid = pid;
        return keel::Error::ok();
    }

    keel::Result<keel::Array<numkit::sys::PciDevice>> pciDevices(keel::Allocator *alloc) override
    {
        keel::Array<numkit::sys::PciDevice> out(alloc);
        numkit::sys::PciDevice d{};
        d.bus = 0; d.device = 2; d.function = 0;
        d.vendorId = 0x8086u; d.deviceId = 0xA7A0u;
        d.classCode = 0x03u; d.subclass = 0x00u;
        d.name = keel::String::from("Intel Iris Xe", alloc);
        d.driver = keel::String::from("i915", alloc);
        out.push_back(keel::move(d));
        return out;
    }

    keel::Result<keel::Array<numkit::sys::UsbDevice>> usbDevices(keel::Allocator *alloc) override
    {
        return keel::Array<numkit::sys::UsbDevice>(alloc);
    }

    keel::Result<keel::Array<numkit::sys::GpuAdapter>> gpuAdapters(keel::Allocator *alloc) override
    {
        return keel::Array<numkit::sys::GpuAdapter>(alloc);
    }

    keel::Result<keel::Array<numkit::sys::KernelModule>> kernelModules(keel::Allocator *alloc) override
    {
        keel::Array<numkit::sys::KernelModule> out(alloc);
        out.push_back(numkit::sys::KernelModule{
            keel::String::from("nvme.drv", alloc),
            keel::String::from("/boot/drivers/nvme.drv", alloc),
            0ULL, 32768ULL, 1u
        });
        return out;
    }

    keel::Result<keel::String> kernelLog(keel::Allocator *alloc) override
    {
        return keel::String::from("[0.001] boot ok\n", alloc);
    }

    keel::Result<keel::Array<numkit::sys::NetInterface>> netInterfaces(keel::Allocator *alloc) override
    {
        keel::Array<numkit::sys::NetInterface> out(alloc);
        numkit::sys::NetInterface nic{};
        nic.name = keel::String::from("eth0", alloc);
        nic.ipv4 = keel::String::from("10.0.2.15", alloc);
        nic.up = true;
        out.push_back(keel::move(nic));
        return out;
    }

    keel::Result<keel::Array<numkit::sys::NetSocket>> netSockets(keel::Allocator *alloc) override
    {
        return keel::Array<numkit::sys::NetSocket>(alloc);
    }

    keel::Result<keel::Array<keel::String>> resolveDns(keel::StringRef /*host*/, keel::Allocator *alloc) override
    {
        keel::Array<keel::String> out(alloc);
        out.push_back(keel::String::from("1.1.1.1", alloc));
        return out;
    }

    keel::Result<numkit::sys::PingResult> ping(keel::StringRef host, keel::u32 count,
                                               keel::u32 /*timeoutMs*/, keel::Allocator *alloc) override
    {
        numkit::sys::PingResult r{};
        r.host = keel::String::from(host, alloc);
        r.resolvedIp = keel::String::from("1.1.1.1", alloc);
        r.transmitted = count;
        r.received = count;
        r.rttMs = keel::Array<keel::f64>(count, 1.25, alloc);
        r.minMs = 1.25;
        r.avgMs = 1.25;
        r.maxMs = 1.25;
        return r;
    }
};

} // namespace

TEST(NumkitOsTest, SandboxedVfsOperationsSearchAndHashes)
{
    numkit::FsContext fs;
    auto mockFs = keel::make_unique<MockSandboxFS>();
    mockFs->writeFile("/data/alpha.m", "x = 1;\ny = 2;\nz = 3;\n");
    mockFs->writeFile("/data/notes.txt", "hello world\nneedle line\nbye\n");
    fs.registerVirtualFS(keel::move(mockFs));
    fs.pushScriptOrigin("sandbox", "/data");
    fs.setCwd("/data");

    EXPECT_EQ(numkit::os::pwd(&fs).toString(), "/data");
    EXPECT_TRUE(numkit::os::mkdir(numkit::Value::fromString("work"), numkit::Value(), &fs).logicalSpan()[0]);
    EXPECT_TRUE(numkit::os::isfolder(numkit::Value::fromString("/data/work"), &fs).logicalSpan()[0]);

    EXPECT_TRUE(numkit::os::copyfile(
        numkit::Value::fromString("alpha.m"),
        numkit::Value::fromString("work"), {}, &fs).logicalSpan()[0]);
    EXPECT_TRUE(numkit::os::isfile(numkit::Value::fromString("/data/work/alpha.m"), &fs).logicalSpan()[0]);

    EXPECT_TRUE(numkit::os::movefile(
        numkit::Value::fromString("work/alpha.m"),
        numkit::Value::fromString("work/beta.m"), {}, &fs).logicalSpan()[0]);
    EXPECT_FALSE(numkit::os::isfile(numkit::Value::fromString("/data/work/alpha.m"), &fs).logicalSpan()[0]);
    EXPECT_TRUE(numkit::os::isfile(numkit::Value::fromString("/data/work/beta.m"), &fs).logicalSpan()[0]);

    // Wildcard ls and dir
    const auto lsM = numkit::os::ls(numkit::Value::fromString("*.m"), &fs);
    EXPECT_EQ(lsM.toString(), "alpha.m");

    // head, tail, grep, findfiles, sha256sum, crc32sum, du, rm
    EXPECT_EQ(numkit::os::head(numkit::Value::fromString("alpha.m"), numkit::Value::scalar(1.0), &fs).toString(), "x = 1;\n");
    EXPECT_EQ(numkit::os::tail(numkit::Value::fromString("alpha.m"), numkit::Value::scalar(1.0), &fs).toString(), "z = 3;\n");

    const auto hits = numkit::os::grep(numkit::Value::fromString("needle"), numkit::Value::fromString("/data"), &fs);
    ASSERT_EQ(hits.numel(), 1u);
    EXPECT_DOUBLE_EQ(numkit::structs::field(hits, "line").toScalar(), 2.0);

    EXPECT_TRUE(numkit::os::writefile(
        numkit::Value::fromString("work/written.txt"),
        numkit::Value::fromString("written-ok"), &fs).logicalSpan()[0]);
    EXPECT_TRUE(numkit::os::isfile(numkit::Value::fromString("/data/work/written.txt"), &fs).logicalSpan()[0]);

    const auto found = numkit::os::findfiles(numkit::Value::fromString("/data"), numkit::Value::fromString("*.m"), &fs);
    EXPECT_EQ(found.numel(), 2u);

    const auto sha = numkit::os::sha256sum(numkit::Value::fromString("notes.txt"), &fs);
    EXPECT_EQ(sha.toString().size(), 64u);
    const auto crc = numkit::os::crc32sum(numkit::Value::fromString("notes.txt"), &fs);
    EXPECT_EQ(crc.toString().size(), 8u);

    EXPECT_GT(numkit::os::du(numkit::Value::fromString("/data"), &fs).toScalar(), 20.0);

    // UNIX flags & source globbing: mkdir -p, cp *.txt, mv *.txt, rm -rf
    EXPECT_TRUE(numkit::os::mkdir(
        numkit::Value::fromString("-p"),
        numkit::Value::fromString("/data/work/sub/nested"), &fs).logicalSpan()[0]);
    EXPECT_TRUE(numkit::os::isfolder(numkit::Value::fromString("/data/work/sub/nested"), &fs).logicalSpan()[0]);
    EXPECT_TRUE(numkit::os::copyfile(
        numkit::Value::fromString("/data/*.txt"),
        numkit::Value::fromString("/data/work/sub/nested"), {}, &fs).logicalSpan()[0]);
    EXPECT_TRUE(numkit::os::isfile(numkit::Value::fromString("/data/work/sub/nested/notes.txt"), &fs).logicalSpan()[0]);

    const numkit::Value rmTarget = numkit::Value::fromString("/data/work");
    EXPECT_TRUE(numkit::os::rm(
        numkit::Value::fromString("-rf"),
        keel::ArrayRef<numkit::Value>(&rmTarget, 1u), &fs).logicalSpan()[0]);
    EXPECT_FALSE(numkit::os::isfolder(numkit::Value::fromString("/data/work"), &fs).logicalSpan()[0]);
    // Force rm -rf on already-absent directory succeeds cleanly
    EXPECT_TRUE(numkit::os::rm(
        numkit::Value::fromString("-rf"),
        keel::ArrayRef<numkit::Value>(&rmTarget, 1u), &fs).logicalSpan()[0]);
}

TEST(NumkitOsTest, SandboxedSystemProviderAndLiteContext)
{
    numkit::sys::LitePluginContext ctx;
    auto mockSp = keel::make_unique<MockSystemProvider>();
    MockSystemProvider *rawSp = mockSp.get();
    ctx.setSystemProvider(keel::move(mockSp));

    numkit::os::install(ctx);
    // Idempotent second install must succeed cleanly
    EXPECT_NO_THROW(numkit::os::install(ctx));

    numkit::Value out;
    ctx.invoke("", "uname", {}, 1u, keel::MutArrayRef<numkit::Value>(&out, 1u));
    EXPECT_EQ(out.toString(), "cmdeck 0.9 x86_64");

    numkit::Value flagS = numkit::Value::fromString("-s");
    ctx.invoke("", "uname", keel::ArrayRef<numkit::Value>(&flagS, 1u), 1u, keel::MutArrayRef<numkit::Value>(&out, 1u));
    EXPECT_EQ(out.toString(), "cmdeck");

    ctx.invoke("", "sysinfo", {}, 1u, keel::MutArrayRef<numkit::Value>(&out, 1u));
    EXPECT_EQ(numkit::structs::field(out, "sysname").toString(), "cmdeck");

    ctx.invoke("", "uptimems", {}, 1u, keel::MutArrayRef<numkit::Value>(&out, 1u));
    EXPECT_DOUBLE_EQ(out.toScalar(), 123000.0);

    ctx.invoke("", "cputemp", {}, 1u, keel::MutArrayRef<numkit::Value>(&out, 1u));
    EXPECT_EQ(out.numel(), 0u);

    ctx.invoke("", "ps", {}, 1u, keel::MutArrayRef<numkit::Value>(&out, 1u));
    EXPECT_DOUBLE_EQ(numkit::structs::field(out, "pid").toScalar(), 101.0);

    numkit::Value pidArg = numkit::Value::fromString("101");
    ctx.invoke("", "kill", keel::ArrayRef<numkit::Value>(&pidArg, 1u), 0u, {});
    EXPECT_EQ(rawSp->killedPid, 101ULL);

    ctx.invoke("", "lspci", {}, 1u, keel::MutArrayRef<numkit::Value>(&out, 1u));
    EXPECT_EQ(numkit::structs::field(out, "driver").toString(), "i915");

    ctx.invoke("", "lsdrv", {}, 1u, keel::MutArrayRef<numkit::Value>(&out, 1u));
    EXPECT_EQ(numkit::structs::field(out, "name").toString(), "nvme.drv");

    ctx.invoke("", "disks", {}, 1u, keel::MutArrayRef<numkit::Value>(&out, 1u));
    EXPECT_EQ(numkit::structs::field(out, "mount").toString(), "/data");

    numkit::Value hostArg = numkit::Value::fromString("one.one.one.one");
    ctx.invoke("", "ping", keel::ArrayRef<numkit::Value>(&hostArg, 1u), 1u, keel::MutArrayRef<numkit::Value>(&out, 1u));
    EXPECT_DOUBLE_EQ(numkit::structs::field(out, "received").toScalar(), 4.0);
}

TEST(NumkitOsTest, NativeSystemProviderSmoke)
{
    const auto cpu = numkit::os::lscpu();
    EXPECT_GE(numkit::structs::field(cpu, "logicalCores").toScalar(), 1.0);
    const auto memory = numkit::os::mem();
    EXPECT_GT(numkit::structs::field(memory, "totalBytes").toScalar(), 0.0);
    EXPECT_GT(numkit::structs::field(memory, "totalMib").toScalar(), 0.0);
    const auto procs = numkit::os::ps();
    EXPECT_GE(procs.numel(), 1u);
    const auto mounts = numkit::os::df();
    EXPECT_GE(mounts.numel(), 1u);
}
