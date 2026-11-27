// SPDX-License-Identifier: Apache-2.0
// Native Cutefish OS port of UTM - Host Capabilities, QEMU Argument Builder & qemu-img

#pragma once

#include "utm_config.h"

#include <cstdint>
#include <optional>
#include <string>
#include <string_view>
#include <utility>
#include <vector>

namespace utm {

struct UefiFirmware
{
    std::string codePath;
    std::string varsTemplatePath;
};

struct HostInfo
{
    std::string hostArchitecture = "x86_64";
    int logicalCpus = 4;
    uint64_t totalMemoryMib = 8192;
    bool kvmDevicePresent = false;
    bool kvmAccessible = false;
    std::string qemuImgPath;
    std::string swtpmPath;
    std::string audioBackend = "none"; // "pipewire", "pa", "alsa", "none"

    static HostInfo detect();

    std::string findQemuSystem(std::string_view arch) const;
    std::optional<UefiFirmware> findUefiFirmware(std::string_view arch) const;
    bool canUseKvmFor(std::string_view guestArch) const;
};

struct RuntimePaths
{
    std::string bundlePath;
    std::string qmpSocketPath;
    std::string vncSocketPath;
    std::string serialSocketPath;
    std::string swtpmSocketPath;
    std::string efiVarsPath;
    std::string debugLogPath;
};

struct QemuLaunchPlan
{
    std::string executable;
    std::vector<std::string> arguments;
    std::vector<std::string> warnings;
    bool usingKvm = false;

    std::string fullCommandLine() const;
};

class QemuCommandBuilder
{
public:
    static QemuLaunchPlan build(const UTMConfig& config,
                                const RuntimePaths& paths,
                                const HostInfo& host);
};

struct DiskImageInfo
{
    std::string format;
    uint64_t virtualSizeBytes = 0;
    uint64_t actualSizeBytes = 0;
};

struct SnapshotEntry
{
    std::string id;
    std::string tag;
    std::string vmSize;
    std::string date;
};

class QemuImg
{
public:
    // Creates a QCOW2 or raw image. Uses qemu-img when installed, or writes a
    // valid minimal QCOW2 v3 / sparse raw image directly so VM creation works
    // even before qemu-utils is installed.
    static bool createDiskImage(const std::string& path,
                                uint64_t sizeMib,
                                bool rawFormat = false,
                                std::string* errorOut = nullptr);

    static bool resizeDiskImage(const std::string& path,
                                uint64_t newSizeMib,
                                std::string* errorOut = nullptr);

    static std::optional<DiskImageInfo> inspectDiskImage(const std::string& path);

    static std::vector<SnapshotEntry> listOfflineSnapshots(const std::string& qcow2Path);
    static bool createOfflineSnapshot(const std::string& qcow2Path, const std::string& name, std::string* errorOut = nullptr);
    static bool applyOfflineSnapshot(const std::string& qcow2Path, const std::string& name, std::string* errorOut = nullptr);
    static bool deleteOfflineSnapshot(const std::string& qcow2Path, const std::string& name, std::string* errorOut = nullptr);
};

} // namespace utm
