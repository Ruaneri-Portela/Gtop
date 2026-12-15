#pragma once
#include <algorithm>
#include <cctype>
#include <initializer_list>
#include <string>

namespace gtop::gpu {
inline std::string lower(std::string value) {
    std::transform(value.begin(), value.end(), value.begin(),
        [](unsigned char c) { return static_cast<char>(std::tolower(c)); });
    return value;
}
inline bool has(const std::string &s, const char *part) {
    return s.find(part) != std::string::npos;
}
inline bool any(const std::string &s, std::initializer_list<const char *> parts) {
    for (const auto *part : parts) if (has(s, part)) return true;
    return false;
}
inline std::string vendor(std::string name, unsigned id = 0) {
    name = lower(name);
    if (id == 0x8086 || has(name, "intel")) return "Intel";
    if (id == 0x10de || any(name, {"nvidia", "geforce", "quadro"})) return "NVIDIA";
    if (id == 0x1002 || id == 0x1022 || any(name, {"amd", "radeon", "advanced micro", "ati "})) return "AMD";
    if (id == 0x106b || any(name, {"apple", "agx"})) return "Apple";
    return {};
}
inline bool hd3000(unsigned device) {
    return device == 0x0112 || device == 0x0122 || device == 0x0116 || device == 0x0126;
}
inline std::string architecture(const std::string &maker, const std::string &model,
                                unsigned device = 0) {
    const auto v = vendor(maker);
    const auto n = lower(model);
    if (v == "Intel") {
        if (hd3000(device) || device == 0x0102 || device == 0x0106 || device == 0x010a ||
            any(n, {"hd graphics 3000", "hd graphics 2000", "sandy bridge", "sandybridge", "snb gt2", "snb gt1"}))
            return "Gen6 / Sandy Bridge";
        if (any(n, {"iris xe", "xe-lp", "tigerlake", "tiger lake", "alderlake", "alder lake", "raptorlake", "raptor lake", "dg1"}) ||
            device == 0x9a49 || device == 0x9a40 || device == 0x9a78 ||
            device == 0x9a60 || device == 0x46a6 || device == 0x46aa ||
            device == 0x46a8 || device == 0x46a3 || device == 0x4905 ||
            device == 0x4909) return "Xe-LP";
    } else if (v == "NVIDIA") {
        if (any(n, {"ampere", "geforce rtx 30", "rtx a2000", "rtx a4000", "rtx a4500",
                    "rtx a5000", "rtx a5500", "rtx a6000", "a100", "a10 ", "a30", "a40",
                    "ga10", "ga100", "jetson orin"}) || device == 0x25a2) return "Ampere";
        if (any(n, {"blackwell", "geforce rtx 50", "gb10", "gb20", "b100", "b200"}))
            return "Blackwell";
    } else if (v == "AMD") {
        if (any(n, {"terascale2", "terascale 2", "turks", "whistler", "barts", "cypress", "juniper", "redwood", "cedar", "radeon hd 5", "radeon hd 63", "radeon hd 64", "radeon hd 65", "radeon hd 66", "radeon hd 67", "radeon hd 68"}) ||
            device == 0x6740 || device == 0x6741 || device == 0x6742)
            return "TeraScale2";
        if (any(n, {"rdna2", "rdna 2", "navi 21", "navi21", "navi 22", "navi22",
                    "navi 23", "navi23", "navi 24", "navi24", "radeon rx 6",
                    "raphael", "granite ridge", "rembrandt", "radeon 610m", "radeon 660m", "radeon 680m",
                    "gfx103"}) || device == 0x164e || device == 0x13c0)
            return "RDNA2";
    } else if (v == "Apple") {
        if (any(n, {"apple m4", "g16", "agxg16"})) return "G16";
    }
    return {};
}
} // namespace gtop::gpu
