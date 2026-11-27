// SPDX-License-Identifier: Apache-2.0
// Native Cutefish OS port of UTM - Configuration & .utm Bundle Model

#pragma once

#include <cstdint>
#include <optional>
#include <string>
#include <string_view>
#include <utility>
#include <vector>

namespace utm {

struct ArchSpec
{
    std::string id;
    std::string displayName;
    std::vector<std::string> targets;
    std::string defaultTarget;
    std::vector<std::string> cpus;
    std::string defaultCpu;
    std::vector<std::string> displayDevices;
    std::string defaultDisplay;
    std::vector<std::string> networkDevices;
    std::string defaultNetwork;
    std::vector<std::string> soundDevices;
    std::string defaultSound;
    bool supportsUefi = false;
    bool supportsKvmOnX86_64 = false;
    bool supportsKvmOnAarch64 = false;
};

struct OsPreset
{
    std::string id;
    std::string name;
    std::string icon;
    std::string defaultArch;
    int recommendedRamMib = 4096;
    int recommendedDiskGib = 32;
    bool uefi = true;
    bool virtio = true;
};

const std::vector<ArchSpec>& architectures();
const ArchSpec* findArchitecture(std::string_view id);
const std::vector<OsPreset>& osPresets();

struct UTMInfo
{
    std::string name = "Virtual Machine";
    std::string icon = "linux";
    bool iconCustom = false;
    std::string notes;
    std::string uuid;
};

struct UTMSystem
{
    std::string architecture = "x86_64";
    std::string target = "q35";
    std::string cpu = "default";
    std::vector<std::string> cpuFlagsAdd;
    std::vector<std::string> cpuFlagsRemove;
    int cpuCount = 0; // 0 = auto host cores
    bool forceMulticore = false;
    int memorySizeMib = 4096;
    int jitCacheSizeMib = 0;
};

struct UTMQemuTweaks
{
    bool debugLog = false;
    bool uefiBoot = true;
    bool rngDevice = true;
    bool balloonDevice = true;
    bool tpmDevice = false;
    bool hypervisor = true; // KVM on Linux
    bool tso = false;
    bool rtcLocalTime = false;
    bool ps2Controller = false;
    bool interruptRemapping = true;
    bool memoryLock = false;
    bool disposable = false; // runtime / optional
    std::string machinePropertyOverride;
    std::vector<std::string> additionalArguments;
};

struct UTMInput
{
    std::string usbBusSupport = "3.0"; // "disabled", "2.0", "3.0"
    bool usbSharing = false;
    int maximumUsbShare = 3;
};

struct UTMSharing
{
    std::string directoryShareMode = "None"; // "None", "VirtFS", "WebDAV"
    bool directoryShareReadOnly = false;
    std::string directorySharePath;
    bool clipboardSharing = true;
};

struct UTMDisplay
{
    std::string hardware = "virtio-vga";
    int vgaRamMib = 64;
    bool dynamicResolution = true;
    std::string upscalingFilter = "Linear";   // "Linear", "Nearest"
    std::string downscalingFilter = "Linear"; // "Linear", "Nearest"
    bool nativeResolution = true;
};

struct UTMDrive
{
    std::string identifier;
    std::string imageName;         // Inside <bundle>/Data/
    std::string externalImagePath; // External ISO or disk path on Linux
    std::string imageType = "Disk"; // "Disk", "CD", "BIOS", "LinuxKernel", "LinuxInitrd", "LinuxDTB", "None"
    std::string interface = "VirtIO"; // "VirtIO", "IDE", "SCSI", "NVMe", "USB", "Floppy", "SD", "MTD", "PFlash", "None"
    int interfaceVersion = 1;
    bool readOnly = false;
    int sizeMib = 32768; // Used when creating new drives

    bool isExternal() const { return imageName.empty(); }
    std::string resolvedPath(const std::string& bundlePath) const;
};

struct UTMPortForward
{
    std::string protocol = "TCP"; // "TCP", "UDP"
    std::string hostAddress;
    int hostPort = 0;
    std::string guestAddress;
    int guestPort = 0;
};

struct UTMNetwork
{
    std::string mode = "Emulated"; // "Emulated", "Shared", "Bridged", "Host"
    std::string hardware = "virtio-net-pci";
    std::string macAddress;
    bool isolateFromHost = false;
    std::vector<UTMPortForward> portForwards;
    std::string bridgeInterface;
    std::string vlanGuestAddress;
    std::string vlanHostAddress;
    std::string vlanDhcpStartAddress;
    std::string vlanDnsServerAddress;

    static std::string generateMacAddress();
};

struct UTMSerial
{
    std::string mode = "Builtin"; // "Builtin", "TcpClient", "TcpServer", "Ptty"
    std::string target = "Auto";  // "Auto", "Manual"
    std::string hardware;
    int tcpPort = 0;
};

struct UTMSound
{
    std::string hardware = "intel-hda";
};

struct UTMConfig
{
    int configurationVersion = 4;
    std::string backend = "QEMU";
    UTMInfo information;
    UTMSystem system;
    UTMQemuTweaks qemu;
    UTMInput input;
    UTMSharing sharing;
    std::vector<UTMDisplay> displays;
    std::vector<UTMDrive> drives;
    std::vector<UTMNetwork> networks;
    std::vector<UTMSerial> serials;
    std::vector<UTMSound> sounds;

    static UTMConfig makeDefault(std::string_view name = "Virtual Machine",
                                 std::string_view archId = "x86_64",
                                 std::string_view iconName = "linux");

    void applyArchitectureDefaults(std::string_view archId);

    std::string toXmlPlist() const;
    static std::optional<UTMConfig> fromPlistBytes(std::string_view bytes, std::string* errorOut = nullptr);

    static std::optional<UTMConfig> loadFromBundle(const std::string& bundlePath, std::string* errorOut = nullptr);
    bool saveToBundle(const std::string& bundlePath, std::string* errorOut = nullptr) const;
};

// XML Property List DOM for lossless Apple PLIST reading/writing
struct XmlPlistValue
{
    enum class Type {
        Nil,
        String,
        Integer,
        Real,
        Bool,
        Data,
        Array,
        Dict,
    };

    Type type = Type::Nil;
    std::string stringVal;
    int64_t intVal = 0;
    double realVal = 0.0;
    bool boolVal = false;
    std::vector<XmlPlistValue> arrayVal;
    std::vector<std::pair<std::string, XmlPlistValue>> dictVal;

    static XmlPlistValue makeString(std::string s);
    static XmlPlistValue makeInt(int64_t v);
    static XmlPlistValue makeReal(double v);
    static XmlPlistValue makeBool(bool v);
    static XmlPlistValue makeArray(std::vector<XmlPlistValue> arr = {});
    static XmlPlistValue makeDict(std::vector<std::pair<std::string, XmlPlistValue>> entries = {});

    const XmlPlistValue* find(std::string_view key) const;
    std::string stringOr(std::string_view key, std::string fallback = {}) const;
    int64_t intOr(std::string_view key, int64_t fallback = 0) const;
    bool boolOr(std::string_view key, bool fallback = false) const;
    void set(std::string key, XmlPlistValue val);

    static std::optional<XmlPlistValue> parseXml(std::string_view xml, std::string* errorOut = nullptr);
    std::string serializeXml() const;
};

} // namespace utm
