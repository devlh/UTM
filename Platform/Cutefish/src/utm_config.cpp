// SPDX-License-Identifier: Apache-2.0
// Native Cutefish OS port of UTM - Configuration & .utm Bundle Model

#include "utm_config.h"

#include "base/property_list.h"
#include "base/uuid.h"

#include <algorithm>
#include <cctype>
#include <charconv>
#include <cstdio>
#include <cstdlib>
#include <filesystem>
#include <fstream>
#include <random>
#include <sstream>

namespace fs = std::filesystem;

namespace utm {

const std::vector<ArchSpec>& architectures()
{
    static const std::vector<ArchSpec> kSpecs = {
        {
            .id = "x86_64",
            .displayName = "x86_64 (64-bit Intel/AMD)",
            .targets = {"q35", "pc", "microvm"},
            .defaultTarget = "q35",
            .cpus = {"default", "host", "max", "qemu64", "Skylake-Client", "Haswell", "EPYC"},
            .defaultCpu = "default",
            .displayDevices = {"virtio-vga", "virtio-vga-gl", "VGA", "qxl-vga", "vmware-svga", "cirrus-vga", "virtio-gpu-pci"},
            .defaultDisplay = "virtio-vga",
            .networkDevices = {"virtio-net-pci", "e1000", "e1000e", "rtl8139", "vmxnet3"},
            .defaultNetwork = "virtio-net-pci",
            .soundDevices = {"intel-hda", "AC97", "virtio-sound-pci", "ES1370", "sb16"},
            .defaultSound = "intel-hda",
            .supportsUefi = true,
            .supportsKvmOnX86_64 = true,
            .supportsKvmOnAarch64 = false,
        },
        {
            .id = "aarch64",
            .displayName = "ARM64 (aarch64)",
            .targets = {"virt", "sbsa-ref", "raspi3b", "raspi4b"},
            .defaultTarget = "virt",
            .cpus = {"default", "host", "max", "cortex-a72", "cortex-a76", "neoverse-n1"},
            .defaultCpu = "default",
            .displayDevices = {"virtio-ramfb", "virtio-gpu-pci", "virtio-gpu-gl-pci", "ramfb"},
            .defaultDisplay = "virtio-gpu-pci",
            .networkDevices = {"virtio-net-pci", "e1000", "usb-net"},
            .defaultNetwork = "virtio-net-pci",
            .soundDevices = {"intel-hda", "virtio-sound-pci", "usb-audio"},
            .defaultSound = "intel-hda",
            .supportsUefi = true,
            .supportsKvmOnX86_64 = false,
            .supportsKvmOnAarch64 = true,
        },
        {
            .id = "riscv64",
            .displayName = "RISC-V 64 (riscv64)",
            .targets = {"virt", "sifive_u"},
            .defaultTarget = "virt",
            .cpus = {"default", "rv64", "max"},
            .defaultCpu = "default",
            .displayDevices = {"virtio-gpu-pci", "ramfb"},
            .defaultDisplay = "virtio-gpu-pci",
            .networkDevices = {"virtio-net-pci", "e1000"},
            .defaultNetwork = "virtio-net-pci",
            .soundDevices = {"intel-hda", "virtio-sound-pci"},
            .defaultSound = "intel-hda",
            .supportsUefi = true,
            .supportsKvmOnX86_64 = false,
            .supportsKvmOnAarch64 = false,
        },
        {
            .id = "i386",
            .displayName = "i386 (32-bit x86 PC)",
            .targets = {"pc", "q35", "isapc"},
            .defaultTarget = "pc",
            .cpus = {"default", "qemu32", "pentium3", "pentium2", "486"},
            .defaultCpu = "default",
            .displayDevices = {"VGA", "cirrus-vga", "vmware-svga", "virtio-vga"},
            .defaultDisplay = "VGA",
            .networkDevices = {"e1000", "rtl8139", "pcnet", "ne2k_isa"},
            .defaultNetwork = "rtl8139",
            .soundDevices = {"sb16", "AC97", "ES1370", "intel-hda"},
            .defaultSound = "AC97",
            .supportsUefi = true,
            .supportsKvmOnX86_64 = true,
            .supportsKvmOnAarch64 = false,
        },
        {
            .id = "arm",
            .displayName = "ARM (32-bit armhf)",
            .targets = {"virt", "versatilepb", "raspi2b"},
            .defaultTarget = "virt",
            .cpus = {"default", "cortex-a15", "max"},
            .defaultCpu = "default",
            .displayDevices = {"virtio-gpu-pci", "ramfb"},
            .defaultDisplay = "virtio-gpu-pci",
            .networkDevices = {"virtio-net-pci", "usb-net"},
            .defaultNetwork = "virtio-net-pci",
            .soundDevices = {"intel-hda", "AC97"},
            .defaultSound = "intel-hda",
            .supportsUefi = true,
            .supportsKvmOnX86_64 = false,
            .supportsKvmOnAarch64 = false,
        },
        {
            .id = "ppc64",
            .displayName = "PowerPC 64 (ppc64)",
            .targets = {"pseries", "mac99"},
            .defaultTarget = "pseries",
            .cpus = {"default", "POWER9", "POWER8"},
            .defaultCpu = "default",
            .displayDevices = {"VGA", "virtio-vga"},
            .defaultDisplay = "VGA",
            .networkDevices = {"virtio-net-pci", "e1000", "sungem"},
            .defaultNetwork = "virtio-net-pci",
            .soundDevices = {"AC97", "ES1370"},
            .defaultSound = "AC97",
            .supportsUefi = false,
            .supportsKvmOnX86_64 = false,
            .supportsKvmOnAarch64 = false,
        },
        {
            .id = "ppc",
            .displayName = "PowerPC 32 (Mac G3/G4)",
            .targets = {"mac99", "g3beige"},
            .defaultTarget = "mac99",
            .cpus = {"default", "G4", "G3"},
            .defaultCpu = "default",
            .displayDevices = {"VGA"},
            .defaultDisplay = "VGA",
            .networkDevices = {"sungem", "rtl8139"},
            .defaultNetwork = "sungem",
            .soundDevices = {"screamer", "ES1370"},
            .defaultSound = "screamer",
            .supportsUefi = false,
            .supportsKvmOnX86_64 = false,
            .supportsKvmOnAarch64 = false,
        },
        {
            .id = "m68k",
            .displayName = "Motorola 68k (Quadra 800)",
            .targets = {"q800"},
            .defaultTarget = "q800",
            .cpus = {"default", "m68040"},
            .defaultCpu = "default",
            .displayDevices = {"nubus-macfb"},
            .defaultDisplay = "nubus-macfb",
            .networkDevices = {"dp8393x"},
            .defaultNetwork = "dp8393x",
            .soundDevices = {"asc"},
            .defaultSound = "asc",
            .supportsUefi = false,
            .supportsKvmOnX86_64 = false,
            .supportsKvmOnAarch64 = false,
        },
    };
    return kSpecs;
}

const ArchSpec* findArchitecture(std::string_view id)
{
    for (const auto& spec : architectures()) {
        if (spec.id == id)
            return &spec;
    }
    return nullptr;
}

const std::vector<OsPreset>& osPresets()
{
    static const std::vector<OsPreset> kPresets = {
        {"cutefish", "Cutefish OS", "debian", "x86_64", 4096, 32, true, true},
        {"debian", "Debian GNU/Linux", "debian", "x86_64", 4096, 32, true, true},
        {"ubuntu", "Ubuntu Linux", "ubuntu", "x86_64", 4096, 40, true, true},
        {"fedora", "Fedora Workstation", "fedora", "x86_64", 4096, 40, true, true},
        {"arch", "Arch Linux", "arch-linux", "x86_64", 4096, 32, true, true},
        {"alpine", "Alpine Linux", "alpine", "x86_64", 1024, 16, true, true},
        {"linux", "Generic Linux", "linux", "x86_64", 4096, 32, true, true},
        {"windows11", "Windows 11", "windows-11", "x86_64", 8192, 64, true, false},
        {"windows10", "Windows 10", "windows", "x86_64", 4096, 64, true, false},
        {"freebsd", "FreeBSD", "freebsd", "x86_64", 4096, 32, true, true},
        {"macos", "macOS / Classic Mac", "macos", "ppc", 1024, 16, false, false},
        {"dos", "Retro PC / MS-DOS", "msdos", "i386", 256, 2, false, false},
    };
    return kPresets;
}

std::string UTMDrive::resolvedPath(const std::string& bundlePath) const
{
    if (!imageName.empty()) {
        if (bundlePath.empty())
            return imageName;
        return (fs::path(bundlePath) / "Data" / imageName).string();
    }
    return externalImagePath;
}

std::string UTMNetwork::generateMacAddress()
{
    std::random_device rd;
    std::mt19937 gen(rd());
    std::uniform_int_distribution<int> dist(0, 255);
    int b0 = (dist(gen) & 0xFC) | 0x02; // Locally administered unicast MAC (52:54:00 style or local)
    char buf[24];
    std::snprintf(buf, sizeof(buf), "52:54:00:%02X:%02X:%02X",
                  b0, dist(gen), dist(gen));
    return buf;
}

XmlPlistValue XmlPlistValue::makeString(std::string s)
{
    XmlPlistValue v;
    v.type = Type::String;
    v.stringVal = std::move(s);
    return v;
}

XmlPlistValue XmlPlistValue::makeInt(int64_t val)
{
    XmlPlistValue v;
    v.type = Type::Integer;
    v.intVal = val;
    return v;
}

XmlPlistValue XmlPlistValue::makeReal(double val)
{
    XmlPlistValue v;
    v.type = Type::Real;
    v.realVal = val;
    return v;
}

XmlPlistValue XmlPlistValue::makeBool(bool val)
{
    XmlPlistValue v;
    v.type = Type::Bool;
    v.boolVal = val;
    return v;
}

XmlPlistValue XmlPlistValue::makeArray(std::vector<XmlPlistValue> arr)
{
    XmlPlistValue v;
    v.type = Type::Array;
    v.arrayVal = std::move(arr);
    return v;
}

XmlPlistValue XmlPlistValue::makeDict(std::vector<std::pair<std::string, XmlPlistValue>> entries)
{
    XmlPlistValue v;
    v.type = Type::Dict;
    v.dictVal = std::move(entries);
    return v;
}

const XmlPlistValue* XmlPlistValue::find(std::string_view key) const
{
    if (type != Type::Dict)
        return nullptr;
    for (const auto& [k, val] : dictVal) {
        if (k == key)
            return &val;
    }
    return nullptr;
}

std::string XmlPlistValue::stringOr(std::string_view key, std::string fallback) const
{
    const auto* v = find(key);
    if (!v || v->type != Type::String)
        return fallback;
    return v->stringVal;
}

int64_t XmlPlistValue::intOr(std::string_view key, int64_t fallback) const
{
    const auto* v = find(key);
    if (!v)
        return fallback;
    if (v->type == Type::Integer)
        return v->intVal;
    if (v->type == Type::Real)
        return static_cast<int64_t>(v->realVal);
    if (v->type == Type::String) {
        int64_t out = fallback;
        std::from_chars(v->stringVal.data(), v->stringVal.data() + v->stringVal.size(), out);
        return out;
    }
    return fallback;
}

bool XmlPlistValue::boolOr(std::string_view key, bool fallback) const
{
    const auto* v = find(key);
    if (!v)
        return fallback;
    if (v->type == Type::Bool)
        return v->boolVal;
    if (v->type == Type::Integer)
        return v->intVal != 0;
    if (v->type == Type::String)
        return v->stringVal == "true" || v->stringVal == "YES" || v->stringVal == "1";
    return fallback;
}

void XmlPlistValue::set(std::string key, XmlPlistValue val)
{
    type = Type::Dict;
    for (auto& [k, existing] : dictVal) {
        if (k == key) {
            existing = std::move(val);
            return;
        }
    }
    dictVal.emplace_back(std::move(key), std::move(val));
}

namespace {

std::string xmlEscape(std::string_view s)
{
    std::string out;
    out.reserve(s.size() + 8);
    for (char c : s) {
        switch (c) {
        case '&': out += "&amp;"; break;
        case '<': out += "&lt;"; break;
        case '>': out += "&gt;"; break;
        case '"': out += "&quot;"; break;
        case '\'': out += "&apos;"; break;
        default: out.push_back(c); break;
        }
    }
    return out;
}

std::string xmlUnescape(std::string_view s)
{
    std::string out;
    out.reserve(s.size());
    for (size_t i = 0; i < s.size(); ++i) {
        if (s[i] == '&') {
            size_t semi = s.find(';', i + 1);
            if (semi != std::string_view::npos) {
                std::string_view ent = s.substr(i + 1, semi - i - 1);
                if (ent == "amp") { out.push_back('&'); i = semi; continue; }
                if (ent == "lt") { out.push_back('<'); i = semi; continue; }
                if (ent == "gt") { out.push_back('>'); i = semi; continue; }
                if (ent == "quot") { out.push_back('"'); i = semi; continue; }
                if (ent == "apos") { out.push_back('\''); i = semi; continue; }
                if (!ent.empty() && ent[0] == '#') {
                    uint32_t cp = 0;
                    bool ok = false;
                    if (ent.size() > 2 && (ent[1] == 'x' || ent[1] == 'X')) {
                        auto res = std::from_chars(ent.data() + 2, ent.data() + ent.size(), cp, 16);
                        ok = (res.ec == std::errc{});
                    } else {
                        auto res = std::from_chars(ent.data() + 1, ent.data() + ent.size(), cp, 10);
                        ok = (res.ec == std::errc{});
                    }
                    if (ok && cp < 0x80) {
                        out.push_back(static_cast<char>(cp));
                        i = semi;
                        continue;
                    }
                }
            }
        }
        out.push_back(s[i]);
    }
    return out;
}

struct XmlCursor
{
    std::string_view src;
    size_t pos = 0;
    std::string error;

    void skipWsAndComments()
    {
        while (pos < src.size()) {
            if (std::isspace(static_cast<unsigned char>(src[pos]))) {
                ++pos;
                continue;
            }
            if (src.substr(pos, 4) == "<!--") {
                size_t end = src.find("-->", pos + 4);
                pos = (end == std::string_view::npos) ? src.size() : end + 3;
                continue;
            }
            if (src.substr(pos, 2) == "<?") {
                size_t end = src.find("?>", pos + 2);
                pos = (end == std::string_view::npos) ? src.size() : end + 2;
                continue;
            }
            if (src.substr(pos, 9) == "<!DOCTYPE") {
                size_t end = src.find('>', pos + 9);
                pos = (end == std::string_view::npos) ? src.size() : end + 1;
                continue;
            }
            break;
        }
    }

    bool parseTag(std::string& tagName, bool& isClosing, bool& selfClosing)
    {
        skipWsAndComments();
        if (pos >= src.size() || src[pos] != '<') {
            error = "Expected '<'";
            return false;
        }
        ++pos;
        isClosing = false;
        selfClosing = false;
        if (pos < src.size() && src[pos] == '/') {
            isClosing = true;
            ++pos;
        }
        size_t start = pos;
        while (pos < src.size() && !std::isspace(static_cast<unsigned char>(src[pos])) && src[pos] != '>' && src[pos] != '/') {
            ++pos;
        }
        tagName = std::string(src.substr(start, pos - start));
        while (pos < src.size() && src[pos] != '>') {
            if (src[pos] == '/')
                selfClosing = true;
            ++pos;
        }
        if (pos >= src.size()) {
            error = "Unterminated tag <" + tagName + ">";
            return false;
        }
        ++pos; // consume '>'
        return true;
    }

    std::optional<std::string> readTextUntilCloseTag(std::string_view expectedTag)
    {
        size_t start = pos;
        std::string closeSeq = "</" + std::string(expectedTag) + ">";
        size_t end = src.find(closeSeq, pos);
        if (end == std::string_view::npos) {
            error = "Missing closing tag " + closeSeq;
            return std::nullopt;
        }
        std::string raw = xmlUnescape(src.substr(start, end - start));
        pos = end + closeSeq.size();
        return raw;
    }

    std::optional<XmlPlistValue> parseValue()
    {
        std::string tag;
        bool closing = false;
        bool selfClosing = false;
        if (!parseTag(tag, closing, selfClosing) || closing) {
            if (error.empty())
                error = "Unexpected closing tag </" + tag + ">";
            return std::nullopt;
        }

        if (tag == "plist") {
            if (selfClosing)
                return XmlPlistValue::makeDict();
            auto inner = parseValue();
            if (!inner)
                return std::nullopt;
            std::string endTag;
            bool endClosing = false;
            bool endSelf = false;
            if (!parseTag(endTag, endClosing, endSelf) || !endClosing || endTag != "plist") {
                error = "Expected </plist>";
                return std::nullopt;
            }
            return inner;
        }

        if (tag == "true")
            return XmlPlistValue::makeBool(true);
        if (tag == "false")
            return XmlPlistValue::makeBool(false);

        if (tag == "string") {
            if (selfClosing)
                return XmlPlistValue::makeString({});
            auto text = readTextUntilCloseTag("string");
            if (!text)
                return std::nullopt;
            return XmlPlistValue::makeString(std::move(*text));
        }

        if (tag == "integer") {
            if (selfClosing)
                return XmlPlistValue::makeInt(0);
            auto text = readTextUntilCloseTag("integer");
            if (!text)
                return std::nullopt;
            std::string_view sv = *text;
            while (!sv.empty() && std::isspace(static_cast<unsigned char>(sv.front())))
                sv.remove_prefix(1);
            while (!sv.empty() && std::isspace(static_cast<unsigned char>(sv.back())))
                sv.remove_suffix(1);
            int64_t val = 0;
            std::from_chars(sv.data(), sv.data() + sv.size(), val);
            return XmlPlistValue::makeInt(val);
        }

        if (tag == "real") {
            if (selfClosing)
                return XmlPlistValue::makeReal(0.0);
            auto text = readTextUntilCloseTag("real");
            if (!text)
                return std::nullopt;
            char* endp = nullptr;
            double val = std::strtod(text->c_str(), &endp);
            return XmlPlistValue::makeReal(val);
        }

        if (tag == "data" || tag == "date") {
            if (selfClosing)
                return XmlPlistValue::makeString({});
            auto text = readTextUntilCloseTag(tag);
            if (!text)
                return std::nullopt;
            XmlPlistValue v;
            v.type = (tag == "data") ? XmlPlistValue::Type::Data : XmlPlistValue::Type::String;
            v.stringVal = std::move(*text);
            return v;
        }

        if (tag == "array") {
            XmlPlistValue arr = XmlPlistValue::makeArray();
            if (selfClosing)
                return arr;
            while (true) {
                skipWsAndComments();
                if (src.substr(pos, 8) == "</array>") {
                    pos += 8;
                    break;
                }
                auto elem = parseValue();
                if (!elem)
                    return std::nullopt;
                arr.arrayVal.push_back(std::move(*elem));
            }
            return arr;
        }

        if (tag == "dict") {
            XmlPlistValue dict = XmlPlistValue::makeDict();
            if (selfClosing)
                return dict;
            while (true) {
                skipWsAndComments();
                if (src.substr(pos, 7) == "</dict>") {
                    pos += 7;
                    break;
                }
                std::string kTag;
                bool kClose = false;
                bool kSelf = false;
                if (!parseTag(kTag, kClose, kSelf) || kClose || kTag != "key") {
                    error = "Expected <key> inside <dict>";
                    return std::nullopt;
                }
                std::string key;
                if (!kSelf) {
                    auto kText = readTextUntilCloseTag("key");
                    if (!kText)
                        return std::nullopt;
                    key = std::move(*kText);
                }
                auto val = parseValue();
                if (!val)
                    return std::nullopt;
                dict.dictVal.emplace_back(std::move(key), std::move(*val));
            }
            return dict;
        }

        error = "Unsupported plist tag <" + tag + ">";
        return std::nullopt;
    }
};

void writeIndent(std::ostringstream& ss, int depth)
{
    for (int i = 0; i < depth; ++i)
        ss << '\t';
}

void serializeNode(std::ostringstream& ss, const XmlPlistValue& node, int depth)
{
    switch (node.type) {
    case XmlPlistValue::Type::Nil:
    case XmlPlistValue::Type::String:
        writeIndent(ss, depth);
        ss << "<string>" << xmlEscape(node.stringVal) << "</string>\n";
        break;
    case XmlPlistValue::Type::Data:
        writeIndent(ss, depth);
        ss << "<data>" << xmlEscape(node.stringVal) << "</data>\n";
        break;
    case XmlPlistValue::Type::Integer:
        writeIndent(ss, depth);
        ss << "<integer>" << node.intVal << "</integer>\n";
        break;
    case XmlPlistValue::Type::Real:
        writeIndent(ss, depth);
        ss << "<real>" << node.realVal << "</real>\n";
        break;
    case XmlPlistValue::Type::Bool:
        writeIndent(ss, depth);
        ss << (node.boolVal ? "<true/>\n" : "<false/>\n");
        break;
    case XmlPlistValue::Type::Array:
        if (node.arrayVal.empty()) {
            writeIndent(ss, depth);
            ss << "<array/>\n";
        } else {
            writeIndent(ss, depth);
            ss << "<array>\n";
            for (const auto& elem : node.arrayVal)
                serializeNode(ss, elem, depth + 1);
            writeIndent(ss, depth);
            ss << "</array>\n";
        }
        break;
    case XmlPlistValue::Type::Dict:
        if (node.dictVal.empty()) {
            writeIndent(ss, depth);
            ss << "<dict/>\n";
        } else {
            writeIndent(ss, depth);
            ss << "<dict>\n";
            for (const auto& [k, v] : node.dictVal) {
                writeIndent(ss, depth + 1);
                ss << "<key>" << xmlEscape(k) << "</key>\n";
                serializeNode(ss, v, depth + 1);
            }
            writeIndent(ss, depth);
            ss << "</dict>\n";
        }
        break;
    }
}

XmlPlistValue convertBasePlist(const cutefish::base::plist::Value& pv)
{
    using PType = cutefish::base::plist::Value::Type;
    switch (pv.type) {
    case PType::String:
        return XmlPlistValue::makeString(pv.text);
    case PType::Boolean:
        return XmlPlistValue::makeBool(pv.boolean);
    case PType::Array: {
        std::vector<XmlPlistValue> items;
        items.reserve(pv.array.size());
        for (const auto& child : pv.array)
            items.push_back(convertBasePlist(child));
        return XmlPlistValue::makeArray(std::move(items));
    }
    case PType::Dictionary: {
        std::vector<std::pair<std::string, XmlPlistValue>> entries;
        entries.reserve(pv.members.size());
        for (const auto& [k, child] : pv.members)
            entries.emplace_back(k, convertBasePlist(child));
        return XmlPlistValue::makeDict(std::move(entries));
    }
    case PType::Other:
    default:
        return XmlPlistValue::makeString(pv.text);
    }
}

std::string upperUuid(std::string s)
{
    for (char& c : s)
        c = static_cast<char>(std::toupper(static_cast<unsigned char>(c)));
    return s;
}

} // namespace

std::optional<XmlPlistValue> XmlPlistValue::parseXml(std::string_view xml, std::string* errorOut)
{
    XmlCursor cursor{xml};
    auto res = cursor.parseValue();
    if (!res && errorOut)
        *errorOut = cursor.error;
    return res;
}

std::string XmlPlistValue::serializeXml() const
{
    std::ostringstream ss;
    ss << "<?xml version=\"1.0\" encoding=\"UTF-8\"?>\n";
    ss << "<!DOCTYPE plist PUBLIC \"-//Apple//DTD PLIST 1.0//EN\" \"http://www.apple.com/DTDs/PropertyList-1.0.dtd\">\n";
    ss << "<plist version=\"1.0\">\n";
    serializeNode(ss, *this, 0);
    ss << "</plist>\n";
    return ss.str();
}

UTMConfig UTMConfig::makeDefault(std::string_view name, std::string_view archId, std::string_view iconName)
{
    UTMConfig cfg;
    cfg.information.name = std::string(name);
    cfg.information.icon = std::string(iconName);
    cfg.information.uuid = upperUuid(cutefish::base::Uuid::generate().toString());
    cfg.applyArchitectureDefaults(archId);
    return cfg;
}

void UTMConfig::applyArchitectureDefaults(std::string_view archId)
{
    const ArchSpec* spec = findArchitecture(archId);
    if (!spec)
        spec = &architectures().front();

    system.architecture = spec->id;
    system.target = spec->defaultTarget;
    system.cpu = spec->defaultCpu;

    qemu.uefiBoot = spec->supportsUefi;
    qemu.rngDevice = (spec->defaultTarget == "q35" || spec->defaultTarget == "virt");
    qemu.balloonDevice = (spec->defaultTarget == "q35" || spec->defaultTarget == "virt");
    qemu.hypervisor = (spec->supportsKvmOnX86_64 || spec->supportsKvmOnAarch64);

    if (spec->defaultTarget == "q35" || spec->defaultTarget == "virt") {
        input.usbBusSupport = "3.0";
    } else if (spec->id == "m68k") {
        input.usbBusSupport = "disabled";
    } else {
        input.usbBusSupport = "2.0";
    }

    displays.clear();
    if (!spec->defaultDisplay.empty()) {
        UTMDisplay disp;
        disp.hardware = spec->defaultDisplay;
        disp.dynamicResolution = (spec->id == "x86_64" || spec->id == "aarch64" || spec->id == "riscv64");
        displays.push_back(std::move(disp));
    }

    networks.clear();
    if (!spec->defaultNetwork.empty()) {
        UTMNetwork net;
        net.mode = "Emulated";
        net.hardware = spec->defaultNetwork;
        net.macAddress = UTMNetwork::generateMacAddress();
        networks.push_back(std::move(net));
    }

    sounds.clear();
    if (!spec->defaultSound.empty()) {
        UTMSound snd;
        snd.hardware = spec->defaultSound;
        sounds.push_back(std::move(snd));
    }

    if (serials.empty()) {
        UTMSerial ser;
        ser.mode = "Builtin";
        ser.target = "Auto";
        serials.push_back(std::move(ser));
    }
}

std::string UTMConfig::toXmlPlist() const
{
    XmlPlistValue root = XmlPlistValue::makeDict();
    root.set("Backend", XmlPlistValue::makeString(backend));
    root.set("ConfigurationVersion", XmlPlistValue::makeInt(configurationVersion));

    // Information
    XmlPlistValue info = XmlPlistValue::makeDict();
    info.set("Name", XmlPlistValue::makeString(information.name));
    if (!information.icon.empty())
        info.set("Icon", XmlPlistValue::makeString(information.icon));
    info.set("IconCustom", XmlPlistValue::makeBool(information.iconCustom));
    if (!information.notes.empty())
        info.set("Notes", XmlPlistValue::makeString(information.notes));
    info.set("UUID", XmlPlistValue::makeString(
        information.uuid.empty() ? upperUuid(cutefish::base::Uuid::generate().toString()) : information.uuid));
    root.set("Information", std::move(info));

    // System
    XmlPlistValue sys = XmlPlistValue::makeDict();
    sys.set("Architecture", XmlPlistValue::makeString(system.architecture));
    sys.set("Target", XmlPlistValue::makeString(system.target));
    sys.set("CPU", XmlPlistValue::makeString(system.cpu));
    {
        std::vector<XmlPlistValue> addFlags, remFlags;
        for (const auto& f : system.cpuFlagsAdd)
            addFlags.push_back(XmlPlistValue::makeString(f));
        for (const auto& f : system.cpuFlagsRemove)
            remFlags.push_back(XmlPlistValue::makeString(f));
        sys.set("CPUFlagsAdd", XmlPlistValue::makeArray(std::move(addFlags)));
        sys.set("CPUFlagsRemove", XmlPlistValue::makeArray(std::move(remFlags)));
    }
    sys.set("CPUCount", XmlPlistValue::makeInt(system.cpuCount));
    sys.set("ForceMulticore", XmlPlistValue::makeBool(system.forceMulticore));
    sys.set("MemorySize", XmlPlistValue::makeInt(system.memorySizeMib));
    sys.set("JITCacheSize", XmlPlistValue::makeInt(system.jitCacheSizeMib));
    root.set("System", std::move(sys));

    // QEMU
    XmlPlistValue q = XmlPlistValue::makeDict();
    q.set("DebugLog", XmlPlistValue::makeBool(qemu.debugLog));
    q.set("UEFIBoot", XmlPlistValue::makeBool(qemu.uefiBoot));
    q.set("RNGDevice", XmlPlistValue::makeBool(qemu.rngDevice));
    q.set("BalloonDevice", XmlPlistValue::makeBool(qemu.balloonDevice));
    q.set("TPMDevice", XmlPlistValue::makeBool(qemu.tpmDevice));
    q.set("Hypervisor", XmlPlistValue::makeBool(qemu.hypervisor));
    q.set("TSO", XmlPlistValue::makeBool(qemu.tso));
    q.set("RTCLocalTime", XmlPlistValue::makeBool(qemu.rtcLocalTime));
    q.set("PS2Controller", XmlPlistValue::makeBool(qemu.ps2Controller));
    q.set("InterruptRemapping", XmlPlistValue::makeBool(qemu.interruptRemapping));
    q.set("MemoryLock", XmlPlistValue::makeBool(qemu.memoryLock));
    if (!qemu.machinePropertyOverride.empty())
        q.set("MachinePropertyOverride", XmlPlistValue::makeString(qemu.machinePropertyOverride));
    {
        std::vector<XmlPlistValue> extraArgs;
        for (const auto& arg : qemu.additionalArguments) {
            XmlPlistValue argDict = XmlPlistValue::makeDict();
            argDict.set("String", XmlPlistValue::makeString(arg));
            extraArgs.push_back(std::move(argDict));
        }
        q.set("AdditionalArguments", XmlPlistValue::makeArray(std::move(extraArgs)));
    }
    root.set("QEMU", std::move(q));

    // Input
    XmlPlistValue inp = XmlPlistValue::makeDict();
    inp.set("UsbBusSupport", XmlPlistValue::makeString(input.usbBusSupport));
    inp.set("UsbSharing", XmlPlistValue::makeBool(input.usbSharing));
    inp.set("MaximumUsbShare", XmlPlistValue::makeInt(input.maximumUsbShare));
    root.set("Input", std::move(inp));

    // Sharing
    XmlPlistValue shr = XmlPlistValue::makeDict();
    shr.set("DirectoryShareMode", XmlPlistValue::makeString(sharing.directoryShareMode));
    shr.set("DirectoryShareReadOnly", XmlPlistValue::makeBool(sharing.directoryShareReadOnly));
    shr.set("ClipboardSharing", XmlPlistValue::makeBool(sharing.clipboardSharing));
    if (!sharing.directorySharePath.empty())
        shr.set("DirectorySharePath", XmlPlistValue::makeString(sharing.directorySharePath));
    root.set("Sharing", std::move(shr));

    // Display
    {
        std::vector<XmlPlistValue> arr;
        for (const auto& d : displays) {
            XmlPlistValue item = XmlPlistValue::makeDict();
            item.set("Hardware", XmlPlistValue::makeString(d.hardware));
            item.set("VgaRamMib", XmlPlistValue::makeInt(d.vgaRamMib));
            item.set("DynamicResolution", XmlPlistValue::makeBool(d.dynamicResolution));
            item.set("UpscalingFilter", XmlPlistValue::makeString(d.upscalingFilter));
            item.set("DownscalingFilter", XmlPlistValue::makeString(d.downscalingFilter));
            item.set("NativeResolution", XmlPlistValue::makeBool(d.nativeResolution));
            arr.push_back(std::move(item));
        }
        root.set("Display", XmlPlistValue::makeArray(std::move(arr)));
    }

    // Drive
    {
        std::vector<XmlPlistValue> arr;
        for (const auto& drv : drives) {
            XmlPlistValue item = XmlPlistValue::makeDict();
            std::string id = drv.identifier.empty()
                ? upperUuid(cutefish::base::Uuid::generate().toString())
                : drv.identifier;
            item.set("Identifier", XmlPlistValue::makeString(id));
            if (!drv.imageName.empty())
                item.set("ImageName", XmlPlistValue::makeString(drv.imageName));
            if (!drv.externalImagePath.empty())
                item.set("ExternalImagePath", XmlPlistValue::makeString(drv.externalImagePath));
            item.set("ImageType", XmlPlistValue::makeString(drv.imageType));
            item.set("Interface", XmlPlistValue::makeString(drv.interface));
            item.set("InterfaceVersion", XmlPlistValue::makeInt(drv.interfaceVersion));
            item.set("ReadOnly", XmlPlistValue::makeBool(drv.readOnly));
            arr.push_back(std::move(item));
        }
        root.set("Drive", XmlPlistValue::makeArray(std::move(arr)));
    }

    // Network
    {
        std::vector<XmlPlistValue> arr;
        for (const auto& net : networks) {
            XmlPlistValue item = XmlPlistValue::makeDict();
            item.set("Mode", XmlPlistValue::makeString(net.mode));
            item.set("Hardware", XmlPlistValue::makeString(net.hardware));
            item.set("MacAddress", XmlPlistValue::makeString(
                net.macAddress.empty() ? UTMNetwork::generateMacAddress() : net.macAddress));
            item.set("IsolateFromHost", XmlPlistValue::makeBool(net.isolateFromHost));
            if (!net.bridgeInterface.empty())
                item.set("BridgeInterface", XmlPlistValue::makeString(net.bridgeInterface));
            if (!net.vlanGuestAddress.empty())
                item.set("VlanGuestAddress", XmlPlistValue::makeString(net.vlanGuestAddress));
            if (!net.vlanHostAddress.empty())
                item.set("VlanHostAddress", XmlPlistValue::makeString(net.vlanHostAddress));
            if (!net.vlanDhcpStartAddress.empty())
                item.set("VlanDhcpStartAddress", XmlPlistValue::makeString(net.vlanDhcpStartAddress));
            if (!net.vlanDnsServerAddress.empty())
                item.set("VlanDnsServerAddress", XmlPlistValue::makeString(net.vlanDnsServerAddress));

            std::vector<XmlPlistValue> pfArr;
            for (const auto& pf : net.portForwards) {
                XmlPlistValue pfv = XmlPlistValue::makeDict();
                pfv.set("Protocol", XmlPlistValue::makeString(pf.protocol));
                if (!pf.hostAddress.empty())
                    pfv.set("HostAddress", XmlPlistValue::makeString(pf.hostAddress));
                pfv.set("HostPort", XmlPlistValue::makeInt(pf.hostPort));
                if (!pf.guestAddress.empty())
                    pfv.set("GuestAddress", XmlPlistValue::makeString(pf.guestAddress));
                pfv.set("GuestPort", XmlPlistValue::makeInt(pf.guestPort));
                pfArr.push_back(std::move(pfv));
            }
            item.set("PortForward", XmlPlistValue::makeArray(std::move(pfArr)));
            arr.push_back(std::move(item));
        }
        root.set("Network", XmlPlistValue::makeArray(std::move(arr)));
    }

    // Serial
    {
        std::vector<XmlPlistValue> arr;
        for (const auto& ser : serials) {
            XmlPlistValue item = XmlPlistValue::makeDict();
            item.set("Mode", XmlPlistValue::makeString(ser.mode));
            item.set("Target", XmlPlistValue::makeString(ser.target));
            if (!ser.hardware.empty())
                item.set("Hardware", XmlPlistValue::makeString(ser.hardware));
            if (ser.tcpPort > 0)
                item.set("TcpPort", XmlPlistValue::makeInt(ser.tcpPort));
            arr.push_back(std::move(item));
        }
        root.set("Serial", XmlPlistValue::makeArray(std::move(arr)));
    }

    // Sound
    {
        std::vector<XmlPlistValue> arr;
        for (const auto& snd : sounds) {
            XmlPlistValue item = XmlPlistValue::makeDict();
            item.set("Hardware", XmlPlistValue::makeString(snd.hardware));
            arr.push_back(std::move(item));
        }
        root.set("Sound", XmlPlistValue::makeArray(std::move(arr)));
    }

    return root.serializeXml();
}

std::optional<UTMConfig> UTMConfig::fromPlistBytes(std::string_view bytes, std::string* errorOut)
{
    std::optional<XmlPlistValue> rootOpt;
    if (bytes.substr(0, 8) == "bplist00") {
        auto bp = cutefish::base::plist::read(bytes);
        if (!bp) {
            if (errorOut)
                *errorOut = "Invalid binary property list";
            return std::nullopt;
        }
        rootOpt = convertBasePlist(*bp);
    } else {
        rootOpt = XmlPlistValue::parseXml(bytes, errorOut);
    }
    if (!rootOpt || rootOpt->type != XmlPlistValue::Type::Dict) {
        if (errorOut && errorOut->empty())
            *errorOut = "Root of config.plist is not a dictionary";
        return std::nullopt;
    }

    const XmlPlistValue& root = *rootOpt;
    UTMConfig cfg;
    cfg.backend = root.stringOr("Backend", "QEMU");
    cfg.configurationVersion = static_cast<int>(root.intOr("ConfigurationVersion", 4));

    if (cfg.backend == "Apple") {
        if (errorOut)
            *errorOut = "Apple Virtualization.framework bundles are macOS-only; convert or use QEMU backend.";
        return std::nullopt;
    }

    if (const auto* info = root.find("Information")) {
        cfg.information.name = info->stringOr("Name", "Virtual Machine");
        cfg.information.icon = info->stringOr("Icon", "linux");
        cfg.information.iconCustom = info->boolOr("IconCustom", false);
        cfg.information.notes = info->stringOr("Notes", {});
        cfg.information.uuid = info->stringOr("UUID", upperUuid(cutefish::base::Uuid::generate().toString()));
    } else {
        cfg.information.uuid = upperUuid(cutefish::base::Uuid::generate().toString());
    }

    if (const auto* sys = root.find("System")) {
        cfg.system.architecture = sys->stringOr("Architecture", "x86_64");
        cfg.system.target = sys->stringOr("Target", "q35");
        cfg.system.cpu = sys->stringOr("CPU", "default");
        if (const auto* addArr = sys->find("CPUFlagsAdd"); addArr && addArr->type == XmlPlistValue::Type::Array) {
            for (const auto& f : addArr->arrayVal) {
                if (f.type == XmlPlistValue::Type::String)
                    cfg.system.cpuFlagsAdd.push_back(f.stringVal);
            }
        }
        if (const auto* remArr = sys->find("CPUFlagsRemove"); remArr && remArr->type == XmlPlistValue::Type::Array) {
            for (const auto& f : remArr->arrayVal) {
                if (f.type == XmlPlistValue::Type::String)
                    cfg.system.cpuFlagsRemove.push_back(f.stringVal);
            }
        }
        cfg.system.cpuCount = static_cast<int>(sys->intOr("CPUCount", 0));
        cfg.system.forceMulticore = sys->boolOr("ForceMulticore", false);
        cfg.system.memorySizeMib = static_cast<int>(sys->intOr("MemorySize", 2048));
        cfg.system.jitCacheSizeMib = static_cast<int>(sys->intOr("JITCacheSize", 0));
    }

    if (const auto* q = root.find("QEMU")) {
        cfg.qemu.debugLog = q->boolOr("DebugLog", false);
        cfg.qemu.uefiBoot = q->boolOr("UEFIBoot", false);
        cfg.qemu.rngDevice = q->boolOr("RNGDevice", true);
        cfg.qemu.balloonDevice = q->boolOr("BalloonDevice", false);
        cfg.qemu.tpmDevice = q->boolOr("TPMDevice", false);
        cfg.qemu.hypervisor = q->boolOr("Hypervisor", true);
        cfg.qemu.tso = q->boolOr("TSO", false);
        cfg.qemu.rtcLocalTime = q->boolOr("RTCLocalTime", false);
        cfg.qemu.ps2Controller = q->boolOr("PS2Controller", false);
        cfg.qemu.interruptRemapping = q->boolOr("InterruptRemapping", true);
        cfg.qemu.memoryLock = q->boolOr("MemoryLock", false);
        cfg.qemu.machinePropertyOverride = q->stringOr("MachinePropertyOverride", {});
        if (const auto* args = q->find("AdditionalArguments"); args && args->type == XmlPlistValue::Type::Array) {
            for (const auto& elem : args->arrayVal) {
                if (elem.type == XmlPlistValue::Type::String) {
                    cfg.qemu.additionalArguments.push_back(elem.stringVal);
                } else if (elem.type == XmlPlistValue::Type::Dict) {
                    std::string s = elem.stringOr("String", {});
                    if (!s.empty())
                        cfg.qemu.additionalArguments.push_back(std::move(s));
                }
            }
        }
    }

    if (const auto* inp = root.find("Input")) {
        cfg.input.usbBusSupport = inp->stringOr("UsbBusSupport", "3.0");
        cfg.input.usbSharing = inp->boolOr("UsbSharing", false);
        cfg.input.maximumUsbShare = static_cast<int>(inp->intOr("MaximumUsbShare", 3));
    }

    if (const auto* shr = root.find("Sharing")) {
        cfg.sharing.directoryShareMode = shr->stringOr("DirectoryShareMode", "None");
        cfg.sharing.directoryShareReadOnly = shr->boolOr("DirectoryShareReadOnly", false);
        cfg.sharing.clipboardSharing = shr->boolOr("ClipboardSharing", true);
        cfg.sharing.directorySharePath = shr->stringOr("DirectorySharePath", {});
    }

    if (const auto* dispArr = root.find("Display"); dispArr && dispArr->type == XmlPlistValue::Type::Array) {
        for (const auto& d : dispArr->arrayVal) {
            if (d.type != XmlPlistValue::Type::Dict)
                continue;
            UTMDisplay disp;
            disp.hardware = d.stringOr("Hardware", "virtio-vga");
            disp.vgaRamMib = static_cast<int>(d.intOr("VgaRamMib", 64));
            disp.dynamicResolution = d.boolOr("DynamicResolution", true);
            disp.upscalingFilter = d.stringOr("UpscalingFilter", "Linear");
            disp.downscalingFilter = d.stringOr("DownscalingFilter", "Linear");
            disp.nativeResolution = d.boolOr("NativeResolution", true);
            cfg.displays.push_back(std::move(disp));
        }
    }

    if (const auto* drvArr = root.find("Drive"); drvArr && drvArr->type == XmlPlistValue::Type::Array) {
        for (const auto& d : drvArr->arrayVal) {
            if (d.type != XmlPlistValue::Type::Dict)
                continue;
            UTMDrive drv;
            drv.identifier = d.stringOr("Identifier", upperUuid(cutefish::base::Uuid::generate().toString()));
            drv.imageName = d.stringOr("ImageName", {});
            drv.externalImagePath = d.stringOr("ExternalImagePath", {});
            drv.imageType = d.stringOr("ImageType", "Disk");
            drv.interface = d.stringOr("Interface", "VirtIO");
            drv.interfaceVersion = static_cast<int>(d.intOr("InterfaceVersion", 1));
            drv.readOnly = d.boolOr("ReadOnly", drv.imageName.empty());
            cfg.drives.push_back(std::move(drv));
        }
    }

    if (const auto* netArr = root.find("Network"); netArr && netArr->type == XmlPlistValue::Type::Array) {
        for (const auto& n : netArr->arrayVal) {
            if (n.type != XmlPlistValue::Type::Dict)
                continue;
            UTMNetwork net;
            net.mode = n.stringOr("Mode", "Emulated");
            net.hardware = n.stringOr("Hardware", "virtio-net-pci");
            net.macAddress = n.stringOr("MacAddress", UTMNetwork::generateMacAddress());
            net.isolateFromHost = n.boolOr("IsolateFromHost", false);
            net.bridgeInterface = n.stringOr("BridgeInterface", {});
            net.vlanGuestAddress = n.stringOr("VlanGuestAddress", {});
            net.vlanHostAddress = n.stringOr("VlanHostAddress", {});
            net.vlanDhcpStartAddress = n.stringOr("VlanDhcpStartAddress", {});
            net.vlanDnsServerAddress = n.stringOr("VlanDnsServerAddress", {});

            if (const auto* pfArr = n.find("PortForward"); pfArr && pfArr->type == XmlPlistValue::Type::Array) {
                for (const auto& p : pfArr->arrayVal) {
                    if (p.type != XmlPlistValue::Type::Dict)
                        continue;
                    UTMPortForward pf;
                    pf.protocol = p.stringOr("Protocol", p.stringOr("protocol", "TCP"));
                    pf.hostAddress = p.stringOr("HostAddress", p.stringOr("hostAddress", {}));
                    pf.hostPort = static_cast<int>(p.intOr("HostPort", p.intOr("hostPort", 0)));
                    pf.guestAddress = p.stringOr("GuestAddress", p.stringOr("guestAddress", {}));
                    pf.guestPort = static_cast<int>(p.intOr("GuestPort", p.intOr("guestPort", 0)));
                    net.portForwards.push_back(std::move(pf));
                }
            }
            cfg.networks.push_back(std::move(net));
        }
    }

    if (const auto* serArr = root.find("Serial"); serArr && serArr->type == XmlPlistValue::Type::Array) {
        for (const auto& s : serArr->arrayVal) {
            if (s.type != XmlPlistValue::Type::Dict)
                continue;
            UTMSerial ser;
            ser.mode = s.stringOr("Mode", "Builtin");
            ser.target = s.stringOr("Target", "Auto");
            ser.hardware = s.stringOr("Hardware", {});
            ser.tcpPort = static_cast<int>(s.intOr("TcpPort", 0));
            cfg.serials.push_back(std::move(ser));
        }
    }

    if (const auto* sndArr = root.find("Sound"); sndArr && sndArr->type == XmlPlistValue::Type::Array) {
        for (const auto& s : sndArr->arrayVal) {
            if (s.type != XmlPlistValue::Type::Dict)
                continue;
            UTMSound snd;
            snd.hardware = s.stringOr("Hardware", "intel-hda");
            cfg.sounds.push_back(std::move(snd));
        }
    }

    return cfg;
}

std::optional<UTMConfig> UTMConfig::loadFromBundle(const std::string& bundlePath, std::string* errorOut)
{
    fs::path configFile = fs::path(bundlePath) / "config.plist";
    std::ifstream in(configFile, std::ios::binary);
    if (!in) {
        if (errorOut)
            *errorOut = "Cannot open " + configFile.string();
        return std::nullopt;
    }
    std::ostringstream buf;
    buf << in.rdbuf();
    return fromPlistBytes(buf.str(), errorOut);
}

bool UTMConfig::saveToBundle(const std::string& bundlePath, std::string* errorOut) const
{
    std::error_code ec;
    fs::create_directories(fs::path(bundlePath) / "Data", ec);
    if (ec) {
        if (errorOut)
            *errorOut = "Failed to create .utm bundle directory: " + ec.message();
        return false;
    }
    fs::path configFile = fs::path(bundlePath) / "config.plist";
    std::ofstream out(configFile, std::ios::binary | std::ios::trunc);
    if (!out) {
        if (errorOut)
            *errorOut = "Cannot write " + configFile.string();
        return false;
    }
    std::string xml = toXmlPlist();
    out.write(xml.data(), static_cast<std::streamsize>(xml.size()));
    if (!out.good()) {
        if (errorOut)
            *errorOut = "Error flushing " + configFile.string();
        return false;
    }
    return true;
}

} // namespace utm
