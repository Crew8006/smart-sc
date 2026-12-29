// crew8006.smartsc 0.2 - longer, adjustable virtual safety car (F1 25, Swofty Launcher 1.6+)
// Copyright (c) 2026 crew8006. All rights reserved.
//
// The game rolls a VSC length of 30-90 s. It also keeps a global "length override": while it is above 0 the next
// VSC uses it as its length in seconds, then the game resets it to -1. This addon keeps that override set to the
// length chosen in the launcher.
//
// No game address is hard-coded. The override is found from the code that reads it: the addon scans for the
// instruction bytes below and reads the variable's address out of the instruction. If the pattern is not found
// exactly once, or a check fails, the addon logs why and does nothing.

#ifndef NOMINMAX
#define NOMINMAX
#endif

#include <cstdint>
#include <cstring>
#include <string>
#include <vector>
#include <swofty/events.hpp>
#include <swofty/mixin.hpp>

SWOFTY_SETTING(int, vsc_seconds, 120); // 0 = leave the game's own random length

namespace {

// mov eax,[override] / test eax,eax / jle / cvtsi2ss / movss [duration],xmm0 / mov dword [override],-1
const char *const kPattern =
    "8B 05 ?? ?? ?? ?? 85 C0 7E 16 C5 F2 2A C0 C5 FA 11 05 ?? ?? ?? ?? C7 05 ?? ?? ?? ?? FF FF FF FF";

volatile int32_t *g_override = nullptr; // null = feature off
int32_t g_armed = 0;                    // the length we last wrote, 0 when none is waiting
uint32_t g_frame = 0;

template <class T> T rd(uintptr_t addr)
{
    T v;
    std::memcpy(&v, reinterpret_cast<const void *>(addr), sizeof v);
    return v;
}

struct Image {
    uintptr_t base = 0;
    uintptr_t size = 0;
    std::vector<std::string> exec; // names of the executable sections
    struct Range { uintptr_t begin = 0, end = 0; };
    std::vector<Range> writable;   // sections the game can write to
};

// The override must lie in a section the game can write to. A write into a read-only
// section (such as .rdata) would crash the game, so that address is refused.
bool is_writable(const Image &im, uintptr_t addr, size_t len)
{
    for (const Image::Range &r : im.writable)
        if (addr >= r.begin && addr + len <= r.end)
            return true;
    return false;
}

Image read_image()
{
    Image im;
    if (!swofty::api || !swofty::api->module_base)
        return im;
    uintptr_t base = swofty::api->module_base();
    if (!base)
        return im;
    uint32_t pe = rd<uint32_t>(base + 0x3C);
    if (rd<uint32_t>(base + pe) != 0x4550)
        return im;
    uint16_t nsec = rd<uint16_t>(base + pe + 6);
    uint16_t optsize = rd<uint16_t>(base + pe + 20);
    uintptr_t opt = base + pe + 24;
    im.size = rd<uint32_t>(opt + 56);
    uintptr_t sh = opt + optsize;
    for (uint16_t i = 0; i < nsec; i++, sh += 40) {
        char name[9] = {};
        std::memcpy(name, reinterpret_cast<const void *>(sh), 8);
        const uint32_t vsize = rd<uint32_t>(sh + 8);   // VirtualSize
        const uint32_t va = rd<uint32_t>(sh + 12);     // VirtualAddress
        const uint32_t raw = rd<uint32_t>(sh + 16);    // SizeOfRawData
        const uint32_t chars = rd<uint32_t>(sh + 36);  // Characteristics
        if (chars & 0x20000000u)                       // IMAGE_SCN_MEM_EXECUTE
            im.exec.push_back(name);
        if (chars & 0x80000000u) {                     // IMAGE_SCN_MEM_WRITE
            const uintptr_t begin = base + va;
            const uintptr_t len = vsize > raw ? vsize : raw;
            im.writable.push_back({begin, begin + len});
        }
    }
    im.base = base;
    return im;
}

bool find_override()
{
    if (!swofty::api || !swofty::api->scan) {
        swofty::log("[crew8006.smartsc] this core has no scan; VSC length unchanged");
        return false;
    }
    Image im = read_image();
    if (!im.base) {
        swofty::log("[crew8006.smartsc] cannot read the game image; VSC length unchanged");
        return false;
    }
    std::vector<std::string> sections = im.exec;
    for (const char *extra : {".xtls", ".text"}) {
        bool have = false;
        for (const std::string &s : sections)
            have = have || s == extra;
        if (!have)
            sections.push_back(extra);
    }
    for (const std::string &s : sections) {
        uintptr_t hit = 0;
        int n = swofty::api->scan(s.c_str(), kPattern, &hit);
        swofty::log("[crew8006.smartsc] scan %s: %d hit(s)", s.c_str(), n);
        if (n > 1) {
            swofty::log("[crew8006.smartsc] the pattern is not unique here; VSC length unchanged");
            return false;
        }
        if (n != 1 || !hit)
            continue;

        int32_t d_read = rd<int32_t>(hit + 2);
        int32_t d_duration = rd<int32_t>(hit + 18);
        int32_t d_reset = rd<int32_t>(hit + 24);
        uintptr_t t_read = hit + 6 + static_cast<intptr_t>(d_read);
        uintptr_t t_duration = hit + 22 + static_cast<intptr_t>(d_duration);
        uintptr_t t_reset = hit + 32 + static_cast<intptr_t>(d_reset);
        swofty::log("[crew8006.smartsc] code at +0x%llx, override at +0x%llx, duration at +0x%llx",
                    (unsigned long long)(hit - im.base), (unsigned long long)(t_read - im.base),
                    (unsigned long long)(t_duration - im.base));
        if (t_read != t_reset || !is_writable(im, t_read, sizeof(int32_t))) {
            swofty::log("[crew8006.smartsc] the instructions do not point at one writable variable; "
                        "VSC length unchanged");
            return false;
        }
        int32_t cur = rd<int32_t>(t_read);
        if (cur < -1 || cur > 3600) {
            swofty::log("[crew8006.smartsc] the value there is %d, not what a VSC override holds; VSC length unchanged",
                        int(cur));
            return false;
        }
        g_override = reinterpret_cast<volatile int32_t *>(t_read);
        swofty::log("[crew8006.smartsc] found the override (currently %d)", int(cur));
        return true;
    }
    swofty::log("[crew8006.smartsc] pattern not found on this game build; VSC length unchanged");
    return false;
}

bool plausible(int32_t v) { return v >= -1 && v <= 3600; }

void on_frame(double, void *)
{
    g_frame++;
    if (!g_override) {
        if (g_frame == 120 || g_frame == 1200) // the code may not be readable right at load: try twice more
            find_override();
        if (!g_override)
            return;
    }

    int32_t secs = vsc_seconds;
    int32_t now = *g_override;

    if (!plausible(now)) { // not the variable we expected: stop for good
        swofty::log("[crew8006.smartsc] override reads %d, not the value expected here; disabling", int(now));
        g_override = nullptr;
        return;
    }
    if (g_armed > 0 && now <= 0) { // the game used our value and reset the override
        swofty::log("[crew8006.smartsc] a VSC started; the game used the %d s override", int(g_armed));
        g_armed = 0;
    }
    if (secs <= 0) // option set to 0: leave the game alone
        return;
    if (now <= 0 || (g_armed > 0 && now == g_armed && secs != g_armed)) {
        *g_override = secs;
        g_armed = secs;
    }
}

} // namespace

SWOFTY_ON_LOAD
{
    swofty::log("[crew8006.smartsc] 0.2 loading; VSC length option %d s (0 = game default)", int(vsc_seconds));
    find_override();
    swofty::events::on_frame(on_frame);
}

SWOFTY_ADDON()
