// SPDX-License-Identifier: Apache-2.0
// Unit & Integration Tests for UTM Cutefish Core Backend

#include "qemu_installer.h"
#include "qemu_system.h"
#include "qmp_client.h"
#include "rfb_client.h"
#include "utm_config.h"
#include "vm_instance.h"

#include "base/event_loop.h"
#include "base/json.h"
#include "base/local_socket.h"
#include "base/timer.h"

#include <chrono>
#include <cstdlib>
#include <cstring>
#include <filesystem>
#include <iostream>
#include <string>
#include <unistd.h>

#define UTM_CHECK(expr)                                                                            \
    do {                                                                                           \
        if (!(expr)) {                                                                             \
            std::cerr << "CHECK FAILED at " << __FILE__ << ":" << __LINE__ << ": " #expr << "\n"; \
            std::exit(1);                                                                          \
        }                                                                                          \
    } while (false)

namespace fs = std::filesystem;

namespace {

void testPlistAndBundleRoundTrip()
{
    fs::path tmpDir = fs::temp_directory_path() / ("utm-core-test-" + std::to_string(::getpid()));
    fs::remove_all(tmpDir);
    fs::path bundle = tmpDir / "Test & Machine.utm";

    utm::UTMConfig cfg = utm::UTMConfig::makeDefault("Cutefish <Dev> & Test", "x86_64", "debian");
    cfg.information.notes = "Line 1 & Line 2 <tag>";
    cfg.system.memorySizeMib = 6144;
    cfg.system.cpuCount = 6;
    cfg.system.cpuFlagsAdd = {"avx2", "sse4.2"};
    cfg.qemu.uefiBoot = true;
    cfg.qemu.tpmDevice = true;
    cfg.qemu.additionalArguments = {"-smbios type=2"};
    cfg.sharing.directoryShareMode = "VirtFS";
    cfg.sharing.directorySharePath = "/tmp";
    cfg.networks[0].portForwards.push_back({"TCP", "127.0.0.1", 2222, "10.0.2.15", 22});

    utm::UTMDrive disk;
    disk.identifier = "DISK-0";
    disk.imageName = "disk-0.qcow2";
    disk.imageType = "Disk";
    disk.interface = "VirtIO";
    cfg.drives.push_back(disk);

    std::string err;
    bool saved = cfg.saveToBundle(bundle.string(), &err);
    UTM_CHECK(saved && err.empty());
    UTM_CHECK(fs::exists(bundle / "config.plist"));
    UTM_CHECK(fs::is_directory(bundle / "Data"));

    auto loaded = utm::UTMConfig::loadFromBundle(bundle.string(), &err);
    UTM_CHECK(loaded.has_value());
    UTM_CHECK(loaded->information.name == "Cutefish <Dev> & Test");
    UTM_CHECK(loaded->information.icon == "debian");
    UTM_CHECK(loaded->information.notes == "Line 1 & Line 2 <tag>");
    UTM_CHECK(loaded->system.memorySizeMib == 6144);
    UTM_CHECK(loaded->system.cpuCount == 6);
    UTM_CHECK(loaded->system.cpuFlagsAdd.size() == 2);
    UTM_CHECK(loaded->qemu.uefiBoot == true);
    UTM_CHECK(loaded->qemu.tpmDevice == true);
    UTM_CHECK(loaded->sharing.directoryShareMode == "VirtFS");
    UTM_CHECK(loaded->sharing.directorySharePath == "/tmp");
    UTM_CHECK(loaded->drives.size() == 1);
    UTM_CHECK(loaded->drives[0].imageName == "disk-0.qcow2");
    UTM_CHECK(loaded->networks.size() == 1);
    UTM_CHECK(loaded->networks[0].portForwards.size() == 1);
    UTM_CHECK(loaded->networks[0].portForwards[0].hostPort == 2222);
    UTM_CHECK(loaded->networks[0].portForwards[0].guestPort == 22);

    fs::remove_all(tmpDir);
}

void testQemuCommandBuilder()
{
    utm::HostInfo host;
    host.hostArchitecture = "x86_64";
    host.logicalCpus = 8;
    host.totalMemoryMib = 16384;
    host.kvmDevicePresent = true;
    host.kvmAccessible = true;
    host.audioBackend = "pipewire";

    utm::UTMConfig cfg = utm::UTMConfig::makeDefault("Debian VM", "x86_64", "debian");
    cfg.system.memorySizeMib = 4096;
    cfg.system.cpuCount = 4;
    cfg.networks[0].portForwards.push_back({"TCP", "", 8080, "", 80});

    utm::UTMDrive emptyCd;
    emptyCd.imageType = "CD";
    emptyCd.interface = "IDE";
    cfg.drives.push_back(emptyCd);

    utm::UTMDrive drv;
    drv.imageName = "root.qcow2";
    drv.imageType = "Disk";
    drv.interface = "VirtIO";
    cfg.drives.push_back(drv);

    utm::RuntimePaths rp;
    rp.bundlePath = "/tmp/Debian.utm";
    rp.qmpSocketPath = "/tmp/qmp.sock";
    rp.vncSocketPath = "/tmp/vnc.sock";
    rp.serialSocketPath = "/tmp/serial.sock";

    auto plan = utm::QemuCommandBuilder::build(cfg, rp, host);
    UTM_CHECK(plan.usingKvm == true);
    std::string cmd = plan.fullCommandLine();
    UTM_CHECK(cmd.find("-nodefaults") != std::string::npos);
    UTM_CHECK(cmd.find("-accel kvm") != std::string::npos);
    UTM_CHECK(cmd.find("-cpu host") != std::string::npos);
    UTM_CHECK(cmd.find("-m 4096") != std::string::npos);
    UTM_CHECK(cmd.find("unix:/tmp/vnc.sock") != std::string::npos);
    UTM_CHECK(cmd.find("unix:/tmp/qmp.sock,server=on,wait=off") != std::string::npos);
    UTM_CHECK(cmd.find("hostfwd=tcp::8080-:80") != std::string::npos);
    UTM_CHECK(cmd.find("romfile=") != std::string::npos);
    UTM_CHECK(cmd.find("pipewire,id=audio0") != std::string::npos);
    // Empty CD tray has no bootindex; Disk gets bootindex=0
    UTM_CHECK(cmd.find("ide-cd,id=dev-drive0,bus=ide.0,drive=drive0 ") != std::string::npos);
    UTM_CHECK(cmd.find("virtio-blk-pci,id=dev-drive1,drive=drive1,bootindex=0") != std::string::npos);

    // Mounting an ISO (even if appended after Disk, and even with commas in filename)
    // must give ide-cd bootindex=0 ahead of virtio-blk-pci bootindex=1!
    cfg.drives.clear();
    cfg.drives.push_back(drv); // index 0 = Disk
    utm::UTMDrive mountedCd;
    mountedCd.imageType = "CD";
    mountedCd.interface = "IDE";
    mountedCd.externalImagePath = "/tmp/Fedora,Live.iso";
    cfg.drives.push_back(mountedCd); // index 1 = Mounted CD ISO

    auto isoPlan = utm::QemuCommandBuilder::build(cfg, rp, host);
    std::string isoCmd = isoPlan.fullCommandLine();
    UTM_CHECK(isoCmd.find("file=/tmp/Fedora,,Live.iso,file.locking=off") != std::string::npos);
    UTM_CHECK(isoCmd.find("ide-cd,id=dev-drive1,bus=ide.0,drive=drive1,bootindex=0") != std::string::npos);
    UTM_CHECK(isoCmd.find("virtio-blk-pci,id=dev-drive0,drive=drive0,bootindex=1") != std::string::npos);

    utm::UTMConfig armCfg = utm::UTMConfig::makeDefault("ARM64 VM", "aarch64", "linux");
    auto armPlan = utm::QemuCommandBuilder::build(armCfg, rp, host);
    UTM_CHECK(armPlan.usingKvm == false);
    UTM_CHECK(armPlan.fullCommandLine().find("tcg,tb-size=") != std::string::npos);
}

void testQcow2CreationAndInspection()
{
    fs::path tmpFile = fs::temp_directory_path() / ("utm-disk-" + std::to_string(::getpid()) + ".qcow2");
    fs::remove(tmpFile);

    std::string err;
    bool ok = utm::QemuImg::createDiskImage(tmpFile.string(), 20480, false, &err);
    UTM_CHECK(ok);
    UTM_CHECK(fs::exists(tmpFile));

    auto info = utm::QemuImg::inspectDiskImage(tmpFile.string());
    UTM_CHECK(info.has_value());
    UTM_CHECK(info->format == "qcow2");
    UTM_CHECK(info->virtualSizeBytes == 20480ULL * 1024ULL * 1024ULL);

    fs::remove(tmpFile);
}

void testMockQmpAndRfbClients()
{
    cutefish::base::EventLoop loop;
    std::string qmpPath = "/tmp/utm-test-qmp-" + std::to_string(::getpid()) + ".sock";
    std::string vncPath = "/tmp/utm-test-vnc-" + std::to_string(::getpid()) + ".sock";

    cutefish::base::LocalServer qmpServer(&loop);
    UTM_CHECK(qmpServer.listen(qmpPath));
    std::unique_ptr<cutefish::base::LocalSocket> qmpPeer;
    bool sawPauseCmd = false;

    qmpServer.onNewConnection = [&](int fd) {
        qmpPeer = std::make_unique<cutefish::base::LocalSocket>(&loop);
        qmpPeer->adopt(fd);
        qmpPeer->onReadyRead = [&] {
            std::string req = qmpPeer->readAll();
            if (req.find("qmp_capabilities") != std::string::npos) {
                qmpPeer->write("{\"return\": {}, \"id\": \"qmp-init\"}\r\n");
            }
            if (req.find("\"execute\":\"stop\"") != std::string::npos) {
                sawPauseCmd = true;
                qmpPeer->write("{\"event\": \"STOP\", \"data\": {}}\r\n");
                qmpPeer->write("{\"return\": {}, \"id\": \"cmd-1\"}\r\n");
            }
        };
        qmpPeer->write("{\"QMP\": {\"version\": {\"qemu\": {\"major\": 10}}}}\r\n");
    };

    utm::QmpClient qmp;
    bool qmpPausedAck = false;
    bool qmpStopEvent = false;
    qmp.onEvent = [&](const std::string& ev, const auto&) {
        if (ev == "STOP")
            qmpStopEvent = true;
    };
    qmp.connectWithRetry(qmpPath, 5, std::chrono::milliseconds(20));
    qmp.pause([&](bool ok, const auto&, const std::string&) {
        qmpPausedAck = ok;
    });

    cutefish::base::LocalServer vncServer(&loop);
    UTM_CHECK(vncServer.listen(vncPath));
    std::unique_ptr<cutefish::base::LocalSocket> vncPeer;
    int vncStage = 0;

    vncServer.onNewConnection = [&](int fd) {
        vncPeer = std::make_unique<cutefish::base::LocalSocket>(&loop);
        vncPeer->adopt(fd);
        vncPeer->onReadyRead = [&] {
            std::string data = vncPeer->readAll();
            if (vncStage == 0 && data.size() >= 12) {
                vncStage = 1;
                const char sec[2] = {1, 1};
                vncPeer->write(std::string_view(sec, 2));
            } else if (vncStage == 1 && !data.empty()) {
                vncStage = 2;
                const char okBytes[4] = {0, 0, 0, 0};
                vncPeer->write(std::string_view(okBytes, 4));
            } else if (vncStage == 2 && !data.empty()) {
                vncStage = 3;
                std::string init;
                init.push_back(0); init.push_back(4);
                init.push_back(0); init.push_back(4);
                init.append(16, '\0');
                init.push_back(0); init.push_back(0); init.push_back(0); init.push_back(4);
                init += "Test";
                vncPeer->write(init);
            } else if (vncStage == 3 && data.size() >= 10) {
                vncStage = 4;
                std::string upd;
                upd.push_back(0);
                upd.push_back(0);
                upd.push_back(0); upd.push_back(2);

                upd.append(8, '\0');
                upd.push_back(char(0xFF)); upd.push_back(char(0xFF));
                upd.push_back(char(0xFE)); upd.push_back(char(0xFE));

                upd.push_back(0); upd.push_back(0);
                upd.push_back(0); upd.push_back(0);
                upd.push_back(0); upd.push_back(2);
                upd.push_back(0); upd.push_back(2);
                upd.append(4, '\0');
                for (int i = 0; i < 4; ++i) {
                    upd.push_back(char(0x10));
                    upd.push_back(char(0x20));
                    upd.push_back(char(0xE0));
                    upd.push_back(char(0xFF));
                }
                vncPeer->write(upd);
            }
        };
        vncPeer->write("RFB 003.008\n");
    };

    utm::RfbClient rfb;
    bool gotFrame = false;
    rfb.onFrameUpdated = [&](const cutefish::ui::Image& img) {
        if (img.width() == 4 && img.height() == 4 && img.bits()[0] == 0xFFE02010U) {
            gotFrame = true;
            loop.quit(0);
        }
    };
    rfb.connectWithRetry(vncPath, 5, std::chrono::milliseconds(20));

    cutefish::base::Timer timeout(&loop);
    timeout.setSingleShot(true);
    timeout.onTimeout = [&] { loop.quit(1); };
    timeout.start(std::chrono::seconds(3));

    int rc = loop.run();
    UTM_CHECK(rc == 0);
    UTM_CHECK(sawPauseCmd);
    UTM_CHECK(qmpPausedAck);
    UTM_CHECK(qmpStopEvent);
    UTM_CHECK(gotFrame);
    UTM_CHECK(rfb.supportsExtendedKeys());

    qmpServer.close();
    vncServer.close();
}

} // namespace

int main()
{
    auto x86Pkgs = utm::QemuPackageInstaller::packagesForArchitecture("x86_64");
    UTM_CHECK(x86Pkgs.size() == 3 && x86Pkgs[0] == "qemu-system-x86" && x86Pkgs[2] == "ovmf");
    auto armPkgs = utm::QemuPackageInstaller::packagesForArchitecture("aarch64");
    UTM_CHECK(!armPkgs.empty() && armPkgs[0] == "qemu-system-arm");

    testPlistAndBundleRoundTrip();
    testQemuCommandBuilder();
    testQcow2CreationAndInspection();
    testMockQmpAndRfbClients();
    std::cout << "All UTM Cutefish Core tests passed!\n";
    return 0;
}
