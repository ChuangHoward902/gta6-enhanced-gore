// SPDX-License-Identifier: PolyForm-Noncommercial-1.0.0
// Required Notice: Copyright (c) 2026 ChuangHoward902 (https://github.com/ChuangHoward902/gta6-enhanced-gore)
// Kerosene - Enhanced Gore (Sandbox > Enhanced Gore): where a bullet hits somebody's torso the body gives way, deeper
// with every hit, and past a number of hits of a strong gun in it, or with the one that kills, the belly opens and shows what's
// inside: in one place, on the side that was hit; on who is down the other side opens as well when it's hit, smaller. Heads
// and limbs come off the game's own way, but any of them and as many as are hit.
//
// Two halves. This one: who was hit, where on their body, and how much. The other makes the shape of every body each frame, with
// the hollows in it: they're places of the standing pose the bodies' meshes are made in, so a hollow moves with the body, with
// its clothes, and stays on it when it's dead. That's done by the game's own programs, which get our instructions while it starts
// (goreskin.cpp), whatever the layer. Where that isn't possible, by a layer that takes a table of hollows (vodka-rdna's
// vodka_wounds). Where neither is, bodies stay whole: limbs come off and flesh flies, and the page says so.
// The rules (how hits add up, how deep, what goes where inside) are wound_rules.h.
//
// How (game build 1.0.2.1 only: the build and the first bytes of what is used are checked, everything is read and written
// under SEH, and a fault switches this off for the session):
//   Hits. The game keeps the places bullets landed this frame in two plain lists (HAS_BULLET_IMPACTED_IN_AREA, 0x0253D090,
//   and the count of a shooter's hits on somebody, 0x0253D4C0, read them): place, who shot, what was hit. Each is there for
//   one frame, for the dead too. No hook, no scan: two counts are read a frame.
//   Where on the body: bodyshape::bodyPlace; and where its skin is now, on somebody fat or slim: bodyshape::bodySkin.
//   Who is who for the renderer: the game hands it a value with everybody it draws that is 1.6 for all of them, from
//   +0x194 of a person's drawing component (0x04E726B0: ECS id -> component). A wounded person's is 1.6 and a few
//   millionths: nothing to see, and it says which of the table's people they are. Put back when they're let go.
//   Blades. A knife's stab, or one that is thrown, isn't in those lists. It's seen by what it does: somebody loses health,
//   by you, while a blade is in your hand or just left it. It counts for the front of the belly, wherever it went in.
//   The game's mark of who hurt them last is cleared after every stab, so what they lose afterwards isn't taken for another,
//   and what is no more than their bleeding (wound::bleeding) never is.
//   What's inside are objects of the game's own, made small (objsize.cpp) and attached to the bone the wound is on: the
//   pieces of brain, muscle and bone its effects throw about (gibs.cpp), kidneys and guts.
//   What flies out is the game's own effect for a limb that is blown off, small (its biggest piece is a stump). Its flesh is
//   gone after 3 seconds, so pieces that stay fly out with it: objects again, whose way and landing place are worked out
//   when they leave. The blood on the clothes around an open wound is what the effect for a head paints on them.
//   What comes off: the game's own routine for it, which takes any part of anybody (0x033A8E00: a request with a bit for each
//   part). By itself the game asks for one after a shot only with some guns, and hardly ever for a second one.
// Who: people of the street, and the story's (Story Characters). Those walk on into the next scene, so while they live only
// what you and your guards shoot opens them or takes a limb, nobody the game keeps from harm loses one, and a minute after
// the last hit they're whole again.
// Never: you, children (the game's own data says which bodies are a child's; whom it doesn't know is left out too), the
// real people who play themselves (cs_tal_), a woman who is expecting (cs_kat), a body nobody can see (cs_null), whoever
// isn't human (animals, a giant, an ape man, an alien, mannequins, an arcade game's figures), and your bodyguards.
#include "engine.h"
#include "kerosene.h"

#include <atomic>
#include <cstring>
#include <iterator>

namespace wounds {
namespace {
using wound::Vec;

bool g_on = true;
int g_after = 3;
bool g_bitByBit = true;            // a wound shows a little of what's inside, with the next hit more, with the third all of it
enum { kStrongGuns, kEveryGun };
int g_opens = kStrongGuns;
bool g_limbs = true;
bool g_story = true;
bool g_blades = true, g_blasts = true;
bool g_noStomp = true;             // with a blade or a tool in your hand you don't stomp on who lies there
bool g_rams = true;                // vehicles take arms and legs off
int g_ramFrom = 60;                // km/h
int g_limbAfter = 4;               // hits before an arm or a leg comes off: wound::comesOff
int g_mostFlesh = 160;             // pieces on the ground: the oldest goes for a new one
bool g_spray = true;
bool g_sounds = false;             // what's heard when a part comes off somebody
enum { kEverything, kBrain, kNothing };
int g_inside = kEverything;
int g_stays = 120;                 // seconds flesh lies on the ground; 0: only the effect's, 3 seconds
constexpr int kMostPeople = 40;    // with wounds at once: the one hit longest ago is let go for a new one
constexpr int kMostFilled = 24;    // open wounds with objects in them: those of the people hit last
constexpr float kFar = 220.f;      // metres from you: let go
constexpr double kSlotRest = 1.0;  // a number rests this long before it's somebody else's
constexpr float kThroat = 0.95f;   // above this much of a torso it's too thin for a wound: what hits there counts for the neck
constexpr double kHeals = 60;      // seconds after the last hit: a story character who lives is whole again
constexpr double kStruckFor = 60;  // seconds after the last hit on a head, an arm or a leg: what hit it counts no more

struct Hole {
    int bone = -1;
    float in[12] = {};      // from the standing pose into that bone
    float high = 0;         // how high up the torso: 0 at its root, 1 at the neck
    double sprayAt = 0;     // when flesh last flew out of it
    bool dressed = false;   // the objects inside were asked for (made, or none could be)
    Object inside[wound::kLumps];
    wound::Lump lumps[wound::kLumps];  // where each of them lies
    float size = 1;         // how much bigger than on somebody slim
    bodyshape::Patch patch; // the clothes or the skin it opened in
    Vec put[2];             // where the wound was and which way out of the body was, when all of them were put in (settle)
    double putAt = 0;
    int shown = 0;          // the step it was filled for
    struct Edge { bodyshape::Patch patch; Vec at, put, out; float reach = 1; } edges[wound::kEdges];  // the clothes at its edge, on every side: blood lies there
    wound::Rope rope;       // what hangs out and swings
    Vec root, right, up, out, ropeAt[wound::Rope::kMost];  // the wound's own directions in the bone, and where the rope's points were there, when they were put on last
    float floor = -1e9f;    // how high the ground is under it, looked for now and then
    double floorAt = 0;
    struct Under { bodyshape::Patch patch; Vec at; } under[wound::Rope::kMost];  // the clothes under what hangs out, for when they are down
    bool known = false, lies = false;  // `under` was looked for; it lies there and doesn't swing
    double laidAt = 0, upAt = 0, layAt = 0;
    Vec from[wound::Rope::kMost];  // where its points were when it was laid down
    Vec turn(Vec v) const { return {v.x * in[0] + v.y * in[3] + v.z * in[6], v.x * in[1] + v.y * in[4] + v.z * in[7], v.x * in[2] + v.y * in[5] + v.z * in[8]}; }
    Vec toBone(Vec v) const { return turn(v) + Vec{in[9], in[10], in[11]}; }
};
struct Person {
    Ped ped;
    int serial = 0;           // the same person wounded again after they were let go is another one
    uint64_t obj = 0;
    uint32_t plain = 0x3FCCCCCD;  // the value that is there without a wound
    uintptr_t comp = 0;
    int slot = 0;
    double hitAt = 0, lookAt = 0, fleshAt = 0, stainAt = 0;
    wound::Way lastWay = wound::Bullet;
    double strongAt = -100;       // a strong gun last hit their torso, and where
    bodyshape::BodyPlace place;
    bool dead = false;            // seen dead: what kills them opens them, not what hits them after that
    bool story = false;
    bool heavy = false;           // an XXL body
    wound::Body body;
    std::vector<Hole> holes;  // one for each of body.wounds
};
std::vector<Person> g_people;
double g_rest[wound::kPeople + 1] = {};
bool g_dirty = false;       // the renderer's table isn't what it should be
bool g_faulted = false;
int g_serials = 0;
std::string g_why;          // why it can't work here ("" when it can)

#if defined(_WIN32) && defined(_MSC_VER)
constexpr uint32_t kComponent = 0x04E726B0, kCount = 0x0253D4C0, kInArea = 0x0253D090;
struct List { uint32_t at, count, shooter, hit; };
constexpr List kLists[2] = {{0x07641430, 0x07642430, 0x07643450, 0x07644460}, {0x07642440, 0x07643440, 0x07643C58, 0x07644C68}};
constexpr int kListMost = 256;
constexpr size_t kEcs = 0x9C, kValue = 0x194;
constexpr uint32_t kPlain = 0x3FCCCCCD, kMark = 0x3FCCCD00;  // 1.6, and 1.6 with somebody's number in it

using Put = int (*)(const void*, unsigned);
Put renderer() {
    static const Put fn = reinterpret_cast<Put>(reinterpret_cast<void*>(GetProcAddress(GetModuleHandleW(nullptr), "vodka_wounds")));
    return fn;
}
uintptr_t g_base = 0;

bool peek(uintptr_t a, void* out, size_t n) {
    __try {
        memcpy(out, reinterpret_cast<const void*>(a), n);
        return true;
    } __except (EXCEPTION_EXECUTE_HANDLER) {
        return false;
    }
}
template <class T> bool rd(uintptr_t a, T& v) { return a > 0x10000 && peek(a, &v, sizeof(T)); }
bool put(uintptr_t a, uint32_t v) {
    __try {
        *reinterpret_cast<volatile uint32_t*>(a) = v;
        return true;
    } __except (EXCEPTION_EXECUTE_HANDLER) {
        return false;
    }
}
uintptr_t componentOf(uint32_t ecs) {
    __try {
        return reinterpret_cast<uintptr_t (*)(uint32_t)>(g_base + kComponent)(ecs);
    } __except (EXCEPTION_EXECUTE_HANDLER) {
        g_faulted = true;
        return 0;
    }
}
int hand(const void* table, unsigned bytes) {
    __try {
        return renderer()(table, bytes);
    } __except (EXCEPTION_EXECUTE_HANDLER) {
        g_faulted = true;
        return -1;
    }
}
// `mov r, [rip + x]` or `lea r, [rip + x]` (seven bytes) at `at` reads `target`.
bool points(uint32_t at, uint32_t target) {
    int32_t rel = 0;
    return rd(g_base + at + 3, rel) && at + 7 + uint32_t(rel) == target;
}
// Who makes the hollows.
enum How { kNobodyDoes, kTheGame, kTheLayer };
How how() {
    static How is = kNobodyDoes;
    static double next = 0;
    if (is != kNobodyDoes || util::now() < next) return is;
    next = util::now() + 1;  // (the hook on the records may need another try)
    static const bool layer = renderer() && hand(nullptr, 0) > 0;
    is = goreskin::ready() ? kTheGame : layer ? kTheLayer : kNobodyDoes;
    static How told = How(-1);
    if (is != told) told = is, util::log("wounds: hollows by %s", is == kTheGame ? "the game's own programs" : is == kTheLayer ? "the layer" : "nobody: limbs and flesh only");
    return is;
}
bool check() {
    static int state = 0;  // 0 not checked, 1 usable, -1 not
    if (g_faulted) return g_why = "Stopped after a fault", false;
    if (state) return state > 0;
    state = -1;
    const auto no = [](const char* what) { return util::log("wounds: off: %s", what), false; };
    g_why = "needs game build 1.0.2.1";
    if (!bodyshape::supported(nullptr)) return no("another game build");
    g_base = reinterpret_cast<uintptr_t>(getGameBase());
    static const uint8_t first[] = {0x89, 0xC8, 0x25, 0x00, 0x00, 0x3E, 0x00, 0x3D, 0x00, 0x00, 0x06, 0x00, 0x75};
    uint8_t now[sizeof first] = {};
    if (!peek(g_base + kComponent, now, sizeof now) || memcmp(now, first, sizeof first)) return no("the game's code isn't where 1.0.2.1 has it");
    if (!points(kCount + 0x1C, kLists[0].count) || !points(kCount + 0x70, kLists[0].shooter) || !points(kCount + 0x77, kLists[0].hit) ||
        !points(kInArea + 0xA6, kLists[1].count) || !points(kInArea + 0xBB, kLists[1].at) || !points(kInArea + 0xC4, kLists[1].shooter))
        return no("the game's list of hits isn't where 1.0.2.1 has it");
    g_why.clear();
    util::log("wounds: ready");
    state = 1;
    return true;
}

// ---- who ------------------------------------------------------------------------------------------
using ListFn = int (*)(int, Entity*, int);
ListFn listAll() {  // ViceHook 0.14.0: all people, the dead as well
    static const ListFn list = [] {
        HMODULE vh = GetModuleHandleW(L"ViceHook.dll");
        return vh ? reinterpret_cast<ListFn>(reinterpret_cast<void*>(GetProcAddress(vh, "worldGetAll"))) : nullptr;
    }();
    return list;
}
// ViceHook's list costs it nothing, but another loader's own ViceHook.dll may need 50 to 100 ms for one: with VISE every bullet that hit somebody new, a car or a
// wall was a hitch, and a fast car five of them a second (GitHub, issue 2). So the game is asked itself: its pool of people, and its routine that says by
// which 16 bytes a script knows one of its objects.
constexpr uint32_t kNameOf = 0x002A6520, kPeople = 0x0ABB6918;
constexpr uint8_t kNameOfBytes[] = {0x41, 0x56, 0x56, 0x57, 0x53, 0x48, 0x83, 0xEC, 0x38, 0xC5, 0xF8, 0x57, 0xC0, 0x48, 0x89, 0xD6, 0x48, 0x89, 0xCF, 0xC5, 0xF8, 0x29, 0x44, 0x24, 0x20, 0x41, 0x83, 0xF8, 0x02};
struct Pool { uintptr_t first = 0; uint32_t size = 0, most = 0; uintptr_t slots = 0; };
bool peoplesPool(Pool* p) {
    static int ok = 0;  // 1 the routine is where this build has it, -1 it isn't
    uint8_t is[sizeof kNameOfBytes] = {};
    if (!ok) ok = peek(g_base + kNameOf, is, sizeof is) && !memcmp(is, kNameOfBytes, sizeof is) ? 1 : -1;
    uintptr_t pool = 0;
    return ok > 0 && rd(g_base + kPeople, pool) && rd(pool, p->first) && rd(pool + 8, p->size) && rd(pool + 0xC, p->most) && rd(pool + 0x28, p->slots) && p->first && p->size && p->most && p->most <= 16384;
}
bool nameOf(uint64_t obj, Entity* out) {
    alignas(16) uint64_t name[2] = {};
    __try {
        reinterpret_cast<void (*)(uint64_t, void*, int)>(g_base + kNameOf)(obj, name, 2);
    } __except (EXCEPTION_EXECUTE_HANDLER) {
        return false;
    }
    out->a = name[0], out->b = name[1];
    return out->valid() && metaped::objectOf(*out) == obj;
}
constexpr uint32_t kLives = 0x1FFFF;  // the lower bits of a pool's slot that is in use; of a free one they say which is free next
bool lives(const Pool& p, uint32_t i) {
    uint32_t slot = 0;
    return i < p.most && rd(p.slots + size_t(i) * 4, slot) && (slot & kLives) == kLives;
}
// All people, the dead as well, as ViceHook's list has them.
int listPeople(Entity* out, int most) {
    Pool pool;
    if (!peoplesPool(&pool)) {
        const ListFn list = listAll();
        return list ? std::min(list(VH_WORLD_PEDS, out, most), most) : -1;
    }
    int n = 0;
    for (uint32_t i = 0; i < pool.most && n < most; ++i)
        if (lives(pool, i) && nameOf(pool.first + size_t(pool.size) * i, &out[n])) ++n;
    return n;
}
Ped pedOf(uint64_t obj) {
    if (Pool pool; peoplesPool(&pool)) {  // a bullet hits cars and walls as well: they aren't in it
        const uint64_t at = obj - pool.first;
        Ped p;
        return obj >= pool.first && at % pool.size == 0 && at / pool.size < pool.most && lives(pool, uint32_t(at / pool.size)) && nameOf(obj, &p) ? p : Ped{};
    }
    if (const ListFn list = listAll()) {
        static Entity all[1024];
        const int n = std::min(list(VH_WORLD_PEDS, all, int(std::size(all))), int(std::size(all)));
        for (int i = 0; i < n; ++i)
            if (metaped::objectOf(all[i]) == obj) return all[i];
        return Ped{};
    }
    for (const Ped& p : game::nearbyPeds(150.f, 256))
        if (metaped::pedObject(p) == obj) return p;
    return Ped{};
}
// Whoever is near one of these places, dead or alive (the game's own list of those near somebody, nearbyPeds, has nobody who is dead).
std::vector<Ped> around(const std::vector<Vector3>& places, float radius) {
    static Entity all[1024];
    const int n = listPeople(all, int(std::size(all)));
    if (n < 0) return game::nearbyPeds(100.f, 256);
    const Ped me = game::me();
    std::vector<Ped> out;
    for (int i = 0; i < n; ++i) {
        const Vector3 c = game::coords(all[i]);
        if (std::any_of(places.begin(), places.end(), [&](const Vector3& p) { return game::dist(p, c) <= radius; }) && all[i] != me && game::exists(all[i]) && !limbs::is(all[i])) out.push_back(all[i]);
    }
    return out;
}
// Who is about you, a few of them looked at in every frame and all of them every fifth of a second: asked about in one frame they were a spike in the
// frame times, five times a second (gta6-mods.fr, 2026-12-26). So where they are and what health they have may be that old.
struct Soul { Ped p; uint64_t obj = 0; Vector3 at{}; int hp = 0; uint32_t round = 0; };
std::vector<Soul> g_souls;
constexpr double kRound = 0.2;
// How many of so many to look at in this frame, for all of them to have been looked at in a round. from: when it began, last: when the frame before was.
size_t share(size_t n, double now, double* last) {
    const double dt = std::min(kRound, std::max(0.0, now - *last));
    *last = now;
    return std::min(n, size_t(std::ceil(double(n) * dt / kRound)));
}
void souls(double now) {
    static std::vector<Ped> all;
    static size_t next = 0;
    static uint32_t round = 0;
    static double began = -1, last = 0;
    if (next >= all.size() && now - began >= kRound) {
        g_souls.erase(std::remove_if(g_souls.begin(), g_souls.end(), [](const Soul& s) { return s.round != round; }), g_souls.end());
        game::nearbyNamed(&all);
        next = 0, ++round, began = now;
    }
    const Vector3 me = game::coords(game::me());
    for (size_t k = share(all.size(), now, &last); k > 0 && next < all.size(); --k) {
        const Ped p = all[next++];
        const Vector3 at = game::coords(p);
        if (game::dist(at, me) > 100.f || !ENTITY::DOES_ENTITY_EXIST(p) || !ENTITY::IS_ENTITY_A_PED(p) || PED::IS_PED_A_PLAYER(p) || limbs::is(p)) continue;
        const uint64_t obj = metaped::objectOf(p);
        if (!obj) continue;
        auto s = std::find_if(g_souls.begin(), g_souls.end(), [obj](const Soul& e) { return e.obj == obj; });
        if (s == g_souls.end()) s = g_souls.insert(g_souls.end(), Soul{});
        *s = Soul{p, obj, at, ENTITY::GET_ENTITY_HEALTH(p), round};
    }
}
// Who somebody is here; kNobody: they never have wounds.
enum Who { kNobody, kStreet, kStory };
Who whoIs(const Ped& p) {
    if (!game::exists(p) || !game::isPed(p) || p == game::me() || p == game::basePed() || PED::IS_PED_A_PLAYER(p) || !PED::IS_PED_HUMAN(p)) return kNobody;
    const uint64_t model = game::modelOf(p);
    const models::Model* m = models::find(models::PEDS, model);
    if (!m) return kNobody;
    const auto named = [m](const char* start) { return m->name.rfind(start, 0) == 0; };
    for (const char* no : {"cs_tal_", "cs_kat", "cs_null", "cs_kyle_monster", "cs_mister_mangrove", "css_ufoara_m_00"})
        if (named(no)) return kNobody;
    if (m->category == "Mannequins" || m->category == "Arcade Games") return kNobody;
    // The story's: a body of their own, the leads', or somebody the game knows by name. People who work at a shop, a bank or
    // a gate have a character of their own as well: theirs is a model of the street's (a_ ambient, s_ service, g_ gang).
    bool story = named("cs_") || m->category == "Player & Protagonists" || game::leadOfModel(model) >= 0;
    if (!story && !named("a_") && !named("s_") && !named("g_")) {
        const Entity pc = PERSCHAR::_GET_PERSCHAR_INDEX_FROM_PED_INDEX(p);
        story = pc.valid() && PERSCHAR::VI_GET_PERSCHAR_CHARACTER_HASH(pc);
    }
    if (story && !g_story) return kNobody;
    const char body = wearlook::bodyOf(model, named("ie_gsshp_"));  // by the game's data; two shopkeepers aren't in it
    if (body != 'm' && body != 'f' && body != 'M' && body != 'F' && body != 'b') return kNobody;  // a child's, or not known
    if (bodyguards::isBodyguard(p)) return kNobody;
    return story ? kStory : kStreet;
}
bool ours(uint64_t shooter) {
    if (shooter == metaped::pedObject(game::me())) return true;
    const Ped p = pedOf(shooter);
    return game::exists(p) && bodyguards::isBodyguard(p);
}
// A hit by what this shooter holds, in pistol hits, and whether it can open a wound. A shotgun's pellets are hits of their own.
// By the game's own groups, and by our list's categories: the game has its machine guns under "heavy", not under "MG".
struct Gun { float weight = 1; bool strong = false, placed = false; wound::Way way = wound::Bullet; };  // placed: where it hit is a place of the standing pose
constexpr struct { const char *group, *category; Gun gun; } kGuns[] = {
    {"GROUP_PISTOL", "Pistols", {1.f, false}}, {"GROUP_REVOLVER", "Revolvers", {1.5f, true}}, {"GROUP_SMG", "SMGs", {0.9f, false}},
    {"GROUP_RIFLE", "Assault Rifles", {1.6f, true}}, {"GROUP_REPEATER", "Rifles", {1.8f, true}}, {"GROUP_MG", "Machine Guns", {1.7f, true}},
    {"GROUP_HEAVY", "Machine Guns", {1.7f, true}},
    {"GROUP_SHOTGUN", "Shotguns", {0.5f, true}}, {"GROUP_SNIPER", "Sniper Rifles", {4.f, true}}};
Gun gunOf(uint64_t shooter, double now) {
    static uint64_t last = 0;
    static double at = -1;
    static Gun gun;
    if (shooter == last && now - at < 0.5) return gun;
    last = shooter;
    at = now;
    gun = {1, g_opens == kEveryGun};
    const Ped p = shooter == metaped::pedObject(game::me()) ? game::me() : pedOf(shooter);
    alignas(16) uint32_t w[4] = {};
    if (game::exists(p)) vh::invoke<uint64_t>(0x465FE2ABC5781BB4ull, p, w, 0, FALSE);  // GET_CURRENT_PED_WEAPON(ped, Hash*, int, bool)
    const uint32_t group = w[0] ? uint32_t(WEAPON::GET_WEAPONTYPE_GROUP(w[0])) : 0;
    const char* category = weapons::category(w[0]);
    for (const auto& e : kGuns)
        if (util::joaat(e.group) == group || !strcmp(e.category, category)) gun = {e.gun.weight, e.gun.strong || g_opens == kEveryGun};
    static std::vector<uint32_t> told;
    if (told.size() < 40 && std::find(told.begin(), told.end(), w[0]) == told.end()) {
        told.push_back(w[0]);
        util::log("wounds: shot by %s (%016llX, you %016llX) with %08X, group %08X, \"%s\": %.1f a hit%s", p == game::me() ? "you" : game::exists(p) ? "somebody" : "nobody known", (unsigned long long)shooter,
                  (unsigned long long)metaped::pedObject(game::me()), w[0], group, category, gun.weight, gun.strong ? ", opens" : "");
    }
    return gun;
}

// ---- the renderer's number on somebody ------------------------------------------------------------
bool mark(Person& x) {
    uint32_t ecs = 0, now = 0;
    const uint32_t want = kMark + uint32_t(x.slot);
    if (!rd(uintptr_t(x.obj) + kEcs, ecs)) return false;
    const uintptr_t c = componentOf(ecs);
    if (!c || !rd(c + kValue, now)) return false;
    x.comp = c;
    if (now == want) return true;
    if ((now & 0xFFFFFF00u) != kMark) {
        float is = 0;
        memcpy(&is, &now, sizeof is);
        if (!(is >= 1.f && is <= 2.5f)) {  // not what people have (1.6, some 1.5): something of the game's own, left alone
            static int told = 0;
            if (told++ < 3) util::log("wounds: a person's value is %08X: left alone", now);
            return false;
        }
        x.plain = now;
    }
    return put(c + kValue, want);
}
void unmark(Person& x) {
    uint32_t now = 0;
    if (x.comp && rd(x.comp + kValue, now) && now == kMark + uint32_t(x.slot)) put(x.comp + kValue, x.plain);
}
// Somebody's wounds for the game's programs.
void tell(const Person& x) {
    const wound::Packed p = wound::packed(x.body, g_after);
    goreskin::set(x.obj, p.words, p.n);
}
void sendTable(double now) {
    if (how() != kTheLayer) {
        g_dirty = false;
        if (how() == kTheGame)
            for (const Person& x : g_people) tell(x);
        return;
    }
    std::vector<wound::Row> rows;
    for (const Person& x : g_people) rows.push_back({x.slot, x.body.dents(g_after)});
    const std::vector<uint8_t> t = wound::table(rows);
    if (hand(t.data(), unsigned(t.size())) == 1) g_dirty = false;
    else {
        static double told = -100;
        if (now - told > 10) told = now, util::log("wounds: the renderer refused the table (%d bytes)", int(t.size()));
    }
}

// ---- what's inside ---------------------------------------------------------------------------------
// The game's own: the pieces of brain, muscle and bone a head or a limb of its people bursts into (gibs.cpp), a kidney from
// its missions, and a cut of fish that looks like guts. piece: what a gibs::kObject becomes, -1 an object as it is.
// middle: in the model's own metres.
struct Stuff { const char* model; int piece; Vec middle; float size; };
constexpr Stuff kStuff[wound::kOrgans] = {
    {gibs::kObject, gibs::BrainLarge, {-0.006f, -0.095f, 0.014f}, 0.068f},
    {gibs::kObject, gibs::BrainSmall, {-0.038f, -0.015f, 0.043f}, 0.070f},
    {gibs::kObject, gibs::BrainFolded, {0.f, -0.075f, 0.035f}, 0.115f},
    {"cvar_am_kidney_01a", -1, {-0.019f, 0.014f, 0.023f}, 0.52f},
    {gibs::kObject, gibs::Muscle, {-0.135f, -0.200f, -0.010f}, 0.120f},
    {"prop_am_ld_mission_eco_fish_chunk_01a", -1, {-0.005f, 0.001f, 0.018f}, 0.62f},
    {gibs::kObject, gibs::BoneShort, {0.030f, -0.410f, -0.035f}, 0.085f},
    {gibs::kObject, gibs::GutsBelly, {}, 1.f},  // (ours, made for a wound as it is)
    {gibs::kObject, gibs::GutsB, {}, 1.f},
    {gibs::kObject, gibs::GutsC, {}, 1.f},
    {gibs::kObject, gibs::GutsFewA, {}, 1.f},
    {gibs::kObject, gibs::GutsFewB, {}, 1.f},
    {gibs::kObject, gibs::GutsPeekA, {}, 1.f},
    {gibs::kObject, gibs::GutsPeekB, {}, 1.f},
    {gibs::kObject, gibs::GutsSwing0, {}, 1.f},
    {gibs::kObject, gibs::GutsSwing1, {}, 1.f},
    {gibs::kObject, gibs::GutsSwing2, {}, 1.f},
    {gibs::kObject, gibs::GutsTorn0, {}, 1.f},
    {gibs::kObject, gibs::GutsTorn1, {}, 1.f},
    {gibs::kObject, gibs::GutsTorn2, {}, 1.f},
    {gibs::kObject, gibs::GutsRimT, {}, 1.f},
    {gibs::kObject, gibs::GutsRimS, {}, 1.f},
    {gibs::kObject, gibs::GutsRimB, {}, 1.f}};

// A wound's own directions (right, up and out of the body, seen from outside) in the bone it's on, as the skin or the clothes carry them
// now: longer than 1 on somebody fat, where they are stretched, and so is the wound.
struct Frame {
    Vec right, up, out, root;
    Frame(const Person& x, size_t hole) : Frame(x, x.holes[hole], x.holes[hole].patch, x.body.wounds[hole].at, x.body.wounds[hole].in) {}
    Frame(const Person& x, const Hole& h, const bodyshape::Patch& patch, Vec place, Vec in) {
        const Vec o = in * -1.f, u = wound::unit(Vec{0, 0, 1} - o * o.z, Vec{0, 1, 0}), r = wound::cross(u, o);
        const Vec at[4] = {place, place + r * 0.05f, place + u * 0.05f, place - o * 0.05f};
        Vec now[4];
        if (bodyshape::bodyPatch(x.obj, h.bone, patch, place, in, now)) root = now[0], right = now[1], up = now[2], out = wound::unit(wound::cross(right, up), h.turn(o));
        else if (bodyshape::bodySkin(x.obj, h.bone, o, at, 4, now)) root = now[0], right = (now[1] - now[0]) * 20.f, up = (now[2] - now[0]) * 20.f, out = (now[0] - now[3]) * 20.f;
        else root = h.toBone(place), right = h.turn(r), up = h.turn(u), out = h.turn(o);
    }
    Vec at(float x, float y, float z) const { return root + right * x + up * y + out * z; }
    // Of length 1 and at right angles, for turning something; and how much bigger the wound is than on somebody slim, in steps.
    Frame straight() const {
        Frame f = *this;
        f.out = wound::unit(out, {0, 0, 1}), f.up = wound::unit(up - f.out * wound::dot(up, f.out), {0, 1, 0}), f.right = wound::cross(f.up, f.out);
        return f;
    }
    float size() const {
        const float s = (wound::length(right) + wound::length(up)) * 0.5f;
        return s < 1.08f ? 1.f : s < 1.22f ? 1.15f : s < 1.4f ? 1.3f : 1.5f;
    }
};
// How to turn something so that its axes point these ways (radians; x pitch, y roll, z yaw: the game's order 2).
Vector3 turned(Vec x, Vec y, Vec z) { return Vector3{std::asin(std::min(1.f, std::max(-1.f, y.z))), std::atan2(-x.z, z.z), std::atan2(-y.x, y.y)}; }

// Puts one of a wound's lumps where it belongs: `f` the wound's directions now. What's inside fills the hole to the brim, no less and no more.
constexpr float kBrim = 0.015f;  // how far under the wound's place wound::fill has the lumps' upper sides
bool attach(const Object& o, const Person& x, size_t hole, const wound::Lump& l, const Frame& f, bool again = false) {
    const Stuff& s = kStuff[l.what];
    const Frame g = f.straight();
    const int step = x.body.wounds[hole].step;
    const float all = l.what >= wound::Bowels || step >= wound::kAllOfIt ? 1.f : step == 2 ? 0.7f : 0.5f, size = s.size * x.holes[hole].size * all * l.size;
    const float k = 0.0174532925f, cx = std::cos(l.pitch * k), sx = std::sin(l.pitch * k), cy = std::cos(l.roll * k), sy = std::sin(l.roll * k), cz = std::cos(l.turn * k), sz = std::sin(l.turn * k);
    const float t[3][3] = {{cz * cy - sz * sx * sy, -sz * cx, cz * sy + sz * sx * cy}, {sz * cy + cz * sx * sy, cz * cx, sz * sy - cz * sx * cy}, {-cx * sy, sx, cx * cy}};
    Vec m[3];  // its axes in the bone
    for (int j = 0; j < 3; ++j) m[j] = g.right * t[0][j] + g.up * t[1][j] + g.out * t[2][j];
    Vec edge;
    if (l.edge >= 0) {  // this one lies on the clothes where it is, and faces the way they do there
        const Hole::Edge& e = x.holes[hole].edges[l.edge];
        const Frame there(x, x.holes[hole], e.patch, e.at, x.body.wounds[hole].in);
        const Vec faces = there.straight().out, away = g.right * wound::kEdge[l.edge].x + g.up * wound::kEdge[l.edge].y;
        m[2] = wound::dot(faces, g.out) > 0.5f ? faces : g.out;
        m[1] = wound::unit(away - m[2] * wound::dot(away, m[2]), g.up), m[0] = wound::cross(m[1], m[2]);
        // As far from the middle as what is in there reaches, however the clothes are stretched: along them.
        const float far_ = wound::kStep[step].r * x.holes[hole].size * (step >= wound::kAllOfIt ? 0.94f : 1.f) * e.reach - wound::dot(there.root - f.root, away);
        edge = there.root + m[1] * (std::min(0.05f, std::max(-0.05f, far_)) / std::max(0.5f, wound::dot(m[1], away))) + m[2] * (0.003f + 0.008f * (1 - l.size));  // (small ones are thin: they lie higher, or loose clothes hide them)
    }
    const float most = x.holes[hole].size * 1.15f;  // a back that bends is stretched: they stay together
    const auto close = [most](Vec way) { return std::min(1.f, most / std::max(0.1f, wound::length(way))); };
    const float deep = l.what >= wound::Bowels ? l.deep : l.deep + (x.holes[hole].size * all - 1) * 0.024f - kBrim;  // (bigger ones are thicker: their upper sides stay where they are)
    const Vec mid = s.middle * size, p = l.edge >= 0 ? edge : f.root + f.right * (l.x * all * close(f.right)) + f.up * (l.y * all * close(f.up)) - g.out * deep - (m[0] * mid.x + m[1] * mid.y + m[2] * mid.z);
    if (!again) {
        if (!objsize::set(o, size)) return false;
        ENTITY::SET_ENTITY_COLLISION(o, FALSE, FALSE, FALSE);
    }
    ENTITY::ATTACH_ENTITY_TO_ENTITY(o, x.ped, x.holes[hole].bone, Vector3{p.x, p.y, p.z}, turned(m[0], m[1], m[2]), FALSE, FALSE, FALSE, FALSE, 2);
    return ENTITY::IS_ENTITY_ATTACHED(o) != FALSE;
}
bool attached(const Object& o, const Person& x, size_t hole, Vec p, Vec right, Vec up, Vec out) {  // the same for what is worked out already
    ENTITY::ATTACH_ENTITY_TO_ENTITY(o, x.ped, x.holes[hole].bone, Vector3{p.x, p.y, p.z}, turned(right, up, out), FALSE, FALSE, FALSE, FALSE, 2);
    return ENTITY::IS_ENTITY_ATTACHED(o) != FALSE;
}
// Flesh and blood fly out of a wound: what the game shows when a limb is blown off, on the bone the wound is on. At its own
// size its biggest piece is a stump as long as a hand, so it's a small one, and three of them when a wound opens.
void spray(Person& x, size_t hole, bool opened, double now) {
    if (!g_spray || !gibs::ready() || (!opened && now < x.holes[hole].sprayAt + 0.12)) return;
    x.holes[hole].sprayAt = now;
    const Frame f(x, hole), g = f.straight();
    static const int limb = int(util::joaat("blood_dismemberment_limb")), head = int(util::joaat("blood_dismemberment_head"));
    const auto start = [&](int effect, Vec p, float size) {
        gibs::use();
        vh::invoke<int>(0x57CE79C1E5D77DA6ull, effect, x.ped, x.holes[hole].bone, Vector3{p.x, p.y, p.z}, turned(g.out, g.right, g.up), size, FALSE, FALSE, FALSE, FALSE, 0);  // once, on a ped's bone
    };
    start(limb, f.at(0, 0, -0.02f), 0.28f);
    if (opened) start(limb, f.at(0.035f, 0.02f, -0.02f), 0.25f), start(limb, f.at(-0.03f, -0.03f, -0.02f), 0.25f);
    if (opened || (x.body.wounds[hole].open && now >= x.stainAt)) {  // it paints the clothes around it red
        x.stainAt = now + 1.5;
        start(head, f.at(0, 0, 0.02f), opened ? 0.9f : 0.6f);
    }
}
Person* find(uint64_t obj) {
    for (Person& x : g_people)
        if (x.obj == obj) return &x;
    return nullptr;
}

// ---- flesh that stays ------------------------------------------------------------------------------
// half: from a piece's middle to its underside, in the model's own metres.
struct Meat { int piece; Vec middle; float half, size; };  // piece: -1 the object as it is, meat
constexpr Meat kMeat[] = {
    {gibs::BrainLarge, {-0.006f, -0.095f, 0.014f}, 0.39f, 0.070f}, {gibs::BrainSmall, {-0.038f, -0.015f, 0.043f}, 0.35f, 0.072f},
    {gibs::BrainFolded, {-0.001f, -0.075f, 0.039f}, 0.155f, 0.125f}, {gibs::Muscle, {-0.134f, -0.196f, -0.009f}, 0.12f, 0.180f},
    {gibs::BoneShort, {0.029f, -0.411f, -0.035f}, 0.17f, 0.080f}, {gibs::GutsThin, {0.001f, -0.164f, -0.002f}, 0.041f, 0.48f}, {gibs::GutsThick, {-0.007f, -0.137f, -0.014f}, 0.063f, 0.42f}, {-1, {-0.1685f, -0.1275f, 0.0455f}, 0.1965f, 0.130f}};
enum Burst { kHit, kOpened, kAgain, kLimb, kHead, kLimbShotSmall, kLimbShot, kLimbShotBig };
const char* const kBursts[] = {"f", "ggbmmfffo", "gmf", "mmfffo", "bbbbooffff",
    "mmmmmffffffffooooo",                     // detached hand/foot: 18 pieces (5 muscle, 8 flesh, 5 bone)
    "mmmmmmmmffffffffffffffoooooooo",         // detached forearm/calf: 30 pieces (8 muscle, 14 flesh, 8 bone)
    "mmmmmmmmmmmmfffffffffffffffffffffoooooooooooo"};  // detached upper arm/thigh: 45 pieces (12 muscle, 21 flesh, 12 bone)
struct Piece {
    Object o;
    int what = 0, tries = 0;
    float size = 0, t = 0;  // t: seconds on its way
    wound::Flight way;
    Vec up{0, 0, 1};        // the ground's, where it lands
    float plain = 0;        // how high the floor is around where it came from
    bool worn = false, lies = false;
    double since = 0, lookAt = 0;  // when it landed first
};
std::vector<Piece> g_flesh;
struct Fall { Vec at, out; Ped from; uint32_t seed; Burst kind; float scale = 1.f; };
std::vector<Fall> g_falls;    // to be made, by the worker
bool g_falling = false;       // a job is making some
int g_era = 0;                // everything was cleared: what a job still makes isn't wanted
uint32_t g_seeds = 1;

// Who was hit in the head, an arm or a leg lately, and how much.
constexpr int kLimbs = 15;
struct Struck {
    uint64_t obj = 0;
    Ped ped;
    float hits[kLimbs] = {}, strong[kLimbs] = {};  // in pistol hits
    double at = 0, headAt = -100, neckAt = -100, lookAt = 0;  // (hits on the head and on the neck)
    bool headless = false;
    Vec head, out;  // where the head was hit last, and which way that faces
};
std::vector<Struck> g_struck;

void burst(const Ped& p, Vec at, Vec out, Burst kind) {
    if (!g_spray || g_stays <= 0 || g_falls.size() >= 32) return;
    if (PED::IS_PED_IN_ANY_VEHICLE(p, FALSE, FALSE, FALSE) || ENTITY::IS_ENTITY_IN_WATER(p)) return;
    g_falls.push_back({at, out, p, g_seeds += 16, kind, 1.f});
}
}  // namespace
void burstDetached(const Ped& p, Vec at, Vec out, int tier, float scale) {
    if (!g_spray || g_stays <= 0 || g_falls.size() >= 32) return;
    if (PED::IS_PED_IN_ANY_VEHICLE(p, FALSE, FALSE, FALSE) || ENTITY::IS_ENTITY_IN_WATER(p)) return;
    // A valid entity for the shape-test exclusion: passing an empty entity into the
    // engine shape test can fault later (0xC0000005 at 0x3C). The player is always valid here.
    const Ped keep = game::me();
    if (!keep.valid()) return;
    const Burst kind = tier <= 0 ? kLimbShotSmall : tier == 1 ? kLimbShot : kLimbShotBig;
    g_falls.push_back({at, out, keep, g_seeds += 16, kind, scale});
}
// The ground under a place, and which way it faces.
bool ground(Vec at, float* z, Vec* up) {
    alignas(16) float found[4] = {}, normal[4] = {};
    if (!MISC::GET_GROUND_Z_AND_NORMAL_FOR_3D_COORD(Vector3{at.x, at.y, at.z}, reinterpret_cast<Any>(found), reinterpret_cast<Any>(normal)) || !std::isfinite(found[0])) return false;
    *z = found[0];
    const Vec n{normal[0], normal[1], normal[2]};
    *up = n.z > 0.5f && std::fabs(wound::length(n) - 1.f) < 0.05f ? n : Vec{0, 0, 1};
    return true;
}
// The floor around a place: what most of it is as low as.
float floorNear(Vec at, float from) {
    float z = 0, all[9];
    Vec up;
    int n = 0;
    for (int i = 0; i < 9; ++i) {
        const float a = float(i) * 0.7853982f, r = i < 8 ? 0.7f : 0.f;
        if (ground({at.x + std::cos(a) * r, at.y + std::sin(a) * r, from}, &z, &up)) all[n++] = z;
    }
    if (!n) return -1e9f;
    std::sort(all, all + n);
    return all[n / 3];
}
// The ground where something comes to lie, asked for from the height `from`. What the game answers is the map's own shape for that, and around the foot of a lamp post
// or a machine that belongs to the map it stands out further than anybody can see (steps of 8, 19 and 30 cm around a traffic light): what lies there hangs in the air.
// So where it isn't as high as the floor it comes from (`near`, at `level`; a slope apart), it has to be as high nearly all around, or `at` goes to the nearest place
// beside it that is lower. Each question costs 16 microseconds.
bool floorAt(Vec* at, float from, Vec near_, float level, float* z, Vec* up) {
    if (!ground({at->x, at->y, from}, z, up)) return false;
    const float tilt = std::sqrt(std::max(0.f, 1 - up->z * up->z)) / std::max(0.5f, up->z);  // (an edge looks steep: that's no slope)
    if (up->z > 0.93f && std::fabs(*z - level) < 0.05f + 1.2f * tilt * std::hypot(at->x - near_.x, at->y - near_.y)) return true;
    struct Spot { Vec at, up; };
    for (int turn = 0; turn < 4; ++turn) {
        Spot all[8];
        int n = 0, high = 0;
        float low = *z;
        for (int i = 0; i < 8; ++i) {
            const float a = float(i) * 0.7853982f, r = i & 1 ? 0.42f : 0.25f;
            Spot s{{at->x + std::cos(a) * r, at->y + std::sin(a) * r, 0}, {}};
            if (!ground({s.at.x, s.at.y, from}, &s.at.z, &s.up)) continue;
            high += s.at.z > *z - 0.05f, low = std::min(low, s.at.z);
            all[n++] = s;
        }
        if (low > *z - 0.05f || high >= 7) break;
        const Spot* to = nullptr;
        for (int i = 0; i < n && !to; ++i)
            if (all[i].at.z < low + 0.03f) to = &all[i];
        at->x = to->at.x, at->y = to->at.y, *z = to->at.z, *up = to->up;
    }
    return true;
}
// How much of the way from one place to another is free of walls, cars and things: 1 all of it.
float freeWay(Vec from, Vec to, const Entity& but) {
    const int h = SHAPETEST::START_EXPENSIVE_SYNCHRONOUS_SHAPE_TEST_LOS_PROBE(Vector3{from.x, from.y, from.z}, Vector3{to.x, to.y, to.z}, 1 | 2 | 16, but, 7);
    alignas(16) uint64_t hit[2] = {}, end[2] = {}, normal[2] = {}, ent[2] = {};
    if (vh::invoke<uint32_t>(0xAEF704E212175383ull, h, hit, end, normal, ent, FALSE) != 2 || !(hit[0] & 0xFF)) return 1.f;  // GET_SHAPE_TEST_RESULT
    float at[3];
    memcpy(at, end, sizeof at);
    const float whole = wound::length(to - from), there = wound::length(Vec{at[0], at[1], at[2]} - from);
    return std::isfinite(there) && whole > 0.01f ? std::max(0.f, std::min(1.f, (there - 0.14f) / whole)) : 1.f;
}
bool inWater(Vec at) {
    alignas(16) float level[4] = {};
    return WATER::GET_WATER_HEIGHT(Vector3{at.x, at.y, at.z + 1.f}, reinterpret_cast<Any>(level)) && level[0] > at.z + 0.1f && level[0] < at.z + 4.f;
}
namespace {
// Where it lands. False: nowhere near, or in water.
bool aim(Piece& p, Vec from, Vec out, const Entity& of, float plain, uint32_t seed) {  // plain: how high the floor is around there
    const float rest = kMeat[p.what].half * p.size * 0.7f;  // it sinks into the grass a little
    float z = 0;
    p.plain = plain;
    if (!ground({from.x, from.y, from.z + 0.3f}, &z, &p.up) || from.z - z > 5.f) return false;
    from.z = std::max(from.z, z + rest + 0.05f);
    p.way = wound::fly(seed, from, out);
    if (!p.way.land(z + rest)) return false;
    const float way = freeWay(from, p.way.at(p.way.ends) + Vec{0, 0, 0.15f}, of);
    p.way.v.x *= way, p.way.v.y *= way;
    for (int i = 0; i < 2; ++i) {  // the ground there may be higher or lower than under the wound
        const Vec there = p.way.at(p.way.ends);
        Vec to = there;
        if (!floorAt(&to, from.z + 0.3f, from, plain, &z, &p.up) || from.z - z > 6.f || !p.way.land(z + rest)) return false;
        if (to.x != there.x || to.y != there.y) p.way.v.x = (to.x - from.x) / p.way.ends, p.way.v.y = (to.y - from.y) / p.way.ends;
    }
    float water = 0;
    alignas(16) float level[4] = {};
    if (WATER::GET_WATER_HEIGHT(Vector3{from.x, from.y, from.z}, reinterpret_cast<Any>(level))) water = level[0];
    return !(water > z + 0.05f && water < from.z + 3.f);
}
void place(const Piece& p) {
    const Meat& m = kMeat[p.what];
    const float t = std::min(p.t, p.way.ends);
    Vec a[3];
    wound::lie(p.way, p.up, p.way.ends - t, a);
    const Vec at = p.way.at(t) - (a[0] * m.middle.x + a[1] * m.middle.y + a[2] * m.middle.z) * p.size;
    ENTITY::SET_ENTITY_COORDS_NO_OFFSET(p.o, Vector3{at.x, at.y, at.z}, FALSE, FALSE, FALSE, -1.0f);
    ENTITY::SET_ENTITY_ROTATION(p.o, turned(a[0], a[1], a[2]), 2, TRUE);
}
}  // namespace
int spare() { return places::left(); }
namespace {
// Of the places for such objects, those that stay the game's own.
int kept() { return std::max(60, places::most() / 8); }
// How many pieces may lie about now: what's inside people has its places already.
size_t room() { return size_t(std::max(0, std::min(g_mostFlesh, int(g_flesh.size()) + spare() - kept()))); }
// Makes what falls out of one wound (worker fiber), under the ground until it looks as it should.
void drop(const Fall& f) {
    const uint64_t key = util::modelKey(gibs::kObject);
    const int era = g_era;
    if (!game::loadModel(key, 5000)) return;
    wound::Dice dice(f.seed);
    std::vector<Piece> all;
    const bool real = gibs::guts();
    const float level = floorNear(f.at, f.at.z + 0.3f);
    for (const char* c = kBursts[f.kind]; *c; ++c) {
        Piece p;
        p.what = *c == 'g' && real ? 5 + int(dice.roll() * 2) : *c == 'b' || *c == 'g' ? int(dice.roll() * 3) : *c == 'm' ? 3 : *c == 'o' ? 4 : 7;
        p.size = kMeat[p.what].size * (0.8f + 0.2f * float(int(dice.roll() * 3)));  // three sizes of each: every size keeps a little memory for good
        if (f.kind >= kLimbShotSmall) p.size *= f.scale;  // limb-shot chunks scale with the limb tier/size
        if (aim(p, f.at, f.out, f.from, level, f.seed + uint32_t(c - kBursts[f.kind]) + 1)) all.push_back(p);
    }
    std::vector<Object> made;
    all.resize(size_t(std::max(0, std::min(int(all.size()), spare() - kept() / 2))));
    if (!all.empty() && era == g_era) game::createObjects(std::vector<uint64_t>(all.size(), key), Vector3{f.at.x, f.at.y, f.at.z - 4.f}, &made);
    for (size_t i = 0; i < made.size(); ++i) {
        if (!made[i].valid()) continue;
        if (era != g_era || !objsize::set(made[i], all[i].size)) {
            game::deleteEntity(made[i]);
            continue;
        }
        const size_t most = room();  // 0 when what's inside people needs all there is
        while (!g_flesh.empty() && g_flesh.size() >= most) {
            game::deleteEntity(g_flesh.front().o);
            g_flesh.erase(g_flesh.begin());
        }
        if (g_flesh.size() >= most) {
            game::deleteEntity(made[i]);
            continue;
        }
        ENTITY::SET_ENTITY_COLLISION(made[i], FALSE, FALSE, FALSE);
        all[i].o = made[i];
        g_flesh.push_back(all[i]);
    }
    game::releaseModel(key);
}
void flesh(double now) {
    if (!g_falls.empty() && !g_falling && jobs::queued() <= 1) {
        const Fall f = g_falls.front();
        g_falls.erase(g_falls.begin());
        g_falling = true;
        if (!jobs::post("Enhanced Gore", [f] { drop(f); g_falling = false; })) g_falling = false;
    }
    if (g_flesh.empty()) return;
    if (g_flesh.size() > room()) {
        game::deleteEntity(g_flesh.front().o);
        g_flesh.erase(g_flesh.begin());
        return;
    }
    const float dt = std::min(0.1f, std::max(0.f, MISC::GET_FRAME_TIME()));
    for (size_t i = g_flesh.size(); i-- > 0;) {
        Piece& p = g_flesh[i];
        if (p.lies) {
            if (now < p.lookAt) continue;
            p.lookAt = now + std::max(1.0, double(g_flesh.size()) / 160) + 0.03 * double(i % 16);  // some 160 of them a second, however many there are
            if (now - p.since < g_stays && game::exists(p.o) && game::dist(game::coords(p.o), game::coords(game::me())) < kFar) {
                // What it fell on may have gone since (a car, somebody): then it falls on.
                const Vec at = p.way.at(p.way.ends);
                const float rest = kMeat[p.what].half * p.size * 0.7f;
                float z = 0;
                Vec up;
                wound::Flight on;
                on.from = at, on.yaw = p.way.yaw;
                if (ground({at.x, at.y, at.z + 0.2f}, &z, &up) && at.z - z - rest > 0.05f && at.z - z < 12.f && on.land(z + rest)) p.way = on, p.up = up, p.t = 0, p.lies = false;
                continue;
            }
            game::deleteEntity(p.o);
            g_flesh.erase(g_flesh.begin() + long(i));
        } else if (!p.worn) {  // what draws an object may be there a frame or two after it
            p.worn = kMeat[p.what].piece < 0 || gibs::wear(p.o, gibs::Piece(kMeat[p.what].piece)) || ++p.tries > 20;
        } else {
            p.t += dt;
            place(p);
            if (p.t >= p.way.ends) {
                p.lies = true, p.since = p.since ? p.since : now, p.lookAt = now + 1;
                static int told = 0;
                const Vec at = p.way.at(p.way.ends);
                if (at.z - p.plain > 0.3f && p.up.z > 0.93f && told < 12) ++told, util::log("wounds: flesh lies %.2f m over the floor at %.1f %.1f %.1f", at.z - p.plain, at.x, at.y, at.z);
            }
        }
    }
}
#endif
void clean() {
#if defined(_WIN32) && defined(_MSC_VER)
    ++g_era;
    g_falls.clear();
    g_struck.clear();
    for (Piece& p : g_flesh)
        if (p.o.valid() && game::exists(p.o)) game::deleteEntity(p.o);
    g_flesh.clear();
#endif
}
void undress(Hole& h) {
    for (Object& o : h.inside) {
        if (o.valid() && game::exists(o)) game::deleteEntity(o);
        o = Object{};
    }
    h.dressed = false, h.shown = 0, h.rope.n = 0, h.known = h.lies = false;
}
void undress(Person& x) {
    for (Hole& h : x.holes) undress(h);
}
#if defined(_WIN32) && defined(_MSC_VER)
bool g_dressing = false;  // a job is making what's inside somebody
// The wound's objects (worker fiber: a model has to load first, and by then the person may be gone).
void dress(uint64_t obj, int serial, size_t hole) {
    const auto still = [&]() -> Person* {
        Person* x = g_inside != kNothing ? find(obj) : nullptr;
        return x && x->serial == serial && x->holes[hole].dressed && game::exists(x->ped) ? x : nullptr;
    };
    Person* x = still();
    if (!x) return;
    wound::Lump all[wound::kLumps];
    int n = 0;
    for (const double until = util::now() + 3; !gibs::guts() && gibs::makingGuts() && util::now() < until;) WAIT(0);
    if (!(x = still())) return;
    const wound::Wound& w = x->body.wounds[hole];
    const int step = w.step;
    const bool ours = gibs::guts() && g_inside == kEverything;
    n = wound::fill(uint32_t(serial) * 8 + uint32_t(hole), g_inside == kEverything, x->holes[hole].high > wound::kChest, all, ours, !w.back(), {step, w.loop});
    for (int k = 0; ours && k < wound::kEdges; ++k) all[n++] = wound::edge(k, step);
    // One that shows more now: what is in it already turns into what belongs there, in one frame; only what is new is made.
    Object old[wound::kLumps];
    std::swap(old, x->holes[hole].inside);
    const auto drop = [&old](int from) {
        for (int i = from; i < wound::kLumps; ++i)
            if (old[i].valid() && game::exists(old[i])) game::deleteEntity(old[i]);
    };
    if (x->holes[hole].shown && ours && old[0].valid() && game::exists(old[0])) {
        Hole& h = x->holes[hole];
        const Frame f(*x, hole);
        h.size = f.size();
        for (int i = 0; i < n; ++i) {
            if (!old[i].valid() || !game::exists(old[i]) || !gibs::wear(old[i], gibs::Piece(kStuff[all[i].what].piece))) continue;
            h.lumps[i] = all[i];
            if (attach(old[i], *x, hole, all[i], f)) h.inside[i] = old[i], old[i] = Object{};
        }
        h.put[0] = f.root, h.put[1] = f.straight().out;
    }
    drop(0);
    x->holes[hole].shown = step;
    bool have[wound::kLumps];
    for (int i = 0; i < wound::kLumps; ++i) have[i] = x->holes[hole].inside[i].valid();
    std::vector<uint64_t> keys;
    for (int i = 0; i < n; ++i) {
        const uint64_t key = util::modelKey(kStuff[all[i].what].model);
        if (!have[i] && std::find(keys.begin(), keys.end(), key) == keys.end() && game::loadModel(key, 5000)) keys.push_back(key);
    }
    for (const double until = util::now() + 5; !gibs::ready() && util::now() < until;) WAIT(0);
    if ((x = still()) && spare() > n + 10) {
        Vector3 at = game::coords(x->ped);
        at.z -= 2.f;  // under the ground until they're attached
        std::vector<uint64_t> want;
        std::vector<int> which;
        for (int i = 0; i < n; ++i) {
            const uint64_t key = util::modelKey(kStuff[all[i].what].model);
            if (!have[i] && std::find(keys.begin(), keys.end(), key) != keys.end()) want.push_back(key), which.push_back(i);
        }
        std::vector<Object> made;
        if (!want.empty()) game::createObjects(want, at, &made);  // all at once: one by one it took half a second, and people wait their turn
        if ((x = still())) {
            Hole& h = x->holes[hole];
            std::copy(std::begin(all), std::end(all), std::begin(h.lumps));
            const Frame f(*x, hole);
            h.size = f.size(), h.put[0] = f.root, h.put[1] = f.straight().out, h.putAt = util::now(), h.rope.n = 0, h.known = h.lies = false;
        }
        for (size_t k = 0; k < made.size(); ++k) {
            if (!made[k].valid()) continue;
            if (!(x = still()) || !attach(made[k], *x, hole, all[which[k]], Frame(*x, hole))) {
                static int told = 0;
                if (x && told++ < 5) util::log("wounds: %s didn't go into a wound", kStuff[all[which[k]].what].model);
                game::deleteEntity(made[k]);
            } else {
                x->holes[hole].inside[which[k]] = made[k];
            }
        }
    }
    for (uint64_t key : keys) game::releaseModel(key);
    // What draws an object may be there a frame or two after it.
    for (int tries = 0, left = 1; left && tries < 60 && (x = still()); ++tries, WAIT(0)) {
        left = 0;
        for (int i = 0; i < n; ++i)
            if (kStuff[all[i].what].piece >= 0 && x->holes[hole].inside[i].valid() && !gibs::wear(x->holes[hole].inside[i], gibs::Piece(kStuff[all[i].what].piece))) ++left;
    }
}
void keepFrame(Hole& h, const Frame& f) {
    const Frame g = f.straight();
    h.put[0] = f.root, h.put[1] = g.out, h.root = f.root, h.right = g.right, h.up = g.up, h.out = g.out;
}
// Skin and clothes move on their own when somebody bends, falls or lies there: what's inside goes along, one wound a frame. (What swings is swing()'s.)
void settle(double now) {
    int looked = 0;
    for (Person& x : g_people)
        for (size_t i = 0; i < x.holes.size() && looked < 3; ++i) {
            Hole& h = x.holes[i];
            const bool some = std::any_of(std::begin(h.inside), std::end(h.inside), [](const Object& o) { return o.valid(); });
            if (!h.dressed || !some || now < h.putAt + 0.05 || !game::exists(x.ped)) continue;
            const Frame f(x, i);
            const Vec out = f.straight().out;
            ++looked, h.putAt = now;
            for (int k = 0; k < wound::kLumps; ++k) {  // the clothes beside it move on their own: what lies on them goes along
                if (h.lumps[k].edge < 0 || !h.inside[k].valid() || !game::exists(h.inside[k])) continue;
                Hole::Edge& e = h.edges[h.lumps[k].edge];
                const Frame there(x, h, e.patch, e.at, x.body.wounds[i].in);
                const Vec faces = there.straight().out;
                if (wound::length(there.root - e.put) < 0.002f && wound::dot(faces, e.out) > 0.997f) continue;
                e.put = there.root, e.out = faces;
                attach(h.inside[k], x, i, h.lumps[k], f, true);
            }
            if (wound::length(f.root - h.put[0]) < 0.005f && wound::dot(out, h.put[1]) > 0.985f) continue;
            keepFrame(h, f);
            for (int k = 0; k < wound::kLumps; ++k)
                if (h.inside[k].valid() && game::exists(h.inside[k]) && !(h.rope.n && wound::hangs(h.lumps[k].what))) attach(h.inside[k], x, i, h.lumps[k], f, true);
            return;
        }
}
// Whoever is down or dead: what hangs out of them lies along their clothes, towards the legs, and goes where those go. Nothing swings.
// (As a rope it stood up in the air: a belly is round.)
void lay(Person& x, size_t i, int points, double now) {
    Hole& h = x.holes[i];
    const wound::Wound& w = x.body.wounds[i];
    const wound::Lump& l = h.lumps[1];
    const Vec o = w.in * -1.f, u = wound::unit(Vec{0, 0, 1} - o * o.z, Vec{0, 1, 0}), r = wound::cross(u, o);
    const float slant = l.turn * 0.0174532925f;
    if (!h.known) {
        h.known = true;
        float far_ = 0;
        for (int k = 0; k < points; ++k) {
            if (k) far_ += h.rope.length[k];
            const Vec even = w.at + r * (l.x * h.size + std::sin(slant) * far_) + u * (l.y * h.size - std::cos(slant) * far_);
            h.under[k].at = even;
            if (!bodyshape::bodyCover(x.obj, &h.under[k].at, w.in, &h.under[k].patch)) h.under[k].at = even, h.under[k].patch = {};
        }
    }
    const float thick = l.what == wound::Torn0 ? 0.016f : 0.012f;
    const Frame f(x, i), g = f.straight();
    Vec place[wound::Rope::kMost], faces[wound::Rope::kMost], p[wound::Rope::kMost];
    for (int k = 0; k < points; ++k) {
        const Frame there(x, h, h.under[k].patch, h.under[k].at, w.in);
        const Vec out = there.straight().out;
        faces[k] = wound::dot(out, g.out) > 0.2f ? out : g.out;
        place[k] = there.root + faces[k] * (k ? thick : 0.005f);
    }
    wound::lay(place, h.rope.length, points, p);
    const float part = std::min(1.f, float(now - h.laidAt) / 0.3f), soft = part * part * (3 - 2 * part);
    float moved = 0;
    for (int k = 0; k < points; ++k) p[k] = h.from[k] * (1 - soft) + p[k] * soft, moved = std::max(moved, wound::length(p[k] - h.ropeAt[k]));
    if (moved < 0.0015f) return;
    for (int k = 0; k + 1 < points; ++k) {
        const Vec y = wound::unit(p[k] - p[k + 1], g.up), way = faces[k] + faces[k + 1];
        const Vec z = wound::unit(way - y * wound::dot(way, y), g.out);
        if (game::exists(h.inside[1 + k])) attached(h.inside[1 + k], x, i, p[k], wound::cross(y, z), y, z);
    }
    std::copy(p, p + points, h.ropeAt);
}
// What hangs out of a wound swings. The mass in the wound says where that is in the world by now and how it's turned; the rope hangs from there, and its parts go
// back onto the bone the way they hang. Every frame for the ones near you, seldom for the rest.
constexpr float kSwingNear = 35.f;
constexpr int kMostSwing = 8;
void swing(double now) {
    static double lookAt = 0;
    static Vector3 eye{};
    if (now > lookAt) lookAt = now + 0.2, eye = CAM::GET_FINAL_RENDERED_CAM_COORD();
    int many = 0;
    for (Person& x : g_people)
        for (size_t i = 0; i < x.holes.size() && many < kMostSwing; ++i) {
            Hole& h = x.holes[i];
            if (!h.dressed || !h.inside[0].valid() || h.lumps[0].what < wound::Bowels || !h.inside[1].valid() || !wound::hangs(h.lumps[1].what)) continue;
            const Vec* const joint = wound::hinges(h.lumps[1].what);
            if (!h.inside[2].valid() || !h.inside[3].valid() || !game::exists(h.inside[0]) || !game::exists(h.inside[1])) continue;
            const Vector3 o = game::coords(h.inside[0]);
            if (game::dist(o, eye) > kSwingNear) { h.rope.at = -1; continue; }
            // The wound's directions in the world: those of the mass, less what that is turned by itself.
            const auto axis = [&](float ax, float ay) {
                const Vector3 p = ENTITY::GET_OFFSET_FROM_ENTITY_IN_WORLD_COORDS(h.inside[0], Vector3{ax, ay, 0});
                return wound::unit(Vec{p.x - o.x, p.y - o.y, p.z - o.z}, {0, 0, 1});
            };
            const Vec mx = axis(1, 0), my = axis(0, 1);
            const float own = h.lumps[0].turn * 0.0174532925f, c = std::cos(own), s = std::sin(own);
            const Vec right = mx * c - my * s, up = mx * s + my * c, out = wound::cross(right, up), at = Vec{o.x, o.y, o.z} + out * (h.lumps[0].deep);
            // Down or dead, or it's how they lie there: up again is a second on their feet.
            const bool down = x.dead || up.z < 0.25f || ENTITY::IS_ENTITY_DEAD(x.ped) || engine::ped::isDown(toHandle(x.ped)) || PED::IS_PED_RAGDOLL(x.ped);
            if (down) h.upAt = now + 1;
            if (h.lies && now < h.upAt) {
                if (now - h.laidAt < 0.4 || now >= h.layAt) h.layAt = now + 0.05 + 0.01 * double(i), lay(x, i, h.rope.n, now);
                continue;
            }
            ++many;
            if (h.rope.n == 0) keepFrame(h, Frame(x, i));
            const auto place = [&](float px, float py, float pz) { return at + right * px + up * py + out * pz; };
            const float big = h.size;
            const wound::Lump& l = h.lumps[1];
            const auto hinge = [&](int k) { return place(l.x * big, h.lumps[1 + k].y * big, -h.lumps[1 + k].deep * big); };
            const Vec top = hinge(0);
            const float slant = l.turn * 0.0174532925f;
            const Vec rest = wound::unit(up * -std::cos(slant) + right * std::sin(slant), {0, 0, -1});
            constexpr int points = 4;
            if (now > h.floorAt) {
                h.floorAt = now + 0.4 + 0.02 * double(i);
                Vec way;
                float z = 0;
                h.floor = ground(top, &z, &way) && top.z - z < 0.8f ? z : -1e9f;
            }
            if (h.rope.n != points) {  // it comes out of the wound, and falls
                Vec p[wound::Rope::kMost];
                p[0] = top;
                const Vec first = wound::unit(out + rest * 0.35f, out);
                for (int k = 1; k < points; ++k) p[k] = p[k - 1] + first * (wound::length(joint[k] - joint[k - 1]) * l.size * big);
                h.rope.begin(p, points, now);
                h.rope.push(right * ((x.serial & 1) ? 0.45f : -0.45f) + out * 0.3f);
                for (Vec& v : h.ropeAt) v = {9, 9, 9};
            }
            const auto world = [&](Vec v) { return at + right * wound::dot(v - h.root, h.right) + up * wound::dot(v - h.root, h.up) + out * wound::dot(v - h.root, h.out); };
            if (down && !h.lies) {
                h.lies = true, h.laidAt = now, h.layAt = 0;
                const bool hung = h.ropeAt[0].x < 8;
                for (int k = 0; k < points; ++k) h.from[k] = h.ropeAt[k];
                if (!hung) h.laidAt = now - 1;  // it never hung: it's there at once
                lay(x, i, points, now);
                continue;
            }
            if (h.lies) {  // back on their feet: it hangs from where it lay
                h.lies = false;
                Vec p[wound::Rope::kMost];
                for (int k = 0; k < points; ++k) p[k] = world(h.ropeAt[k]);
                h.rope.begin(p, points, now);
            }
            h.rope.move(top, out, rest, h.floor, now, x.dead ? 0.f : 0.5f);
            // Back into the bone's own space.
            const auto bone = [&](Vec v) { return h.right * wound::dot(v, right) + h.up * wound::dot(v, up) + h.out * wound::dot(v, out); };
            Vec now_[wound::Rope::kMost];
            float moved = 0;
            for (int k = 0; k < points; ++k) now_[k] = h.root + bone(h.rope.p[k] - at), moved = std::max(moved, wound::length(now_[k] - h.ropeAt[k]));
            if (moved < 0.0006f) continue;
            Vec a[wound::Rope::kMost][3];
            h.rope.axes(out, rest, a);
            for (int k = 0; k + 1 < points; ++k) {
                if (!game::exists(h.inside[1 + k])) continue;
                attached(h.inside[1 + k], x, i, now_[k], bone(a[k][0]), bone(a[k][1]), bone(a[k][2]));
            }
            std::copy(now_, now_ + points, h.ropeAt);
        }
}
// Who shows what's inside: the ones hit last. One wound at a time, when the worker has nothing else to do.
void organs(double now) {
    static double next = 0;
    if (g_dressing || now < next || how() == kNobodyDoes) return;  // (in a body that is whole nobody would see it)
    next = now + 0.02;
    std::vector<Person*> order;
    for (Person& x : g_people)
        if (std::any_of(x.body.wounds.begin(), x.body.wounds.end(), [](const wound::Wound& w) { return w.open; })) order.push_back(&x);
    std::sort(order.begin(), order.end(), [](const Person* a, const Person* b) { return a->hitAt > b->hitAt; });
    int room = kMostFilled;
    for (size_t i = 0; i < order.size(); ++i) {
        Person& x = *order[i];
        const int open = int(std::count_if(x.body.wounds.begin(), x.body.wounds.end(), [](const wound::Wound& w) { return w.open; }));
        room = open <= room ? room - open : -1;
        if (g_inside == kNothing || room < 0) {
            if (std::any_of(x.holes.begin(), x.holes.end(), [](const Hole& h) { return h.dressed; })) undress(x);
            continue;
        }
        for (size_t h = 0; h < x.holes.size(); ++h) {
            if ((x.holes[h].dressed && x.holes[h].shown == x.body.wounds[h].step) || !x.body.wounds[h].open) continue;
            if (jobs::queued() > 1) return;
            x.holes[h].dressed = true;
            g_dressing = true;
            if (!jobs::post("Enhanced Gore", [obj = x.obj, serial = x.serial, h] { dress(obj, serial, h); g_dressing = false; })) g_dressing = false;
            return;
        }
    }
}
#endif

void letGo(Person& x, double now) {
#if defined(_WIN32) && defined(_MSC_VER)
    if (game::exists(x.ped) && metaped::pedObject(x.ped) == x.obj) mark(x);  // where its value is now
    unmark(x);
    goreskin::set(x.obj, nullptr, 0);
#endif
    undress(x);
    g_rest[x.slot] = now + kSlotRest;
    g_dirty = true;
}
void letGoAt(size_t i, double now) {
    letGo(g_people[i], now);
    g_people.erase(g_people.begin() + long(i));
}
void healStory() {
    const double now = util::now();
    for (size_t i = g_people.size(); i-- > 0;)
        if (g_people[i].story) letGoAt(i, now);
}

#if defined(_WIN32) && defined(_MSC_VER)
Person* take(const Ped& p, uint64_t obj, bool story, double now) {
    if (g_people.size() >= size_t(kMostPeople)) {
        size_t oldest = 0;
        for (size_t i = 1; i < g_people.size(); ++i)
            if (g_people[i].hitAt < g_people[oldest].hitAt) oldest = i;
        letGoAt(oldest, now);
    }
    int slot = 0;
    for (int s = 1; s <= wound::kPeople && !slot; ++s)
        if (now >= g_rest[s] && std::none_of(g_people.begin(), g_people.end(), [s](const Person& x) { return x.slot == s; })) slot = s;
    if (!slot) return nullptr;
    Person x;
    x.ped = p;
    x.obj = obj;
    x.slot = slot;
    x.lookAt = now;
    x.story = story;
    x.dead = ENTITY::IS_ENTITY_DEAD(p) && MISC::GET_GAME_TIMER() - int(PED::GET_PED_TIME_OF_DEATH(p)) > 1000;
    x.serial = ++g_serials;
    const char body = wearlook::bodyOf(game::modelOf(p));
    x.heavy = body == 'M' || body == 'F';
    if (!mark(x)) return nullptr;
    g_people.push_back(std::move(x));
    return &g_people.back();
}
constexpr int kBellyBone = 14410;  // SKEL_Spine0's tag
// Somebody's lower spine as a place of their torso; false: they have no skeleton now.
bool spine(const Ped& p, uint64_t obj, bodyshape::BodyPlace* at) {
    const Vector3 c = PED::GET_PED_BONE_COORDS(p, kBellyBone, Vector3{0, 0, 0});
    const float inside[3] = {c.x, c.y, c.z};
    return bodyshape::bodyPlace(obj, inside, at) && at->part == wound::Torso;
}
// From there to a place of the standing pose, on the bone that carries that one, unless an arm is in front of it.
void carry(uint64_t obj, Vec to, bodyshape::BodyPlace* at) {
    const Vec skin = at->world + at->toWorld(to - at->at);
    const float there[3] = {skin.x, skin.y, skin.z};
    bodyshape::BodyPlace found;
    if (bodyshape::bodyPlace(obj, there, &found) && found.part == wound::Torso) *at = found;
    at->world = at->world + at->toWorld(to - at->at);
    at->at = to;
}
// A wound opens, or shows more of what's inside: in the belly, on the side it's on.
void opens(Person& x, size_t i, double now) {
    const auto out = [&x](Vec at, Vec in, Burst kind) {
        const Vec way = x.place.toWorld(in * -1.f);
        burst(x.ped, x.place.world + x.place.toWorld(at - x.place.at) + way * 0.04f, way, kind);
    };
    wound::Wound& w = x.body.wounds[i];
    Hole& h = x.holes[i];
    bodyshape::BodyPlace belly;
    if (spine(x.ped, x.obj, &belly)) {
        h.high = wound::intoBelly(&w.at, &w.in, belly.neck, w.step);
        carry(x.obj, w.at, &belly);
        h.bone = belly.bone, x.place = belly;
        memcpy(h.in, belly.toBone, sizeof h.in);
        if (!bodyshape::bodyCover(x.obj, &w.at, w.in, &h.patch) && x.heavy) w.at = w.at - w.in * wound::heavier(w.in, h.high);
    }
    for (int k; (k = x.body.gather(int(i))) >= 0;) undress(x.holes[size_t(k)]);
    const Vec o = w.in * -1.f, u = wound::unit(Vec{0, 0, 1} - o * o.z, Vec{0, 1, 0}), r = wound::cross(u, o);
    for (int k = 0; k < wound::kEdges; ++k) {
        Hole::Edge& e = h.edges[k];
        // Where the body falls away from there it's nearer to the middle: beside a slim waist it would stand in the air. And where
        // it rises, too: what is above a wound under a breast lay on that, away from the rest.
        for (const float part : {1.f, 0.8f, 0.6f}) {
            const Vec even = e.at = w.at + (r * wound::kEdge[k].x + u * wound::kEdge[k].y) * (wound::kStep[w.step].r * part);
            const bool on = bodyshape::bodyCover(x.obj, &e.at, w.in, &e.patch);
            const float high = on ? wound::dot(e.at - even, o) : 0;
            if (part == 1) e.reach = 1;
            if (high >= 0.02f) e.reach = std::max(0.6f, part - 0.2f);
            if (on && high > -0.045f && high < 0.02f) break;
            e.at = even, e.patch = {};
        }
    }
    x.fleshAt = now + 0.2;
    g_dirty = true;
    spray(x, i, w.step != 2, now);
    out(w.at, w.in, w.step >= wound::kAllOfIt ? kOpened : kAgain);
}
// Somebody who dies of a strong gun's hit opens where one was in the belly, however few it took.
void dies(Person& x, double now) {
    if (x.dead || !ENTITY::IS_ENTITY_DEAD(x.ped)) return;
    x.dead = true;
    const int i = now - x.strongAt < 1 ? x.body.kill(g_after, !g_bitByBit ? wound::Torn : x.lastWay) : -1;
    if (i >= 0) opens(x, size_t(i), now);
}
// `spared`: it goes deeper, and opens only if it kills.
bool wounded(Person& x, const bodyshape::BodyPlace& at, Gun gun, bool spared, double now) {
    const float high = at.neck > 0.1f ? at.at.z / at.neck : 0.5f;
    Hole h;
    h.bone = at.bone, h.high = high;
    memcpy(h.in, at.toBone, sizeof h.in);
    Vec skin = at.at, in;
    wound::toSkin(&skin, &in, high);
    // The place whose skin is where the bullet was felt: on somebody fat it hangs lower than on the standing pose. (A blade's
    // and a blast's are given as places of the standing pose: somebody who bends over the knife would only lead it away from there.)
    const Vec hit = h.toBone(at.at);
    for (int i = 0; i < 2 && !gun.placed; ++i) {
        Vec now;
        if (!bodyshape::bodySkin(x.obj, at.bone, in * -1.f, &skin, 1, &now)) break;
        const Vec off = now - hit, d{off.x * h.in[0] + off.y * h.in[1] + off.z * h.in[2], off.x * h.in[3] + off.y * h.in[4] + off.z * h.in[5], off.x * h.in[6] + off.y * h.in[7] + off.z * h.in[8]};
        const Vec along = d - in * wound::dot(d, in);
        skin = skin - along * std::min(1.f, 0.06f / std::max(0.001f, wound::length(along)));
    }
    if (at.neck > 0.1f) skin.z = std::min(0.86f * at.neck, std::max(0.08f * at.neck, skin.z));
    if (x.heavy) skin = skin - in * wound::heavier(in, high);
    int opened = -1;  // a hit in the chest leaves a hole and opens nothing
    const int i = x.body.hit(skin, in, gun.weight, g_after, &opened, gun.strong && high <= wound::kChest, !spared, g_bitByBit || gun.way == wound::Blade ? gun.way : wound::Torn, now);
    if (i < 0) return false;
    if (size_t(i) >= x.holes.size()) x.holes.push_back(h);
    x.hitAt = now, x.lastWay = gun.way;
    g_dirty = true;
    if (gun.strong) {  // a pistol only leaves its hole, and that deeper
        x.strongAt = now, x.place = at;
        if (opened >= 0) opens(x, size_t(opened), now);
        else if (!spared) {
            spray(x, size_t(i), false, now);
            if (now >= x.fleshAt) {
                x.fleshAt = now + 0.2;
                const Vec out = at.toWorld(in * -1.f);
                burst(x.ped, at.world + out * 0.04f, out, x.body.wounds[size_t(i)].open ? kAgain : kHit);
            }
        }
        dies(x, now);
    }
    static int told = 0;
    if (told < 40) {
        ++told;
        const wound::Dent d = wound::dentOf(x.body.wounds[size_t(i)], g_after);
        util::log("wounds: person %d, bone %d at (%.3f %.3f %.3f), %.2f from its line: wound %d has %.1f, %.1f cm across, %.1f cm deep%s%s", x.slot, at.bone, skin.x, skin.y, skin.z, at.miss, i,
                  x.body.wounds[size_t(i)].weight, d.r * 200, d.d * 100, x.body.opened ? ", and there's an open one" : "", told == 40 ? " (the last one written)" : "");
    }
    return true;
}

// ---- what comes off --------------------------------------------------------------------------------
constexpr uint8_t kTakeBytes[] = {0x41, 0x57, 0x41, 0x56, 0x41, 0x55, 0x41, 0x54, 0x56, 0x57, 0x55, 0x53, 0x48, 0x81, 0xEC, 0xE8, 0x02, 0x00, 0x00};
constexpr uint8_t kMayBytes[] = {0x56, 0x48, 0x83, 0xEC, 0x20, 0x48, 0x89, 0xCE, 0xE8};
constexpr uint32_t kMay = 0x033A9680;  // whether the game lets anything be taken off somebody
constexpr uint32_t kTake = 0x033A8E00, kRequest = 0x01BFC6F0, kGibs = 0x0AB56D88, kPedPool = 0x0ABB6918;

bool canTake() {
    static int ok = 0;
    constexpr auto& take = kTakeBytes;
    static const uint8_t request[] = {0x56, 0x48, 0x83, 0xEC, 0x20, 0xC4, 0xE2, 0x79, 0x18, 0x05};
    uint8_t a[sizeof take] = {}, b[sizeof request] = {}, c[sizeof kMayBytes] = {};
    if (!ok) ok = peek(g_base + kTake, a, sizeof a) && !memcmp(a, take, sizeof a) && peek(g_base + kRequest, b, sizeof b) && !memcmp(b, request, sizeof b) && peek(g_base + kMay, c, sizeof c) && !memcmp(c, kMayBytes, sizeof c) ? 1 : -1;
    return ok > 0;
}
bool lets(uint64_t obj) {  // the game, by itself
    __try {
        return obj && reinterpret_cast<bool (*)(uint64_t)>(g_base + kMay)(obj);
    } __except (EXCEPTION_EXECUTE_HANDLER) {
        return false;
    }
}
// It takes nothing off who has been dead for ten seconds: bodies that lay there kept all they had, whatever hit them (LibertyCity, 2026-12-27). So for as long as we
// ask, or have it take something, they died just now. The game's routine that tells how long ago it was knows where it's written.
constexpr uint32_t kDeadFor = 0x004CB5D0;
constexpr uint8_t kDeadForBytes[] = {0x56, 0x48, 0x83, 0xEC, 0x20, 0xE8}, kDeadForThen[] = {0x48, 0x85, 0xC0, 0x74, 0x15, 0x48, 0x8B, 0x70, 0x20, 0xE8}, kDeadForLast[] = {0x2B, 0x86, 0x00, 0x01, 0x00, 0x00};
int32_t* diedJustNow(uint64_t obj, int32_t* was) {  // null: nothing changed; else what to put back there
    static int ok = 0;
    uint8_t is[36] = {};
    if (!ok) ok = peek(g_base + kDeadFor, is, sizeof is) && !memcmp(is, kDeadForBytes, 6) && !memcmp(is + 10, kDeadForThen, 10) && !memcmp(is + 24, kDeadForLast, 6) ? 1 : -1;
    if (ok < 0 || !obj) return nullptr;
    __try {
        const uint32_t who = *reinterpret_cast<uint32_t*>(obj + 0x9C);
        const int32_t since = reinterpret_cast<int32_t (*)(uint32_t)>(g_base + kDeadFor)(who);
        if (since <= 9000) return nullptr;
        const uint64_t of = g_base + kDeadFor + 10 + int64_t(*reinterpret_cast<int32_t*>(g_base + kDeadFor + 6));
        const uint64_t x = reinterpret_cast<uint64_t (*)(uint32_t)>(of)(who);
        if (!x) return nullptr;
        int32_t* const at = reinterpret_cast<int32_t*>(*reinterpret_cast<uint64_t*>(x + 0x20) + 0x100);
        *was = *at;
        *at += since;
        return at;
    } __except (EXCEPTION_EXECUTE_HANDLER) {
        return nullptr;
    }
}
bool mayLose(uint64_t obj) {
    if (lets(obj)) return true;
    int32_t was = 0;
    int32_t* const at = diedJustNow(obj, &was);
    if (!at) return false;
    const bool may = lets(obj);
    *at = was;
    return may;
}
uint64_t objOf(uint32_t who) {  // whom a request is about
    uintptr_t pool = 0, first = 0, flags = 0;
    uint32_t size = 0, flag = 0;
    const uint32_t i = who & 0x1FFFF;
    if (!rd(g_base + kPedPool, pool) || !rd(pool, first) || !rd(pool + 8, size) || !rd(pool + 0x28, flags) || !rd(flags + size_t(i) * 4, flag) || (flag ^ who) >> 17) return 0;
    return first + size_t(size) * i;
}
// The game takes parts off people by itself as well, by rules of its own for guns and blasts. It asks here first (0x033A8E00 with our detour in front): what is
// to lie there has to be copied before it's off (limbs.cpp). So it's told yes, and what it wanted is done in the next tick, by the same routine. A request with
// +0x6D set takes a part off without blood, with +0x6E also off who may not lose any: both are left alone.
using TakeFn = int (*)(uintptr_t manager, void* request);
TakeFn g_take = nullptr;            // the game's own, behind our detour
std::atomic<bool> g_asks{false};    // limbs stay: it asks
struct Asked { uint32_t who = 0; uint64_t bits = 0; float push[3] = {}; };
Asked g_asked[64];
int g_askedCount = 0;
SRWLOCK g_askedLock = SRWLOCK_INIT;
constexpr uint64_t kParts = 0x7FFB;  // heads, necks, arms and legs; the rest (bones that break, a whole body) goes on as it is
bool askedFor(uint8_t* r) {
    bool kept = false;
    __try {
        const uint64_t bits = *reinterpret_cast<uint64_t*>(r + 0x60);
        if (!g_asks.load(std::memory_order_relaxed) || r[0x6D] || r[0x6E] || !bits || (bits & ~kParts) || !lets(objOf(*reinterpret_cast<uint32_t*>(r)))) return false;
        Asked a;
        a.who = *reinterpret_cast<uint32_t*>(r), a.bits = bits;
        memcpy(a.push, r + 0x10, sizeof a.push);
        AcquireSRWLockExclusive(&g_askedLock);
        if (g_askedCount < int(std::size(g_asked))) g_asked[g_askedCount++] = a, kept = true;
        ReleaseSRWLockExclusive(&g_askedLock);
    } __except (EXCEPTION_EXECUTE_HANDLER) {
    }
    return kept;
}
int takeDetour(uintptr_t manager, void* request) { return askedFor(static_cast<uint8_t*>(request)) ? 1 : g_take(manager, request); }
// The same without ViceHook: VISE's ViceHook.dll has a hookInstall that never does it. `bytes` are the function's first, whole instructions that can run anywhere.
// They run in a page of our own, which then jumps on behind them. The page stays when we go: a thread of the game may still be in it.
struct Front { uintptr_t at; const uint8_t* bytes; int n; };
std::vector<Front> g_fronts;
void jumpTo(uint8_t* at, uint64_t to) {  // jmp [rip+0]
    const uint8_t jmp[6] = {0xFF, 0x25};
    memcpy(at, jmp, sizeof jmp), memcpy(at + sizeof jmp, &to, sizeof to);
}
bool inFrontOurselves(uint32_t of, void* ours, void** was, const uint8_t* bytes, int n) {
    uint8_t is[32] = {}, now[32];
    const uintptr_t at = g_base + of;
    if (n < 14 || n > int(sizeof is) || !peek(at, is, size_t(n)) || memcmp(is, bytes, size_t(n))) return false;
    auto* page = static_cast<uint8_t*>(VirtualAlloc(nullptr, 0x1000, MEM_COMMIT | MEM_RESERVE, PAGE_READWRITE));
    DWORD old = 0;
    if (!page) return false;
    memcpy(page, bytes, size_t(n));
    jumpTo(page + n, at + uintptr_t(n));
    if (!VirtualProtect(page, 0x1000, PAGE_EXECUTE_READ, &old)) return false;
    FlushInstructionCache(GetCurrentProcess(), page, 0x1000);
    *was = page;
    memset(now, 0x90, sizeof now);
    jumpTo(now, reinterpret_cast<uint64_t>(ours));
    if (!bodyshape::writeCode(at, now, size_t(n))) return *was = nullptr, false;
    g_fronts.push_back({at, bytes, n});
    return true;
}
void frontsAway() {  // the game's own bytes back
    if (g_fronts.empty()) return;
    for (const Front& f : g_fronts) bodyshape::writeCode(f.at, f.bytes, size_t(f.n));
    g_fronts.clear();
    Sleep(50);  // whoever was in ours is through
}
// A function of the game's with ours in front of it (ViceHook puts the game's bytes back when Kerosene goes). `was`: the way to the game's own, there before the first
// call can come, from whatever thread.
bool inFront(uint32_t of, void* ours, void** was, const uint8_t* bytes, int n) {
    using Install = int (*)(HMODULE, void*, void*, void**, const void*, int);
    const Install install = reinterpret_cast<Install>(reinterpret_cast<void*>(GetProcAddress(GetModuleHandleW(L"ViceHook.dll"), "hookInstall")));
    HMODULE me = nullptr;
    GetModuleHandleExW(GET_MODULE_HANDLE_EX_FLAG_FROM_ADDRESS | GET_MODULE_HANDLE_EX_FLAG_UNCHANGED_REFCOUNT, reinterpret_cast<LPCWSTR>(&takeDetour), &me);
    if (install && me && install(me, reinterpret_cast<void*>(g_base + of), ours, was, bytes, n) > 0 && *was) return true;
    return inFrontOurselves(of, ours, was, bytes, n);
}
void askFirst() {
    static bool tried = false;
    if (tried || !canTake()) return;
    tried = true;
    const bool ok = inFront(kTake, reinterpret_cast<void*>(&takeDetour), reinterpret_cast<void**>(&g_take), kTakeBytes, int(sizeof kTakeBytes));
    if (!ok) g_take = nullptr;
    util::log("wounds: what the game takes off people by itself %s", ok ? "is asked for first" : "can't be asked for first");
}
// What's heard when a part comes off somebody, a crack and then something wet: 0x041371B0 (their audio, the part) picks it by the part, 0 to 14, and plays it
// once for each part of a person. No other sound goes that way (every sound the game started was noted while hands came off, 2026-12-24). On its worker threads.
constexpr uint32_t kCrack = 0x041371B0;
constexpr uint8_t kCrackBytes[] = {0x41, 0x57, 0x41, 0x56, 0x41, 0x54, 0x56, 0x57, 0x55, 0x53, 0x48, 0x81, 0xEC, 0xF0, 0x03, 0x00, 0x00, 0x41, 0x89, 0xD7};
using CrackFn = void (*)(void* audio, uint32_t part);
CrackFn g_crack = nullptr;          // the game's own, behind our detour
std::atomic<bool> g_silent{false};
void crackDetour(void* audio, uint32_t part) {
    if (!g_silent.load(std::memory_order_relaxed)) g_crack(audio, part);
}
void silence(bool on) {
    static bool tried = false;
    if (on && !tried && canTake()) {
        tried = true;
        util::log("wounds: what comes off %s", inFront(kCrack, reinterpret_cast<void*>(&crackDetour), reinterpret_cast<void**>(&g_crack), kCrackBytes, int(sizeof kCrackBytes)) ? "can be silent" : "is heard: the game isn't as expected there");
    }
    g_silent.store(on, std::memory_order_relaxed);
}
}  // namespace
// Which parts of somebody are off (the game's list of them: 0x38 bytes each, a bit for each part at +0x28). Heads aren't in it.
uint64_t offOf(uint64_t obj) {
    uintptr_t m = 0, t = 0;
    uint16_t n = 0;
    if (!rd(g_base + kGibs, m) || !rd(m + 0x10, t) || !rd(m + 0x18, n)) return 0;
    for (int i = 0; i < n; ++i) {
        uint64_t who = 0, bits = 0;
        if (!rd(t + size_t(i) * 0x38, who)) return 0;
        if (who == obj) return rd(t + size_t(i) * 0x38 + 0x28, bits) ? bits : 0;
    }
    return 0;
}
namespace {
// Whatever takes a part off somebody, we or the game by itself (a blast, some of its guns), is in that list: each new one's limb flies off and stays (limbs.cpp).
// Those that we take off tell of it before (limbHit).
struct Knock { uint64_t obj = 0; Vec way; double at = -100; };
Knock g_knocks[16];        // which way somebody's arm or leg was last hit
struct Ours { uint64_t obj = 0, bits = 0; double at = -100; };
Ours g_ours[16];           // the arms and legs we took something off
size_t g_nextOurs = 0;
void knocked(uint64_t obj, Vec way, double now) {
    Knock* k = &g_knocks[0];
    for (Knock& x : g_knocks)
        if (x.obj == obj || x.at < k->at) { k = &x; if (x.obj == obj) break; }
    *k = {obj, way, now};
}
void lame(const Ped& p, uint64_t obj, int limb, double now);  // a leg came off somebody
void cameOff(double now) {
    static std::vector<std::pair<uint64_t, uint64_t>> before;  // whose, which
    uintptr_t m = 0, t = 0;
    uint16_t n = 0;
    std::vector<std::pair<uint64_t, uint64_t>> all;
    if (!rd(g_base + kGibs, m) || !rd(m + 0x10, t) || !rd(m + 0x18, n) || n > 1024) return;
    all.reserve(n);
    for (int i = 0; i < n; ++i) {
        uint64_t who = 0, bits = 0;
        if (rd(t + size_t(i) * 0x38, who) && who && rd(t + size_t(i) * 0x38 + 0x28, bits)) all.push_back({who, bits & 0x7FF8});
    }
    for (const auto& a : all) {
        uint64_t had = 0;
        for (const auto& b : before)
            if (b.first == a.first) had = b.second;
        uint64_t fresh = a.second & ~had;
        for (const Ours& o : g_ours)
            if (o.obj == a.first && now - o.at < 3) fresh &= ~o.bits;
        if (!fresh) continue;
        const Ped p = pedOf(a.first);
        if (!game::exists(p) || metaped::pedObject(p) != a.first || whoIs(p) == kNobody) continue;
        const Vector3 v = vh::invoke<Vector3>(0x95BE623A0D24F67Eull, p, FALSE), c = game::coords(p), me = game::coords(game::me());  // GET_ENTITY_SPEED_VECTOR
        Vec way = wound::unit(Vec{v.x, v.y, 0}, wound::unit({c.x - me.x, c.y - me.y, 0}, {1, 0, 0}));
        for (const Knock& k : g_knocks)
            if (k.obj == a.first && now - k.at < 0.5) way = k.way;
        for (int from : {3, 6, 9, 12}) {  // of an arm or a leg the most that came off: its last bit
            const uint64_t of = fresh >> from & 7, gone = had >> from & 7;
            if (!of || of <= gone) continue;
            const int part = from + (of & 4 ? 2 : of & 2 ? 1 : 0);
            limbs::lost(p, a.first, part, way, Vec{v.x, v.y, v.z}, had);
            if (part >= 9) lame(p, a.first, part, now);
        }
    }
    before.swap(all);
}
}  // namespace
bool may(const Ped& p) { return whoIs(p) != kNobody; }
bool hasHead(const Ped& p) {
    std::vector<uint32_t> parts;
    return !metaped::read(p, &parts) || std::find(parts.begin(), parts.end(), util::joaat("heads")) != parts.end();
}
namespace {
bool takeNow(uint64_t obj, int part, Vec push) {
    __try {
        const uintptr_t pool = *reinterpret_cast<uintptr_t*>(g_base + kPedPool);
        alignas(32) uint8_t r[0x100] = {};
        reinterpret_cast<void* (*)(void*)>(g_base + kRequest)(r);
        const uint32_t i = uint32_t((uintptr_t(obj) - *reinterpret_cast<uintptr_t*>(pool)) / *reinterpret_cast<uint32_t*>(pool + 8)) & 0x1FFFF;
        *reinterpret_cast<uint32_t*>(r) = (reinterpret_cast<uint32_t*>(*reinterpret_cast<uintptr_t*>(pool + 0x28))[i] & 0xFFFE0000u) | i;  // who
        memcpy(r + 0x10, &push, sizeof push);
        *reinterpret_cast<uint64_t*>(r + 0x60) = 1ull << part;
        return ((g_take ? g_take : reinterpret_cast<TakeFn>(g_base + kTake))(*reinterpret_cast<uintptr_t*>(g_base + kGibs), r) & 0xFF) != 0;
    } __except (EXCEPTION_EXECUTE_HANDLER) {
        g_faulted = true;
        return false;
    }
}
// The game takes this part off somebody; `push`: which way what flies goes.
bool takeCall(uint64_t obj, int part, Vec push) {
    int32_t was = 0;
    int32_t* const at = lets(obj) ? nullptr : diedJustNow(obj, &was);
    const bool off = takeNow(obj, part, push);
    if (at) *at = was;
    return off;
}
void limbHit(uint64_t obj, const Ped& p, uint64_t shooter, const bodyshape::BodyPlace& at, Gun gun, double now) {
    const int limb = at.limb == 1 && !limbs::ready(p) ? 0 : at.limb;  // a head that can't lie there bursts, wherever it was hit
    if (limb < 0 || limb >= kLimbs || !canTake() || limbs::waits(obj, limb)) return;
    auto s = std::find_if(g_struck.begin(), g_struck.end(), [obj](const Struck& e) { return e.obj == obj; });
    if (s == g_struck.end()) {
        if (g_struck.size() >= 32) g_struck.erase(std::min_element(g_struck.begin(), g_struck.end(), [](const Struck& a, const Struck& b) { return a.at < b.at; }));
        Struck e;
        e.obj = obj, e.ped = p;
        g_struck.push_back(e);
        s = g_struck.end() - 1;
    }
    s->at = now;
    if (at.limb == 1) s->neckAt = now;
    s->hits[limb] += gun.weight;
    if (gun.strong) s->strong[limb] += gun.weight;
    if (limb == 1) s->hits[0] += gun.weight, s->strong[0] += gun.strong ? gun.weight : 0.f;
    const Ped who = shooter == metaped::pedObject(game::me()) ? game::me() : pedOf(shooter);
    Vec way{0, 0, 1};
    if (game::exists(who)) {
        const Vector3 c = game::coords(who);
        way = wound::unit(at.world - Vec{c.x, c.y, c.z}, way);
    }
    if (!limb) s->head = at.world, s->out = way, s->headAt = now, s->lookAt = std::min(s->lookAt, now + 0.05);
    else knocked(obj, way, now);
    const int first = limb > 1 ? limb - limb % 3 : limb, last = limb > 1 ? first + 2 : limb;  // all that hit this arm or leg counts, wherever it did
    float strong = 0;
    for (int i = first; i <= last; ++i) strong += s->strong[i];
    if (!wound::comesOff(limb, strong, s->hits[limb], g_limbAfter)) return;
    if (limb > 1 ? (offOf(obj) >> limb & (7u >> (limb % 3))) != 0 : s->headless || !hasHead(p)) return;  // it, or the arm or leg it was on, is off
    for (int i = first; i <= last; ++i) s->hits[i] = s->strong[i] = 0;
    if (!mayLose(obj)) return;
    if (limb) burst(p, at.world, way, kLimb);                             // (a head's that is shot to pieces: when it's seen to be gone)
    const Vector3 v = vh::invoke<Vector3>(0x95BE623A0D24F67Eull, p, FALSE);  // GET_ENTITY_SPEED_VECTOR
    if (!limb || !limbs::lost(p, obj, limb, way, {v.x, v.y, v.z}, offOf(obj), &who)) comesOff(p, obj, limb, way, who);
}
}  // namespace
// ---- a leg is off ----------------------------------------------------------------------------------
// Nobody walks on without a leg or a foot: they fall and don't get up any more, but they live (g_legsKill: they die of it). What holds them down is the game's own knock-out,
// which leaves somebody 10 health: that's given back. They'd lie there like the dead then, so they writhe: small pushes to an arm, the head, the other leg keep their body
// awake, and the game curls it up and turns it over by itself.
namespace {
struct Lame { Ped p; uint64_t obj = 0; int hp = 0, held = 0; bool left = false, down = false; uint32_t seed = 0; float away = 0; double since = 0, push = 0, cries = 0, look = 0; };
std::vector<Lame> g_lame;
bool g_legsKill = false;
float g_writhe = 0.42f, g_writheEvery = 0.13f;  // how hard they are pushed, and how often: less, and the game soon lets their body rest for good
constexpr int kAlive = 60;            // somebody with less than 50 health dies
constexpr double kStrong = 40;        // seconds they writhe; then less and less, till they lie still and only moan
constexpr double kWrithes = 90;       // seconds till then: pushed on for good they looked like a body that never comes to rest (LibertyCity, 2027-01-01)
void floors(Lame& l) {
    l.hp = std::max(kAlive, int(ENTITY::GET_ENTITY_HEALTH(l.p))), l.held = 0, l.down = true;
    PED::SET_PED_CAN_RAGDOLL(l.p, TRUE);
    TASK::TASK_KNOCKED_OUT(l.p, 0, FALSE);
}
void lame(const Ped& p, uint64_t obj, int limb, double now) {
    if (ENTITY::IS_ENTITY_DEAD(p) || std::any_of(g_lame.begin(), g_lame.end(), [&](const Lame& l) { return l.obj == obj && l.p == p; })) return;
    Lame l;
    l.p = p, l.obj = obj, l.left = limb < 12, l.seed = uint32_t(int64_t(now * 1000)), l.since = l.cries = now, l.push = now + 1.2, l.look = now + 2.5;
    if (!PED::IS_PED_IN_ANY_VEHICLE(p, FALSE, FALSE, FALSE)) floors(l);
    if (g_lame.size() >= 24) g_lame.erase(g_lame.begin());
    g_lame.push_back(l);
}
void lie(double now) {
    for (size_t i = g_lame.size(); i-- > 0;) {
        Lame& l = g_lame[i];
        if (l.held >= 4 && now < l.look && now < l.cries && now < l.push) continue;  // (every question to the game takes some microseconds)
        if (!game::exists(l.p) || metaped::pedObject(l.p) != l.obj || ENTITY::IS_ENTITY_DEAD(l.p)) {
            g_lame.erase(g_lame.begin() + long(i));
            continue;
        }
        if (l.held < 4) {  // the health the knock-out took
            ++l.held;
            if (l.down && ENTITY::GET_ENTITY_HEALTH(l.p) <= 10) ENTITY::SET_ENTITY_HEALTH(l.p, l.hp, Entity{}, FALSE, FALSE);
        }
        if (now >= l.look) {  // out of their car, or on their feet for whatever reason
            l.look = now + 0.7;
            l.away = game::dist(game::coords(l.p), game::coords(game::me()));
            if (!PED::IS_PED_IN_ANY_VEHICLE(l.p, FALSE, FALSE, FALSE)) {
                const Vector3 c = PED::GET_PED_BONE_COORDS(l.p, kBellyBone, Vector3{0, 0, 0});
                float under = 0;
                Vec up;
                if (!l.down || (ground({c.x, c.y, c.z}, &under, &up) && c.z - under > 0.75f && c.z - under < 1.4f)) floors(l), l.push = now + 1.2;
            }
        }
        wound::Dice d(l.seed += 7);
        const float tired = float(std::min(6.0, 1 + std::max(0.0, now - l.since - kStrong) / 20));
        if (now >= l.cries) {
            l.cries = now + (2.5 + 4 * d.roll()) * std::min(3.f, tired);
            if (l.away < 60) AUDIO::PLAY_PAIN(l.p, 1, 0.f, FALSE, FALSE);
        }
        if (now < l.push) continue;
        if (now - l.since > kWrithes) { l.push = now + 1e6; continue; }
        l.push = now + g_writheEvery * (0.5 + 1.5 * d.roll()) * tired;
        if (!l.down || l.away > 45 || !PED::IS_PED_RAGDOLL(l.p)) {  // too far to be seen; or the game has let their body rest: it feels no push any more
            l.push = now + 0.7;
            continue;
        }
        static const int kArms[] = {13, 14, 15, 16, 17, 18, 12, 9}, kLeft[] = {1, 2, 3}, kRight[] = {4, 5, 6};  // the parts of a body, as pushes count them
        const float of = d.roll();
        const int part = of < 0.75f ? kArms[int(of / 0.75f * 7.99f)] : (l.left ? kRight : kLeft)[int((of - 0.75f) / 0.25f * 2.99f)];
        const float way = d.roll() * 6.2831853f, hard = g_writhe * (0.5f + 0.8f * d.roll());
        ENTITY::APPLY_FORCE_TO_ENTITY(l.p, 1, Vector3{std::cos(way) * hard, std::sin(way) * hard, hard * 0.7f}, Vector3{0, 0, 0}, part, FALSE, TRUE, TRUE, FALSE, TRUE);
    }
}
}  // namespace
bool comesOff(const Ped& p, uint64_t obj, int limb, Vec way, const Ped& by) {
    if (!game::exists(p) || metaped::pedObject(p) != obj || !takeCall(obj, limb, way * 2.f + Vec{0, 0, 0.8f})) return false;
    if (limb > 1) g_ours[g_nextOurs++ % std::size(g_ours)] = {obj, 7ull << (limb - limb % 3), util::now()};
    for (Struck& s : g_struck)
        if (limb == 1 && s.obj == obj) s.headless = true;  // it lies there whole
    if (!ENTITY::IS_ENTITY_DEAD(p)) {
        if (limb < 2 || (limb >= 9 && g_legsKill)) ENTITY::SET_ENTITY_HEALTH(p, 0, by, FALSE, FALSE);
        else if (limb >= 9) lame(p, obj, limb, util::now());
    }
    static int told = 0;
    if (told++ < 10) util::log("wounds: part %d came off", limb);
    return true;
}
namespace {
// What the game wanted to take off somebody by itself since the last tick (askedFor): the same, but it stays.
void asked(double now) {
    static Asked all[std::size(g_asked)];
    AcquireSRWLockExclusive(&g_askedLock);
    const int n = g_askedCount;
    std::copy(g_asked, g_asked + n, all);
    g_askedCount = 0;
    ReleaseSRWLockExclusive(&g_askedLock);
    for (int i = 0; i < n; ++i) {
        const uint64_t obj = objOf(all[i].who), bits = all[i].bits;
        const Ped p = obj ? pedOf(obj) : Ped{};
        if (!game::exists(p) || metaped::pedObject(p) != obj) continue;
        const bool stays = whoIs(p) != kNobody;  // never a child's, yours, or that of somebody whose wounds aren't shown either: the game's way for them
        if (!stays) {
            for (int part = 0; part < kLimbs; ++part)
                if (bits >> part & 1) takeCall(obj, part, {all[i].push[0], all[i].push[1], all[i].push[2]});
            continue;
        }
        const Vector3 v = vh::invoke<Vector3>(0x95BE623A0D24F67Eull, p, FALSE);  // GET_ENTITY_SPEED_VECTOR
        const Vec speed{v.x, v.y, v.z};
        const float* const push = all[i].push;
        Vec way = wound::unit({push[0], push[1], push[2]}, wound::unit({v.x, v.y, 0}, {1, 0, 0}));
        for (const Knock& k : g_knocks)
            if (k.obj == obj && now - k.at < 0.5) way = k.way;
        const auto s = std::find_if(g_struck.begin(), g_struck.end(), [obj](const Struck& e) { return e.obj == obj; });
        const uint64_t had = offOf(obj);
        const auto off = [&](int part) {
            if (!limbs::waits(obj, part) && (!part || !limbs::lost(p, obj, part, way, speed, had, &p))) comesOff(p, obj, part, way, p);
        };
        if ((bits & 3) && !limbs::headOff(p, obj)) off(s != g_struck.end() ? s->neckAt > s->headAt && now - s->neckAt < 0.5 && limbs::ready(p) : (bits & 2) && limbs::ready(p));
        for (int from = 3; from < kLimbs; from += 3)  // of an arm or a leg the most that comes off
            if (const uint64_t of = bits >> from & 7) off(from + (of & 4 ? 2 : of & 2 ? 1 : 0));
        static int told = 0;
        if (told++ < 20) util::log("wounds: the game takes parts %llX off somebody", (unsigned long long)bits);
    }
}
// A head that went, by our hand or the game's own: what was in it lies about.
void heads(double now) {
    for (size_t i = g_struck.size(); i-- > 0;) {
        Struck& s = g_struck[i];
        const bool headHit = !s.headless && now - s.headAt <= 1.5;
        if (now - s.at <= kStruckFor && now < s.lookAt) continue;
        if (now - s.at > kStruckFor || !game::exists(s.ped)) {
            g_struck.erase(g_struck.begin() + long(i));
            continue;
        }
        s.lookAt = now + (headHit ? 0.05 : 0.25);
        if (!headHit) continue;
        if (hasHead(s.ped)) continue;
        s.headless = true;
        burst(s.ped, s.head, s.out, kHead);
    }
}
void hits(double now) {
    struct Hit { float at[4]; uint64_t shooter, hit; };
    static struct { uint64_t obj; double until; } refused[32] = {};  // cars, walls and people left out: not asked about at every bullet
    static size_t nextRefused = 0;
    Hit seen[64];
    int n = 0;
    for (const List& l : kLists) {
        int32_t count = 0;
        if (!rd(g_base + l.count, count) || count <= 0) continue;
        for (int i = 0; i < std::min(count, int32_t(kListMost)) && n < int(std::size(seen)); ++i) {
            Hit h;
            if (!rd(g_base + l.hit + size_t(i) * 8, h.hit) || !h.hit || !rd(g_base + l.shooter + size_t(i) * 8, h.shooter) || !peek(g_base + l.at + size_t(i) * 16, h.at, 16)) continue;
            bool twice = false;  // the second list may hold one of the first's
            for (int j = 0; j < n; ++j) twice |= seen[j].hit == h.hit && !memcmp(seen[j].at, h.at, 12);
            if (!twice) seen[n++] = h;
        }
    }
    for (int i = 0; i < n; ++i) {
        const Hit& h = seen[i];
        Person* x = find(h.hit);
        Ped p;
        bool story = x && x->story;
        if (x) p = x->ped;
        else {
            bool no = false;
            for (const auto& r : refused) no |= r.obj == h.hit && now < r.until;
            if (no) continue;
            p = pedOf(h.hit);
            if (p.valid() && limbs::is(p) && limbs::shot(p, h.at, h.shooter, now)) continue;  // detached limb shot apart
            const Who who = p.valid() ? whoIs(p) : kNobody;
            if (who == kNobody) {
                refused[nextRefused] = {h.hit, now + 5};
                nextRefused = (nextRefused + 1) % std::size(refused);
                continue;
            }
            story = who == kStory;
        }
        bodyshape::BodyPlace at;
        if (!bodyshape::bodyPlace(h.hit, h.at, &at)) continue;
        if (at.part == wound::Torso && at.neck > 0.1f && at.at.z > kThroat * at.neck) at.part = wound::Neck, at.limb = 1;
        const Gun gun = gunOf(h.shooter, now);
        const bool dead = ENTITY::IS_ENTITY_DEAD(p), spared = story && !dead && !ours(h.shooter);
        if (at.part != wound::Torso) {
            if (g_limbs && !spared && (dead || ENTITY::GET_ENTITY_CAN_BE_DAMAGED(p))) limbHit(h.hit, p, h.shooter, at, gun, now);
            continue;
        }
        if (!x) x = take(p, h.hit, story, now);
        if (x) wounded(*x, at, gun, spared, now);
    }
}
// ---- blades ----------------------------------------------------------------------------------------
constexpr float kStab = 1.6f;           // in pistol hits: the second one opens it
constexpr double kThrown = 2.5;         // seconds a thrown knife has to reach somebody
constexpr int kLeast = 8;               // health a stab costs at the least
// A hit that counts for the front of the belly, wherever it came from. Whoever it is, now with a wound there; null: nobody who may.
Person* belly(const Ped& p, uint64_t obj, Gun gun, bool spared, double now) {
    Person* x = find(obj);
    const Who who = x ? kStreet : whoIs(p);
    if (who == kNobody) return nullptr;
    bodyshape::BodyPlace at;
    if (!spine(p, obj, &at)) return nullptr;
    static uint32_t n = 0;
    carry(obj, wound::belly(at.neck, n++), &at);
    if (!x) x = take(p, obj, who == kStory, now);
    if (x) gun.placed = true, wounded(*x, at, gun, spared && x->story, now);
    return x;
}
void blades(double now) {
    struct Seen { uint64_t obj; int hp; };
    static std::vector<Seen> before;
    static double heldAt = -100, stabAt = -100;
    const Ped me = game::me();
    if (!game::exists(me)) return;
    const bool held = !strcmp(weapons::category(engine::weapon::held(toHandle(me))), "Knives & Blades");
    if (held) heldAt = now;
    if (now - heldAt > kThrown) return before.clear();
    static int times = 0;  // NPC Health set lower takes health from everybody at once: that's no stab
    if (times != *npchealth::index()) times = *npchealth::index(), before.clear();
    std::vector<Seen> seen;
    const Vector3 here = game::coords(me);
    const float reach = held ? 4.f : 30.f;
    for (const Soul& s : g_souls) {
        const Ped& p = s.p;
        const uint64_t obj = s.obj;
        if (game::dist(s.at, here) > reach + 3) continue;  // (they may have come nearer since)
        const int hp = ENTITY::GET_ENTITY_HEALTH(p);
        seen.push_back({obj, hp});
        const auto was = std::find_if(before.begin(), before.end(), [obj](const Seen& s) { return s.obj == obj; });
        if (was == before.end() || was->hp - hp < std::min(kLeast, was->hp) || was->hp <= 0 || now - stabAt < 0.15) continue;
        if (metaped::pedObject(p) != obj || game::dist(game::coords(p), here) > reach) continue;
        const bool yours = ENTITY::HAS_ENTITY_BEEN_DAMAGED_BY_ENTITY(p, me, TRUE, FALSE) != FALSE;
        const bool fighting = PED::IS_PED_IN_MELEE_COMBAT(me) && PED::GET_MELEE_TARGET_FOR_PED(me) == p;
        const int most = ENTITY::GET_ENTITY_MAX_HEALTH(p, FALSE);
        const bool bleeds = wound::bleeding(was->hp, was->hp - hp, most), counts = !bleeds && (yours || fighting);
        static int told[2] = {};  // what counts, and what doesn't
        if (told[counts] < 60) {
            ++told[counts];
            util::log("wounds: a blade, %s: %d health, %d of %d left (by you %d, fighting %d)%s%s", held ? "in your hand" : "thrown", was->hp - hp, hp, most, yours, fighting,
                      counts ? "" : bleeds ? ": bleeding, no stab" : ": not yours", told[counts] == 60 ? " (the last one written)" : "");
        }
        if (!counts) continue;
        stabAt = now;
        ENTITY::CLEAR_ENTITY_LAST_DAMAGE_ENTITY(p);
        belly(p, obj, Gun{kStab, true, false, wound::Blade}, false, now);
    }
    before.swap(seen);
}
// ---- blasts ----------------------------------------------------------------------------------------
// A grenade, a sticky bomb, a launcher's shell, a car that blows up. The game says whether there's an explosion near a place, so
// whoever loses health with one within reach was in it. Enough of it tears the belly open, front and back, and flesh flies every way.
constexpr float kBlastReach = 7.f;   // metres
constexpr int kBlastOpens = 40;      // health it costs to be torn open; less makes it deeper
constexpr float kBlastDead = 4.5f;   // metres: the dead lose no health, and the game takes nothing off them: for them it's enough to lie near
// Arms and legs of somebody that come off all at once, each with its chance; `along`: which way whatever took them went. How many did.
int takeSome(const Ped& p, uint64_t obj, const float (&likely)[4], uint64_t had, Vec along, Vec speed, const Ped& by, wound::Dice& d, double now) {
    int off = 0;
    bool done[4] = {};
    for (const float chance : likely) {
        if (d.roll() >= chance) continue;
        const float pick = d.roll();
        int which = pick < 0.35f ? 3 : pick < 0.7f ? 2 : pick < 0.85f ? 1 : 0;  // legs more often: that's where a car hits
        for (int i = 0; i < 4 && done[which]; ++i) which = (which + 1) % 4;
        done[which] = true;
        const float how = d.roll();
        const int from = 3 + which * 3, part = from + (how < 0.45f ? 2 : how < 0.85f ? 1 : 0);
        if ((had >> part & (7u >> (part % 3))) || limbs::waits(obj, part)) continue;  // it, or what it was on, is off
        const Vec side{-along.y, along.x, 0};
        const Vec way = wound::unit(along + side * d.about(0.7f) + Vec{0, 0, 0.15f + 0.3f * d.roll()}, along);
        knocked(obj, way, now);
        if (limbs::lost(p, obj, part, way, speed, had, &by) || comesOff(p, obj, part, way, by)) ++off;
    }
    return off;
}
bool blastIn(float x, float y, float z, float r) { return FIRE::IS_EXPLOSION_IN_SPHERE(-1, Vector3{x, y, z}, r) != FALSE; }
Vec blastWay(const Vector3& c, wound::Dice& d) {  // away from where it was: the game only says whether there's one in a sphere
    Vec from{};
    for (const Vec to : {Vec{1, 0, 0}, Vec{-1, 0, 0}, Vec{0, 1, 0}, Vec{0, -1, 0}})
        if (blastIn(c.x + to.x * kBlastDead, c.y + to.y * kBlastDead, c.z, kBlastDead)) from = from + to;
    const float any = d.roll() * 6.2831853f;
    return wound::unit(Vec{} - from, {std::cos(any), std::sin(any), 0});
}
// Somebody who was dead before it went off.
void blastDead(const Ped& p, uint64_t obj, double now) {
    if (!g_limbs || whoIs(p) == kNobody || !canTake() || !mayLose(obj)) return;
    const Vector3 c = game::coords(p);
    static uint32_t seed = 0;
    wound::Dice d(uint32_t(int64_t(now * 1000)) + ++seed * 131);
    const Vec way = blastWay(c, d);
    const float close = blastIn(c.x, c.y, c.z, 1.5f) ? 1.f : blastIn(c.x, c.y, c.z, 3.f) ? 0.5f : 0.f;
    const float likely[] = {0.6f + 0.4f * close, 0.2f + 0.6f * close, 0.5f * close, 0.35f * close};
    const int off = takeSome(p, obj, likely, offOf(obj), way, {0, 0, 0}, game::me(), d, now);
    static int told = 0;
    if (told++ < 40) util::log("wounds: a blast by somebody dead%s: %d off", close == 1 ? ", right there" : close > 0 ? ", near" : "", off);
}
// Somebody it hurt or killed, and where they were when it went off: it throws them a metre or more before they lose health. The game takes something off few of those it kills and nothing off who lives, even with a grenade between their feet (LibertyCity,
// 2026-12-28). Right there an arm or a leg goes for sure, up to three metres away for every other one. They live on: see lame().
void blastHurt(const Ped& p, uint64_t obj, const Vector3& at, bool dead, bool yours, double now) {
    const Who who = whoIs(p);
    if (!g_limbs || who == kNobody || (who == kStory && !dead && !yours) || !canTake() || !mayLose(obj) || PED::IS_PED_IN_ANY_VEHICLE(p, FALSE, FALSE, FALSE)) return;
    const Vector3 c = game::coords(p);
    const auto within = [&at](float r) { return blastIn(at.x, at.y, at.z, r) || blastIn(at.x, at.y, at.z - 0.9f, r); };  // (it lies at their feet, they are measured at the hips)
    const bool there = within(1.5f);
    if (!there && !within(3.f)) return;
    static uint32_t seed = 0;
    wound::Dice d(uint32_t(int64_t(now * 1000)) + ++seed * 173);
    const float likely[] = {there ? 1.f : 0.5f, there ? 0.45f : 0.1f, there ? 0.2f : 0.f, 0.f};
    const Vector3 v = vh::invoke<Vector3>(0x95BE623A0D24F67Eull, p, FALSE);  // GET_ENTITY_SPEED_VECTOR
    const float speed = std::sqrt(v.x * v.x + v.y * v.y + v.z * v.z), slow = speed > 14 ? 14 / speed : 1.f;
    const Vec way = blastWay(at, d);
    const int off = takeSome(p, obj, likely, offOf(obj), way, {v.x * slow, v.y * slow, v.z * slow}, yours ? game::me() : p, d, now);
    if (off) burst(p, {c.x, c.y, c.z}, way, kLimb);
    static int told = 0;
    if (told++ < 40) util::log("wounds: a blast %s somebody it %s: %d off", there ? "right by" : "near", dead ? "killed" : "hurt", off);
}
void blasts(double now) {
    static std::vector<Soul> had;       // what everybody had when it went off
    static std::vector<uint64_t> done;  // each once a blast
    static double until = 0;
    const Vector3 me = game::coords(game::me());
    if (FIRE::IS_EXPLOSION_IN_SPHERE(-1, me, 120.f)) {
        if (now >= until) {
            done.clear(), had = g_souls;
            for (const Ped& p : around({me}, 120.f)) {  // the dead aren't among those
                if (std::any_of(g_souls.begin(), g_souls.end(), [&p](const Soul& s) { return s.p == p; }) || !ENTITY::IS_ENTITY_DEAD(p)) continue;
                if (const uint64_t obj = metaped::pedObject(p)) had.push_back(Soul{p, obj, {}, 0, 0});
            }
        }
        until = now + 0.5;
    }
    if (now >= until) return;
    for (const Soul& was : had) {
        const Ped& p = was.p;
        const uint64_t obj = was.obj;
        if (std::find(done.begin(), done.end(), obj) != done.end()) continue;
        const int hp = ENTITY::GET_ENTITY_HEALTH(p), lost = was.hp - hp;
        const bool corpse = was.hp <= 0;
        if ((lost <= 0 && !corpse) || metaped::pedObject(p) != obj || limbs::is(p) || !FIRE::IS_EXPLOSION_IN_SPHERE(-1, game::coords(p), corpse ? kBlastDead : kBlastReach)) continue;
        done.push_back(obj);
        if (corpse) blastDead(p, obj, now);
        const bool dead = hp <= 0 || ENTITY::IS_ENTITY_DEAD(p), torn = dead || lost >= kBlastOpens;
        const bool yours = ENTITY::HAS_ENTITY_BEEN_DAMAGED_BY_ENTITY(p, game::me(), TRUE, FALSE) != FALSE;
        if (!corpse) blastHurt(p, obj, was.at, dead, yours, now);
        Person* x = belly(p, obj, Gun{torn ? 24.f : 1.f, true, false, torn ? wound::Torn : wound::Bullet}, !dead && !yours, now);
        static int told = 0;
        if (told++ < 40) util::log("wounds: a blast: %d health, %d left%s%s", lost, hp, torn ? ", torn open" : "", x ? "" : " (not somebody who may)");
        if (!x || !torn) continue;
        const Vec out = x->place.toWorld({0, -1, 0}), side = x->place.toWorld({1, 0, 0}), from = x->place.world + out * 0.05f;
        burst(p, from, wound::unit(out + side * 1.2f, out), kOpened);
        burst(p, from, wound::unit(out - side * 1.2f, out), kOpened);
    }
}
// ---- strike, don't stomp -----------------------------------------------------------------------------
// The game stomps on whoever is dead, and often on who is only down, whatever is in your hand. Its melee moves are in one table, by name: a definition each. Three
// of them are stomps. While you hold a blade or a tool they're what the game does with that on the ground anyway: the stab, the chop or the blow it has for it.
constexpr uint32_t kMoves = 0x0ABB6490, kMoveOf = 0x013D7DC0;  // the table of definitions, and the routine that finds one in it
constexpr uint32_t kStomps[] = {0x8E106171, 0xDE10F0E9, 0x313D3654};
constexpr uint32_t kStompKind = 0xD5885313, kStrikeKind = 0xE5105CF7;    // what sort of move it is (+0xA0)
constexpr size_t kMoveFrom = 0x20, kMoveSize = 0xB0, kKind = 0xA0;       // of a definition: what comes after its name
struct Strikes { uint32_t of[3]; };
constexpr Strikes kStabs{{0x01181B90, 0x52B73ECD, 0x73267FAB}}, kChops{{0x0C342F4E, 0xFA588B97, 0x2DE272AA}}, kBlows{{0x16B761EF, 0xAE9C91AB, 0xC4CABE07}};
const Strikes* strikesOf(uint32_t weapon) {
    constexpr uint32_t kMachete = 0xED6E6008, kCleaver = 0xD5B28DE0;
    // The tools for one hand and the baton. With what takes two (a bat, a pipe, a shovel, a golf club) nobody stomps.
    static const uint32_t kTools[] = {0x3BB4EDF6, 0x573FE73A, 0xF59F9D17, 0x92B24A47, 0x72E7B75C, 0xD39BACD9, 0x2ADA4BA0, 0xDC972F17, 0xC64CC482, 0x535741A4, 0x6531E559, 0x304358ED};
    if (weapon == kMachete || weapon == kCleaver) return &kChops;
    if (std::find(std::begin(kTools), std::end(kTools), weapon) != std::end(kTools)) return &kBlows;
    return !strcmp(weapons::category(weapon), "Knives & Blades") ? &kStabs : nullptr;
}
uint64_t moveOf(uint32_t name) {
    __try {
        const uint64_t table = *reinterpret_cast<uint64_t*>(*reinterpret_cast<uint64_t*>(g_base + kMoves) + 8);
        const uint64_t m = reinterpret_cast<uint64_t (*)(uint64_t, uint32_t)>(g_base + kMoveOf)(table, name);
        return m && *reinterpret_cast<uint32_t*>(m + 0x10) == name ? m : 0;
    } __except (EXCEPTION_EXECUTE_HANDLER) {
        return 0;
    }
}
struct Stomp { uint64_t at = 0; uint8_t was[kMoveSize] = {}, now[kMoveSize] = {}; };
Stomp g_stomps[3];
const Strikes* g_strikes = nullptr;  // what the stomps are now; null: stomps
bool putMove(uint64_t at, const uint8_t* what) {
    __try {
        return memcpy(reinterpret_cast<void*>(at + kMoveFrom), what, kMoveSize), true;
    } __except (EXCEPTION_EXECUTE_HANDLER) {
        return false;
    }
}
void stompsAgain() {  // as the game has them
    if (!g_strikes) return;
    g_strikes = nullptr;
    uint8_t is[kMoveSize];
    for (Stomp& s : g_stomps)
        if (s.at && peek(s.at + kMoveFrom, is, sizeof is) && !memcmp(is, s.now, sizeof is)) putMove(s.at, s.was);  // (else the game has read its table anew)
}
void stomps(double now) {
    static int state = 0;
    static double look = 0;
    if (state < 0 || now < look) return;
    look = now + 0.1;
    if (!state) {
        static const uint8_t first[] = {0x56, 0x44, 0x0F, 0xB7, 0x81, 0xA8, 0x00, 0x00, 0x00, 0x4D, 0x85, 0xC0, 0x74};
        uint8_t is[sizeof first] = {};
        state = peek(g_base + kMoveOf, is, sizeof is) && !memcmp(is, first, sizeof is) ? 1 : -1;
        if (state < 0) return util::log("wounds: stomps stay: the table of moves isn't where 1.0.2.1 has it");
    }
    const Ped me = game::me();
    const Strikes* const want = g_on && g_noStomp && game::exists(me) ? strikesOf(engine::weapon::held(toHandle(me))) : nullptr;
    if (want == g_strikes || (game::exists(me) && PED::IS_PED_PERFORMING_MELEE_ACTION(me, 0, 0))) return;  // (not in the middle of one)
    stompsAgain();
    if (!want) return;
    Stomp all[3];
    for (int i = 0; i < 3; ++i) {
        const uint64_t from = moveOf(want->of[i]);
        uint32_t kind = 0, strike = 0;
        all[i].at = moveOf(kStomps[i]);
        if (!all[i].at || !from || !rd(all[i].at + kKind, kind) || !rd(from + kKind, strike) || kind != kStompKind || strike != kStrikeKind ||
            !peek(all[i].at + kMoveFrom, all[i].was, kMoveSize) || !peek(from + kMoveFrom, all[i].now, kMoveSize)) {
            state = -1;
            return util::log("wounds: stomps stay: move %d isn't what 1.0.2.1 has (%08X, %08X)", i, kind, strike);
        }
    }
    std::copy(std::begin(all), std::end(all), g_stomps);
    g_strikes = want;
    for (const Stomp& s : g_stomps) putMove(s.at, s.now);
    static int told = 0;
    if (told++ < 5) util::log("wounds: no stomping: %s", want == &kStabs ? "stabs" : want == &kChops ? "chops" : "blows");
}
// The dead lose no health to a blade and the game notes no hit on them: a stab is what is left of a move that was a stomp, at the moment the hand is down.
void stabsTheDead(double now) {
    static double since = 0, look = 0;
    static uint32_t in = 0;
    static bool done = false;
    if ((g_strikes != &kStabs && g_strikes != &kChops) || (!in && now < look)) return;
    look = now + 0.03;
    const Ped me = game::me();
    uint32_t is = 0;
    for (uint32_t name : kStomps)
        if (PED::IS_PED_PERFORMING_MELEE_ACTION(me, 0, name)) is = name;
    if (is != in) in = is, since = now, done = false;
    if (!in || done || now - since < 0.4) return;
    done = true;
    Ped who{};
    float best = 1.7f;
    const Vector3 c = game::coords(me);
    for (const Ped& p : around({c}, 3.f)) {
        const Vector3 b = PED::GET_PED_BONE_COORDS(p, kBellyBone, Vector3{0, 0, 0});
        const float d = std::hypot(b.x - c.x, b.y - c.y);
        if (d < best && ENTITY::IS_ENTITY_DEAD(p)) best = d, who = p;
    }
    const uint64_t obj = who.valid() ? metaped::pedObject(who) : 0;
    if (!obj) return;
    const bool may = belly(who, obj, Gun{kStab, true, false, wound::Blade}, false, now) != nullptr;
    static int told = 0;
    if (told++ < 20) util::log("wounds: a blade in somebody dead, %.2f m from you%s", best, may ? "" : " (not somebody who may)");
}
// ---- vehicles ----------------------------------------------------------------------------------------
// Somebody loses health with a fast vehicle at them that the game says did it: arms and legs come off, more of them the faster it was. What it did just before
// counts, for the hit slows it down. The dead lose no health: for them it's enough that it runs into them.
struct Ram { Vehicle v; Vec way; float speed = 0, top = 0; double topAt = 0; bool yours = false; Vector3 at{}, v3{}; };
struct Near { Ped p; uint64_t obj = 0; int hp = 0; double lostAt = -100, ridesAt = -100, apartAt = -100; };  // when they last went along with one; when one last came at them
void ram(const Near& n, const Ram& r, int hp, double now) {
    const uint64_t obj = n.obj;
    const Who who = whoIs(n.p);
    const bool dead = hp <= 0 || ENTITY::IS_ENTITY_DEAD(n.p);
    if (who == kNobody || (who == kStory && !dead && !r.yours) || !canTake() || !mayLose(obj)) return;
    static uint32_t seed = 0;
    wound::Dice d(uint32_t(int64_t(now * 1000)) + ++seed * 77);
    const float over = r.top * 3.6f / float(std::max(10, g_ramFrom));  // 1: just fast enough
    const float likely[] = {0.8f + (over - 1), 0.4f + (over - 1) * 0.7f, (over - 1.2f) * 0.6f, (over - 1.6f) * 0.5f};
    const Vector3 v = vh::invoke<Vector3>(0x95BE623A0D24F67Eull, n.p, FALSE);  // GET_ENTITY_SPEED_VECTOR
    const float speed = std::sqrt(v.x * v.x + v.y * v.y + v.z * v.z), slow = speed > 14 ? 14 / speed : 1.f;
    const uint64_t had = offOf(obj);
    const int off = takeSome(n.p, obj, likely, had, r.way, {v.x * slow, v.y * slow, v.z * slow}, r.yours ? game::me() : n.p, d, now);
    if (off) {
        const Vector3 c = game::coords(n.p);
        burst(n.p, {c.x, c.y, c.z}, r.way, kLimb);
    }
    static int told = 0;
    if (told++ < 40) util::log("wounds: hit by %s vehicle at %.0f km/h: %d health, %d left: %d off", r.yours ? "your" : "a", r.top * 3.6f, n.hp - hp, hp, off);
}
void rams(double now) {
    constexpr float kLook = 25.f;  // metres from a fast vehicle: who may be hit before the next look
    static std::vector<Ram> fast;
    static std::vector<Near> near_;
    static std::vector<std::pair<uint64_t, double>> done;  // each once a crash
    static std::vector<Entity> all;  // everybody there is, dead or alive, looked at a few in a frame
    static size_t nextOne = 0;
    static double look = 0, last = 0;
    const float least = float(g_ramFrom) / 3.6f;
    if (now >= look) {
        look = now + 0.2;
        std::vector<Ram> was;
        was.swap(fast);
        const Vehicle mine = game::vehicle();
        const auto add = [&](const Vehicle& v, bool yours) {
            const float speed = ENTITY::GET_ENTITY_SPEED(v);
            const auto old = std::find_if(was.begin(), was.end(), [&](const Ram& r) { return r.v == v; });
            if (fast.size() >= 8 || (speed < least && (old == was.end() || now - old->topAt > 0.4))) return;
            fast.push_back(old != was.end() ? *old : Ram{v, {}, speed, speed, now, yours});
        };
        if (game::exists(mine)) add(mine, true);
        if (!fast.empty()) limbs::expect(nullptr, 0, now);  // (yours: somebody else's has nothing made ready before somebody is in its way)
        for (const Vehicle& v : game::nearbyFast(80.f, 32, least))
            if (!(v == mine)) add(v, false);
        for (const Ram& r : was)  // slower now, but not for long
            if (std::none_of(fast.begin(), fast.end(), [&r](const Ram& f) { return f.v == r.v; }) && game::exists(r.v) && (r.yours || game::dist(game::coords(r.v), game::coords(game::me())) < 90.f)) add(r.v, r.yours);
        near_.erase(std::remove_if(near_.begin(), near_.end(), [&](const Near& n) {
            const Vector3 c = game::coords(n.p);
            return !game::exists(n.p) || std::none_of(fast.begin(), fast.end(), [&](const Ram& r) { return game::dist(game::coords(r.v), c) <= kLook + 5; });
        }), near_.end());
        done.erase(std::remove_if(done.begin(), done.end(), [now](const auto& e) { return now - e.second > 1.5; }), done.end());
    }
    if (fast.empty()) return void((all.clear(), nextOne = 0, last = now));
    if (nextOne >= all.size()) {
        all.resize(1024);
        const int n = listPeople(all.data(), int(all.size()));
        if (n >= 0) all.resize(size_t(n));
        else all.clear(), game::nearbyNamed(&all);
        nextOne = 0;
    }
    for (Ram& r : fast) r.at = game::coords(r.v);  // (asked once a frame)
    for (size_t k = share(all.size(), now, &last); k > 0 && nextOne < all.size(); --k) {
        const Ped p = all[nextOne++];
        const Vector3 c = game::coords(p);
        if (std::none_of(fast.begin(), fast.end(), [&](const Ram& r) { return game::dist(r.at, c) <= kLook; })) continue;
        const uint64_t obj = metaped::pedObject(p);
        if (!obj || p == game::me() || limbs::is(p) || std::any_of(near_.begin(), near_.end(), [obj](const Near& n) { return n.obj == obj; }) || PED::IS_PED_IN_ANY_VEHICLE(p, FALSE, FALSE, FALSE)) continue;
        near_.push_back(Near{p, obj, ENTITY::GET_ENTITY_HEALTH(p)});
    }
    if (near_.empty()) return;
    for (size_t i = fast.size(); i-- > 0;) {
        Ram& r = fast[i];
        if (!game::exists(r.v)) {
            fast.erase(fast.begin() + long(i));
            continue;
        }
        const Vector3 v = vh::invoke<Vector3>(0x95BE623A0D24F67Eull, r.v, FALSE);
        r.speed = std::sqrt(v.x * v.x + v.y * v.y + v.z * v.z), r.v3 = v;
        if (r.speed >= r.top || now - r.topAt > 0.3) r.top = std::min(r.speed, r.top + 1.5f), r.topAt = now, r.way = wound::unit({v.x, v.y, 0}, {1, 0, 0});
    }
    const Near* next = nullptr;  // who is hit next: in the way of one, and at most a second off
    float soon = 1.f;
    for (Near& n : near_) {
        const Vector3 c = game::coords(n.p);
        // Who lies on a pickup goes as fast as it does and touches it all the time: it doesn't hit them (LibertyCity, 2027-01-02: bodies were torn apart on the way).
        const Vector3 goes = vh::invoke<Vector3>(0x95BE623A0D24F67Eull, n.p, FALSE);
        bool rides = false, comes = false;
        for (const Ram& r : fast) {
            if (game::dist(r.at, c) > 6.5f + r.top * 0.12f) continue;
            const float apart = std::hypot(r.v3.x - goes.x, r.v3.y - goes.y);
            if (apart < std::max(3.f, 0.3f * r.speed)) rides = true;
            else if (apart > 0.5f * least) comes = true;
        }
        if (comes && now - n.ridesAt > 1.5) n.apartAt = now;
        else if (rides) n.ridesAt = now;
        for (const Ram& r : fast) {
            const Vector3 &a = r.at, &b = c;
            const float dx = b.x - a.x, dy = b.y - a.y, ahead = dx * r.way.x + dy * r.way.y, aside = std::fabs(dx * r.way.y - dy * r.way.x), in = ahead / std::max(1.f, r.speed);
            if (r.top >= least && ahead > 0 && aside < 2.5f && std::fabs(b.z - a.z) < 4 && in < soon) soon = in, next = &n;
        }
        const int hp = ENTITY::GET_ENTITY_HEALTH(n.p), lost = n.hp - hp;
        if (lost < 5 && (hp > 0 || n.hp > 0)) { if (hp > n.hp) n.hp = hp; continue; }
        if (!game::exists(n.p)) continue;
        const Ram* by = nullptr;
        float best = 1e9f;
        for (const Ram& r : fast) {
            const float d = game::dist(r.at, c);
            if (r.top >= least && d < best && d < 6.5f + r.top * 0.12f) best = d, by = &r;  // (from its middle: a truck is long; and some frames may have gone by)
        }
        const Near was = n;
        if (std::any_of(done.begin(), done.end(), [&](const auto& e) { return e.first == n.obj; })) {
            n.hp = hp;
            continue;
        }
        const bool hit = by && now - n.apartAt < 0.6 && (lost >= 5 ? ENTITY::HAS_ENTITY_BEEN_DAMAGED_BY_ANY_VEHICLE(n.p) != FALSE :
                                            ENTITY::IS_ENTITY_TOUCHING_ENTITY(n.p, by->v) || (best < 4 && ENTITY::GET_ENTITY_SPEED(n.p) > 3));
        if (!hit) {  // the game says so some frames after the health is gone
            if (lost < 5) continue;
            if (now - n.lostAt > 1) n.lostAt = now;
            if (now - n.lostAt > 0.25) n.hp = hp, n.lostAt = -100;
            continue;
        }
        n.hp = hp, n.lostAt = -100;
        done.push_back({n.obj, now});
        ram(was, *by, hp, now);
    }
    if (next) limbs::expect(&next->p, next->obj, now);
}
#endif

std::string status() {
#if defined(_WIN32) && defined(_MSC_VER)
    if (check()) return how() == kNobodyDoes ? i18n::tr(goreskin::late() ? "Restart the game: bodies open then" : "Limbs and flesh only") : util::fmt("%d / %d", int(g_people.size()), kMostPeople);
#endif
    return i18n::tr(g_why);
}
}  // namespace

bool* on() { return &g_on; }
int staysFor() { return g_stays; }
int takesLimbs(uint32_t weapon) {
#if defined(_WIN32) && defined(_MSC_VER)
    const char* const category = weapon && g_on ? weapons::category(weapon) : "";
    if (!strcmp(category, "Launchers") || !strcmp(category, "Throwables")) return 3;
    for (const auto& e : kGuns)
        if (!strcmp(e.category, category)) return 1;
#else
    (void)weapon;
#endif
    return 0;
}
void clear() {
    const double now = util::now();
    while (!g_people.empty()) letGoAt(g_people.size() - 1, now);
    clean();
    limbs::clear();
#if defined(_WIN32) && defined(_MSC_VER)
    g_lame.clear();
#endif
    gibs::release();
#if defined(_WIN32) && defined(_MSC_VER)
    stompsAgain();
    g_asks.store(false);  // the game does it by itself again
    g_silent.store(false);
    if (g_dirty && check()) sendTable(now);  // Unload Kerosene and a reload: there may be no next frame
#endif
}
void changed() {
    if (!g_on) clear();
}

void tick(double now) {
#if defined(_WIN32) && defined(_MSC_VER)
    static const bool s_unloadHandler = util::onPluginUnload(&clear);
    (void)s_unloadHandler;
    limbs::leave();
    if (!g_on && g_strikes) stompsAgain();
    if ((!g_on && g_people.empty() && !g_dirty) || !check()) return;
    goreskin::again(now);
    silence(g_on && !g_sounds);
    if (g_on) hits(now), asked(now), heads(now);
    if (g_on && limbs::on()) askFirst();
    g_asks.store(g_on && limbs::on() && g_take, std::memory_order_relaxed);
    if (g_on && limbs::on()) cameOff(now);
    if (g_on && g_blades) blades(now);
    if (g_on && g_blasts) blasts(now);
    if (g_on && (g_blades || g_blasts)) souls(now);  // (after the blasts: what they had before one)
    stomps(now);
    if (g_on && g_blades && g_strikes) stabsTheDead(now);
    if (g_on && g_rams && g_limbs) rams(now);
    if (!g_lame.empty()) lie(now);
    for (size_t i = g_people.size(); i-- > 0;) {
        Person& x = g_people[i];
        uint32_t v = 0;
        const bool there = rd(x.comp + kValue, v) && v == kMark + uint32_t(x.slot);
        if (!x.dead && (now >= x.lookAt || now - x.strongAt < 1) && game::exists(x.ped)) dies(x, now);
        if (there && now < x.lookAt) continue;
        x.lookAt = now + 0.25 + 0.01 * double(i % 8);
        if (!game::exists(x.ped) || metaped::pedObject(x.ped) != x.obj || game::dist(game::coords(x.ped), game::coords(game::me())) > kFar || !mark(x)) {
            letGoAt(i, now);
            continue;
        }
        // Whole again: whoever you are now (a switch of the leads), somebody brought back from the dead, and a story character
        // on their feet whose last hit was a while ago.
        const bool up = (x.dead || (x.story && now - x.hitAt > kHeals)) && !engine::ped::isDown(toHandle(x.ped));
        if (up || x.ped == game::me()) letGoAt(i, now);
    }
    if (g_dirty) sendTable(now);
    flesh(now);
    limbs::tick(now);
    if (g_on && g_inside == kEverything) gibs::guts();  // (made ready before anybody needs them)
    settle(now);
    swing(now);
    organs(now);
#else
    (void)now;
#endif
}

void shutdown() {
#if defined(_WIN32) && defined(_MSC_VER)
    frontsAway();
    if (g_people.empty()) return;
    for (Person& x : g_people) unmark(x);
    g_people.clear();
    if (how() != kTheLayer) return;
    const std::vector<uint8_t> none = wound::table({});
    hand(none.data(), unsigned(none.size()));
#endif
}

void settingsRows(ui::Menu& m) {
    m.toggle("Enhanced Gore", &g_on, "Where a bullet hits somebody's torso, the body gives way, deeper with every hit. Strong guns open it.", [] { changed(); })
        .list("Opened By", &g_opens, {"Strong Guns", "Every Gun"}, "Strong guns are shotguns, rifles, machine guns, sniper rifles and revolvers. Pistols and SMGs only make a wound deeper.")
        .integer("Opens After", &g_after, 1, 12, 1, "%d", "Hits before a wound opens. A rifle's counts for more than one, a sniper rifle's for four, a shotgun's pellet for half. A strong gun's hit that kills opens it anyway.", [] { g_dirty = true; })
        .toggle("Opens Bit by Bit", &g_bitByBit, "The first hit shows a little of what's inside, the next one more, the third all of it, whatever the gun. Another place that is hit shows a little of its own. Without this a wound opens all at once.")
        .toggle("Any Limb Comes Off", &g_limbs, "A strong gun takes off the head, arm or leg it hits, any gun a hand or a foot, as many as you like. Without this the game does it its own way.")
        .integer("Limbs Come Off After", &g_limbAfter, 1, 20, 1, "%d", "Hits before an arm or a leg comes off; a hand, a foot or the neck takes half as many. A rifle's counts for more than one, a sniper rifle's for four, a shotgun's pellet for half.")
#if defined(_WIN32) && defined(_MSC_VER)
        .toggle("A Lost Leg Kills", &g_legsKill, "Whoever loses a leg or a foot dies of it at once. Without this they fall and never get up again, but they live.")
        .toggle("Vehicles Tear Limbs Off", &g_rams, "Arms and legs come off whoever a fast vehicle hits, yours or any other. The faster it was, the more of them.")
        .integer("Vehicles: From", &g_ramFrom, 30, 200, 10, "%d km/h", "How fast a vehicle must be to take an arm or a leg off.")
#endif
        ;
    limbs::settingsRows(m);
    m.toggle("Story Characters", &g_story, "The story's characters get wounds and lose limbs too. While they live, only your shots and your bodyguards' open a wound or take a limb, and a minute after the last hit they're whole again.", [] { if (!g_story) healStory(); })
        .toggle("Blades Open the Belly", &g_blades, "A knife, cleaver or machete makes a wound too, in the belly wherever it goes in. It stays small, and a loop of bowel hangs out and swings. The second stab opens it, or the one that kills. Thrown ones count as well.")
        .toggle("Strike, Don't Stomp", &g_noStomp, "With a knife, a machete, a hammer or another tool in your hand you strike whoever lies on the ground with it. Without this the game often stomps on them, always when they're dead.")
        .toggle("Blasts Tear Them Open", &g_blasts, "A grenade or any other explosion tears open the belly of whoever it catches, and their insides fly out. Whoever is close to it loses an arm or a leg as well, and may live on without it.")
        .list("What's Inside", &g_inside, {"Everything", "Brain", "Nothing"}, "What fills an open wound: brain, kidneys, muscle and guts, only the brain, or nothing.", [] { for (Person& x : g_people) undress(x); })
        .toggle("Flesh Flies", &g_spray, "Flesh and blood fly out where a bullet hits, more of it when a wound opens.")
        .toggle("Flesh Sounds", &g_sounds, "The crack and the wet sound when a part comes off somebody. Without this it's silent.")
        .integer("Flesh Stays", &g_stays, 0, 600, 30, "%d s", "How long flesh lies on the ground. 0: only what the game throws about, gone after 3 seconds.")
        .integer("Flesh at Once", &g_mostFlesh, 40, 1000, 40, "%d", "How many pieces of flesh may lie on the ground at once, everybody's together. The oldest goes for a new one. Hundreds of them in view cost frames.")
        .info("People With Wounds", "How many people have wounds now. The one hit longest ago heals when there are more.", [] { return status(); })
        .action("Clear Wounds", "Everybody's wounds are gone.", [] { clear(); });
}
}  // namespace wounds
