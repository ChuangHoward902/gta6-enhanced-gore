// SPDX-License-Identifier: PolyForm-Noncommercial-1.0.0
// Required Notice: Copyright (c) 2026 ChuangHoward902 (https://github.com/ChuangHoward902/gta6-enhanced-gore)
// places.cpp: room for more objects than the game has places for (Enhanced Gore: flesh on the ground, what's inside people, bones).
//
// The game lists every object a script has made, in 400 places, some 20 to 60 of them its own. When there's none left it stops itself (exe+0xCB5A5B).
// How many there are is in its settings, and it asks for that number once, just before it makes the list. A plugin is there earlier, so the one call
// that asks (5 bytes) becomes the number itself: "mov eax, n". Three lists get longer that way, those that every such object takes one place of and that
// a few hundred could fill (measured in the running game, 2026-12-24: exactly 1.00 each). The next ones have 2,000 to 98,000 places and stay as they are.
//   Only at 1.0.2.1's places, and only if all of the bytes there are what they should be: all three or none. A list keeps the size it was made with, so
// nothing changes for a game that had made them already (left() counts what there is), nor when Kerosene goes: then the bytes are the game's again.
#include "kerosene.h"
#include "version.h"

#if defined(_WIN32) && defined(_MSC_VER)
#include <psapi.h>
#endif

namespace places {
#if defined(_WIN32) && defined(_MSC_VER)
namespace {
constexpr uint32_t kMore = 1200;
struct List {
    uint32_t made, call;  // where the game keeps it, and where it asks how many
    uint8_t was[5];
    uint32_t size, places;  // of one entry; as the game has it
};
constexpr List kLists[] = {{0x07BC4FD8, 0x05B49F90, {0xE8, 0xAB, 0x4F, 0x58, 0xFF}, 120, 400},
                           {0x07445E88, 0x05B49D37, {0xE8, 0x04, 0x52, 0x58, 0xFF}, 32, 500},
                           {0x098F84A0, 0x05C8FE67, {0xE8, 0xD4, 0xF0, 0x43, 0xFF}, 32, 1850}};
uint8_t* g_base = nullptr;  // the game, once it's known to be this build

bool peek(const void* at, void* out, size_t n) {
    __try {
        memcpy(out, at, n);
        return true;
    } __except (EXCEPTION_EXECUTE_HANDLER) {
        return false;
    }
}
bool write(uint8_t* at, const uint8_t (&bytes)[5]) {
    DWORD old = 0, tmp = 0;
    if (!VirtualProtect(at, sizeof bytes, PAGE_EXECUTE_READWRITE, &old)) return false;
    bool ok = true;
    __try {
        memcpy(at, bytes, sizeof bytes);
    } __except (EXCEPTION_EXECUTE_HANDLER) {
        ok = false;
    }
    VirtualProtect(at, sizeof bytes, old, &tmp);
    FlushInstructionCache(GetCurrentProcess(), at, sizeof bytes);
    return ok;
}
void asOurs(const List& l, uint8_t (&out)[5]) {
    const uint32_t n = l.places + kMore;
    out[0] = 0xB8;
    memcpy(out + 1, &n, 4);
}
// How many places a list has and how many are taken; false while there is none, or it isn't what it was found to be.
bool look(const List& l, uint32_t* most, uint32_t* used) {
    uintptr_t at = 0;
    uint32_t v[3] = {};  // the size of one, places, taken
    if (!g_base || !peek(g_base + l.made, &at, sizeof at) || at < 0x10000 || !peek(reinterpret_cast<void*>(at + 8), v, sizeof v)) return false;
    if (v[0] != l.size || v[1] < 100 || v[1] > 100000 || v[2] > v[1]) return false;
    *most = v[1], *used = v[2];
    return true;
}
bool isGame(uint8_t* base) {
    uint32_t pe = 0, stamp = 0;
    return base && peek(base + 0x3C, &pe, 4) && pe >= 0x40 && pe <= 0x1000 && peek(base + pe + 8, &stamp, 4) && stamp == KEROSENE_GAME_BUILD;
}
}  // namespace

// The same without ViceHook, for a layer that loads the plugins by itself before the game runs (LarpMoreBetter): ViceHook comes to them some four seconds
// later, and the game may have made its lists by then. Nothing is logged here: watch() says it.
void early() {
    HMODULE all[1024];
    DWORD need = 0;
    if (!EnumProcessModules(GetCurrentProcess(), all, sizeof all, &need)) return;
    for (DWORD i = 0; i < std::min<DWORD>(need / sizeof(HMODULE), 1024); i++) {
        auto* base = reinterpret_cast<uint8_t*>(all[i]);
        if (!isGame(base)) continue;
        for (const List& l : kLists) {
            uint8_t now[5] = {};
            if (!peek(base + l.call, now, sizeof now) || memcmp(now, l.was, sizeof now)) return;
        }
        for (const List& l : kLists) {
            uint8_t ours[5];
            asOurs(l, ours);
            write(base + l.call, ours);
        }
        return;
    }
}
void watch() {
    auto* base = static_cast<uint8_t*>(getGameBase());
    if (!isGame(base)) return;
    g_base = base;
    bool ready = true, late = false, before = true;
    for (const List& l : kLists) {
        uint8_t now[5] = {}, ours[5];
        uint32_t most = 0, used = 0;
        asOurs(l, ours);
        if (!peek(base + l.call, now, sizeof now) || (memcmp(now, l.was, sizeof now) && memcmp(now, ours, sizeof now))) ready = false;
        before &= !memcmp(now, ours, sizeof now);
        late |= look(l, &most, &used) && most < l.places + kMore;
    }
    if (!ready) return util::log("places: the game isn't as expected there: %d objects at most", most());
    for (const List& l : kLists) {
        uint8_t ours[5];
        asOurs(l, ours);
        ready &= write(base + l.call, ours);
    }
    util::log("places: %u more for objects%s%s", kMore, ready ? "" : " (not all of the lists)", late ? ", from the game's next start on: it has made its lists already" : before ? ", since before the game ran" : "");
}
int most() {
    uint32_t least = 0;
    for (const List& l : kLists) {
        uint32_t all = 0, used = 0;
        if (look(l, &all, &used)) least = least ? std::min(least, all) : all;
    }
    return least ? int(least) : 400;
}
int left() {
    uint32_t least = 1000;
    for (const List& l : kLists) {
        uint32_t all = 0, used = 0;
        if (look(l, &all, &used)) least = std::min(least, all - used);
    }
    return int(least);
}
void shutdown() {
    if (!g_base) return;
    for (const List& l : kLists) {
        uint8_t now[5] = {}, ours[5];
        asOurs(l, ours);
        if (peek(g_base + l.call, now, sizeof now) && !memcmp(now, ours, sizeof now)) write(g_base + l.call, l.was);
    }
}
#else
void early() {}
void watch() {}
int most() { return 400; }
int left() { return 1000; }
void shutdown() {}
#endif
}  // namespace places
