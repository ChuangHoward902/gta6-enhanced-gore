// SPDX-License-Identifier: PolyForm-Noncommercial-1.0.0
// Required Notice: Copyright (c) 2026 ChuangHoward902 (https://github.com/ChuangHoward902/gta6-enhanced-gore)
// objsize.cpp: an object drawn at another size (Enhanced Gore: a steak is too big for a skull).
//
// The game has no native for it, but it draws an object with its matrix as it is: axes half as long, half the size.
// Writing the matrix isn't enough for an attached object: the game makes that one's anew every frame, from the bone it
// hangs on, and hands it to the object's own SetMatrix, a virtual function. So a sized object gets a copy of its class's
// function table in which that one entry leads to the few bytes below: they make the axes as long as asked and go on into
// the game's SetMatrix. None of the game's code changes, no other object is touched, and nothing has to run every frame.
// The copies stay in memory for good, one per size: the game may still move an object after Kerosene is unloaded.
#include "kerosene.h"

#if defined(_WIN32) && defined(_MSC_VER)
#include <cstddef>

namespace objsize {
namespace {
constexpr uint32_t kTable = 0x0633E180, kSetMatrix = 0x05270110;  // CObject's (game build 1.0.2.1)
constexpr int kEntries = 127, kEntry = 0x170 / 8;

struct Sized {
    float by[4];         // the axes' length; 1 for the fourth number of a row
    float one[4];        // 0, 0, 0, 1
    uint64_t own, none;  // the game's SetMatrix
    uint8_t code[192];
    uint8_t unwind[8];
    RUNTIME_FUNCTION rf;
    uint32_t pad;
    uint64_t before[2], table[kEntries];
};
static_assert(offsetof(Sized, one) == 0x10 && offsetof(Sized, own) == 0x20 && offsetof(Sized, code) == 0x30);  // as the code below has them

// sub rsp, 78h; for each of the first three rows at rdx: r * by / sqrt(r.r), its fourth number as it was; the last row as it
// is; all of it to [rsp+30h], rdx there, the fifth argument passed on; call [own]; add rsp, 78h; ret. rcx, r8 and r9 stay.
const uint8_t kCode[] = {
    0x48, 0x83, 0xEC, 0x78, 0xC5, 0xF8, 0x10, 0x25, 0xC4, 0xFF, 0xFF, 0xFF, 0xC5, 0xF8, 0x10, 0x02, 0xC4, 0xE3, 0x79, 0x40,
    0xE8, 0x77, 0xC5, 0xD0, 0x58, 0x2D, 0xC2, 0xFF, 0xFF, 0xFF, 0xC5, 0xF8, 0x51, 0xED, 0xC5, 0xD8, 0x5E, 0xED, 0xC5, 0xD0,
    0x59, 0xE8, 0xC4, 0xE3, 0x51, 0x0C, 0xE8, 0x08, 0xC5, 0xF8, 0x11, 0x6C, 0x24, 0x30, 0xC5, 0xF8, 0x10, 0x42, 0x10, 0xC4,
    0xE3, 0x79, 0x40, 0xE8, 0x77, 0xC5, 0xD0, 0x58, 0x2D, 0x97, 0xFF, 0xFF, 0xFF, 0xC5, 0xF8, 0x51, 0xED, 0xC5, 0xD8, 0x5E,
    0xED, 0xC5, 0xD0, 0x59, 0xE8, 0xC4, 0xE3, 0x51, 0x0C, 0xE8, 0x08, 0xC5, 0xF8, 0x11, 0x6C, 0x24, 0x40, 0xC5, 0xF8, 0x10,
    0x42, 0x20, 0xC4, 0xE3, 0x79, 0x40, 0xE8, 0x77, 0xC5, 0xD0, 0x58, 0x2D, 0x6C, 0xFF, 0xFF, 0xFF, 0xC5, 0xF8, 0x51, 0xED,
    0xC5, 0xD8, 0x5E, 0xED, 0xC5, 0xD0, 0x59, 0xE8, 0xC4, 0xE3, 0x51, 0x0C, 0xE8, 0x08, 0xC5, 0xF8, 0x11, 0x6C, 0x24, 0x50,
    0xC5, 0xF8, 0x10, 0x42, 0x30, 0xC5, 0xF8, 0x11, 0x44, 0x24, 0x60, 0x48, 0x8D, 0x54, 0x24, 0x30, 0x8A, 0x84, 0x24, 0xA0,
    0x00, 0x00, 0x00, 0x88, 0x44, 0x24, 0x20, 0xFF, 0x15, 0x43, 0xFF, 0xFF, 0xFF, 0x48, 0x83, 0xC4, 0x78, 0xC3};
static_assert(sizeof kCode <= sizeof Sized::code);
const uint8_t kUnwind[8] = {0x01, 0x04, 0x01, 0x00, 0x04, 0xE2, 0x00, 0x00};  // sub rsp, 78h

bool peek(uintptr_t a, void* out, size_t n) {
    __try {
        memcpy(out, reinterpret_cast<const void*>(a), n);
        return true;
    } __except (EXCEPTION_EXECUTE_HANDLER) {
        return false;
    }
}
bool put(uintptr_t a, uint64_t v) {
    __try {
        InterlockedExchange64(reinterpret_cast<volatile LONG64*>(a), LONG64(v));
        return true;
    } __except (EXCEPTION_EXECUTE_HANDLER) {
        return false;
    }
}
struct Made { float size; Sized* s; };
std::vector<Made> g_made;

// The table for one size, or null.
Sized* sized(uintptr_t base, float size) {
    for (const Made& m : g_made)
        if (std::fabs(m.size - size) < 0.004f) return m.s;
    if (g_made.size() >= 64) return nullptr;
    static const uint8_t first[] = {0x41, 0x56, 0x56, 0x57, 0x55, 0x53, 0x48, 0x83, 0xEC, 0x30, 0x44, 0x89, 0xCD};
    uint8_t now[sizeof first] = {};
    uint64_t t[kEntries + 2] = {};
    if (!peek(base + kSetMatrix, now, sizeof now) || memcmp(now, first, sizeof first) || !peek(base + kTable - 16, t, sizeof t) || t[2 + kEntry] != base + kSetMatrix) return nullptr;
    auto* s = static_cast<Sized*>(VirtualAlloc(nullptr, sizeof(Sized), MEM_COMMIT | MEM_RESERVE, PAGE_EXECUTE_READWRITE));
    if (!s) return nullptr;
    s->by[0] = s->by[1] = s->by[2] = size, s->by[3] = s->one[3] = 1.f;
    s->own = base + kSetMatrix;
    memcpy(s->code, kCode, sizeof kCode);
    memcpy(s->unwind, kUnwind, sizeof kUnwind);
    memcpy(s->before, t, sizeof t);
    s->table[kEntry] = reinterpret_cast<uint64_t>(s->code);
    s->rf.BeginAddress = DWORD(offsetof(Sized, code)), s->rf.EndAddress = DWORD(offsetof(Sized, code) + sizeof kCode), s->rf.UnwindData = DWORD(offsetof(Sized, unwind));
    FlushInstructionCache(GetCurrentProcess(), s, sizeof(Sized));
    RtlAddFunctionTable(&s->rf, 1, reinterpret_cast<DWORD64>(s));
    g_made.push_back({size, s});
    return s;
}
}  // namespace

// From the next time the game places it: before attaching it is best. False: the object stays as big as it is.
bool set(const Object& o, float size) {
    if (!(size > 0.02f && size < 20.f)) return false;
    vmods::Info i;  // checks the game's build too
    if (!game::exists(o) || !vmods::inspect(o, &i) || !i.entity) return false;
    const uintptr_t base = reinterpret_cast<uintptr_t>(getGameBase()), at = uintptr_t(i.entity);
    uint64_t table = 0;
    if (!peek(at, &table, 8)) return false;
    bool ours = table == base + kTable;
    for (const Made& m : g_made) ours |= table == reinterpret_cast<uint64_t>(m.s->table);
    if (!ours) return false;  // not a plain object
    if (std::fabs(size - 1.f) < 0.004f) return put(at, base + kTable);
    const Sized* s = sized(base, size);
    return s && put(at, reinterpret_cast<uint64_t>(s->table));
}
}  // namespace objsize
#else
namespace objsize {
bool set(const Object&, float) { return false; }
}  // namespace objsize
#endif
