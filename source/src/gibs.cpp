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
#if defined(_WIN32) && defined(_MSC_VER)
#include <atomic>
#include <thread>
#include "guttex.h"
#endif

namespace gibs {
namespace {
const char* const kNames[kPieces] = {"ptfx_model_gore_brain_l", "ptfx_model_gore_brain_s1", "ptfx_model_gore_brain_s2", "ptfx_model_gore_muscle_01",
                                     "ptfx_model_gore_bone_01", "ptfx_model_gore_bone_02", "ptfx_model_gore_bone_03"};
const uint32_t kAsset = util::joaat("core_blood");
void letSender();  // the thread that sends the pictures must be over before the plugin goes
bool g_asked = false;
}  // namespace

// Asked for even when the game has it already: what nobody asked for it may unload at any time, and our models of brain, muscle and bones use its shapes.
bool ready() {
    const bool there = STREAMING::HAS_NAMED_PTFX_ASSET_LOADED(kAsset);
    if (!g_asked || !there) STREAMING::REQUEST_NAMED_PTFX_ASSET(kAsset);
    g_asked = true;
    return there;
}
void use() { GRAPHICS::USE_PARTICLE_FX_ASSET(int(kAsset)); }
void release() {
    letSender();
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
Made g_made[kAll];
Made g_nothing;  // the object's own model without a shape in it: what waits draws that
constexpr size_t kRoom = 1 << 18;
size_t g_used = 0;
uint64_t* room(size_t words) {  // kept for good: the game may still draw it
    static uint8_t* const all = static_cast<uint8_t*>(VirtualAlloc(nullptr, kRoom, MEM_COMMIT | MEM_RESERVE, PAGE_READWRITE));
    if (!all || g_used + words * 8 > kRoom) return nullptr;
    uint64_t* const w = reinterpret_cast<uint64_t*>(all + g_used);
    g_used += words * 8;
    return w;
}

// ---- intestines ------------------------------------------------------------------------------------
// The game has none, so these shapes and pictures are ours. They come with the plugin as two of its resources (1 the shapes, 2 the
// pictures; without them guts() stays false and a wound is filled as it was before), and go to the card once, for good:
//  - shapes, already in the game's own packed way (points of 24 bytes, triangles in lots of at most 128), into buffers the game makes;
//  - pictures through the device the game draws with (guttex.h), each at a place of its own in the game's one big list of them;
//  - a table of six numbers in that list for each model, where the game keeps those of all materials: colour, roughness, two of the
//    game's plain ones, roughness again, bumps. The word beside a table's address says whether the card has been given it: 0, not yet.
constexpr int kGuts = kAll - GutsBelly, kPictures = 3, kSets = GutsSwing0 - GutsBelly + 3;  // (the three parts of each thing that swings share their pictures, and so do the three of the rim)
constexpr int setOf(int shape) { return shape < GutsSwing0 - GutsBelly ? shape : shape < GutsTorn0 - GutsBelly ? kSets - 3 : shape < GutsRimT - GutsBelly ? kSets - 2 : kSets - 1; }
constexpr uint32_t kDevice = 0x075DF048, kPlaces = 0x0A943AA8, kPlacesSize = 0x075DF190, kNewTable = 0x000F9F00, kNewBuffer = 0x04EC54F0, kSeeVertices = 0x04EC5A70, kSeePacked = 0x04EC5BB0, kView = 0x061ECDA0;
#pragma pack(push, 1)
struct ShapeHead { char name[16]; uint32_t levels; float middle[3], reach, low[3], high[3]; };
struct LevelHead { uint32_t points, pointBytes, lots, triangles, corners, packedBytes; float low[3], high[3]; };
#pragma pack(pop)
constexpr size_t kLayout = 0x140;  // what a point is made of, as the game has it
struct Guts {
    ShapeHead head{};
    const uint8_t* level[4] = {};  // in the resource: a LevelHead and what follows it
    uint64_t shapes[4] = {}, table = 0;
};
struct Making {
    int step = 0;  // -1: it can't be done here
    Guts all[kGuts];
    guttex::Image pictures[kSets * kPictures];
    uint32_t number[kSets * kPictures] = {};
    guttex::Upload upload;
    std::thread sender;
    std::atomic<int> sent{0};  // 1 it's on its way, -1 it isn't
    double since = 0, most = 0;  // most: the longest a frame had to wait for it
    int next = 0;
};
Making g_guts;

// Memory for good, on 64 bytes: the game reads boxes in it as whole 16-byte lots.
uint8_t* keep(size_t n) {
    static uint8_t* const all = static_cast<uint8_t*>(VirtualAlloc(nullptr, kRoom, MEM_COMMIT | MEM_RESERVE, PAGE_READWRITE));
    static size_t used = 0;
    n = (n + 63) & ~size_t(63);
    if (!all || used + n > kRoom) return nullptr;
    used += n;
    return all + used - n;
}
const uint8_t* resource(int id, uint32_t* size) {
    HMODULE self = nullptr;
    if (!GetModuleHandleExW(GET_MODULE_HANDLE_EX_FLAG_FROM_ADDRESS | GET_MODULE_HANDLE_EX_FLAG_UNCHANGED_REFCOUNT, reinterpret_cast<LPCWSTR>(&kStore), &self)) return nullptr;
    const HRSRC r = FindResourceW(self, MAKEINTRESOURCEW(id), MAKEINTRESOURCEW(10));  // RT_RCDATA
    const HGLOBAL g = r ? LoadResource(self, r) : nullptr;
    *size = r ? SizeofResource(self, r) : 0;
    return g ? static_cast<const uint8_t*>(LockResource(g)) : nullptr;
}
// Where everything is in the two resources. False: they aren't there, or aren't what they should be.
bool readGuts() {
    uint32_t size = 0, n = 0;
    const uint8_t* p = resource(1, &size);
    if (!p || size < 8 || (memcpy(&n, p + 4, 4), n) != kGuts) return false;
    size_t at = 8;
    for (Guts& g : g_guts.all) {
        if (at + sizeof g.head > size) return false;
        memcpy(&g.head, p + at, sizeof g.head), at += sizeof g.head;
        if (!g.head.levels || g.head.levels > 4) return false;
        for (uint32_t k = 0; k < g.head.levels; ++k) {
            LevelHead l;
            if (at + sizeof l > size) return false;
            memcpy(&l, p + at, sizeof l), g.level[k] = p + at;
            at += sizeof l + kLayout + size_t(l.pointBytes) + l.packedBytes;
            if (at > size) return false;
        }
    }
    p = resource(2, &size);
    if (!p || size < 8 || memcmp(p, "GTX1", 4) || (memcpy(&n, p + 4, 4), n) != kSets * kPictures) return false;
    at = 8;
    for (guttex::Image& i : g_guts.pictures) {
        uint32_t h[5];  // how wide and high, levels, format, bytes
        if (at + sizeof h > size) return false;
        memcpy(h, p + at, sizeof h), at += sizeof h;
        i.w = h[0], i.h = h[1], i.mips = h[2], i.format = DXGI_FORMAT(h[3]), i.data = p + at, at += h[4];
        uint64_t bytes = 0;
        for (uint32_t m = 0; m < i.mips && m < 16; ++m) bytes += uint64_t(guttex::level(i, m).row) * guttex::level(i, m).rows;
        if (at > size || bytes != h[4]) return false;
    }
    return true;
}
// One of the game's buffers, a copy of `b` (0x40 bytes) with our bytes in it; it makes a view of them as well.
bool buffer(uint8_t* b, const void* data, uint32_t bytes, bool points) {
    auto* const view = reinterpret_cast<uint64_t*>(keep(0x20));
    if (!view) return false;
    const uintptr_t game = reinterpret_cast<uintptr_t>(getGameBase());
    view[0] = game + kView, view[1] = reinterpret_cast<uint64_t>(b), view[2] = 0xFFFFFFFFFFFF0214ull, view[3] = 0;
    const uint32_t words = bytes / 4;
    memcpy(b + 8, &words, 4), memset(b + 0x18, 0, 0x28), memcpy(b + 0x28, &view, 8);
    uint64_t from[5] = {reinterpret_cast<uint64_t>(data), bytes, 0, 0, 0};
    uint32_t all[3] = {0, words, 0};
    __try {
        if (!reinterpret_cast<uint8_t (*)(void*, void*)>(game + kNewBuffer)(b, from)) return false;
        if (points) reinterpret_cast<void (*)(void*, void*, uint32_t, uint32_t)>(game + kSeeVertices)(view, b, 0, words);
        else reinterpret_cast<void (*)(void*, void*, void*)>(game + kSeePacked)(view, b, all);
        return view[3] != 0;
    } __except (EXCEPTION_EXECUTE_HANDLER) {
        return false;
    }
}
// The shapes of one level, as the game has them: {models, how many}; made like those of `piece`.
uint64_t shapesOf(const uint8_t* from, uintptr_t piece, float reach) {
    LevelHead l;
    memcpy(&l, from, sizeof l), from += sizeof l;
    const uintptr_t model = ptr(ptr(ptr(piece + 0x50))), shape = ptr(ptr(model + 8)), packed = ptr(ptr(shape + 0x40));
    uint8_t *layout = keep(kLayout), *e = keep(0xC0), *pb = keep(0x40), *lots = keep(0x20), *m = keep(0x80), *materials = keep(0x40);
    if (!layout || !e || !pb || !lots || !m || !materials || !peek(shape, e, 0xC0) || !peek(packed, pb, 0x40) || !peek(model, m, 0x40)) return 0;
    const auto set = [](uint8_t* a, auto v) { memcpy(a, &v, sizeof v); };
    memcpy(layout, from, kLayout), from += kLayout;
    uint8_t* const points = e + 0x50;
    if (!buffer(points, from, l.pointBytes, true) || !buffer(pb, from + l.pointBytes, l.packedBytes, false)) return 0;
    set(points + 0x40, layout);
    memset(lots, 0, 0x20);
    const uint64_t counts = uint64_t(l.triangles) | uint64_t(l.corners * 2) << 23;
    set(lots, pb), set(lots + 8, uint16_t(l.lots)), memcpy(lots + 10, &counts, 6);
    set(e + 8, points), set(e + 0x40, lots);
    for (int i = 0; i < 3; ++i) set(e + 0xA0 + 4 * i, -reach), set(e + 0xB0 + 4 * i, reach);
    for (int i = 0; i < 4; ++i) set(m + 0x50 + 4 * i, l.low[i % 3]), set(m + 0x60 + 4 * i, l.high[i % 3]);
    set(m + 0x40, e), set(m + 0x48, m), set(m + 0x70, m + 0x48), set(m + 0x78, uint64_t(0x10001));
    set(m + 8, m + 0x40), set(m + 0x18, m + 0x50);
    memset(materials, 0, 0x40), set(m + 0x20, materials);  // which material each shape has: the first. The list of `piece` goes with the game's file (issue 10)
    return reinterpret_cast<uint64_t>(m + 0x70);
}
// A place in the game's list for a picture: that of a view of four bytes nobody needs. Its number there; 0 when there is none.
uint32_t placeOf(uintptr_t piece, uint64_t* place) {
    static const uint32_t none[4] = {};
    const uintptr_t shape = ptr(ptr(ptr(ptr(ptr(piece + 0x50))) + 8)), packed = ptr(ptr(shape + 0x40));
    uint8_t* const b = keep(0x40);
    if (!b || !peek(packed, b, 0x40) || !buffer(b, none, sizeof none, false)) return 0;
    *place = ptr(ptr(reinterpret_cast<uintptr_t>(b) + 0x28) + 0x18);
    const uintptr_t game = reinterpret_cast<uintptr_t>(getGameBase()), first = ptr(game + kPlaces), size = ptr(game + kPlacesSize);
    return first && *place > first && *place - first < size && !((*place - first) & 31) ? uint32_t((*place - first) / 32) : 0;
}
uint64_t newTable(const uint32_t (&numbers)[8]) {
    alignas(16) uint64_t got[2] = {};
    __try {
        reinterpret_cast<void* (*)(uint64_t*, uint64_t)>(reinterpret_cast<uintptr_t>(getGameBase()) + kNewTable)(got, sizeof numbers);
        if (got[0]) memcpy(reinterpret_cast<void*>(got[0]), numbers, sizeof numbers);
        return got[0];
    } __except (EXCEPTION_EXECUTE_HANDLER) {
        return 0;
    }
}
void send() {  // on a thread of its own: copying sixteen megabytes and making thirty pictures takes longer than a frame
    g_guts.sent = guttex::start(reinterpret_cast<ID3D12Device*>(ptr(reinterpret_cast<uintptr_t>(getGameBase()) + kDevice)), g_guts.pictures, kSets * kPictures, &g_guts.upload) ? 1 : -1;
}
void letSender() {
    if (g_guts.sender.joinable() && g_guts.step == 1) g_guts.sender.join(), g_guts.sender = std::thread(), g_guts.step = g_guts.sent > 0 ? 2 : -1;
}
bool failed(const char* what) {
    util::log("gibs: no intestines (%s; step %d, %lX)", what, g_guts.upload.step, g_guts.upload.said);
    g_guts.step = -1;
    return false;
}

// Our model of a piece for objects that draw `own`: made once, and again when the game has loaded either anew.
uint64_t ours(Piece p, uintptr_t own) {
    const bool guts = p >= GutsBelly;
    if (guts && g_guts.step != 5) return 0;
    const uintptr_t piece = modelOf(guts ? Muscle : p), mine = materialOf(own), theirs = piece ? materialOf(piece) : 0;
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
    if (guts) {
        const Guts& g = g_guts.all[p - GutsBelly];
        w[material + 2] = ptr(mine + 0x10);
        w[buffers + 2] = g.table, w[buffers + 3] = 0;
        float box[12] = {g.head.middle[0], g.head.middle[1], g.head.middle[2], g.head.reach, g.head.low[0], g.head.low[1], g.head.low[2], 0, g.head.high[0], g.head.high[1], g.head.high[2], 0};
        uint32_t was[12];
        memcpy(was, w + 4, sizeof was), memcpy(box + 7, was + 7, 4), memcpy(box + 11, was + 11, 4);
        memcpy(w + 4, box, sizeof box);
        const float until[3] = {3.f, 8.f, 9998.f};  // metres
        for (uint32_t i = 0; i < 4; ++i) {
            const bool there = i < g.head.levels;
            const float to = i + 1 < g.head.levels && i < 3 ? until[i] : 9998.f;
            const uint32_t drawn = there ? 0x7F01 : 0;
            w[10 + i] = there ? g.shapes[i] : 0;
            memcpy(reinterpret_cast<uint8_t*>(w) + 0x70 + 4 * i, &to, 4), memcpy(reinterpret_cast<uint8_t*>(w) + 0x80 + 4 * i, &drawn, 4);
        }
    }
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
bool makingGuts() { return g_guts.step >= 0 && g_guts.step < 5; }
bool guts() {
    Making& g = g_guts;
    if (g.step < 0 || g.step == 5) {
        if (g.step == 5 && g.upload.queue && util::now() - g.since > 5) guttex::letGo(&g.upload);
        return g.step == 5;
    }
    if (!ready()) return false;
    const uintptr_t piece = modelOf(Muscle);
    if (!piece) return false;
    struct Watch {
        double from = util::now();
        ~Watch() { g_guts.most = std::max(g_guts.most, util::now() - from); }
    } watch;
    if (g.step == 0) {
        if (!readGuts()) return failed("they didn't come with the plugin");
        if (!ptr(reinterpret_cast<uintptr_t>(getGameBase()) + kDevice)) return failed("no device");
        g.step = 1, g.since = util::now();
        g.sender = std::thread(send);
    } else if (g.step == 1) {
        if (!g.sent) return false;
        g.sender.join();
        if (g.sent < 0) return failed("the pictures");
        g.step = 2;
    } else if (g.step == 2) {
        if (!guttex::done(g.upload)) return util::now() - g.since > 30 ? failed("the pictures never came") : false;
        g.step = 3, g.next = 0;
    } else if (g.step == 3) {  // one a frame
        const int i = g.next;
        uint64_t place = 0;
        g.number[i] = placeOf(piece, &place);
        if (!g.number[i] || !guttex::view(reinterpret_cast<ID3D12Device*>(ptr(reinterpret_cast<uintptr_t>(getGameBase()) + kDevice)), g.upload.made[i], g.pictures[i], place)) return failed("a picture's place");
        if (++g.next == kSets * kPictures) g.step = 4, g.next = 0;
    } else if (g.step == 4) {
        Guts& one = g.all[g.next / 4];
        const int k = g.next % 4;
        if (k == 0) {
            const uint32_t* const mine = g.number + setOf(g.next / 4) * kPictures;
            uint32_t numbers[8];
            if (!peek(ptr(ptr(materialOf(piece) + 0x30) + 0x10), numbers, sizeof numbers)) return failed("no table to go by");
            numbers[0] = mine[0], numbers[1] = numbers[4] = mine[2], numbers[5] = mine[1];
            if (!(one.table = newTable(numbers))) return failed("no table");
        }
        float reach = 0;
        for (int i = 0; i < 3; ++i) reach += std::max(one.head.low[i] * one.head.low[i], one.head.high[i] * one.head.high[i]);
        if (k < int(one.head.levels) && !(one.shapes[k] = shapesOf(one.level[k], modelOf(BrainLarge), std::sqrt(reach)))) return failed("the shapes");
        if (++g.next == kGuts * 4) g.step = 5, util::log("gibs: intestines ready after %.1f s, at most %.1f ms of a frame", util::now() - g.since, g.most * 1000), g.since = util::now();
    }
    return false;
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
bool guts() { return false; }
bool makingGuts() { return false; }
bool wear(const Object&, Piece) { return false; }
bool rest(const Object&) { return false; }
bool plain(const Object&) { return false; }
int models(uint64_t, uint64_t*, int) { return 0; }
namespace {
void letSender() {}
}
#endif
}  // namespace gibs
