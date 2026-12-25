// SPDX-License-Identifier: PolyForm-Noncommercial-1.0.0
// Required Notice: Copyright (c) 2026 ChuangHoward902 (https://github.com/ChuangHoward902/gta6-enhanced-gore)
// Enhanced Gore as a plugin of its own (EnhancedGore.asi): the start, and what runs every frame.
//
// It goes into the mods folder beside ViceHook.dll, and beside Kerosene.asi if you have it. Nothing of theirs is replaced.
#include "kerosene.h"
#include "own.h"

#include <utility>

#include <delayimp.h>

HMODULE g_module = nullptr;

namespace {
constexpr const char* kOwner = "ENHANCED_GORE_RUNS";  // where the EnhancedGore.asi that runs is loaded
bool g_mine = false, g_stopped = false;
bool first() {  // two copies of it in one game (an old one under another name): the one that came first runs
    char v[32] = {};
    const bool had = GetEnvironmentVariableA(kOwner, v, sizeof v) > 0;
    const auto other = reinterpret_cast<HMODULE>(_strtoui64(v, nullptr, 16));
    HMODULE there = nullptr;
    if (had && other && other != g_module &&
        GetModuleHandleExW(GET_MODULE_HANDLE_EX_FLAG_FROM_ADDRESS | GET_MODULE_HANDLE_EX_FLAG_UNCHANGED_REFCOUNT, reinterpret_cast<LPCWSTR>(other), &there) && there == other)
        return false;
    snprintf(v, sizeof v, "%llx", static_cast<unsigned long long>(reinterpret_cast<uintptr_t>(g_module)));
    SetEnvironmentVariableA(kOwner, v);
    g_mine = true;
    return true;
}
// All of the game's as it was (no natives). ViceHook unloads the plugins when they're loaded again (Insert), and leaves a copy in memory that a thread of the
// game may still be in. That one's DllMain is never told, so ViceHook is asked to call this one before. The next copy starts once this one has let go.
void stop(bool processExit) {
    if (std::exchange(g_stopped, true)) return;
    own::panel::stop();
    bodyshape::shutdown(processExit);
    goreskin::shutdown();
    if (!processExit) wounds::shutdown(), places::shutdown();
    if (g_mine) SetEnvironmentVariableA(kOwner, nullptr);
}
void run() {
    if (!first()) {
        util::log("another EnhancedGore.asi runs in this game already: this one waits");
        while (!first()) WAIT(2000);
    }
    bool told = false, started = false;
    for (;;) {
        const double now = util::now();
        if (own::builtIn()) {
            if (!told) told = true, util::log("%s: this Kerosene has Enhanced Gore inside: this plugin leaves it to that one", GORE_VERSION_STRING);
            WAIT(1000);
            continue;
        }
        if (!started) {
            started = true;
            own::load();
            util::log("%s (game %u, ViceHook %06X)%s", GORE_VERSION_STRING, getGameVersion(), getHookVersion(),
                      getGameVersion() == KEROSENE_GAME_BUILD ? "" : ": made for another build of the game (" KEROSENE_GAME_BUILD_STR "): it stays off");
            own::pages();
            own::panel::start();
        }
        game::learnRotationUnits();
        game::trackAim(now);
        npchealth::tick(now);
        wounds::tick(now);
        vspawn::tickLate(now);
        own::tick(now);
        own::panel::tick(now);
        static const bool s_unloadHandler = util::onPluginUnload([] { stop(false); });  // after theirs, which heal everybody: they're called in this order
        (void)s_unloadHandler;
        WAIT(0);
    }
}
// ViceHook's functions are looked up here and not by Windows (/DELAYLOAD), so that this file can be loaded before ViceHook. All of them or none: false for a
// ViceHook that lacks one.
bool bind() {
    __try {
        return SUCCEEDED(__HrLoadAllImportsForDll("ViceHook.dll"));
    } __except (EXCEPTION_EXECUTE_HANDLER) {
        return false;
    }
}
bool g_bound = false;
}  // namespace

BOOL APIENTRY DllMain(HMODULE module, DWORD reason, LPVOID reserved) {
    switch (reason) {
    case DLL_PROCESS_ATTACH:
        g_module = module;
        DisableThreadLibraryCalls(module);
        // LarpMoreBetter loads every file in mods itself, by name and before the game runs: this one before ViceHook. What has to be there that early is done,
        // and this load is over ("did not load" in the layer's log). ViceHook loads the file again.
        if (!GetModuleHandleW(L"ViceHook.dll")) return places::early(), FALSE;
        if (!(g_bound = bind())) return FALSE;
        goreskin::watch();  // before the game makes its programs (no natives)
        places::watch();    // before it makes its lists of objects (no natives)
        scriptRegister(module, run);
        scriptRegister(module, jobs::workerMain);
        break;
    case DLL_PROCESS_DETACH:
        if (!g_bound) break;
        stop(reserved != nullptr);
        scriptUnregister(module);
        break;
    default: break;
    }
    return TRUE;
}
