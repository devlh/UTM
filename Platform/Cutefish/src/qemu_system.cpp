// SPDX-License-Identifier: Apache-2.0
// Native Cutefish OS port of UTM - Host Capabilities, QEMU Argument Builder & qemu-img

#include "qemu_system.h"

#include "base/event_loop.h"
#include "base/json.h"
#include "base/paths.h"
#include "base/process.h"

#include <algorithm>
#include <array>
#include <chrono>
#include <cstring>
#include <filesystem>
#include <fstream>
#include <sstream>
#include <sys/utsname.h>
#include <thread>
#include <unistd.h>

namespace fs = std::filesystem;

namespace utm {

namespace {

std::string shellQuote(std::string_view arg)
{
    if (arg.empty())
        return "''";
    bool safe = true;
    for (char c : arg) {
        if (!(std::isalnum(static_cast<unsigned char>(c)) || c == '-' || c == '_' || c == '.' || c == '/' || c == ':' || c == '=' || c == ',' || c == '+')) {
            safe = false;
            break;
        }
    }
    if (safe)
        return std::string(arg);

    std::string out = "'";
    for (char c : arg) {
        if (c == '\'')
            out += "'\\''";
        else
            out.push_back(c);
    }
    out.push_back('\'');
    return out;
}

std::string escapeQemuDriveValue(std::string_view val)
{
    std::string out;
    out.reserve(val.size() + 4);
    for (char c : val) {
        if (c == ',')
            out += ",,";
        else
            out.push_back(c);
    }
    return out;
}

std::string escapeQemuDriveParam(std::string_view p)
{
    std::string out;
    out.reserve(p.size());
    for (char c : p) {
        if (c == ',')
            out += ",,";
        else
            out.push_back(c);
    }
    return out;
}

std::vector<std::string> splitCliWords(std::string_view text)
{
    std::vector<std::string> words;
    std::string current;
    bool inSingle = false;
    bool inDouble = false;
    for (size_t i = 0; i < text.size(); ++i) {
        char c = text[i];
        if (c == '\\' && !inSingle && i + 1 < text.size()) {
            current.push_back(text[++i]);
            continue;
        }
        if (c == '\'' && !inDouble) {
            inSingle = !inSingle;
            continue;
        }
        if (c == '"' && !inSingle) {
            inDouble = !inDouble;
            continue;
        }
        if (std::isspace(static_cast<unsigned char>(c)) && !inSingle && !inDouble) {
            if (!current.empty()) {
                words.push_back(std::move(current));
                current.clear();
            }
            continue;
        }
        current.push_back(c);
    }
    if (!current.empty())
        words.push_back(std::move(current));
    return words;
}

void writeBe32(uint8_t* dst, uint32_t v)
{
    dst[0] = static_cast<uint8_t>((v >> 24) & 0xFF);
    dst[1] = static_cast<uint8_t>((v >> 16) & 0xFF);
    dst[2] = static_cast<uint8_t>((v >> 8) & 0xFF);
    dst[3] = static_cast<uint8_t>(v & 0xFF);
}

void writeBe64(uint8_t* dst, uint64_t v)
{
    writeBe32(dst, static_cast<uint32_t>(v >> 32));
    writeBe32(dst + 4, static_cast<uint32_t>(v & 0xFFFFFFFFULL));
}

uint32_t readBe32(const uint8_t* src)
{
    return (uint32_t(src[0]) << 24) | (uint32_t(src[1]) << 16) | (uint32_t(src[2]) << 8) | uint32_t(src[3]);
}

uint64_t readBe64(const uint8_t* src)
{
    return (uint64_t(readBe32(src)) << 32) | uint64_t(readBe32(src + 4));
}

bool writeMinimalQcow2(const std::string& path, uint64_t virtualSizeBytes, std::string* errorOut)
{
    // Standard 64 KiB cluster QCOW2 v3 image:
    // Cluster 0 (0x00000): Header
    // Cluster 1 (0x10000): Refcount table (points to Cluster 2)
    // Cluster 2 (0x20000): Refcount block (16-bit entries for Clusters 0..3 = 1)
    // Cluster 3 (0x30000): L1 table (zeroed; clusters allocated on demand by QEMU)
    constexpr size_t kClusterBits = 16;
    constexpr size_t kClusterSize = 1ULL << kClusterBits; // 65536
    const uint64_t l2EntriesPerCluster = kClusterSize / 8; // 8192
    const uint64_t bytesPerL1Entry = l2EntriesPerCluster * kClusterSize; // 512 MiB
    uint64_t l1Entries = (virtualSizeBytes + bytesPerL1Entry - 1) / bytesPerL1Entry;
    if (l1Entries == 0)
        l1Entries = 1;
    uint64_t l1Clusters = (l1Entries * 8 + kClusterSize - 1) / kClusterSize;
    if (l1Clusters == 0)
        l1Clusters = 1;

    const size_t totalClusters = 3 + static_cast<size_t>(l1Clusters);
    std::vector<uint8_t> image(totalClusters * kClusterSize, 0);

    // Header at offset 0
    uint8_t* hdr = image.data();
    hdr[0] = 'Q'; hdr[1] = 'F'; hdr[2] = 'I'; hdr[3] = 0xFB;
    writeBe32(hdr + 4, 3); // version 3
    writeBe64(hdr + 8, 0); // backing_file_offset
    writeBe32(hdr + 16, 0); // backing_file_size
    writeBe32(hdr + 20, kClusterBits); // cluster_bits = 16
    writeBe64(hdr + 24, virtualSizeBytes); // size
    writeBe32(hdr + 32, 0); // crypt_method = none
    writeBe32(hdr + 36, static_cast<uint32_t>(l1Entries)); // l1_size
    writeBe64(hdr + 40, 3ULL * kClusterSize); // l1_table_offset
    writeBe64(hdr + 48, 1ULL * kClusterSize); // refcount_table_offset
    writeBe32(hdr + 56, 1); // refcount_table_clusters
    writeBe32(hdr + 60, 0); // nb_snapshots
    writeBe64(hdr + 64, 0); // snapshots_offset
    writeBe64(hdr + 72, 0); // incompatible_features
    writeBe64(hdr + 80, 0); // compatible_features
    writeBe64(hdr + 88, 0); // autoclear_features
    writeBe32(hdr + 96, 4); // refcount_order = 4 (16-bit refcounts)
    writeBe32(hdr + 100, 104); // header_length = 104

    // Refcount table at Cluster 1 -> points to Cluster 2
    writeBe64(image.data() + kClusterSize, 2ULL * kClusterSize);

    // Refcount block at Cluster 2 -> mark Clusters 0..(totalClusters-1) with refcount 1
    uint8_t* refBlock = image.data() + 2 * kClusterSize;
    for (size_t c = 0; c < totalClusters; ++c) {
        refBlock[c * 2] = 0;
        refBlock[c * 2 + 1] = 1;
    }

    std::ofstream out(path, std::ios::binary | std::ios::trunc);
    if (!out) {
        if (errorOut)
            *errorOut = "Cannot create disk image at " + path;
        return false;
    }
    out.write(reinterpret_cast<const char*>(image.data()), static_cast<std::streamsize>(image.size()));
    if (!out.good()) {
        if (errorOut)
            *errorOut = "Failed writing QCOW2 image at " + path;
        return false;
    }
    return true;
}

} // namespace

HostInfo HostInfo::detect()
{
    HostInfo info;

    struct utsname uts{};
    if (uname(&uts) == 0) {
        std::string mach = uts.machine;
        if (mach == "amd64")
            mach = "x86_64";
        else if (mach == "arm64")
            mach = "aarch64";
        info.hostArchitecture = mach;
    }

    unsigned int hc = std::thread::hardware_concurrency();
    info.logicalCpus = hc > 0 ? static_cast<int>(hc) : 4;

    std::ifstream meminfo("/proc/meminfo");
    std::string line;
    while (std::getline(meminfo, line)) {
        if (line.rfind("MemTotal:", 0) == 0) {
            std::istringstream iss(line.substr(9));
            uint64_t kb = 0;
            if (iss >> kb && kb > 0)
                info.totalMemoryMib = kb / 1024;
            break;
        }
    }

    info.kvmDevicePresent = fs::exists("/dev/kvm");
    info.kvmAccessible = (access("/dev/kvm", R_OK | W_OK) == 0);

    info.qemuImgPath = cutefish::base::paths::findExecutable("qemu-img");
    info.swtpmPath = cutefish::base::paths::findExecutable("swtpm");

    std::string runtimeDir = cutefish::base::paths::runtimeDirectory();
    if (!runtimeDir.empty() && fs::exists(runtimeDir + "/pipewire-0")) {
        info.audioBackend = "pipewire";
    } else if (!runtimeDir.empty() && fs::exists(runtimeDir + "/pulse/native")) {
        info.audioBackend = "pa";
    } else if (fs::exists("/dev/snd")) {
        info.audioBackend = "alsa";
    } else {
        info.audioBackend = "none";
    }

    return info;
}

std::string HostInfo::findQemuSystem(std::string_view arch) const
{
    std::string binName = "qemu-system-" + std::string(arch);
    return cutefish::base::paths::findExecutable(binName);
}

std::optional<UefiFirmware> HostInfo::findUefiFirmware(std::string_view arch) const
{
    struct CandidatePair {
        const char* code;
        const char* vars;
    };

    std::vector<CandidatePair> candidates;
    if (arch == "x86_64") {
        candidates = {
            {"/usr/share/OVMF/OVMF_CODE_4M.fd", "/usr/share/OVMF/OVMF_VARS_4M.fd"},
            {"/usr/share/OVMF/OVMF_CODE.fd", "/usr/share/OVMF/OVMF_VARS.fd"},
            {"/usr/share/qemu/OVMF.fd", "/usr/share/OVMF/OVMF_VARS.fd"},
            {"/usr/share/edk2/x64/OVMF_CODE.4m.fd", "/usr/share/edk2/x64/OVMF_VARS.4m.fd"},
            {"/usr/share/edk2/ovmf/OVMF_CODE.fd", "/usr/share/edk2/ovmf/OVMF_VARS.fd"},
        };
    } else if (arch == "i386") {
        candidates = {
            {"/usr/share/OVMF/OVMF32_CODE_4M.secboot.fd", "/usr/share/OVMF/OVMF32_VARS_4M.fd"},
            {"/usr/share/edk2/ia32/OVMF_CODE.fd", "/usr/share/edk2/ia32/OVMF_VARS.fd"},
        };
    } else if (arch == "aarch64") {
        candidates = {
            {"/usr/share/AAVMF/AAVMF_CODE.fd", "/usr/share/AAVMF/AAVMF_VARS.fd"},
            {"/usr/share/qemu-efi-aarch64/QEMU_EFI.fd", "/usr/share/AAVMF/AAVMF_VARS.fd"},
            {"/usr/share/edk2/aarch64/QEMU_EFI-pflash.raw", "/usr/share/edk2/aarch64/vars-template-pflash.raw"},
        };
    } else if (arch == "arm") {
        candidates = {
            {"/usr/share/AAVMF/AAVMF32_CODE.fd", "/usr/share/AAVMF/AAVMF32_VARS.fd"},
            {"/usr/share/edk2/arm/QEMU_EFI-pflash.raw", "/usr/share/edk2/arm/vars-template-pflash.raw"},
        };
    } else if (arch == "riscv64") {
        candidates = {
            {"/usr/share/qemu-efi-riscv64/RISCV_VIRT_CODE.fd", "/usr/share/qemu-efi-riscv64/RISCV_VIRT_VARS.fd"},
            {"/usr/share/edk2/riscv/RISCV_VIRT_CODE.fd", "/usr/share/edk2/riscv/RISCV_VIRT_VARS.fd"},
        };
    }

    for (const auto& c : candidates) {
        if (fs::exists(c.code)) {
            UefiFirmware fw;
            fw.codePath = c.code;
            if (fs::exists(c.vars))
                fw.varsTemplatePath = c.vars;
            return fw;
        }
    }
    return std::nullopt;
}

bool HostInfo::canUseKvmFor(std::string_view guestArch) const
{
    if (!kvmAccessible)
        return false;
    if (hostArchitecture == "x86_64" && (guestArch == "x86_64" || guestArch == "i386"))
        return true;
    if (hostArchitecture == "aarch64" && (guestArch == "aarch64" || guestArch == "arm"))
        return true;
    return hostArchitecture == guestArch;
}

std::string QemuLaunchPlan::fullCommandLine() const
{
    std::ostringstream ss;
    ss << shellQuote(executable);
    for (const auto& arg : arguments)
        ss << ' ' << shellQuote(arg);
    return ss.str();
}

QemuLaunchPlan QemuCommandBuilder::build(const UTMConfig& config,
                                         const RuntimePaths& paths,
                                         const HostInfo& host)
{
    QemuLaunchPlan plan;
    const std::string& arch = config.system.architecture;
    std::string foundBin = host.findQemuSystem(arch);
    plan.executable = foundBin.empty() ? ("qemu-system-" + arch) : foundBin;
    if (foundBin.empty()) {
        plan.warnings.push_back("Package providing qemu-system-" + arch + " was not found on PATH.");
    }

    auto& args = plan.arguments;

    // Prevent QEMU default phantom devices (such as duplicate empty IDE CD-ROM on ide.2)
    if (arch != "ppc" && arch != "m68k" && arch != "sparc" && arch != "sparc64") {
        args.push_back("-nodefaults");
    }

    // Name & UUID
    args.push_back("-name");
    args.push_back(config.information.name.empty() ? "Virtual Machine" : config.information.name);
    if (!config.information.uuid.empty()) {
        args.push_back("-uuid");
        args.push_back(config.information.uuid);
    }

    // Accelerator (KVM vs TCG)
    bool useKvm = config.qemu.hypervisor && host.canUseKvmFor(arch);
    plan.usingKvm = useKvm;
    if (config.qemu.hypervisor && !useKvm && host.hostArchitecture == arch) {
        plan.warnings.push_back("KVM hardware virtualization unavailable (/dev/kvm); falling back to TCG software emulation.");
    }

    // Prevent QEMU default phantom devices (such as duplicate empty IDE CD-ROM on ide.2)
    if (arch == "x86_64" || arch == "i386" || arch == "aarch64" || arch == "arm" || arch == "riscv64") {
        args.push_back("-nodefaults");
    }

    // Machine target
    std::string machineArg = config.system.target.empty() ? "q35" : config.system.target;
    const bool isPcTarget = (arch == "x86_64" || arch == "i386") &&
                            (machineArg == "q35" || machineArg.rfind("pc", 0) == 0 ||
                             machineArg == "isapc" || machineArg == "microvm");
    const bool isSingleUnitIde = (machineArg == "q35" || machineArg.rfind("pc-q35", 0) == 0 ||
                                  machineArg == "microvm");
    if (!config.qemu.machinePropertyOverride.empty()) {
        machineArg += "," + config.qemu.machinePropertyOverride;
    } else if (arch == "aarch64" && machineArg.rfind("virt", 0) == 0 && useKvm) {
        machineArg += ",gic-version=host";
    }
    args.push_back("-machine");
    args.push_back(machineArg);

    if (arch == "x86_64" || arch == "i386") {
        args.push_back("-boot");
        args.push_back("menu=on,splash-time=0");
    }

    if (useKvm) {
        args.push_back("-accel");
        args.push_back("kvm");
    } else {
        int tbMib = config.system.jitCacheSizeMib > 0
            ? config.system.jitCacheSizeMib
            : std::max(128, config.system.memorySizeMib / 4);
        std::string tcgOpt = "tcg,tb-size=" + std::to_string(tbMib);
        if (config.system.forceMulticore || arch == "x86_64" || arch == "aarch64" || arch == "riscv64")
            tcgOpt += ",thread=multi";
        args.push_back("-accel");
        args.push_back(tcgOpt);
    }

    // CPU & Flags
    std::string cpuModel = config.system.cpu;
    if (cpuModel.empty() || cpuModel == "default") {
        if (useKvm) {
            cpuModel = "host";
        } else if (arch == "x86_64") {
            cpuModel = "max";
        } else if (arch == "aarch64") {
            cpuModel = "cortex-a72";
        } else if (arch == "riscv64") {
            cpuModel = "rv64";
        } else {
            cpuModel.clear();
        }
    } else if (cpuModel == "host" && !useKvm) {
        cpuModel = "max";
    }

    if (!cpuModel.empty()) {
        for (const auto& f : config.system.cpuFlagsAdd)
            cpuModel += ",+" + f;
        for (const auto& f : config.system.cpuFlagsRemove)
            cpuModel += ",-" + f;
        args.push_back("-cpu");
        args.push_back(cpuModel);
    }

    // SMP cores
    int cpus = config.system.cpuCount > 0 ? config.system.cpuCount : std::min(host.logicalCpus, 4);
    cpus = std::max(1, cpus);
    args.push_back("-smp");
    args.push_back("cpus=" + std::to_string(cpus) + ",sockets=1,cores=" + std::to_string(cpus) + ",threads=1");

    // Memory
    int memMib = std::max(32, config.system.memorySizeMib);
    args.push_back("-m");
    args.push_back(std::to_string(memMib));

    // UEFI Firmware
    if (config.qemu.uefiBoot) {
        if (auto fw = host.findUefiFirmware(arch)) {
            args.push_back("-drive");
            args.push_back("if=pflash,format=raw,unit=0,file=" + fw->codePath + ",readonly=on");
            if (!paths.efiVarsPath.empty() && fs::exists(paths.efiVarsPath)) {
                args.push_back("-drive");
                args.push_back("if=pflash,format=raw,unit=1,file=" + paths.efiVarsPath);
            }
        } else {
            plan.warnings.push_back("UEFI firmware (OVMF/AAVMF) not found on system; attempting legacy BIOS boot.");
        }
    }

    // USB bus & seamless absolute tablet pointer
    if (config.input.usbBusSupport == "3.0") {
        args.push_back("-device");
        args.push_back("qemu-xhci,id=usb-bus");
        if (!config.qemu.ps2Controller) {
            args.push_back("-device");
            args.push_back("usb-tablet,bus=usb-bus.0");
            args.push_back("-device");
            args.push_back("usb-kbd,bus=usb-bus.0");
        }
    } else if (config.input.usbBusSupport == "2.0") {
        args.push_back("-usb");
        if (!config.qemu.ps2Controller) {
            args.push_back("-device");
            args.push_back("usb-tablet");
        }
    }

    // Storage & Boot Drives
    // Pre-assign bootindex so any mounted CD/DVD ISO boots FIRST (bootindex=0),
    // followed by Disk drives, while empty CD/DVD trays get no bootindex so OVMF
    // never wastes time probing empty optical drives.
    std::vector<int> bootIndices(config.drives.size(), -1);
    int nextBootIdx = 0;
    for (size_t i = 0; i < config.drives.size(); ++i) {
        const auto& drv = config.drives[i];
        if (drv.imageType == "CD" && !drv.resolvedPath(paths.bundlePath).empty())
            bootIndices[i] = nextBootIdx++;
    }
    for (size_t i = 0; i < config.drives.size(); ++i) {
        const auto& drv = config.drives[i];
        if (drv.imageType == "Disk" && !drv.resolvedPath(paths.bundlePath).empty())
            bootIndices[i] = nextBootIdx++;
    }

    bool addedVirtioScsi = false;
    int ideBusIdx = 0;
    int scsiIdIdx = 0;
    const bool isPcTarget = (arch == "x86_64" || arch == "i386") &&
                            (machineArg.rfind("pc", 0) == 0 && machineArg.rfind("pc-q35", 0) != 0);
    const bool hasExplicitIdeDevice = (arch == "x86_64" || arch == "i386" ||
                                       (arch == "ppc" || arch == "ppc64"));

    for (size_t i = 0; i < config.drives.size(); ++i) {
        const auto& drv = config.drives[i];
        std::string path = drv.resolvedPath(paths.bundlePath);
        if (drv.imageType == "LinuxKernel") {
            if (!path.empty()) {
                args.push_back("-kernel");
                args.push_back(path);
            }
            continue;
        }
        if (drv.imageType == "LinuxInitrd") {
            if (!path.empty()) {
                args.push_back("-initrd");
                args.push_back(path);
            }
            continue;
        }
        if (drv.imageType == "LinuxDTB") {
            if (!path.empty()) {
                args.push_back("-dtb");
                args.push_back(path);
            }
            continue;
        }
        if (drv.imageType == "BIOS") {
            if (!path.empty()) {
                args.push_back("-bios");
                args.push_back(path);
            }
            continue;
        }

        const bool isCd = (drv.imageType == "CD");
        if (path.empty() && !isCd)
            continue;

        std::string driveId = "drive" + std::to_string(i);
        std::string devId = "dev-drive" + std::to_string(i);
        std::string escapedPath = escapeQemuDriveValue(path);
        int bootIdx = bootIndices[i];
        std::string bootSuffix = (bootIdx >= 0) ? (",bootindex=" + std::to_string(bootIdx)) : std::string{};
        bool isRaw = isCd || path.ends_with(".iso") || path.ends_with(".cdr") || path.ends_with(".raw") || path.ends_with(".img");

        if (drv.interface == "VirtIO" || drv.interface == "virtio") {
            if (isCd) {
                if (!addedVirtioScsi) {
                    args.push_back("-device");
                    args.push_back("virtio-scsi-pci,id=scsi0");
                    addedVirtioScsi = true;
                }
                std::string spec = "if=none,media=cdrom,id=" + driveId + ",readonly=on";
                if (!path.empty())
                    spec += ",format=raw,file=" + escapedPath + ",file.locking=off";
                args.push_back("-drive");
                args.push_back(spec);
                args.push_back("-device");
                args.push_back("scsi-cd,id=" + devId + ",bus=scsi0.0,scsi-id=" +
                               std::to_string(scsiIdIdx++) + ",drive=" + driveId + bootSuffix);
            } else {
                std::string spec = "if=none,media=disk,id=" + driveId + ",file=" + escapedPath;
                if (!isRaw)
                    spec += ",format=qcow2,discard=unmap,detect-zeroes=unmap";
                if (drv.readOnly)
                    spec += ",readonly=on,file.locking=off";
                args.push_back("-drive");
                args.push_back(spec);
                args.push_back("-device");
                args.push_back("virtio-blk-pci,id=" + devId + ",drive=" + driveId + bootSuffix);
            }
        } else if (drv.interface == "NVMe" || drv.interface == "nvme") {
            std::string spec = "if=none,media=disk,id=" + driveId + ",file=" + escapedPath;
            if (!isRaw)
                spec += ",format=qcow2,discard=unmap";
            if (drv.readOnly)
                spec += ",readonly=on,file.locking=off";
            args.push_back("-drive");
            args.push_back(spec);
            args.push_back("-device");
            args.push_back("nvme,id=" + devId + ",drive=" + driveId + ",serial=" + driveId + bootSuffix);
        } else if (drv.interface == "SCSI" || drv.interface == "scsi") {
            if (!addedVirtioScsi) {
                args.push_back("-device");
                args.push_back("virtio-scsi-pci,id=scsi0");
                addedVirtioScsi = true;
            }
            std::string spec = "if=none,id=" + driveId + (isCd ? ",media=cdrom,readonly=on" : ",media=disk");
            if (!path.empty()) {
                if (isCd)
                    spec += ",format=raw,file=" + escapedPath + ",file.locking=off";
                else
                    spec += ",file=" + escapedPath;
            }
            args.push_back("-drive");
            args.push_back(spec);
            args.push_back("-device");
            args.push_back(std::string(isCd ? "scsi-cd" : "scsi-hd") + ",id=" + devId +
                           ",bus=scsi0.0,scsi-id=" + std::to_string(scsiIdIdx++) +
                           ",drive=" + driveId + bootSuffix);
        } else if (drv.interface == "USB" || drv.interface == "usb") {
            std::string spec = "if=none,id=" + driveId + (isCd ? ",media=cdrom,readonly=on" : ",media=disk");
            if (!path.empty()) {
                if (isCd)
                    spec += ",format=raw,file=" + escapedPath + ",file.locking=off";
                else
                    spec += ",file=" + escapedPath;
            }
            args.push_back("-drive");
            args.push_back(spec);
            std::string usbDev = "usb-storage,id=" + devId + ",drive=" + driveId +
                                 ",removable=" + (isCd ? "on" : "off");
            if (config.input.usbBusSupport == "3.0")
                usbDev += ",bus=usb-bus.0";
            usbDev += bootSuffix;
            args.push_back("-device");
            args.push_back(usbDev);
        } else if (drv.interface == "Floppy" || drv.interface == "floppy") {
            std::string spec = "if=floppy,id=" + driveId;
            if (!path.empty())
                spec += ",file=" + escapedPath;
            if (drv.readOnly)
                spec += ",readonly=on";
            args.push_back("-drive");
            args.push_back(spec);
        } else if (hasExplicitIdeDevice) {
            // Explicit ide-cd / ide-hd device so QEMU + OVMF honor bootindex=0 on IDE/AHCI CD-ROMs
            // and QMP blockdev-change-medium can address id=dev-driveN!
            std::string spec = "if=none,id=" + driveId;
            if (isCd) {
                spec += ",media=cdrom,readonly=on";
                if (!path.empty())
                    spec += ",format=raw,file=" + escapedPath + ",file.locking=off";
            } else {
                spec += ",media=disk,file=" + escapedPath;
                if (!isRaw)
                    spec += ",format=qcow2,discard=unmap";
                if (drv.readOnly)
                    spec += ",readonly=on,file.locking=off";
            }
            args.push_back("-drive");
            args.push_back(spec);

            std::string busSpec;
            if (isPcTarget) {
                busSpec = "bus=ide." + std::to_string(ideBusIdx / 2) +
                          ",unit=" + std::to_string(ideBusIdx % 2);
            } else {
                busSpec = "bus=ide." + std::to_string(ideBusIdx);
            }
            ++ideBusIdx;

            args.push_back("-device");
            args.push_back(std::string(isCd ? "ide-cd" : "ide-hd") + ",id=" + devId + "," +
                           busSpec + ",drive=" + driveId + bootSuffix);
        } else {
            // Legacy board fallback (e.g. m68k q800)
            std::string spec = "if=ide,index=" + std::to_string(ideBusIdx++) + ",id=" + driveId;
            if (isCd) {
                spec += ",media=cdrom,readonly=on";
                if (!path.empty())
                    spec += ",format=raw,file=" + escapedPath + ",file.locking=off";
            } else {
                spec += ",media=disk,file=" + escapedPath;
                if (drv.readOnly)
                    spec += ",readonly=on";
            }
            args.push_back("-drive");
            args.push_back(spec);
        }
    }

    // Display & VNC over Unix domain socket
    if (config.displays.empty()) {
        args.push_back("-nographic");
    } else {
        const auto& disp = config.displays.front();
        args.push_back("-vga");
        args.push_back("none");

        std::string devSpec = disp.hardware;
        // Map GL variants safely when running over VNC framebuffer
        if (devSpec == "virtio-vga-gl")
            devSpec = "virtio-vga";
        else if (devSpec == "virtio-gpu-gl-pci")
            devSpec = "virtio-gpu-pci";
        else if (devSpec == "virtio-ramfb" || devSpec == "virtio-ramfb-gl")
            devSpec = "virtio-gpu-pci";

        if ((devSpec == "VGA" || devSpec == "qxl-vga" || devSpec == "vmware-svga") && disp.vgaRamMib >= 16) {
            devSpec += ",vgamem_mb=" + std::to_string(disp.vgaRamMib);
        }
        args.push_back("-device");
        args.push_back(devSpec);

        if (!paths.vncSocketPath.empty()) {
            args.push_back("-display");
            args.push_back("none");
            args.push_back("-vnc");
            args.push_back("unix:" + paths.vncSocketPath);
        }
    }

    // QMP control socket
    if (!paths.qmpSocketPath.empty()) {
        args.push_back("-qmp");
        args.push_back("unix:" + paths.qmpSocketPath + ",server=on,wait=off");
    }

    // Serial console socket
    if (!paths.serialSocketPath.empty() && !config.serials.empty()) {
        args.push_back("-chardev");
        args.push_back("socket,id=charserial0,path=" + paths.serialSocketPath + ",server=on,wait=off");
        args.push_back("-serial");
        args.push_back("chardev:charserial0");
    }

    // Networking
    if (config.networks.empty()) {
        args.push_back("-nic");
        args.push_back("none");
    } else {
        for (size_t i = 0; i < config.networks.size(); ++i) {
            const auto& net = config.networks[i];
            std::string netId = "net" + std::to_string(i);
            if (net.mode == "Bridged" && !net.bridgeInterface.empty()) {
                args.push_back("-netdev");
                args.push_back("bridge,id=" + netId + ",br=" + net.bridgeInterface);
            } else {
                std::string userSpec = "user,id=" + netId;
                if (net.isolateFromHost || net.mode == "Host")
                    userSpec += ",restrict=on";
                if (!net.vlanGuestAddress.empty())
                    userSpec += ",net=" + net.vlanGuestAddress;
                if (!net.vlanHostAddress.empty())
                    userSpec += ",host=" + net.vlanHostAddress;
                if (!net.vlanDhcpStartAddress.empty())
                    userSpec += ",dhcpstart=" + net.vlanDhcpStartAddress;
                if (!net.vlanDnsServerAddress.empty())
                    userSpec += ",dns=" + net.vlanDnsServerAddress;

                for (const auto& pf : net.portForwards) {
                    if (pf.hostPort <= 0 || pf.guestPort <= 0)
                        continue;
                    std::string proto = (pf.protocol == "UDP" || pf.protocol == "udp") ? "udp" : "tcp";
                    userSpec += ",hostfwd=" + proto + ":" + pf.hostAddress + ":" +
                                std::to_string(pf.hostPort) + "-" + pf.guestAddress + ":" +
                                std::to_string(pf.guestPort);
                }
                args.push_back("-netdev");
                args.push_back(userSpec);
            }

            std::string nicDev = net.hardware.empty() ? "virtio-net-pci" : net.hardware;
            nicDev += ",netdev=" + netId;
            if (!net.macAddress.empty())
                nicDev += ",mac=" + net.macAddress;
            // Skip sluggish 262 KiB iPXE UEFI option ROM (PXEv4/v6/HTTPv4/v6 boot delays) on PCI NICs
            if (nicDev.rfind("virtio-net-pci", 0) == 0 || nicDev.rfind("e1000", 0) == 0 ||
                nicDev.rfind("rtl8139", 0) == 0 || nicDev.rfind("vmxnet3", 0) == 0) {
                nicDev += ",romfile=";
            }
            args.push_back("-device");
            args.push_back(nicDev);
        }
    }

    // Audio
    if (!config.sounds.empty() && host.audioBackend != "none") {
        args.push_back("-audiodev");
        args.push_back(host.audioBackend + ",id=audio0");
        const std::string& sndHw = config.sounds.front().hardware;
        if (sndHw == "intel-hda") {
            args.push_back("-device");
            args.push_back("intel-hda");
            args.push_back("-device");
            args.push_back("hda-duplex,audiodev=audio0");
        } else if (!sndHw.empty() && sndHw != "none") {
            args.push_back("-device");
            args.push_back(sndHw + ",audiodev=audio0");
        }
    }

    // VirtFS / 9p Shared Directory
    if (config.sharing.directoryShareMode != "None" && !config.sharing.directorySharePath.empty() &&
        fs::exists(config.sharing.directorySharePath)) {
        std::string fsSpec = "local,id=virtfs0,path=" + config.sharing.directorySharePath +
                             ",security_model=mapped-xattr";
        if (config.sharing.directoryShareReadOnly)
            fsSpec += ",readonly=on";
        args.push_back("-fsdev");
        args.push_back(fsSpec);
        args.push_back("-device");
        args.push_back("virtio-9p-pci,fsdev=virtfs0,mount_tag=share");
    }

    // Extra devices & tweaks
    if (config.qemu.rngDevice && (arch == "x86_64" || arch == "aarch64" || arch == "riscv64" || arch == "ppc64")) {
        args.push_back("-object");
        args.push_back("rng-random,filename=/dev/urandom,id=rng0");
        args.push_back("-device");
        args.push_back("virtio-rng-pci,rng=rng0");
    }

    if (config.qemu.balloonDevice && (arch == "x86_64" || arch == "aarch64" || arch == "riscv64")) {
        args.push_back("-device");
        args.push_back("virtio-balloon-pci");
    }

    if (config.qemu.tpmDevice && !paths.swtpmSocketPath.empty() && !host.swtpmPath.empty()) {
        args.push_back("-chardev");
        args.push_back("socket,id=chrtpm,path=" + paths.swtpmSocketPath);
        args.push_back("-tpmdev");
        args.push_back("emulator,id=tpm0,chardev=chrtpm");
        args.push_back("-device");
        args.push_back(arch == "aarch64" ? "tpm-tis-device,tpmdev=tpm0" : "tpm-crb,tpmdev=tpm0");
    }

    args.push_back("-rtc");
    args.push_back(config.qemu.rtcLocalTime ? "base=localtime,clock=host" : "base=utc,clock=host");

    if (config.qemu.disposable) {
        args.push_back("-snapshot");
    }

    // Additional custom arguments
    for (const auto& extra : config.qemu.additionalArguments) {
        for (auto& token : splitCliWords(extra))
            args.push_back(std::move(token));
    }

    return plan;
}

namespace {

struct SyncProcessResult
{
    bool finished = false;
    std::string stdoutText;
    std::string stderrText;
};

SyncProcessResult runSyncProcess(const std::string& program,
                                 const std::vector<std::string>& args,
                                 std::chrono::milliseconds timeout)
{
    std::optional<cutefish::base::EventLoop> tempLoop;
    cutefish::base::EventLoop* loop = cutefish::base::EventLoop::current();
    if (!loop) {
        tempLoop.emplace();
        loop = &*tempLoop;
    }
    cutefish::base::Process proc(loop);
    SyncProcessResult res;
    if (proc.start(program, args) && proc.waitForFinished(timeout)) {
        res.finished = true;
    }
    res.stdoutText = proc.standardOutput();
    res.stderrText = proc.standardError();
    return res;
}

} // namespace

bool QemuImg::createDiskImage(const std::string& path,
                              uint64_t sizeMib,
                              bool rawFormat,
                              std::string* errorOut)
{
    std::error_code ec;
    fs::create_directories(fs::path(path).parent_path(), ec);

    std::string qemuImg = cutefish::base::paths::findExecutable("qemu-img");
    if (!qemuImg.empty()) {
        std::vector<std::string> args = {
            "create",
            "-f",
            rawFormat ? "raw" : "qcow2",
            path,
            std::to_string(std::max<uint64_t>(1, sizeMib)) + "M",
        };
        auto res = runSyncProcess(qemuImg, args, std::chrono::seconds(30));
        if (res.finished && fs::exists(path))
            return true;
        if (errorOut && !res.stderrText.empty())
            *errorOut = res.stderrText;
    }

    // Built-in fallback when qemu-img is not yet installed
    uint64_t bytes = std::max<uint64_t>(1, sizeMib) * 1024ULL * 1024ULL;
    if (rawFormat) {
        std::ofstream out(path, std::ios::binary | std::ios::trunc);
        if (!out) {
            if (errorOut)
                *errorOut = "Cannot create raw image " + path;
            return false;
        }
        out.close();
        fs::resize_file(path, bytes, ec);
        if (ec) {
            if (errorOut)
                *errorOut = "Cannot resize raw image: " + ec.message();
            return false;
        }
        return true;
    }

    return writeMinimalQcow2(path, bytes, errorOut);
}

bool QemuImg::resizeDiskImage(const std::string& path,
                              uint64_t newSizeMib,
                              std::string* errorOut)
{
    std::string qemuImg = cutefish::base::paths::findExecutable("qemu-img");
    if (qemuImg.empty()) {
        if (errorOut)
            *errorOut = "qemu-img is required to resize existing disk images.";
        return false;
    }
    auto res = runSyncProcess(qemuImg, {"resize", path, std::to_string(newSizeMib) + "M"}, std::chrono::seconds(30));
    if (!res.finished) {
        if (errorOut)
            *errorOut = res.stderrText.empty() ? "qemu-img resize failed" : res.stderrText;
        return false;
    }
    return res.stderrText.find("error:") == std::string::npos;
}

std::optional<DiskImageInfo> QemuImg::inspectDiskImage(const std::string& path)
{
    std::error_code ec;
    if (!fs::exists(path, ec))
        return std::nullopt;

    std::string qemuImg = cutefish::base::paths::findExecutable("qemu-img");
    if (!qemuImg.empty()) {
        auto res = runSyncProcess(qemuImg, {"info", "--output=json", path}, std::chrono::seconds(5));
        if (res.finished) {
            if (auto j = cutefish::base::json::Value::parse(res.stdoutText)) {
                DiskImageInfo info;
                info.format = (*j)["format"].toString("unknown");
                info.virtualSizeBytes = static_cast<uint64_t>((*j)["virtual-size"].toInt(0));
                info.actualSizeBytes = static_cast<uint64_t>((*j)["actual-size"].toInt(0));
                if (info.virtualSizeBytes > 0)
                    return info;
            }
        }
    }

    // Direct header inspection fallback
    DiskImageInfo info;
    info.actualSizeBytes = fs::file_size(path, ec);
    std::ifstream in(path, std::ios::binary);
    std::array<uint8_t, 32> hdr{};
    if (in.read(reinterpret_cast<char*>(hdr.data()), static_cast<std::streamsize>(hdr.size()))) {
        if (hdr[0] == 'Q' && hdr[1] == 'F' && hdr[2] == 'I' && hdr[3] == 0xFB) {
            info.format = "qcow2";
            info.virtualSizeBytes = readBe64(hdr.data() + 24);
            return info;
        }
    }
    info.format = path.ends_with(".iso") ? "iso" : "raw";
    info.virtualSizeBytes = info.actualSizeBytes;
    return info;
}

std::vector<SnapshotEntry> QemuImg::listOfflineSnapshots(const std::string& qcow2Path)
{
    std::vector<SnapshotEntry> list;
    std::string qemuImg = cutefish::base::paths::findExecutable("qemu-img");
    if (qemuImg.empty() || !fs::exists(qcow2Path))
        return list;

    auto res = runSyncProcess(qemuImg, {"info", "--output=json", qcow2Path}, std::chrono::seconds(5));
    if (!res.finished)
        return list;

    auto j = cutefish::base::json::Value::parse(res.stdoutText);
    if (!j || !(*j)["snapshots"].isArray())
        return list;

    for (const auto& item : (*j)["snapshots"].toArray()) {
        SnapshotEntry entry;
        entry.id = item["id"].toString(std::to_string(item["id"].toInt(0)));
        entry.tag = item["name"].toString();
        uint64_t bytes = static_cast<uint64_t>(item["vm-state-size"].toInt(0));
        entry.vmSize = bytes > 0 ? (std::to_string(bytes / (1024 * 1024)) + " MiB") : "Disk";
        int64_t sec = item["date-sec"].toInt(0);
        if (sec > 0) {
            std::time_t t = static_cast<std::time_t>(sec);
            char buf[64]{};
            if (std::tm* tm = std::localtime(&t))
                std::strftime(buf, sizeof(buf), "%Y-%m-%d %H:%M:%S", tm);
            entry.date = buf;
        }
        if (!entry.tag.empty())
            list.push_back(std::move(entry));
    }
    return list;
}

bool QemuImg::createOfflineSnapshot(const std::string& qcow2Path, const std::string& name, std::string* errorOut)
{
    std::string qemuImg = cutefish::base::paths::findExecutable("qemu-img");
    if (qemuImg.empty()) {
        if (errorOut)
            *errorOut = "qemu-img not found";
        return false;
    }
    auto res = runSyncProcess(qemuImg, {"snapshot", "-c", name, qcow2Path}, std::chrono::seconds(30));
    if (!res.finished || !res.stderrText.empty()) {
        if (errorOut)
            *errorOut = res.stderrText;
        return false;
    }
    return true;
}

bool QemuImg::applyOfflineSnapshot(const std::string& qcow2Path, const std::string& name, std::string* errorOut)
{
    std::string qemuImg = cutefish::base::paths::findExecutable("qemu-img");
    if (qemuImg.empty()) {
        if (errorOut)
            *errorOut = "qemu-img not found";
        return false;
    }
    auto res = runSyncProcess(qemuImg, {"snapshot", "-a", name, qcow2Path}, std::chrono::seconds(30));
    if (!res.finished || !res.stderrText.empty()) {
        if (errorOut)
            *errorOut = res.stderrText;
        return false;
    }
    return true;
}

bool QemuImg::deleteOfflineSnapshot(const std::string& qcow2Path, const std::string& name, std::string* errorOut)
{
    std::string qemuImg = cutefish::base::paths::findExecutable("qemu-img");
    if (qemuImg.empty()) {
        if (errorOut)
            *errorOut = "qemu-img not found";
        return false;
    }
    auto res = runSyncProcess(qemuImg, {"snapshot", "-d", name, qcow2Path}, std::chrono::seconds(30));
    if (!res.finished || !res.stderrText.empty()) {
        if (errorOut)
            *errorOut = res.stderrText;
        return false;
    }
    return true;
}

} // namespace utm
