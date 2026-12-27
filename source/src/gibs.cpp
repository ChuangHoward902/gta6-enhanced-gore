// SPDX-License-Identifier: PolyForm-Noncommercial-1.0.0
// Required Notice: Copyright (c) 2026 ChuangHoward902 (https://github.com/ChuangHoward902/gta6-enhanced-gore)
// gibs.cpp: the pieces of a body the game's own effects throw about (brain, muscle, bones), as objects that stay (Deep
// Wounds puts them in a wound).
//
// They are models of an effect file, core_blood: no object has one, and what they're made of is a shader only particles are
// drawn with. But an object draws whatever model its draw handler (+0x28 of the object) points at (+8), looked at every
// frame. So an object of the game's own flesh (gore_mesh01) is pointed at a model of ours: the piece's shapes, the
// object's own shader and numbers, and the piece's textures (a material has a table with their numbers beside its numbers).
// Of the game's own memory only that one pointer of an object we made changes. The models are found by name in the game's
// store of model files (DwdStore), read with everything else under SEH and by build 1.0.2.1's layout only; ours stay in
// memory for good, a few hundred bytes a piece, as the game may still draw one after Kerosene is unloaded.
#include "kerosene.h"

namespace gibs {
namespace {
const char* const kNames[kPieces] = {"ptfx_model_gore_brain_l", "ptfx_model_gore_brain_s1", "ptfx_model_gore_brain_s2", "ptfx_model_gore_muscle_01",
                                     "ptfx_model_gore_bone_01", "ptfx_model_gore_bone_02", "ptfx_model_gore_bone_03"};
const uint32_t kAsset = util::joaat("core_blood");
bool g_asked = false;
}  // namespace

bool ready() {
    g_asked = true;
    if (STREAMING::HAS_NAMED_PTFX_ASSET_LOADED(kAsset)) return true;
    STREAMING::REQUEST_NAMED_PTFX_ASSET(kAsset);
    return false;
}
void use() { GRAPHICS::USE_PARTICLE_FX_ASSET(int(kAsset)); }
void release() {
    if (g_asked) STREAMING::REMOVE_NAMED_PTFX_ASSET(kAsset);
    g_asked = false;
}

#if defined(_WIN32) && defined(_MSC_VER)
namespace {
constexpr uint32_t kStore = 0x0A92E700;  // and what everything found from there must be (their classes' function tables)
constexpr uint32_t kList = 0x0619BB68, kModel = 0x061FFFD0, kGroup = 0x065F6D88, kHandler = 0x0646E360;
constexpr size_t kModelSize = 0xE0, kGroupSize = 0x40, kMaterialSize = 0x40, kBuffersSize = 0x20;

bool peek(uintptr_t a, void* out, size_t n) {
    __try {
        memcpy(out, reinterpret_cast<const void*>(a), n);
        return true;
    } __except (EXCEPTION_EXECUTE_HANDLER) {
        return false;
    }
}
template <class T> T at(uintptr_t a) {
    T v{};
    return a > 0x10000 && peek(a, &v, sizeof v) ? v : T{};
}
uint64_t ptr(uintptr_t a) { return at<uint64_t>(a); }
bool is(uintptr_t a, uint32_t table) { return ptr(a) == reinterpret_cast<uintptr_t>(getGameBase()) + table; }

// One of the game's files of models, by its key; 0 while it isn't loaded.
uintptr_t fileOf(uint64_t key) {
    const uintptr_t store = reinterpret_cast<uintptr_t>(getGameBase()) + kStore;
    char name[8] = {};
    const uint32_t buckets = at<uint32_t>(store + 0x98);
    if (!bodyshape::supported() || !peek(store + 0x18, name, 8) || memcmp(name, "DwdStore", 8) || !buckets || at<uint32_t>(store + 0x40) != 8) return 0;
    uint32_t i = at<uint32_t>(ptr(store + 0x90) + 4 * (key % buckets));
    struct Node { uint64_t key; uint32_t slot, next; } node{};
    for (int steps = 0; i != ~0u && steps < 64; ++steps, i = node.next) {
        if (!peek(ptr(store + 0x80) + 16ull * i, &node, sizeof node)) return 0;
        if (node.key != key) continue;
        const uintptr_t list = ptr(ptr(store + 0x38) + 8ull * node.slot);
        return is(list, kList) ? list : 0;
    }
    return 0;
}
// The piece's model in the game, 0 while its file isn't loaded.
uintptr_t modelOf(Piece p) {
    const uintptr_t list = fileOf(util::modelKey("core_blood"));
    const uint32_t want = util::joaat(kNames[p]);
    for (uint32_t k = 0, n = list ? at<uint16_t>(list + 0x28) : 0; k < n && k < 64; ++k)
        if (at<uint32_t>(ptr(list + 0x20) + 4 * k) == want) {
            const uintptr_t m = ptr(ptr(list + 0x30) + 8 * k);
            return is(m, kModel) ? m : 0;
        }
    return 0;
}
// A model's one material, 0 when it has more or less than one.
uintptr_t materialOf(uintptr_t model) {
    const uintptr_t group = ptr(model + 0x10);
    return is(group, kGroup) && at<uint16_t>(group + 0x18) == 1 ? ptr(ptr(group + 0x10)) : 0;
}

struct Made { uint64_t from[4] = {}; uint64_t* model = nullptr; };
Made g_made[kPieces];
Made g_nothing;  // the object's own model without a shape in it: what waits draws that
constexpr size_t kRoom = 1 << 16;
size_t g_used = 0;
uint64_t* room(size_t words) {  // kept for good: the game may still draw it
    static uint8_t* const all = static_cast<uint8_t*>(VirtualAlloc(nullptr, kRoom, MEM_COMMIT | MEM_RESERVE, PAGE_READWRITE));
    if (!all || g_used + words * 8 > kRoom) return nullptr;
    uint64_t* const w = reinterpret_cast<uint64_t*>(all + g_used);
    g_used += words * 8;
    return w;
}

// Our model of a piece for objects that draw `own`: made once, and again when the game has loaded either anew.
uint64_t ours(Piece p, uintptr_t own) {
    const uintptr_t piece = modelOf(p), mine = materialOf(own), theirs = piece ? materialOf(piece) : 0;
    const uint64_t numbers = mine ? ptr(ptr(mine + 0x30)) : 0, textures = theirs ? ptr(ptr(theirs + 0x30) + 0x10) : 0;
    if (!numbers || !textures || !ptr(theirs + 0x10)) return 0;
    Made& m = g_made[p];
    const uint64_t from[4] = {piece, own, numbers, textures};
    if (m.model && !memcmp(m.from, from, sizeof from)) return reinterpret_cast<uint64_t>(m.model);
    constexpr size_t group = kModelSize / 8, entry = group + kGroupSize / 8, material = entry + 2, buffers = material + kMaterialSize / 8, all = buffers + kBuffersSize / 8;
    if (g_used + all * 8 > kRoom) return 0;
    uint64_t* const w = room(all);
    if (!w || !peek(piece, w, kModelSize) || !peek(ptr(own + 0x10), w + group, kGroupSize) || !peek(mine, w + material, kMaterialSize) || !peek(ptr(mine + 0x30), w + buffers, kBuffersSize)) return 0;
    w[2] = reinterpret_cast<uint64_t>(w + group);
    w[group + 2] = reinterpret_cast<uint64_t>(w + entry);
    w[entry] = reinterpret_cast<uint64_t>(w + material);
    w[material + 2] = ptr(theirs + 0x10);  // which textures the game loads finer when this is seen from near
    w[material + 6] = reinterpret_cast<uint64_t>(w + buffers);
    w[buffers + 2] = textures;
    memcpy(m.from, from, sizeof from);
    m.model = w;
    return reinterpret_cast<uint64_t>(w);
}
// `own` with none of its four levels of shapes (+0x50 on, {shapes, how many} each): nothing is drawn of it.
uint64_t nothing(uintptr_t own) {
    Made& m = g_nothing;
    if (m.model && m.from[1] == own) return reinterpret_cast<uint64_t>(m.model);
    constexpr size_t kLevels = 4, model = kModelSize / 8;
    uint64_t* const w = room(model + kLevels * 2);
    if (!w || !peek(own, w, kModelSize)) return 0;
    for (size_t i = 0; i < kLevels; ++i) {
        const uint64_t level = w[10 + i];
        if (!level) continue;
        uint64_t* const to = w + model + i * 2;
        if (!peek(level, to, 16)) return 0;
        to[1] &= ~0xFFFFull;
        w[10 + i] = reinterpret_cast<uint64_t>(to);
    }
    m.from[1] = own, m.model = w;
    return reinterpret_cast<uint64_t>(w);
}
// Where it's said what an object draws, 0 while nothing draws it; own: the model it has by itself, whatever it wears now.
uintptr_t drawnBy(const Object& o, uint64_t* now, uint64_t* own) {
    vmods::Info i;
    if (!game::exists(o) || !vmods::inspect(o, &i) || !i.entity) return 0;
    const uintptr_t handler = ptr(uintptr_t(i.entity) + 0x28);
    if (!is(handler, kHandler)) return 0;
    *now = *own = ptr(handler + 8);
    for (const Made& m : g_made)
        if (m.model && *now == reinterpret_cast<uint64_t>(m.model)) *own = m.from[1];
    if (g_nothing.model && *now == reinterpret_cast<uint64_t>(g_nothing.model)) *own = g_nothing.from[1];
    return is(*own, kModel) ? handler + 8 : 0;
}
bool put(uintptr_t a, uint64_t v) {
    __try {
        InterlockedExchange64(reinterpret_cast<volatile LONG64*>(a), LONG64(v));
        return true;
    } __except (EXCEPTION_EXECUTE_HANDLER) {
        return false;
    }
}
}  // namespace

int models(uint64_t file, uint64_t* out, int most) {
    const uintptr_t list = file ? fileOf(file) : 0;
    int n = 0;
    for (uint32_t k = 0, all = list ? at<uint16_t>(list + 0x28) : 0; k < all && n < most; ++k) {
        const uintptr_t m = ptr(ptr(list + 0x30) + 8 * k);
        if (is(m, kModel)) out[n++] = m;
    }
    return n;
}
bool wear(const Object& o, Piece p) {
    uint64_t now = 0, own = 0;
    const uintptr_t at = drawnBy(o, &now, &own);
    if (!at) return false;
    if (g_made[p].model && now == reinterpret_cast<uint64_t>(g_made[p].model)) return true;
    const uint64_t to = ours(p, own);
    return to && put(at, to);
}
bool rest(const Object& o) {
    uint64_t now = 0, own = 0;
    const uintptr_t at = drawnBy(o, &now, &own);
    const uint64_t to = at ? nothing(own) : 0;
    return to && (now == to || put(at, to));
}
bool plain(const Object& o) {
    uint64_t now = 0, own = 0;
    const uintptr_t at = drawnBy(o, &now, &own);
    return at && (now == own || put(at, own));
}
#else
bool wear(const Object&, Piece) { return false; }
bool rest(const Object&) { return false; }
bool plain(const Object&) { return false; }
int models(uint64_t, uint64_t*, int) { return 0; }
#endif
}  // namespace gibs
