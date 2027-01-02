// One menu for several mods, version 1. Copy this file into each mod; nothing else is shared, and no mod needs another one.
//
// A mod with settings exports ModMenuPageV1: its rows. A mod with a menu of its own also exports ModMenuHostV1: how much it wants to be the one that is shown.
// The menu with the highest number shows the pages of all mods under each other; the others stay closed. Take any mod out and the rest goes on.
// Everything here is called on ViceHook's script thread only (from the loop between two WAITs), so no locks. Texts are UTF-8.
#pragma once
#include <windows.h>
#include <psapi.h>
#include <cstdint>
#include <cstring>
#include <vector>

enum ModMenuKind : int32_t { MODMENU_TOGGLE = 0, MODMENU_INT = 1, MODMENU_LIST = 2, MODMENU_ACTION = 3, MODMENU_HEADING = 4 };
struct ModMenuRow {
    uint32_t size;              // set by the menu before it asks: sizeof(ModMenuRow)
    int32_t kind;
    const char* label;          // in the language asked for, or else English
    const char* about;          // what it does, a sentence or two
    const char* options;        // MODMENU_LIST: "Low\nMiddle\nHigh"; value is the place in it, from 0
    const char* unit;           // MODMENU_INT: "km/h", or ""
    int32_t value, standard, least, most, step;
    int32_t decimals;           // MODMENU_INT: 2 shows 25 as 0.25
    int32_t idle;               // 1: shown fainter, as it does nothing at the moment
};
struct ModMenuPage {
    uint32_t size;              // sizeof(ModMenuPage)
    const char *id, *title, *version;       // "planecrash", "Plane Crash", "1.0"
    int32_t (*count)();
    // Fills in row i. The texts must stay good until the next call of row (string literals are best). 0: no such row.
    int32_t (*row)(int32_t i, const char* language, ModMenuRow* out);
    // Another value, or an action chosen (v is 1). Only keep it here: no natives, no WAIT, no file. Your own loop does the rest.
    void (*set)(int32_t i, int32_t v);
    // The main colour of this mod's part, 0xRRGGBBFF; 0: the menu's own. Its rows keep it; head, chosen row, ground and scroll bar turn to it (0.22 s)
    // while the cursor is in that part. The menu makes the darker and paler shades itself.
    uint32_t accent;
};
typedef const ModMenuPage* (*ModMenuPageFn)();  // null: not ready, or unloaded (ViceHook can keep an old copy in memory)
typedef int32_t (*ModMenuHostFn)();             // 0: not ready, off or unloaded

namespace modmenu {
struct Found {
    std::vector<const ModMenuPage*> pages;
    HMODULE host = nullptr;
    int32_t priority = 0;
};
// Looks through all modules of the game: when the menu's key is pressed, and once a second while the menu is open. Never every frame.
inline Found find() {
    Found f;
    static std::vector<HMODULE> all(1024);
    DWORD need = 0;
    if (!K32EnumProcessModules(GetCurrentProcess(), all.data(), DWORD(all.size() * sizeof(HMODULE)), &need)) return f;
    if (need > all.size() * sizeof(HMODULE)) {
        all.resize(need / sizeof(HMODULE) + 64);
        if (!K32EnumProcessModules(GetCurrentProcess(), all.data(), DWORD(all.size() * sizeof(HMODULE)), &need)) return f;
    }
    const size_t n = need / sizeof(HMODULE) < all.size() ? need / sizeof(HMODULE) : all.size();
    for (size_t i = 0; i < n; ++i) {
        if (const auto host = reinterpret_cast<ModMenuHostFn>(reinterpret_cast<void*>(GetProcAddress(all[i], "ModMenuHostV1")))) {
            const int32_t p = host();
            if (p > 0 && (p > f.priority || (p == f.priority && all[i] < f.host))) f.priority = p, f.host = all[i];
        }
        const auto page = reinterpret_cast<ModMenuPageFn>(reinterpret_cast<void*>(GetProcAddress(all[i], "ModMenuPageV1")));
        const ModMenuPage* const p = page ? page() : nullptr;
        if (!p || p->size < sizeof(ModMenuPage) || !p->id || !p->title || !p->count || !p->row || !p->set) continue;
        bool twice = false;
        for (const ModMenuPage* q : f.pages) twice |= !strcmp(q->id, p->id);
        if (!twice) f.pages.push_back(p);
    }
    return f;
}
// Is it this mod's menu that is shown?
inline bool mine(const Found& f, HMODULE me) { return f.host == me; }
}  // namespace modmenu
