// Enhanced Gore as a plugin of its own (EnhancedGore.asi): what the gore's files need of Kerosene, without Kerosene.
//
// The gore itself is the very same code that is built into the changed Kerosene (src/wounds.cpp, limbs.cpp, gibs.cpp, goreskin.cpp, objsize.cpp,
// places.cpp, npchealth.cpp) and what that stands on (src/bodyshape.cpp, metaped.cpp, spawn.cpp, jobs.cpp, ttpf.cpp). Those call some sixty small
// functions of Kerosene's other files. Here they are, each as it is there unless a comment says otherwise. Kerosene and ViceHook stay as their
// authors made them: this plugin sits beside them.
//
// Kerosene is by ACDevkit and the Kerosene contributors (https://github.com/ACDevkit/Kerosene). This file is under its MIT License (LICENSE in Kerosene's
// folder, licences/Kerosene-LICENSE.txt in Enhanced Gore's), unlike the others in here (LICENSE.md).
#include "engine.h"
#include "kerosene.h"
#include "own.h"

#include <share.h>
#include <unordered_map>

#include "models_default.inc"
#include "strings.inc"
#include "weapons_catalog.inc"

// ============================================================================================
//  util
// ============================================================================================
namespace util {
std::string fmt(const char* f, ...) {
    char buf[1024];
    const std::string translated = i18n::tr(f ? f : "");
    va_list ap;
    va_start(ap, f);
    vsnprintf(buf, sizeof buf, translated.c_str(), ap);
    va_end(ap);
    return buf;
}
void log(const char* f, ...) {
    char buf[1024];
    va_list ap;
    va_start(ap, f);
    vsnprintf(buf, sizeof buf, f, ap);
    va_end(ap);
    logLine((std::string("[Enhanced Gore] ") + buf).c_str());
}
void notify(const char* f, ...) {  // (what Kerosene shows in a corner is in the log here, and shown when there is a Kerosene)
    char buf[512];
    va_list ap;
    va_start(ap, f);
    vsnprintf(buf, sizeof buf, f, ap);
    va_end(ap);
    log("%s", buf);
    own::say(buf);
}
void toast(const char* f, ...) {
    char buf[512];
    va_list ap;
    va_start(ap, f);
    vsnprintf(buf, sizeof buf, f, ap);
    va_end(ap);
    own::say(buf);
}
std::string lower(std::string s) {
    for (char& c : s)
        if (c >= 'A' && c <= 'Z') c = char(c + 32);
    return s;
}
std::string trim(const std::string& s) {
    const size_t a = s.find_first_not_of(" \t\r\n");
    if (a == std::string::npos) return {};
    return s.substr(a, s.find_last_not_of(" \t\r\n") - a + 1);
}
size_t utf8Len(const std::string& s) {
    return size_t(std::count_if(s.begin(), s.end(), [](char c) { return (c & 0xC0) != 0x80; }));
}
std::string utf8Prefix(const std::string& s, size_t chars) {
    size_t i = 0;
    for (size_t n = 0; i < s.size(); ++i)
        if ((s[i] & 0xC0) != 0x80 && n++ == chars) break;
    return s.substr(0, i);
}
std::vector<std::string> split(const std::string& s, char sep) {
    std::vector<std::string> out;
    for (size_t start = 0;;) {
        const size_t p = s.find(sep, start);
        out.push_back(s.substr(start, p == std::string::npos ? std::string::npos : p - start));
        if (p == std::string::npos) return out;
        start = p + 1;
    }
}
uint32_t joaat(const char* s) {
    uint32_t h = 0;
    for (; *s; ++s) {
        char c = *s;
        if (c >= 'A' && c <= 'Z') c = char(c + 32);
        h += static_cast<uint8_t>(c);
        h += h << 10;
        h ^= h >> 6;
    }
    h += h << 3;
    h ^= h >> 11;
    h += h << 15;
    return h;
}
// The game's model keys: the low 64 bits of MurmurHash3_x64_128 (seed 0) of the name in lower case.
static uint64_t rotl64(uint64_t x, int r) { return (x << r) | (x >> (64 - r)); }
static uint64_t fmix64(uint64_t k) {
    k ^= k >> 33;
    k *= 0xff51afd7ed558ccdULL;
    k ^= k >> 33;
    k *= 0xc4ceb9fe1a85ec53ULL;
    return k ^ k >> 33;
}
uint64_t modelKey(const std::string& name) {
    const std::string s = lower(name);
    const uint64_t c1 = 0x87c37b91114253d5ULL, c2 = 0x4cf5ad432745937fULL;
    uint64_t h1 = 0, h2 = 0;
    size_t at = 0;
    for (; at + 16 <= s.size(); at += 16) {
        uint64_t k1, k2;
        memcpy(&k1, s.data() + at, 8);
        memcpy(&k2, s.data() + at + 8, 8);
        k1 *= c1; k1 = rotl64(k1, 31); k1 *= c2; h1 ^= k1;
        h1 = rotl64(h1, 27); h1 += h2; h1 = h1 * 5 + 0x52dce729;
        k2 *= c2; k2 = rotl64(k2, 33); k2 *= c1; h2 ^= k2;
        h2 = rotl64(h2, 31); h2 += h1; h2 = h2 * 5 + 0x38495ab5;
    }
    uint64_t k[2] = {};
    memcpy(k, s.data() + at, s.size() - at);
    if (s.size() - at > 8) k[1] *= c2, k[1] = rotl64(k[1], 33), k[1] *= c1, h2 ^= k[1];
    if (s.size() - at > 0) k[0] *= c1, k[0] = rotl64(k[0], 31), k[0] *= c2, h1 ^= k[0];
    h1 ^= s.size(), h2 ^= s.size();
    h1 += h2, h2 += h1;
    h1 = fmix64(h1), h2 = fmix64(h2);
    return h1 + h2;
}
std::wstring moduleDir() {  // where EnhancedGore.asi is
    static const std::wstring dir = [] {
        wchar_t p[MAX_PATH * 4] = {};
        const DWORD n = GetModuleFileNameW(g_module, p, DWORD(std::size(p)));
        std::wstring s(p, n);
        const size_t cut = s.find_last_of(L"\\/");
        return cut == std::wstring::npos ? std::wstring() : s.substr(0, cut + 1);
    }();
    return dir;
}
std::wstring dataDir() { return moduleDir() + L"EnhancedGore\\"; }  // (nothing is kept there: only looked at)
bool readable(uint64_t p, size_t n) {
    if (p < 0x10000 || p + n < p) return false;
    char c;
    for (uint64_t q = p; q < p + n; q = (q & ~0xFFFull) + 0x1000)
        if (!ReadProcessMemory(GetCurrentProcess(), reinterpret_cast<const void*>(q), &c, 1, nullptr)) return false;
    return true;
}
double now() {
    static const double inv = [] {
        LARGE_INTEGER f;
        QueryPerformanceFrequency(&f);
        return 1.0 / double(f.QuadPart);
    }();
    LARGE_INTEGER c;
    QueryPerformanceCounter(&c);
    return double(c.QuadPart) * inv;
}
bool onPluginUnload(void (*handler)()) {
    using Register = void (*)(HMODULE, void (*)());
    static const Register add = [] {
        const HMODULE vh = GetModuleHandleW(L"ViceHook.dll");
        return vh ? reinterpret_cast<Register>(reinterpret_cast<void*>(GetProcAddress(vh, "unloadHandlerRegister"))) : nullptr;
    }();
    if (!add || !handler || !g_module) return false;
    add(g_module, handler);
    return true;
}
std::vector<std::string> readLines(const std::wstring& path) {
    std::vector<std::string> out;
    FILE* f = _wfsopen(path.c_str(), L"rb", _SH_DENYNO);
    if (!f) return out;
    std::string all;
    char buf[4096];
    for (size_t n; (n = fread(buf, 1, sizeof buf, f)) > 0;) all.append(buf, n);
    fclose(f);
    if (all.rfind("\xEF\xBB\xBF", 0) == 0) all.erase(0, 3);
    out = split(all, '\n');
    return out;
}
bool Ini::load(const std::wstring& path) {
    kv.clear();
    const std::vector<std::string> lines = readLines(path);
    for (const std::string& raw : lines) {
        const std::string l = trim(raw);
        const size_t eq = l.find('=');
        if (l.empty() || l[0] == '#' || l[0] == ';' || l[0] == '[' || eq == std::string::npos) continue;
        set(trim(l.substr(0, eq)), trim(l.substr(eq + 1)));
    }
    return !lines.empty();
}
bool Ini::save(const std::wstring&, const char*) const { return false; }  // Body Shape's own file: that page isn't in this plugin
std::string Ini::get(const std::string& k, const std::string& def) const {
    for (const auto& p : kv)
        if (p.first == k) return p.second;
    return def;
}
float Ini::getf(const std::string& k, float def) const {
    const std::string v = get(k);
    char* end = nullptr;
    const float f = strtof(v.c_str(), &end);
    return !v.empty() && end != v.c_str() && std::isfinite(f) ? f : def;
}
int Ini::geti(const std::string& k, int def) const {
    const std::string v = get(k);
    char* end = nullptr;
    const long n = strtol(v.c_str(), &end, 0);
    return !v.empty() && end != v.c_str() ? int(n) : def;
}
void Ini::set(const std::string& k, const std::string& v) {
    for (auto& p : kv)
        if (p.first == k) { p.second = v; return; }
    kv.emplace_back(k, v);
}
void Ini::seti(const std::string& k, int v) { set(k, fmt("%d", v)); }
}  // namespace util

// ============================================================================================
//  i18n: the texts of our rows, from Kerosene's own translations (strings.inc, by make_strings.py)
// ============================================================================================
namespace i18n {
static int g_lang = -1;  // -1: English
static uint64_t fnv1a(std::string_view s) {
    uint64_t h = 14695981039346656037ull;
    for (unsigned char c : s) h = (h ^ c) * 1099511628211ull;
    return h;
}
bool setLanguage(const std::string& code) {
    g_lang = -1;
    for (int i = 0; i < kLanguageCount; ++i)
        if (code == kLanguageCodes[i]) g_lang = i;
    return g_lang >= 0 || code == "en-US";
}
std::vector<const char*> codes() { return {std::begin(kLanguageCodes), std::end(kLanguageCodes)}; }
std::string tr(std::string_view english) {
    if (g_lang < 0 || english.empty()) return std::string(english);
    const uint64_t key = fnv1a(english);
    const Text* end = kTexts + std::size(kTexts);
    const Text* t = std::lower_bound(kTexts, end, key, [](const Text& a, uint64_t k) { return a.key < k; });
    return t != end && t->key == key && t->in[g_lang] ? std::string(t->in[g_lang]) : std::string(english);
}
}  // namespace i18n

// ============================================================================================
//  models: the people of the game by name (Kerosene's list)
// ============================================================================================
namespace models {
const Model* find(Kind k, uint64_t key) {
    static std::vector<Model> all;
    static std::unordered_map<uint64_t, size_t> at;
    if (k != PEDS) return nullptr;
    if (all.empty()) {
        all.reserve(std::size(kDefaultPeds));
        for (const char* line : kDefaultPeds) {  // category|name|0xKEY, the key only where the name doesn't give it
            const std::vector<std::string> parts = util::split(line, '|');
            if (parts.size() < 2) continue;
            Model m;
            m.category = util::trim(parts[0]), m.name = util::trim(parts[1]);
            if (parts.size() >= 3 && parts[2].size() > 2) m.key = strtoull(util::trim(parts[2]).c_str(), nullptr, 16);
            if (!m.key) m.key = util::modelKey(m.name);
            if (at.emplace(m.key, all.size()).second) all.push_back(m);
        }
    }
    const auto i = at.find(key);
    return i == at.end() ? nullptr : &all[i->second];
}
}  // namespace models

// The body each human model is built on, from the game's ped data (tools/re/gen_ped_bodies.py); as in wearlook.cpp.
namespace wearlook {
namespace {
struct BodyRow { uint32_t hash; char body; int scale; };
const BodyRow kBodies[] = {
#include "ped_bodies.inc"
};
}  // namespace
char bodyOf(uint64_t model, bool byName) {
    const models::Model* m = models::find(models::PEDS, model);
    if (!m || m->category.rfind("Animals", 0) == 0) return 0;
    const uint32_t h = util::joaat(m->name.c_str());
    const BodyRow* end = kBodies + std::size(kBodies);
    const BodyRow* r = std::lower_bound(kBodies, end, h, [](const BodyRow& a, uint32_t v) { return a.hash < v; });
    if (r != end && r->hash == h) return r->body;
    if (!byName) return 0;
    const std::string n = util::lower(m->name);
    return n.find("_f_") != std::string::npos ? 'f' : n.find("_m_") != std::string::npos ? 'm' : 0;
}
}  // namespace wearlook

namespace weapons {
const char* category(uint32_t w) {
    for (const CatWeapon& c : kCatalog)
        if (c.hash == w) return kCatNames[c.cat];
    return "";
}
}  // namespace weapons

// ============================================================================================
//  game
// ============================================================================================
namespace game {
namespace {
constexpr uint64_t kGetEntityModel = 0x6DEF2C9A2589560Cull, kRequestModel = 0x9DB903CF05D701C5ull, kHasModelLoaded = 0x622A2E49ED7C4747ull,
                   kModelNotNeeded = 0xD742B065B5269106ull, kNearbyPeds = 0x8173B594DC070A03ull;
constexpr uint64_t kFreeAimingAt = 0xF47CF152597E83EEull, kTargetEntity = 0x6637598F5199C222ull;
bool bool8(uint64_t cell) { return (cell & 0xFF) != 0; }
}  // namespace

bool nativeOk(uint64_t nid) {
    static std::vector<std::pair<uint64_t, bool>> cache;
    for (const auto& c : cache)
        if (c.first == nid) return c.second;
    const bool ok = nativeExists(nid) != FALSE;
    cache.emplace_back(nid, ok);
    return ok;
}
Ped me() { return PLAYER::PLAYER_PED_ID(); }
int player() { return PLAYER::GET_PLAYER_INDEX(); }
bool exists(const Entity& e) { return e.valid() && ENTITY::DOES_ENTITY_EXIST(e); }
bool isPed(const Entity& e) { return exists(e) && ENTITY::IS_ENTITY_A_PED(e); }
Vector3 coords(const Entity& e) { return ENTITY::GET_ENTITY_COORDS(e, FALSE); }
Vector3 vec(float x, float y, float z) { return Vector3{x, y, z, 0.f}; }
float dist(Vector3 a, Vector3 b) {
    const float dx = a.x - b.x, dy = a.y - b.y, dz = a.z - b.z;
    return std::sqrt(dx * dx + dy * dy + dz * dz);
}
uint64_t modelOf(const Entity& e) { return e.valid() ? vh::invoke<uint64_t>(kGetEntityModel, e) : 0; }
bool loadModel(uint64_t k, int timeoutMs) {
    if (!k) return false;
    vh::invoke<void>(kRequestModel, k, FALSE);
    for (int waited = 0; waited < timeoutMs; waited += 50) {
        if (bool8(vh::invoke<uint64_t>(kHasModelLoaded, k))) return true;
        WAIT(50);
        vh::invoke<void>(kRequestModel, k, FALSE);
    }
    return bool8(vh::invoke<uint64_t>(kHasModelLoaded, k));
}
void releaseModel(uint64_t k) {
    if (k) vh::invoke<void>(kModelNotNeeded, k);
}

// ---- the leads ---------------------------------------------------------------------------------
namespace {
constexpr uint32_t kJason = 0x072B3FF4u, kLucia = 0xD058819Fu;  // joaat("player_jason"), joaat("player_lucia")
constexpr uint64_t kLuciaBody = 0x6B13B6B43F959856ull, kJasonBody = 0xFBF1DAE41545B75Dull;
Ped leadNow(uint32_t hash) {
    const Entity pc = PERSCHAR::VI_GET_PERSISTENT_CHARACTER(hash);
    return pc.valid() ? Ped(PERSCHAR::_GET_PERSCHAR_PED_INDEX(pc)) : Ped{};
}
}  // namespace
// (Kerosene also keeps the models it has seen on them, for its Model Changer. Here: their own bodies, and what they wear now.)
int leadOfModel(uint64_t key) {
    if (!key) return -1;
    if (key == kJasonBody) return 1;
    if (key == kLuciaBody) return 0;
    for (int l : {1, 0}) {
        const Ped p = leadNow(l ? kJason : kLucia);
        if (exists(p) && modelOf(p) == key) return l;
    }
    return -1;
}
bool isLead(const Ped& p) { return exists(p) && (leadNow(kJason) == p || leadNow(kLucia) == p); }
// The lead you play, also while a menu has you in somebody else's body: theirs waits somewhere then, and nobody is to shoot it up.
Ped basePed() {
    static Ped last;
    static double at = -10;
    if (const double t = util::now(); t - at > 1) {
        at = t, last = Ped{};
        const uint32_t c = uint32_t(PLAYER::VI_GET_PLAYER_CHARACTER_HASH(0));
        if (c == kJason || c == kLucia) last = leadNow(c);
    }
    return last.valid() ? last : me();
}
bool transformed() { return false; }  // (Body Shape asks; its page isn't in this plugin)

// ---- making and taking away ----------------------------------------------------------------------
bool deleteEntity(Entity& e) {
    if (!exists(e)) { e = Entity{}; return true; }
    if (e == me()) return false;
    ENTITY::SET_ENTITY_AS_MISSION_ENTITY(e, TRUE, TRUE);
    Entity ref = e;
    if (ENTITY::IS_ENTITY_A_PED(ref)) PED::DELETE_PED(reinterpret_cast<Any>(&ref));
    else if (ENTITY::IS_ENTITY_A_VEHICLE(ref)) VEHICLE::DELETE_VEHICLE(reinterpret_cast<Any>(&ref));
    else ENTITY::DELETE_ENTITY(reinterpret_cast<Any>(&ref));
    if (ENTITY::DOES_ENTITY_EXIST(e)) {
        ref = e;
        ENTITY::DELETE_ENTITY(reinterpret_cast<Any>(&ref));
    }
    const bool gone = !ENTITY::DOES_ENTITY_EXIST(e);
    if (gone) e = Entity{};
    return gone;
}
namespace {
void show(const Entity& e) {
    if (!ENTITY::IS_ENTITY_VISIBLE(e)) ENTITY::SET_ENTITY_VISIBLE(e, TRUE);
}
}  // namespace
int createObjects(const std::vector<uint64_t>& keys, Vector3 pos, std::vector<Object>* out) {
    std::string why;
    int made = vspawn::objects(keys, pos, out, &why);
    if (!made && !vspawn::lastTimedOut())  // not that way at all: one by one, by ViceHook
        for (size_t i = 0; i < keys.size(); ++i, ++made)
            if (!spawnObject(keys[i], pos, &(*out)[i]) || !(*out)[i].valid()) break;
    for (const Object& o : *out)
        if (o.valid()) show(o);
    if (made < int(keys.size())) util::log("create %d objects: %d there: %s", int(keys.size()), made, why.c_str());
    return made;
}

// ---- who you aim at ------------------------------------------------------------------------------
namespace {
constexpr float kAimConeDeg = 12.f, kAimRange = 60.f;
constexpr double kConeGap = 0.2;
AimInfo g_lastAim;
int g_degVotes = 0, g_radVotes = 0, g_units = 0;  // 0 not known yet (degrees until then), 1 degrees, 2 radians

Vector3 dirFrom(Vector3 rot, bool degrees) {
    const float k = degrees ? 0.01745329252f : 1.0f, px = rot.x * k, yz = rot.z * k;
    return vec(-std::sin(yz) * std::cos(px), std::cos(yz) * std::cos(px), std::sin(px));
}
float dot(Vector3 a, Vector3 b) { return a.x * b.x + a.y * b.y + a.z * b.z; }
Vector3 norm(Vector3 v) {
    const float l = std::sqrt(dot(v, v));
    return l > 1e-5f ? vec(v.x / l, v.y / l, v.z / l) : vec(0, 1, 0);
}
bool aimPedOk(const Entity& e) { return isPed(e) && e != me() && !ENTITY::IS_ENTITY_DEAD(e) && !bodyguards::isBodyguard(e); }
void coneAim(AimInfo* info) {
    const Ped self = me();
    if (!self.valid()) return;
    const Vector3 cam = CAM::GET_GAMEPLAY_CAM_COORD();
    const Vector3 fwd = rotToDir(CAM::GET_GAMEPLAY_CAM_ROT(2));
    const float cosLimit = std::cos(kAimConeDeg * 0.01745329252f);
    float bestDist = kAimRange;
    Entity best;
    std::vector<Ped> all;
    nearbyNamed(&all);
    for (const Ped& p : all) {
        const Vector3 q = coords(p), v = vec(q.x - cam.x, q.y - cam.y, q.z - cam.z);
        const float len = std::sqrt(dot(v, v));
        if (len < 0.2f || len > kAimRange) continue;
        if (dot(v, fwd) / len >= cosLimit && len < bestDist && p != self && !limbs::is(p) && aimPedOk(p)) best = p, bestDist = len;
    }
    info->conePed = best;
    info->cone = best.valid() ? TRUE : FALSE;
}
template <typename Fill, typename Accept>
bool scanManaged(Fill fill, Accept accept) {  // the natives write a pointer to the game's own array: {.., .., count, .., .., references of 16 bytes}
    alignas(16) uint64_t buf[8] = {};
    fill(reinterpret_cast<Any>(buf));
    const uint64_t arr = buf[0];
    if (!util::readable(arr, 0x30)) return false;
    const uint64_t* q = reinterpret_cast<const uint64_t*>(arr);
    const uint64_t count = q[2];
    if (count > 512) return false;
    if (count == 0) return true;
    if (!util::readable(arr + 0x28, size_t(count) * 16)) return false;
    for (uint64_t i = 0; i < count; ++i) {
        Entity e;
        e.a = q[5 + i * 2], e.b = q[6 + i * 2];
        if (e.valid()) accept(e);
    }
    return true;
}
}  // namespace
void learnRotationUnits() {
    if (g_units != 0 || !CAM::IS_GAMEPLAY_CAM_RENDERING()) return;
    const Ped p = me();
    if (!p.valid()) return;
    const Vector3 cam = CAM::GET_GAMEPLAY_CAM_COORD(), rot = CAM::GET_GAMEPLAY_CAM_ROT(2);
    Vector3 tgt = coords(p);
    tgt.z += 0.4f;
    const Vector3 d = norm(vec(tgt.x - cam.x, tgt.y - cam.y, tgt.z - cam.z));
    const float dd = dot(dirFrom(rot, true), d), dr = dot(dirFrom(rot, false), d);
    if (std::fabs(dd - dr) < 0.4f) return;
    if (dd > 0.8f && dd > dr) ++g_degVotes;
    if (dr > 0.8f && dr > dd) ++g_radVotes;
    if (g_degVotes >= 12 && g_degVotes > g_radVotes * 4) g_units = 1;
    if (g_radVotes >= 12 && g_radVotes > g_degVotes * 4) g_units = 2;
}
Vector3 rotToDir(Vector3 rot) { return dirFrom(rot, g_units != 2); }
Entity aimedEntity() {
    Entity target;
    if (!PLAYER::GET_ENTITY_PLAYER_IS_FREE_AIMING_AT(player(), reinterpret_cast<Any>(&target))) return Entity{};
    return target;
}
Entity aimedPed(int* how, bool cone) {
    AimInfo info;
    Entity e;
    if (nativeOk(kFreeAimingAt)) {
        info.free = PLAYER::GET_ENTITY_PLAYER_IS_FREE_AIMING_AT(player(), reinterpret_cast<Any>(&e));
        if (info.free && aimPedOk(e)) info.freePed = e;
    }
    if (!info.freePed.valid() && nativeOk(kTargetEntity)) {
        e = Entity{};
        info.lock = PLAYER::GET_PLAYER_TARGET_ENTITY(player(), reinterpret_cast<Any>(&e));
        if (info.lock && aimPedOk(e)) info.lockPed = e;
    }
    if (cone && !info.freePed.valid() && !info.lockPed.valid()) coneAim(&info);
    if (info.freePed.valid()) info.ped = info.freePed, info.how = 1;
    else if (info.lockPed.valid()) info.ped = info.lockPed, info.how = 2;
    else if (info.conePed.valid()) info.ped = info.conePed, info.how = 3;
    if (how) *how = info.how;
    g_lastAim = info;
    return info.ped;
}
const AimInfo& lastAim() { return g_lastAim; }
void trackAim(double now) {
    static double coneAt = 0;
    const bool cone = now - coneAt >= kConeGap && PLAYER::IS_PLAYER_FREE_AIMING(player()) != FALSE;
    if (cone) coneAt = now;
    aimedPed(nullptr, cone);
}
std::vector<Ped> nearbyPeds(float radius, int max) {
    std::vector<Ped> out;
    const Ped self = me();
    if (!self.valid() || !nativeOk(kNearbyPeds)) return out;
    const Vector3 c = coords(self);
    scanManaged([&](Any buf) { PED::GET_PED_NEARBY_PEDS(self, buf, -1); }, [&](const Entity& e) {
        if (int(out.size()) >= max || e == self) return;
        for (const Ped& o : out)
            if (o == e) return;
        if (dist(coords(e), c) > radius) return;  // (first: for most that is all there is to ask)
        if (ENTITY::DOES_ENTITY_EXIST(e) && ENTITY::IS_ENTITY_A_PED(e) && !PED::IS_PED_A_PLAYER(e) && !limbs::is(e)) out.push_back(e);
    });
    return out;
}
void nearbyNamed(std::vector<Ped>* out) {
    out->clear();
    const Ped self = me();
    if (!self.valid() || !nativeOk(kNearbyPeds)) return;
    scanManaged([&](Any buf) { PED::GET_PED_NEARBY_PEDS(self, buf, -1); }, [&](const Entity& e) {
        if (e != self && std::find(out->begin(), out->end(), e) == out->end()) out->push_back(e);
        return true;
    });
}
std::vector<Vehicle> nearbyFast(float radius, int max, float speed) {
    std::vector<Vehicle> out;
    const Ped self = me();
    if (!self.valid() || !nativeOk(0x05DEF27D30079634ull)) return out;
    const Vector3 c = coords(self);
    scanManaged([&](Any buf) { PED::GET_PED_NEARBY_VEHICLES(self, buf); }, [&](const Entity& e) {
        if (int(out.size()) < max && ENTITY::GET_ENTITY_SPEED(e) >= speed && ENTITY::DOES_ENTITY_EXIST(e) && ENTITY::IS_ENTITY_A_VEHICLE(e) && dist(coords(e), c) <= radius &&
            std::find(out.begin(), out.end(), e) == out.end()) out.push_back(e);
        return true;
    });
    return out;
}
Vehicle vehicle() { return PED::GET_VEHICLE_PED_IS_USING(me(), FALSE); }
std::vector<Vehicle> nearbyVehicles(float radius, int max) {
    constexpr uint64_t kNearbyVehicles = 0x05DEF27D30079634ull;  // GET_PED_NEARBY_VEHICLES
    std::vector<Vehicle> out;
    const Ped self = me();
    if (!self.valid() || !nativeOk(kNearbyVehicles)) return out;
    const Vector3 c = coords(self);
    const Vehicle mine = vehicle();
    scanManaged([&](Any buf) { PED::GET_PED_NEARBY_VEHICLES(self, buf); }, [&](const Entity& e) {
        if (int(out.size()) >= max || e == mine) return;
        for (const Vehicle& o : out)
            if (o == e) return;
        if (ENTITY::DOES_ENTITY_EXIST(e) && ENTITY::IS_ENTITY_A_VEHICLE(e) && dist(coords(e), c) <= radius) out.push_back(e);
    });
    return out;
}
}  // namespace game

// ============================================================================================
//  the engine's two, who is with you, and where the game keeps an entity
// ============================================================================================
namespace engine {
namespace ped {
bool isDown(Handle h) {  // dead or out of a fight (never IS_PED_DEAD_OR_DYING and the like: called on everybody each tick they hung the game)
    const Entity p = toEntity(h);
    if (!game::exists(p) || ENTITY::IS_ENTITY_DEAD(p)) return true;
    const int hp = ENTITY::GET_ENTITY_HEALTH(p);
    return hp <= 20 || (hp <= 100 && PED::IS_PED_RAGDOLL(p));
}
}  // namespace ped
namespace weapon {
uint32_t held(Handle h) {
    alignas(16) uint64_t out[2] = {};
    vh::invoke<uint64_t>(0x465FE2ABC5781BB4ull, toEntity(h), out, 0, FALSE);  // GET_CURRENT_PED_WEAPON(ped, Hash*, int, bool)
    return uint32_t(out[0]);
}
}  // namespace weapon
}  // namespace engine
namespace bodyguards {
// Who fights for you: whoever is in your group (every menu puts its guards there), or on your side: the game takes the group away while you're wanted, and
// its people go by the side alone then. The other lead is on it too, but is no guard. Kerosene's own list isn't known here.
bool isBodyguard(const engine::Handle& h) {
    const Entity p = toEntity(h), self = game::me();
    if (!game::exists(p) || p == self) return false;
    const Entity group = PED::GET_PED_GROUP_INDEX(self);
    if (group.valid() && PED::IS_PED_GROUP_MEMBER(p, group, FALSE)) return true;
    const Hash side = PED::GET_PED_RELATIONSHIP_GROUP_HASH(self);
    return side && PED::GET_PED_RELATIONSHIP_GROUP_HASH(p) == side && !game::isLead(p);
}
}  // namespace bodyguards
namespace wardrobe {
bool isStoryCharacter(const Ped& p) { return game::isLead(p); }
}  // namespace wardrobe
namespace failsafe {
void beforeChange(const char*) {}
}  // namespace failsafe
namespace vmods {
namespace {
constexpr uint64_t kEntityResolve = 0x007BA630;  // entity* (const guid16*)
uint64_t guardedResolve(uint64_t fn, uint64_t a, uint64_t b) {
    alignas(16) uint64_t guid[2] = {a, b};
    __try {
        return reinterpret_cast<uint64_t(__fastcall*)(const void*)>(fn)(guid);
    } __except (EXCEPTION_EXECUTE_HANDLER) {
        return 0;
    }
}
}  // namespace
bool inspect(const Entity& e, Info* out) {  // (only where it is: a car's parts aren't asked for here)
    *out = Info{};
    if (!bodyshape::supported(nullptr)) return false;
    out->entity = guardedResolve(reinterpret_cast<uint64_t>(getGameBase()) + kEntityResolve, e.a, e.b);
    return true;
}
}  // namespace vmods
