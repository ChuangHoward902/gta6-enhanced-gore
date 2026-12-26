// SPDX-License-Identifier: PolyForm-Noncommercial-1.0.0
// Required Notice: Copyright (c) 2026 ChuangHoward902 (https://github.com/ChuangHoward902/gta6-enhanced-gore)
// Kerosene - NPC Health (World > Traffic & Peds): the people around you take more to bring down.
//
// Most people have 150 health and lie down at 50. A blow with a knife or a fist is now and then one that floors them, whatever
// they have: the game's flag against that (DisableMeleeKnockout) is on for as long as this is. With this on everybody within
// 80 m has that many times their own, and what they have left counts as many times too. Each is changed once (new people are
// looked for three times a second). Another setting starts from their own again; Normal, or Kerosene being unloaded, gives it
// back, less the share they have lost. Never you, Jason or Lucia, your guards (Toughness is theirs), animals, or somebody who
// is down already.
#include "engine.h"
#include "kerosene.h"

namespace npchealth {
namespace {
constexpr int kTimes[] = {1, 2, 3, 5, 10, 20};
constexpr int kDown = 50;
constexpr int kNoKnockout = 242;  // ePedScriptConfigFlags of 1.0.2.1: PCF_DisableMeleeKnockout (its name's hash is in the game's table)
int g_index = 0;

struct Tough { Ped p; int own = 0, times = 1; bool steady = false; };  // own: the most they had; steady: the flag was theirs before
std::vector<Tough> g_people;

void give(Tough& t, int times) {
    const int hp = ENTITY::GET_ENTITY_HEALTH(t.p);
    if (hp > 0 && !bodyguards::isBodyguard(t.p)) {  // (somebody you hired since has a guard's health)
        ENTITY::SET_ENTITY_MAX_HEALTH(t.p, t.own * times);
        ENTITY::SET_ENTITY_HEALTH(t.p, std::max(1, int(int64_t(hp) * times / t.times)), Entity{}, FALSE, FALSE);
        if (!t.steady && getGameVersion() == KEROSENE_GAME_BUILD) PED::SET_PED_CONFIG_FLAG(t.p, kNoKnockout, times > 1 ? TRUE : FALSE);
    }
    t.times = times;
}
void restore() {
    for (Tough& t : g_people)
        if (game::exists(t.p)) give(t, 1);
    g_people.clear();
}
}  // namespace

int* index() { return &g_index; }
void changed() {
    if (g_index <= 0) return restore();
    for (Tough& t : g_people)
        if (game::exists(t.p)) give(t, kTimes[g_index]);
}
void tick(double now) {
    static const bool s_unloadHandler = util::onPluginUnload(&restore);
    (void)s_unloadHandler;
    static double next = 0;
    if (g_index <= 0 || now < next) return;
    next = now + 0.3;
    g_people.erase(std::remove_if(g_people.begin(), g_people.end(), [](const Tough& t) { return !game::exists(t.p); }), g_people.end());
    static std::vector<Ped> all;
    game::nearbyNamed(&all);
    const Vector3 me = game::coords(game::me());
    for (const Ped& p : all) {
        if (std::any_of(g_people.begin(), g_people.end(), [&p](const Tough& t) { return t.p == p; }) || game::dist(game::coords(p), me) > 80.f) continue;
        if (!game::isPed(p) || PED::IS_PED_A_PLAYER(p) || limbs::is(p) || !PED::IS_PED_HUMAN(p) || ENTITY::GET_ENTITY_HEALTH(p) <= kDown || bodyguards::isBodyguard(p) || wardrobe::isStoryCharacter(p)) continue;
        Tough t;
        t.p = p, t.own = ENTITY::GET_ENTITY_MAX_HEALTH(p, FALSE);
        if (t.own <= 0) continue;
        t.steady = PED::GET_PED_CONFIG_FLAG(p, kNoKnockout) != FALSE;
        give(t, kTimes[g_index]);
        g_people.push_back(t);
        static int told = 0;
        if (told++ < 3) util::log("npc health: %dx: %d of %d now", t.times, ENTITY::GET_ENTITY_HEALTH(p), ENTITY::GET_ENTITY_MAX_HEALTH(p, FALSE));
    }
}
}  // namespace npchealth
