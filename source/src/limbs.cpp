// SPDX-License-Identifier: PolyForm-Noncommercial-1.0.0
// Required Notice: Copyright (c) 2026 ChuangHoward902 (https://github.com/ChuangHoward902/gta6-enhanced-gore)
// Kerosene - Enhanced Gore: limbs that stay (Sandbox > Enhanced Gore > Limbs Stay). What a gun takes off somebody flies off and lies there.
//
// By itself the game only hides what comes off: it notes the bones of that part, puts a stump on and lets blood fly (0x033A8E00). Nothing falls. So
// here the person is made once more, in the same clothes and held the same way, and of this copy only the limb is drawn (bodyshape::onlyLimb): it is
// the person's own arm or leg, with their skin, their sleeve and their shoe.
//
// How a limb comes about (game build 1.0.2.1 only, as the rest of Enhanced Gore):
//   Stand-ins. Making a person takes the game a third of a second, dressing one a tenth. Nearly all men have one skeleton and nearly all women another,
//   whatever model they are (the rest are matched bone by bone). So while you carry a gun, two men and two women are kept ready, frozen, touching nothing.
//   dressAhead()  while you aim at somebody, one of them gets their look, skin and clothes (metaped::copyLook), less what isn't an arm's; another less what isn't a
//           thigh's or a neck's (a shirt's hem). The game is shown them all along, for it draws somebody only some frames after they're shown.
//   lost()  it's to come off: how the person holds themselves is noted, bone by bone, and the best of the stand-ins is taken; one that hasn't their look yet gets it now.
//   tick()  once it has that, only the limb is left of it, and lies exactly where theirs is. In the same frame theirs goes (wounds::comesOff), and this one flies the way
//           the bullet went, into somebody, a wall, or to the ground, where it ends flat (plan). It stays as long as flesh stays.
//   Nobody ever sees a stand-in whole: from the moment it's made till it's deleted nothing of it is drawn (bodyshape::noneOfIt) but the limb.
//   The cut.  Skin and sleeve close over it (bodyshape::onlyLimb). On that sits a lump of flesh with two strands of muscle and a bone, of the pieces the game's
//           own effects throw about (gibs.cpp): objects that each stand-in brings along, moved with the limb. The effect for a head paints what is around them red.
// Or nothing falls: the flesh is shot off, and the bare bone stays on the body (see "down to the bone").
// The copies are people to the game, so everything of Kerosene's that goes through people leaves them out (limbs::is, game::nearbyPeds).
#include "engine.h"
#include "kerosene.h"

#include <algorithm>
#include <array>
#include <cmath>
#include <cstring>

namespace limbs {
namespace {
using wound::Vec;

bool g_on = true;
int g_most = 8;            // how many may lie about
int g_far = 4;             // about how many metres an arm flies
int g_bones = 30;          // of a hundred arms and legs, how many are shot down to the bone

#if defined(_WIN32) && defined(_MSC_VER)
constexpr float kFar = 90.f;        // metres from you it goes
constexpr double kLate = 0.8;       // seconds: a copy that isn't ready by then isn't shown any more

// The parts of a body as the game counts them (kerosene.h, BodyPlace): the bone each begins at, those along it, and how thick it is there. After the last
// one it goes on for a hand's or a foot's length, the way the last two point.
struct Part { const char* bone[4]; float thick[5]; float tip; };
const Part* partOf(int part) {
    static const Part kHead = {{"SKEL_Neck1", "SKEL_Head"}, {0.055f, 0.080f, 0.060f}, 0.17f};
    static const Part kParts[12] = {
        {{"SKEL_L_Hand"}, {0.032f, 0.016f}, 0.17f},
        {{"SKEL_L_Forearm", "SKEL_L_Hand"}, {0.045f, 0.030f, 0.016f}, 0.17f},
        {{"SKEL_L_UpperArm", "SKEL_L_Forearm", "SKEL_L_Hand"}, {0.055f, 0.042f, 0.030f, 0.016f}, 0.17f},
        {{"SKEL_R_Hand"}, {0.032f, 0.016f}, 0.17f},
        {{"SKEL_R_Forearm", "SKEL_R_Hand"}, {0.045f, 0.030f, 0.016f}, 0.17f},
        {{"SKEL_R_UpperArm", "SKEL_R_Forearm", "SKEL_R_Hand"}, {0.055f, 0.042f, 0.030f, 0.016f}, 0.17f},
        {{"SKEL_L_Foot", "SKEL_L_Toe0"}, {0.050f, 0.035f, 0.025f}, 0.07f},
        {{"SKEL_L_Calf", "SKEL_L_Foot", "SKEL_L_Toe0"}, {0.062f, 0.050f, 0.035f, 0.025f}, 0.07f},
        {{"SKEL_L_Thigh", "SKEL_L_Calf", "SKEL_L_Foot", "SKEL_L_Toe0"}, {0.085f, 0.060f, 0.050f, 0.035f, 0.025f}, 0.07f},
        {{"SKEL_R_Foot", "SKEL_R_Toe0"}, {0.050f, 0.035f, 0.025f}, 0.07f},
        {{"SKEL_R_Calf", "SKEL_R_Foot", "SKEL_R_Toe0"}, {0.062f, 0.050f, 0.035f, 0.025f}, 0.07f},
        {{"SKEL_R_Thigh", "SKEL_R_Calf", "SKEL_R_Foot", "SKEL_R_Toe0"}, {0.085f, 0.060f, 0.050f, 0.035f, 0.025f}, 0.07f}};
    return part == 1 ? &kHead : part >= 3 && part <= 14 ? &kParts[part - 3] : nullptr;
}
// Where it is, in the person's own space: along its middle, and how thick.
struct Shape {
    std::vector<Vec> at;
    std::vector<float> thick;
    Vec middle;  // of its weight
    Vec side;    // which way of it points up or down when it lies there: a head's ears; nothing: whichever is nearest
};
bool shapeOf(const bodyshape::Held& h, int part, const char* less, Shape* s) {  // less: where it ends already
    const Part* p = partOf(part);
    if (!p) return false;
    *s = Shape{};
    int n = 0;
    bool ends = false;
    for (; n < 4 && p->bone[n] && !ends; ++n) {
        ends = less && n && !strcmp(p->bone[n], less);
        bool found = false;
        const Vec v = bodyshape::heldAt(h, p->bone[n], &found);
        if (!found) return false;
        s->at.push_back(v * h.size), s->thick.push_back(p->thick[n] * h.size);
    }
    Vec on;  // the way it goes on
    if (ends) on = {};
    else if (n > 1) on = s->at[size_t(n - 1)] - s->at[size_t(n - 2)];
    else on = s->at[0] - bodyshape::heldAt(h, part == 3 ? "SKEL_L_Forearm" : "SKEL_R_Forearm") * h.size;
    if (!ends) {
        s->at.push_back(s->at.back() + wound::unit(on, {0, 0, -1}) * (p->tip * h.size));
        s->thick.push_back(p->thick[n] * h.size);
    }
    float all = 0;
    for (size_t i = 0; i + 1 < s->at.size(); ++i) {
        const float r = (s->thick[i] + s->thick[i + 1]) / 2, w = wound::length(s->at[i + 1] - s->at[i]) * r * r;
        s->middle = s->middle + (s->at[i] + s->at[i + 1]) * (w / 2), all += w;
    }
    if (all < 1e-7f) return false;
    s->middle = s->middle * (1 / all);
    if (part == 1) s->side = bodyshape::heldWay(h, "SKEL_Head", {1, 0, 0});
    return true;
}
// What of somebody's clothes hangs on a limb's bones without being its own: a shirt's hem on a thigh, its collar on a neck, a vest on a shoulder. That stays with the
// person, and comes off the copy. Next to nothing hangs further down on an arm or a leg.
bool waist(int part) { return part == 1 || part == 11 || part == 14; }  // a head or a whole leg: what is worn on the upper body goes
bool stays(uint32_t category, int part) {
    static const std::array<std::vector<uint32_t>, 3> kLists = [] {
        // with a head or a leg goes only this (hats and glasses the game knocks off by itself); with a whole arm not this; with less of a leg not this
        const char* const all[3][28] = {
            {"masks", "headphones", "haircaps", "hairaccessories", "bandanas", "piercings", "pants", "shorts", "skirts", "dress", "costume", "cycling", "shoes", "boots", "socks", "undies", "lingerie",
             "armorleg", "holstersleg"},
            {"vests", "gilets", "armortorso", "suspenders", "neckwear", "necklaces", "badges", "pins", "aprons", "backpacks", "handbags", "dufflebags", "slings", "bagstraps",
             "parachutes", "holstersshoulder", "beltbuckles", "wings", "lights"},
            {"coats", "aprons", "wraps"}};
        std::array<std::vector<uint32_t>, 3> out;
        for (int k = 0; k < 3; ++k)
            for (const char* name : all[k])
                if (name)
                    for (const char* kind : {"", "alt", "proxy"}) out[size_t(k)].push_back(util::joaat((std::string(kind) + name).c_str()));
        return out;
    }();
    const auto in = [category](const std::vector<uint32_t>& v) { return std::find(v.begin(), v.end(), category) != v.end(); };
    if (waist(part)) return !in(kLists[0]) && metaped::clothing({category}) > 0;
    return part == 5 || part == 8 ? in(kLists[1]) : part >= 9 && in(kLists[2]);
}

// Three axes in the world: where something's own x, y and z point.
struct Axes { Vec a[3]; Vec of(Vec v) const { return a[0] * v.x + a[1] * v.y + a[2] * v.z; } };
Axes turnedBy(const Axes& x, Vec n, float angle) {  // about a line of length 1
    const float c = std::cos(angle), s = std::sin(angle);
    Axes o;
    for (int i = 0; i < 3; ++i) o.a[i] = x.a[i] * c + wound::cross(n, x.a[i]) * s + n * (wound::dot(n, x.a[i]) * (1 - c));
    return o;
}
Vector3 angles(const Axes& x) {  // the game's order 2: x pitch, y roll, z yaw, in radians
    return Vector3{std::asin(std::min(1.f, std::max(-1.f, x.a[1].z))), std::atan2(-x.a[0].z, x.a[2].z), std::atan2(-x.a[1].x, x.a[1].y)};
}

// What shows at the cut: a lump of flesh that closes it, torn muscle at its rim, and the bone out of its middle. How big, how far from the middle, how far out of the
// joint and where around it: in parts of how thick the limb is there, so a thigh's are bigger than a hand's.
struct Shown { int piece; Vec middle; float half, size, side, out, around; };  // piece -1: the object as it is, which lies flat on the cut, the others along the limb; middle and half its length (or thickness): in the model's own metres
constexpr Shown kShown[] = {{-1, {-0.1685f, -0.1275f, 0.0455f}, 0.1965f, 2.5f, 0.f, 0.80f, 0.6f},
                            {gibs::Muscle, {-0.134f, -0.196f, -0.009f}, 0.389f, 2.8f, 0.55f, 0.90f, 1.0f},
                            {gibs::Muscle, {-0.134f, -0.196f, -0.009f}, 0.389f, 3.1f, 0.58f, 0.75f, 3.9f},
                            {gibs::BoneShort, {0.029f, -0.411f, -0.035f}, 0.762f, 1.35f, 0.10f, 1.45f, 1.4f}};
constexpr int kCut = int(std::size(kShown));
enum State { kDresses, kThere, kFlies, kLies };
constexpr float kRoom = 0.015f;     // clothes: thicker than the body in them
struct Limb {
    Ped copy;                 // who only this is drawn of
    uint64_t obj = 0;
    Ped from;                 // who lost it, and how they held it then
    uint64_t fromObj = 0;
    bodyshape::Held held;
    int part = 0;
    const char* less = nullptr;  // from that bone on it was off before
    bool ours = false;        // we take it off, for `by`
    bool early = false;       // theirs is gone since the hit: this one has flown for a while when it's seen first
    Ped by;
    uint32_t seed = 0;
    Vec knocked, speed;       // which way; how fast whoever lost it moved
    State state = kDresses;
    double lostAt = 0, since = 0, lookAt = 0;
    std::vector<metaped::Component> before;  // what the stand-in wore
    bool worn = false;        // it has their look
    int headless = 0;         // a head: frames since theirs was asked to go
    int regrown = 0;          // how often theirs was there again
    int unseen = 0;           // frames till the game draws it, when it wasn't shown while it waited
    int cutIn = 3;            // frames till what shows at the cut has its size
    std::vector<uint32_t> off;  // what isn't the limb's and was asked to go
    double dressedAt = 0, strippedAt = 0;
    Shape shape;
    float size = 1;
    Axes turned;              // how it was turned when it left
    Vec about, up{0, 0, 1};   // the line it turns about on its way; the ground's
    float angle = 0, t = 0;   // how far, all in all; seconds on its way
    Vec axis;                 // the middle of the body it was on
    Vec slid;                 // how far it has moved out of a body since, from its way
    float lift = 0;           // its middle over the ground when it lies there
    double movedAt = 0;       // when something last lay in it
    bool stuck = false;       // a wall is there
    bool wall = false;        // its flight ends at a wall, not on the ground
    int bumps = 0, hops = 0;  // what it ran into, and how often it came up again from the ground
    float level = 0;          // the floor around where it left
    wound::Flight way;
    Object cut[kCut];
    mutable uint32_t shown = 0;  // which of them are drawn by now
};
// A stand-in. While you aim at somebody one or two put on their look, less what hangs on a shoulder or, for a thigh or a neck, what is worn on the upper body.
enum Dress { kPlain, kPutsOn, kTakesOff, kWorn };
struct Spare {
    Ped p;
    uint64_t obj = 0;
    bool woman = false;
    Object cut[kCut];
    Dress dress = kPlain;
    Ped as;                   // whose look it has or gets
    uint64_t asObj = 0;
    bool low = false;         // for a thigh or a neck
    std::vector<metaped::Component> before;  // what it wore
    std::vector<uint32_t> off;               // what goes
    double since = 0, wanted = 0;
    bool shown = false;
};
std::vector<Limb> g_limbs;
std::vector<Spare> g_spares;
bool g_making = false;
int g_era = 0;            // everything was cleared: what a job still makes isn't wanted
uint32_t g_seed = 1;
double g_wantedAt = -1000, g_lostAt = -1000;  // when there was a gun to need them for, and when something came off last
int g_atOnce = 1;         // how many it may take off at once

Vec outOf(const Shape& s) { return wound::unit(s.at[0] - s.at[1], {0, 0, 1}); }  // the way the cut faces
Vec by(const float q[4], Vec v) {  // turned by it
    const Vec u{q[0], q[1], q[2]}, c = wound::cross(u, v) * 2.f;
    return v + c * q[3] + wound::cross(u, c);
}
void put(const Limb& l, Vec middle, const Axes& a, bool all = true) {
    Vec at = middle - a.of(l.shape.middle);
    Axes turned = a;
    float q[4], t[3];
    if (l.part == 1 && bodyshape::limbShift(l.obj, q, t)) {  // hair: see there
        const float back[4] = {-q[0], -q[1], -q[2], q[3]};
        turned = {{a.of(by(back, {1, 0, 0})), a.of(by(back, {0, 1, 0})), a.of(by(back, {0, 0, 1}))}};
        at = at - turned.of(Vec{t[0], t[1], t[2]} * l.size);
    }
    ENTITY::SET_ENTITY_COORDS_NO_OFFSET(l.copy, Vector3{at.x, at.y, at.z}, FALSE, FALSE, FALSE, -1.0f);
    ENTITY::SET_ENTITY_ROTATION(l.copy, angles(turned), 2, TRUE);
    if (!all || l.cutIn > 0) return;
    const float thick = l.shape.thick[0];
    const Vec out = outOf(l.shape), one = wound::unit(wound::cross(out, {0, 1, 0}), {1, 0, 0}), two = wound::cross(out, one);
    for (int i = 0; i < kCut; ++i) {
        const Shown& c = kShown[i];
        if (!l.cut[i].valid()) continue;
        if (!(l.shown >> i & 1) && (c.piece < 0 ? gibs::plain(l.cut[i]) : gibs::wear(l.cut[i], gibs::Piece(c.piece)))) l.shown |= 1u << i;
        const float size = c.size * float(int(thick * 200 + 0.5f)) / 200;
        const Vec from = one * std::cos(c.around) + two * std::sin(c.around);
        const Axes own = c.piece < 0 ? Axes{{from, wound::cross(out, from), out}} : Axes{{wound::cross(out, from), out, from}};  // its thin way out of the limb; or its long one
        const Vec middle_ = l.shape.at[0] + from * (c.side * thick) + out * (c.out * thick - c.half * size);
        const Vec place = middle + a.of(middle_ - own.of(c.middle) * size - l.shape.middle);
        const Axes now{{a.of(own.a[0]), a.of(own.a[1]), a.of(own.a[2])}};
        ENTITY::SET_ENTITY_COORDS_NO_OFFSET(l.cut[i], Vector3{place.x, place.y, place.z}, FALSE, FALSE, FALSE, -1.0f);
        ENTITY::SET_ENTITY_ROTATION(l.cut[i], angles(now), 2, TRUE);
    }
}
// Whether the game has put it somewhere else since: now and then it stands a stand-in up again, and an arm that lay there hung in the air, a metre up.
bool astray(const Limb& l, Vec middle, const Axes& a) {
    float m[16];
    if (!bodyshape::placeNow(l.obj, m)) return false;
    const Vec at = middle - a.of(l.shape.middle);
    const auto off = [](float d) { return std::fabs(d - 32.f * std::round(d / 32.f)); };
    if (off(m[12] - at.x) > 0.03f || off(m[13] - at.y) > 0.03f || std::fabs(m[14] - at.z) > 0.03f) return true;
    return wound::dot({m[0], m[1], m[2]}, a.a[0]) < 0.998f || wound::dot({m[8], m[9], m[10]}, a.a[2]) < 0.998f;
}
// Blood at the cut: `head` paints the clothes around it, `limb` lets some fly.
void bleed(const Limb& l, Vec middle, const Axes& a, float head, float limb) {
    if (!gibs::ready()) return;
    const Vec out = outOf(l.shape), side = wound::unit(wound::cross(out, {0, 1, 0}), {1, 0, 0});
    const Vec at = middle + a.of(l.shape.at[0] + out * 0.01f - l.shape.middle);
    const Vector3 turn = angles(Axes{{a.of(out), a.of(side), a.of(wound::cross(out, side))}});
    static const int kHead = int(util::joaat("blood_dismemberment_head")), kLimb = int(util::joaat("blood_dismemberment_limb"));
    const auto start = [&](int effect, float size) {
        gibs::use();
        vh::invoke<int>(0xAEF262DAD70A4BA1ull, effect, Vector3{at.x, at.y, at.z}, turn, size, FALSE, FALSE, FALSE, FALSE, 0);  // once, at a place
    };
    if (head > 0) start(kHead, head);
    if (limb > 0) start(kLimb, limb);
}
Axes turnAt(const Limb& l, float t) { return turnedBy(l.turned, l.about, l.angle * (l.way.ends > 0 ? std::min(1.f, t / l.way.ends) : 1.f)); }

// How it lies in the end: its long way along the ground, and what bends of it (an elbow, a knee) flat on it too, turned from how it is now as little as
// that takes. lift: its middle over the ground then.
Axes flat(const Limb& l, Vec up, Vec way, float yaw, float* lift) {
    const std::vector<Vec>& p = l.shape.at;
    const Vec e1 = wound::unit(p.back() - p.front(), {0, 0, -1});
    Vec bend;
    for (const Vec& v : p) {
        const Vec d = v - p.front(), off = d - e1 * wound::dot(d, e1);
        if (wound::length(off) > wound::length(bend)) bend = off;
    }
    const Vec now1 = l.turned.of(e1);
    Vec e2 = wound::length(bend) > 0.025f ? wound::unit(bend, {1, 0, 0}) : Vec{};
    if (wound::length(l.shape.side) > 0.5f) e2 = wound::unit(wound::cross(l.shape.side, e1), {1, 0, 0});
    if (wound::length(e2) < 0.5f) {  // straight: whatever of it is level now stays level
        const Vec level = wound::unit(wound::cross(up, now1), {1, 0, 0});
        e2 = {wound::dot(level, l.turned.a[0]), wound::dot(level, l.turned.a[1]), wound::dot(level, l.turned.a[2])};
        e2 = wound::unit(e2 - e1 * wound::dot(e2, e1), {1, 0, 0});
    }
    const Vec e3 = wound::cross(e1, e2);
    const Vec to3 = wound::dot(l.turned.of(e3), up) >= 0 ? up : up * -1.f;
    Vec to1 = now1 - up * wound::dot(now1, up);
    if (wound::length(to1) < 0.35f) to1 = way - up * wound::dot(way, up);
    to1 = wound::unit(to1, {1, 0, 0});
    to1 = to1 * std::cos(yaw) + wound::cross(up, to1) * std::sin(yaw);
    const Vec to2 = wound::cross(to3, to1);
    Axes o;
    const Vec own[3] = {{1, 0, 0}, {0, 1, 0}, {0, 0, 1}};
    for (int i = 0; i < 3; ++i) o.a[i] = to1 * wound::dot(own[i], e1) + to2 * wound::dot(own[i], e2) + to3 * wound::dot(own[i], e3);
    float low = 1e9f;
    for (size_t i = 0; i < p.size(); ++i) low = std::min(low, wound::dot(o.of(p[i] - l.shape.middle), up) - l.shape.thick[i]);
    *lift = std::max(0.f, -low - 0.008f);  // it sinks in a little
    return o;
}
// Where it comes down when it leaves from l.way.from that fast, and how it lies there. A wall on the way ends the flight there (l.wall). `round`: it goes once more round
// on a long way. False: nowhere near, or in water.
bool plan(Limb& l, Vec v, float yaw, bool round) {
    const Vec from = l.way.from, go = wound::unit(Vec{v.x, v.y, 0}, {1, 0, 0});
    float z = 0;
    if (!wounds::ground({from.x, from.y, from.z + 0.4f}, &z, &l.up) || from.z - z > 8.f) return false;
    l.way = wound::Flight{}, l.way.from = from, l.way.v = v;
    l.t = 0, l.slid = {}, l.wall = false;
    Axes end = flat(l, l.up, go, yaw, &l.lift);
    l.way.from.z = std::max(from.z, z + l.lift + 0.02f);
    if (!l.way.land(z + l.lift)) return false;
    const Vec to_ = l.way.at(l.way.ends) - l.way.from;
    const float flat_ = std::hypot(to_.x, to_.y), reach = std::max(0.12f, wound::length(l.shape.at.back() - l.shape.at.front()) * 0.5f);
    if (flat_ > 0.05f) {
        const float all = (flat_ + reach) / flat_, free = wounds::freeWay(l.way.from, l.way.from + Vec{to_.x * all, to_.y * all, to_.z + 0.2f}, l.copy);
        if (free < 1) {  // half of it is in front of its middle
            l.way.ends = std::max(0.02f, (free * (flat_ + reach) - reach) / flat_ * l.way.ends);
            l.wall = true, l.about = wound::unit(wound::cross({0, 0, 1}, go), {1, 0, 0}), l.angle = 8.f * l.way.ends;
            return true;
        }
    }
    for (int i = 0; i < 2; ++i) {  // the ground there may be higher or lower, and slope another way
        const Vec there = l.way.at(l.way.ends);
        Vec to = there;
        if (!wounds::floorAt(&to, std::max(from.z, z) + 0.4f, from, l.level, &z, &l.up) || from.z - z > 9.f) return false;
        end = flat(l, l.up, go, yaw, &l.lift);
        if (!l.way.land(z + l.lift)) return false;
        if (to.x != there.x || to.y != there.y) l.way.v.x = (to.x - l.way.from.x) / l.way.ends, l.way.v.y = (to.y - l.way.from.y) / l.way.ends;
    }
    if (wounds::inWater(l.way.at(l.way.ends))) return false;
    // The turn from how it was to how it lies, about one line.
    float r[3][3];  // columns: where the world's axes go
    for (int i = 0; i < 3; ++i) {
        const Vec w{i == 0 ? 1.f : 0.f, i == 1 ? 1.f : 0.f, i == 2 ? 1.f : 0.f};
        const Vec v = end.a[0] * wound::dot(l.turned.a[0], w) + end.a[1] * wound::dot(l.turned.a[1], w) + end.a[2] * wound::dot(l.turned.a[2], w);
        r[0][i] = v.x, r[1][i] = v.y, r[2][i] = v.z;
    }
    const Vec twice{r[2][1] - r[1][2], r[0][2] - r[2][0], r[1][0] - r[0][1]};
    const float s = wound::length(twice) / 2, c = (r[0][0] + r[1][1] + r[2][2] - 1) / 2;
    l.angle = std::atan2(s, c);
    l.about = s > 1e-3f ? twice * (0.5f / s) : wound::unit(wound::cross({0, 0, 1}, go), {1, 0, 0});
    if (s <= 1e-3f && c < 0) l.about = wound::unit(Vec{std::sqrt(std::max(0.f, r[0][0] + 1)), std::sqrt(std::max(0.f, r[1][1] + 1)), std::sqrt(std::max(0.f, r[2][2] + 1))}, {0, 0, 1});
    if (l.way.ends > 0.55f && round) l.angle += 6.2831853f;
    return true;
}
// It leaves: the way the bullet went, a little to one side or the other, never back to whoever fired.
bool aim(Limb& l, Vec middle, Vec way, uint32_t seed) {
    wound::Dice d(seed);
    float z = 0;
    if (!wounds::ground({middle.x, middle.y, middle.z + 0.4f}, &z, &l.up)) return false;
    l.level = wounds::floorNear(middle, middle.z + 0.4f);
    const bool leg = l.part >= 9, head = l.part == 1, tip = !head && l.part % 3 == 0;  // tip: a hand or a foot
    const Vec ahead = wound::unit(Vec{way.x, way.y, 0}, {1, 0, 0});
    const float turn = d.about(0.14f);
    const Vec go = ahead * std::cos(turn) + Vec{-ahead.y, ahead.x, 0} * std::sin(turn);
    // How far: the lighter it is the further, and not quite so far from near the ground.
    const float over = std::max(0.f, middle.z - z), high = std::max(0.8f, 1.8f + 1.1f * d.roll() + 1.5f * way.z);
    const float far_ = float(g_far) * (0.65f + 0.7f * d.roll()) * (head ? 0.7f : tip ? 1.2f : leg ? 0.9f : 1.f) * (0.7f + 0.3f * std::min(1.f, over / 0.5f));
    const float fast = std::min(10.f, far_ * wound::kFalls / (high + std::sqrt(high * high + 2 * wound::kFalls * over)));
    // Whoever lost it may have been running: that goes with it, but nothing that goes against the bullet, and little that goes across.
    const Vec own = l.speed * (0.6f * 9.f / std::max(9.f, wound::length(l.speed)));
    const float with = wound::dot(own, go);
    Vec across = Vec{own.x, own.y, 0} - go * with;
    across = across * std::min(1.f, 0.15f * fast / std::max(0.01f, wound::length(across)));
    l.way.from = middle, l.bumps = l.hops = 0;
    return plan(l, go * (fast + std::max(0.f, with)) + across + Vec{0, 0, high}, d.about(0.7f), d.roll() < 0.6f);
}
// Something stops it: hardly anything of its speed is left, turned round, and it comes down there. False: it can't.
bool bump(Limb& l, float back) {
    const Vec v = l.way.v, at = l.way.at(l.t) + l.slid;
    const float up = v.z - wound::kFalls * l.t;
    l.turned = turnAt(l, l.t), l.way.from = at, ++l.bumps;
    return plan(l, Vec{v.x * -back, v.y * -back, up > 0 ? up * 0.3f : up * 0.5f}, 0, false);
}
// A copy that isn't needed any more is still drawn for a frame or two after the game was told to delete it. A whole person must never be seen there: nothing of it is
// drawn from here on till it's gone, and it goes far down.
struct Leaving { Ped p; uint64_t obj = 0; int frames = 0; };
std::vector<Leaving> g_leaving;
void remove(Ped p, uint64_t obj, Object* cut) {
    if (p.valid() && game::exists(p)) {
        bodyshape::noneOfIt(obj);
        ENTITY::SET_ENTITY_VISIBLE(p, FALSE);
        Vector3 v = game::coords(game::me());
        v.z -= 150;
        ENTITY::SET_ENTITY_COORDS_NO_OFFSET(p, v, FALSE, FALSE, FALSE, -1.0f);
        game::deleteEntity(p);
    }
    if (obj) g_leaving.push_back({p, obj, 0});
    for (int i = 0; i < kCut; ++i)
        if (cut[i].valid() && game::exists(cut[i])) game::deleteEntity(cut[i]);
}
// The limb where the person has it by now: it's still on them, or only hidden, and moves on with them. drawn: from now on it is. False: it can't be had.
bool take(Limb& l, bool drawn) {
    const Part* part = partOf(l.part);
    const char* const head = l.part == 1 ? "SKEL_Head" : nullptr;
    bodyshape::Held now;
    const bool still = !l.early && game::exists(l.from) && metaped::pedObject(l.from) == l.fromObj && bodyshape::held(l.fromObj, &now) && bodyshape::onlyLimb(l.obj, part->bone[0], now, head, l.less, drawn);
    if (!still && !bodyshape::onlyLimb(l.obj, part->bone[0], l.held, head, l.less, drawn)) return false;
    const bodyshape::Held& h = still ? now : l.held;
    if (!shapeOf(h, l.part, l.less, &l.shape)) return false;
    for (int i = 0; i < 3; ++i) l.turned.a[i] = {h.place[i * 4], h.place[i * 4 + 1], h.place[i * 4 + 2]};
    const Vec at{h.place[12], h.place[13], h.place[14]};
    l.way.from = at + l.turned.of(l.shape.middle);
    l.axis = at + l.turned.of(bodyshape::heldAt(h, l.part >= 9 ? "SKEL_Pelvis" : "SKEL_Spine3") * h.size);
    bodyshape::sizeOf(l.obj, l.size = h.size);
    const uint32_t none = 0;
    goreskin::set(l.obj, &none, 1, goreskin::kOnlyLimb);
    return true;
}
// ---- out of the way of bodies ----------------------------------------------------------------------
int rodsOf(const Limb& l, Vec middle, const Axes& a, wound::Rod* out) {  // it as lines of some thickness, in the world: at most five
    int n = 0;
    for (size_t i = 0; i + 1 < l.shape.at.size() && n < 5; ++i)
        out[n++] = {middle + a.of(l.shape.at[i] - l.shape.middle), middle + a.of(l.shape.at[i + 1] - l.shape.middle), l.shape.thick[i] + kRoom, l.shape.thick[i + 1] + kRoom};
    return n;
}
// Whoever they came off, who lies or falls about where limbs are, and who stands where one flies: looked up when one leaves and twice a second while one moves, once
// while all lie still (it takes the game about a millisecond). Where their bodies are: once a frame, for those near one.
struct Body { Ped p; uint64_t obj = 0, off = 0; bool known = false, heavy = false, up = false, there = false; Vector3 c{}; double seen = -1, at = -1; int n = 0; wound::Rod rods[30]; };
std::vector<Body> g_bodies;
double g_bodiesAt = -1;
// How far a place is from the way it still has to go, on the map.
float offWay(const Limb& l, float x, float y) {
    const Vec a = l.way.at(l.t) + l.slid, b = l.way.at(l.way.ends);
    const float ux = b.x - a.x, uy = b.y - a.y, all = ux * ux + uy * uy, t = all < 1e-4f ? 0.f : std::min(1.f, std::max(0.f, ((x - a.x) * ux + (y - a.y) * uy) / all));
    return std::hypot(x - a.x - ux * t, y - a.y - uy * t);
}
void lookAround(double now, double every) {
    if (now - g_bodiesAt < every && now >= g_bodiesAt) return;
    g_bodiesAt = now, g_bodies.clear();
    const Vector3 me = game::coords(game::me());
    float reach = 0;
    for (const Limb& l : g_limbs)
        if (l.state >= kFlies) reach = std::max(reach, std::hypot(l.way.from.x + l.slid.x - me.x, l.way.from.y + l.slid.y - me.y) + (l.state == kFlies ? 4.f : 0.f));
    const auto add = [](const Ped& p, bool up) {
        const uint64_t obj = metaped::pedObject(p);
        if (!obj || g_bodies.size() >= 24 || std::any_of(g_bodies.begin(), g_bodies.end(), [obj](const Body& b) { return b.obj == obj; })) return;
        Body b;
        b.p = p, b.obj = obj, b.up = up;
        g_bodies.push_back(b);
    };
    const auto stands = [](const Ped& p) { return !ENTITY::IS_ENTITY_DEAD(p) && !PED::IS_PED_RAGDOLL(p); };
    for (const Limb& l : g_limbs)
        if (l.state >= kFlies && game::exists(l.from) && metaped::pedObject(l.from) == l.fromObj) add(l.from, stands(l.from));
    for (const Ped& p : game::nearbyPeds(std::min(45.f, reach + 4.f), 64)) {
        const Vector3 c = game::coords(p);
        bool by = false, way = false;
        for (const Limb& l : g_limbs) {
            if (l.state < kFlies) continue;
            const Vec v = l.way.at(l.t) + l.slid;
            by |= std::hypot(c.x - v.x, c.y - v.y) < 3.f, way |= l.state == kFlies && offWay(l, c.x, c.y) < 1.3f;
        }
        if (!by && !way) continue;
        const bool up = stands(p);
        if ((up ? way : true) && !PED::IS_PED_IN_ANY_VEHICLE(p, FALSE, FALSE, FALSE)) add(p, up);
    }
}
// Somebody's body now, if they're still there.
const Body* bodyNow(Body& b, double now) {
    if (b.at == now) return &b;
    if (!game::exists(b.p) || metaped::pedObject(b.p) != b.obj) return nullptr;
    if (!b.known) {
        const char body = wearlook::bodyOf(game::modelOf(b.p));
        b.known = true, b.off = wounds::offOf(b.obj) | (wounds::hasHead(b.p) ? 0u : 1u), b.heavy = body == 'M' || body == 'F';
        for (const Limb& l : g_limbs)
            if (l.fromObj == b.obj && l.state >= kFlies) b.off |= l.part == 1 ? 3u : 1u << l.part;  // (it may still look as if they had it)
    }
    b.at = now, b.n = bodyshape::bodyRods(b.obj, b.off, b.heavy, b.rods, int(std::size(b.rods)));
    return &b;
}
// The bodies near a place, as lines; those of people who stand only for what flies. whose: only that one's (1), or all but that one's (-1).
int bodiesAt(Vec middle, float near_, bool standing, double now, wound::Rod* out, uint64_t obj = 0, int whose = 0) {
    int m = 0;
    for (Body& b : g_bodies) {
        if (m > 58 || (b.up && !standing) || (whose && (b.obj == obj) != (whose > 0))) continue;
        if (b.seen != now) b.seen = now, b.there = game::exists(b.p), b.c = b.there ? game::coords(b.p) : Vector3{};
        if (!b.there || std::hypot(b.c.x - middle.x, b.c.y - middle.y) > near_ || std::fabs(b.c.z - middle.z) > 2.5f || !bodyNow(b, now)) continue;
        for (int k = 0; k < b.n; ++k) out[m++] = b.rods[k];
    }
    return m;
}
// Whether it runs into somebody between then and now. Then it's where it was right before (l.t). The one it was on stops it only when its middle flies right into them (an
// arm on the side they were shot from): it hung beside them, and all but brushes past.
bool meets(Limb& l, float was, double now) {
    wound::Rod mine[5], own[30], theirs[96];
    lookAround(now, 0.5);
    const Vec a = l.way.at(was), b = l.way.at(l.t), way = wound::unit(b - a, {0, 0, -1}), mid = (a + b) * 0.5f;
    const int m = bodiesAt(mid, 2.6f, true, now, theirs, l.fromObj, -1), o = bodiesAt(mid, 2.6f, true, now, own, l.fromObj, 1);
    if (!m && !o) return false;
    const float till = l.t, thick = l.part % 3 == 0 ? 0.05f : 0.075f;
    for (int k = 0, steps = std::min(12, int(wound::length(b - a) / 0.07f) + 1); k <= steps; ++k) {
        const float t = was + (till - was) * float(k) / float(steps);
        const Vec at = l.way.at(t);
        const wound::Rod ball{at, at, thick, thick};
        const int n = rodsOf(l, at, turnAt(l, t), mine);
        if ((l.part == 1 || !wound::strikes(&ball, 1, own, o, way)) && !wound::strikes(mine, n, theirs, m, way)) continue;  // (a head sat on top)
        return l.t = was + (till - was) * float(std::max(0, k - 1)) / float(steps), true;
    }
    return false;
}
// It moves out of whatever body it lies in, the one it came off first of all, and out of the limbs that lay there before it: along the ground, no faster than `fast`
// metres a second. False: nothing lies in it.
bool slide(Limb& l, size_t self, double now, float dt, float fast) {
    const Vec middle = l.way.at(l.t) + l.slid;
    wound::Rod mine[5], theirs[96];
    const int n = rodsOf(l, middle, turnAt(l, l.t), mine);
    lookAround(now, l.state == kFlies || now - l.movedAt < 2.5 ? 0.5 : 0.95);
    int m = bodiesAt(middle, 2.6f, l.state == kFlies, now, theirs);
    for (size_t i = 0; i < self && i < g_limbs.size() && m < 90; ++i) {
        const Limb& o = g_limbs[i];
        const Vec at = o.way.at(o.t) + o.slid;
        if (o.state == kLies && wound::length(at - middle) < 1.6f) m += rodsOf(o, at, turnAt(o, o.t), theirs + m);
    }
    Vec move = m ? wound::clear(mine, n, theirs, m, Vec{middle.x - l.axis.x, middle.y - l.axis.y, 0}) : Vec{};
    if (wound::length(move) < 0.004f) return false;
    const auto open = [&](Vec by) {
        const Vec up{0, 0, 0.1f};
        return wounds::freeWay(middle + up, middle + by * (1 + 0.25f / wound::length(by)) + up, l.copy) >= 0.95f;
    };
    if (!open(move)) {  // a wall: another way out, the shortest there is
        constexpr float kMost = 2.4f;
        float least = kMost;
        for (int k = 0; k < 8; ++k) {
            const Vec way{std::cos(float(k) * 0.7853982f), std::sin(float(k) * 0.7853982f), 0};
            if (const float d = wound::along(mine, n, theirs, m, way, least); d < least && open(way * d)) least = d, move = way * d;
        }
        if (least >= kMost) return l.stuck = true, false;
    }
    const float left = wound::length(move);
    l.slid = l.slid + move * (std::min(left, fast * dt) / left);
    return true;
}
// On the ground again after it has moved along it. False: there's an edge.
bool rest(Limb& l) {
    const Vec at = l.way.at(l.t) + l.slid;
    Vec on = at;
    float z = 0;
    Vec up;
    if (!wounds::floorAt(&on, at.z + 0.35f, at, at.z - l.lift, &z, &up) || std::fabs(z + l.lift - at.z) > 0.4f) return false;
    l.slid = l.slid + Vec{on.x - at.x, on.y - at.y, z + l.lift - at.z};
    return true;
}
// ---- down to the bone ------------------------------------------------------------------------------
// Sometimes a gun shoots the flesh off an arm or a leg instead. Nothing falls then: its bone, one of the pieces of the game's own effects, sticks out of the stump and stays
// on the body. It swings and falls as the limb would: the game goes on moving the bones it hides, their physics too. It's also what is left where no limb can lie: in a
// car, or when more come off at once than there are stand-ins.
struct Bone { const char *from, *to; int piece; float share, back; };  // where it is, how long in parts of the way from one to the other, how far it begins inside the stump
constexpr Bone kBones[4] = {{"Forearm", "Hand", gibs::BoneLong, 0.95f, 0.02f}, {"UpperArm", "Forearm", gibs::BoneLong, 1.20f, 0.03f},
                            {"Calf", "Foot", gibs::BoneShort, 0.85f, 0.03f}, {"Thigh", "Calf", gibs::BoneWide, 1.05f, 0.04f}};
struct Long { Vec middle; float half; };  // a piece: its middle and half its length (its own y), in the model's metres
Long longOf(int piece) {
    return piece == gibs::BoneLong ? Long{{0.023f, -0.979f, -0.100f}, 1.4735f} : piece == gibs::BoneWide ? Long{{0.f, -0.264f, 0.031f}, 0.671f} : Long{{0.029f, -0.411f, -0.035f}, 0.762f};
}
constexpr size_t kMostBones = 24;
constexpr int kReady = 4;          // objects that wait to become one
struct Bared {
    Ped p;
    uint64_t obj = 0;
    int part = 0, bone = -1, piece = 0, wait = 0;
    const Bone* kind = nullptr;
    Object o;
    Vec out, now;                  // the way the limb went when it came off and the way this goes, in its bone's space
    float size = 1, from = 0, way = 0, turn = 0;  // its own size; how far from the joint it begins and ends; turned about its long way
    double since = 0, lookAt = 0, askAt = 0;
};
std::vector<Bared> g_bared;
std::vector<Object> g_ready;
bool g_boning = false;
void drop(Object& o) { if (o.valid() && game::exists(o)) game::deleteEntity(o); }
const char* sideOf(int part) { return (part - 3) / 3 % 2 ? "SKEL_R_" : "SKEL_L_"; }
void bare(const Ped& p, uint64_t obj, int part, double now) {
    if (g_bones <= 0 || part < 3 || part > 14 || !gibs::ready()) return;
    const bool leg = part >= 9, tip = part % 3 == 0;
    const Bone& k = kBones[(leg ? 2 : 0) + (part % 3 == 2 ? 1 : 0)];
    Bared b;
    Vec next;
    if (!bodyshape::limbBone(obj, (std::string(sideOf(part)) + k.from).c_str(), (std::string(sideOf(part)) + k.to).c_str(), &b.bone, &next)) return;
    wound::Dice d(g_seed += 7);
    const float half = longOf(b.piece = tip ? int(gibs::BoneShort) : k.piece).half, whole = wound::length(next), all = tip ? 0.10f : whole * k.share * (0.8f + 0.3f * d.roll());
    b.size = float(int(all * 50 + 0.5f)) / 50 / (2 * half);  // (in steps: each size keeps some memory for good)
    b.from = tip ? whole - 0.02f : -k.back, b.way = b.from + 2 * half * b.size;  // a hand's and a foot's begins where they were, on the bone before them
    b.out = wound::unit(next, {1, 0, 0}), b.turn = d.about(3.14f);
    b.p = p, b.obj = obj, b.part = part, b.kind = &k, b.since = now;
    while (g_bared.size() >= kMostBones) drop(g_bared.front().o), g_bared.erase(g_bared.begin());
    g_bared.push_back(b);
}
void hang(Bared& b, Vec out) {
    const Long l = longOf(b.piece);
    const Vec one = wound::unit(wound::cross(out, {0, 0, 1}), {0, 1, 0}), two = wound::cross(out, one);
    const Vec x = one * std::cos(b.turn) + two * std::sin(b.turn), z = wound::cross(x, out);
    const Vec at = out * (b.from + l.half * b.size) - (x * l.middle.x + out * l.middle.y + z * l.middle.z) * b.size;
    ENTITY::ATTACH_ENTITY_TO_ENTITY(b.o, b.p, b.bone, Vector3{at.x, at.y, at.z}, angles(Axes{{x, out, z}}), FALSE, FALSE, FALSE, FALSE, 2);
    b.now = out;
}
// What the game hides touches nothing any more: of somebody who lies there it hangs down into the ground. The bone lies on it instead.
void lay(Bared& b, double now) {
    const bool dead = ENTITY::IS_ENTITY_DEAD(b.p), falls = PED::IS_PED_RAGDOLL(b.p);
    b.lookAt = now + (falls ? 0.15 : dead ? 1.0 : 0.4);
    if (b.part % 3 == 0) return;  // a hand's and a foot's is on what is still seen
    if (!dead && !falls && wound::dot(b.now, b.out) > 0.998f) return;
    int index = -1;
    Vec to;
    bodyshape::LimbNow at;
    if (!bodyshape::limbBone(b.obj, (std::string(sideOf(b.part)) + b.kind->from).c_str(), (std::string(sideOf(b.part)) + b.kind->to).c_str(), &index, &to, &at)) return;
    constexpr float kOver = 0.02f;
    float z = 0;
    Vec up, way = by(at.q, b.out);
    const auto under = [&](Vec w) {
        const Vec end = at.at + w * b.way;
        return wounds::ground({end.x, end.y, at.at.z + 0.4f}, &z, &up) && end.z < z + kOver;
    };
    if ((dead || falls) && under(way)) {
        Vec flat{way.x, way.y, 0};
        if (wound::length(flat) < 0.3f) flat = {at.away.x, at.away.y, 0};  // straight down: away from the body
        flat = wound::unit(flat, {1, 0, 0});
        for (int i = 0; i < 3; ++i) {  // the ground there may be higher or lower
            const float rise = std::max(-0.95f, std::min(0.8f, (z + kOver + 0.005f - at.at.z) / b.way));
            way = flat * std::sqrt(1 - rise * rise) + Vec{0, 0, rise};
            if (!under(way)) break;
        }
    }
    const float back[4] = {-at.q[0], -at.q[1], -at.q[2], at.q[3]};
    if (const Vec out = wound::unit(by(back, way), b.out); wound::dot(out, b.now) < 0.998f) hang(b, out);
}
void bones(double now) {  // somebody may be gone, or the arm a hand's bone was on
    for (size_t i = g_bared.size(); i-- > 0;) {
        Bared& b = g_bared[i];
        if (b.o.valid() && !b.wait && now < b.askAt) continue;
        b.askAt = now + 0.1;
        const uint64_t above = (7ull << (b.part - b.part % 3)) & ~((2ull << b.part) - 1);
        const bool there = game::exists(b.p) && metaped::pedObject(b.p) == b.obj && !(wounds::offOf(b.obj) & above) && (b.o.valid() ? game::exists(b.o) : now - b.since < 2);
        if (!there) {
            drop(b.o);
            g_bared.erase(g_bared.begin() + long(i));
            continue;
        }
        if (!b.o.valid()) {
            if (g_ready.empty()) continue;
            b.o = g_ready.back(), g_ready.pop_back();
            b.wait = 2;  // its size takes a frame
            if (!objsize::set(b.o, b.size)) drop(b.o), b.o = Object{};
        } else if (b.wait > 0) {
            if (--b.wait) continue;
            hang(b, b.out);
            if (!gibs::wear(b.o, gibs::Piece(b.piece))) drop(b.o), b.o = Object{};  // only now it's seen
        } else if (now >= b.lookAt) {
            if (ENTITY::IS_ENTITY_ATTACHED(b.o)) lay(b, now);
            else hang(b, b.now);  // one that was only just made may not hold the first time
        }
    }
}
bool gone(const Limb& l, double now) {  // it doesn't lie there after all, but it's off
    if (l.ours) wounds::comesOff(l.from, l.fromObj, l.part, l.knocked, l.by);
    if (game::exists(l.from) && metaped::pedObject(l.from) == l.fromObj) bare(l.from, l.fromObj, l.part, now);
    return false;
}
// What becomes of a limb this frame. False: it goes.
bool step(Limb& l, double now, float dt, int i) {
    if (l.cutIn > 0 && --l.cutIn == 0 && l.state == kLies) put(l, l.way.at(l.t) + l.slid, turnAt(l, l.t));
    if (l.state == kDresses) {
        std::vector<metaped::Component> look;
        if (now - l.lostAt > kLate || !game::exists(l.copy)) return util::log("limbs: part %d wasn't ready in time: %s", l.part, !l.dressedAt ? "no look" : !l.strippedAt ? "too many clothes" : "bones"), gone(l, now);
        if (!metaped::look(l.copy, &look) || (!l.worn && !metaped::differs(l.before, look))) return true;
        if (!l.worn) l.worn = true, l.dressedAt = now;
        std::vector<uint32_t> more;
        bool goes = false;  // what isn't the limb's: asked for already, and still there
        for (const metaped::Component& c : look) {
            if (!stays(c.cat, l.part)) continue;
            if (std::find(l.off.begin(), l.off.end(), c.cat) == l.off.end()) more.push_back(c.cat);
            else goes = true;
        }
        if (!more.empty() && metaped::remove(l.copy, more)) return l.off.insert(l.off.end(), more.begin(), more.end()), true;
        if (goes && now - l.lostAt < kLate * 0.6) return true;
        if (!l.strippedAt) l.strippedAt = now;
        if (!bodyshape::holdsCopies()) return gone(l, now);
        if (l.unseen > 0) return --l.unseen, true;
        // A head is a mesh of its own that the game takes off a frame or more later than it hides an arm: till it's gone this one isn't seen, or there are two (LibertyCity,
        // 2027-01-02).
        if (l.part == 1 && l.ours) {
            if (!wounds::comesOff(l.from, l.fromObj, l.part, l.knocked, l.by)) return false;
            l.ours = false, l.early = true;
        }
        if (l.part == 1 && ++l.headless < 12 && game::exists(l.from) && metaped::pedObject(l.from) == l.fromObj && wounds::hasHead(l.from)) return true;
        if (!take(l, true)) return true;
        l.state = kThere;
    }
    if (l.state == kThere) {  // Theirs goes and this one is there, in the same frame.
        if (!aim(l, l.way.from, l.knocked, l.seed)) return gone(l, now);
        if (l.ours && !wounds::comesOff(l.from, l.fromObj, l.part, l.knocked, l.by)) return false;
        if (l.early) l.t = std::min({float(now - l.lostAt), 0.5f, l.way.ends * 0.6f});
        put(l, l.way.at(l.t), turnAt(l, l.t));
        bleed(l, l.way.at(l.t), turnAt(l, l.t), 0.4f, 0.f);
        l.state = kFlies, g_bodiesAt = -1;
        static int told = 0;
        if (told++ < 40) util::log("limbs: part %d%s is there %.0f ms after the hit (dressed %.0f, less %d things %.0f)", l.part, l.early ? ", off at once," : "", (now - l.lostAt) * 1000, (l.dressedAt - l.lostAt) * 1000, int(l.off.size()), (l.strippedAt - l.lostAt) * 1000);
        return true;
    }
    if (l.state == kFlies) {
        const float was = l.t;
        l.t = std::min(l.way.ends, l.t + dt);
        // Into somebody, or into a wall: it falls down there. Beside them, not in them.
        if (!l.bumps && meets(l, was, now)) {
            if (!bump(l, 0.04f)) return false;
        } else if (l.wall && l.t >= l.way.ends) {
            if (!bump(l, l.bumps > 2 ? 0.f : 0.12f)) return false;
        } else if (l.bumps && !l.stuck) {
            slide(l, size_t(i), now, dt, 2.f);
        }
        const bool there = !l.wall && l.t >= l.way.ends;
        const Vec v = l.way.v;
        if (there && !l.hops && !l.bumps && std::hypot(v.x, v.y) > 1.2f) {  // it comes up again a little, and further on
            const Axes as = turnAt(l, l.t);
            const float down = wound::kFalls * l.way.ends - v.z;
            bleed(l, l.way.at(l.t), as, 0.f, 0.22f);
            l.turned = as, l.way.from = l.way.at(l.t), ++l.hops;
            if (!plan(l, Vec{v.x * 0.3f, v.y * 0.3f, std::min(1.3f, down * 0.22f)}, wound::Dice(l.seed + 3).about(0.7f), false)) return false;
            put(l, l.way.from, l.turned);
            return true;
        }
        if (there && !rest(l)) l.slid = {};
        if (there) l.state = kLies, l.since = l.since ? l.since : now, l.lookAt = now + 1, l.movedAt = now, l.stuck = false;
        put(l, l.way.at(l.t) + l.slid, turnAt(l, l.t));
        if (there) bleed(l, l.way.at(l.t) + l.slid, turnAt(l, l.t), 0.f, 0.22f);
        return true;
    }
    const bool look = now >= l.lookAt;
    if (look) l.lookAt = now + 1 + 0.03 * double(i % 16);
    if (look && l.part == 1 && l.regrown < 5 && game::exists(l.from) && metaped::pedObject(l.from) == l.fromObj && wounds::hasHead(l.from)) {  // dressed anew by the game
        ++l.regrown;
        wounds::comesOff(l.from, l.fromObj, l.part, l.knocked, l.from);
        util::log("limbs: somebody whose head lies there had one again: off");
    }
    // Bodies still fall and roll about for a while: it gets out of their way.
    static uint32_t frame = 0;
    if (!i) ++frame;
    if ((now - l.movedAt < 2.5 && !l.stuck && (frame + uint32_t(i)) % 3 == 0) || look) {
        const Vec was = l.slid;
        if (slide(l, size_t(i), now, dt * 3, 1.2f)) {
            l.movedAt = now;
            if (rest(l)) put(l, l.way.at(l.t) + l.slid, turnAt(l, l.t));
            else l.slid = was, l.stuck = true;
        }
    }
    const bool gone_ = l.part != 1 && l.cutIn <= 0 && astray(l, l.way.at(l.t) + l.slid, turnAt(l, l.t));
    if ((gone_ || look) && ENTITY::IS_ENTITY_ATTACHED(l.copy)) {  // somebody took it all the same: it's not to be carried
        const Ped me = game::me();
        const bool yours = PED::_GET_FIRST_ENTITY_PED_IS_CARRYING(me) == Entity(l.copy);
        ENTITY::DETACH_ENTITY(l.copy, FALSE, FALSE);
        ENTITY::FREEZE_ENTITY_POSITION(l.copy, TRUE);
        ENTITY::SET_ENTITY_COLLISION(l.copy, FALSE, FALSE, FALSE);
        if (yours) TASK::CLEAR_PED_TASKS(me, TRUE, FALSE);
        put(l, l.way.at(l.t) + l.slid, turnAt(l, l.t));
        static int told = 0;
        if (told++ < 20) util::log("limbs: part %d was picked up%s: back on the ground", l.part, yours ? " by you" : "");
    }
    if (l.part == 1) {
        put(l, l.way.at(l.t) + l.slid, turnAt(l, l.t), false);
    } else if (gone_) {
        put(l, l.way.at(l.t) + l.slid, turnAt(l, l.t));
        static int told = 0;
        if (told++ < 40) util::log("limbs: part %d was stood up by the game: back on the ground, %.1f s after it came down", l.part, now - l.since);
    }
    if (!look) return true;
    l.stuck = false;
    // What it lay on may be gone (a car): then it falls on.
    const Vec at = l.way.at(l.t) + l.slid;
    float z = 0;
    Vec up;
    if (wounds::ground({at.x, at.y, at.z + 0.2f}, &z, &up) && at.z - z - l.lift > 0.06f && at.z - z < 12.f) {
        const Axes as = turnAt(l, l.t);
        l.turned = as, l.angle = 0, l.t = 0, l.slid = {}, l.way = wound::Flight{}, l.way.from = at;
        if (l.way.land(z + l.lift)) l.state = kFlies;
    }
    return now - l.since < wounds::staysFor() && game::exists(l.copy) && metaped::pedObject(l.copy) == l.obj && game::dist(game::coords(l.copy), game::coords(game::me())) < kFar;
}

// ---- the stand-ins ---------------------------------------------------------------------------------
constexpr const char* kStandIn[2] = {"a_m_x_aa_genpop_casual_mixed_mid_00", "a_f_x_aa_genpop_casual_mixed_mid_00"};
constexpr double kKept = 90;        // seconds they're kept after there was a gun to need them for
Vector3 below() {                   // where they wait: near enough to be kept by the game, under your feet
    Vector3 v = game::coords(game::me());
    v.z -= 8;
    return v;
}
// In the air, on a bridge or a roof that is no hiding place: a helicopter had a trail of flesh behind it (LibertyCity, 2026-12-27). So what waits draws nothing.
// piece: what it will be, -1 the game's own flesh. False: it can't be had.
bool waits(const Object& o, int piece) {  // worker fiber; what draws an object may be there a frame or two after it
    for (int k = 0; k < 20; ++k, WAIT(0))
        if (gibs::rest(o) && (piece < 0 || (gibs::wear(o, gibs::Piece(piece)) && gibs::rest(o)))) return true;
    return false;
}
// What the game can't make now isn't asked for again at once: every try costs a frame something.
struct Later {
    double at = 0, wait = 0;
    void failed() { wait = std::min(60.0, std::max(1.0, wait * 2)), at = util::now() + wait; }
    void went() { wait = at = 0; }
} g_stockLater, g_bonesLater;
void stock(bool woman) {  // worker fiber
    const int era = g_era;
    g_stockLater.failed();
    const uint64_t key = util::modelKey(kStandIn[woman]);
    if (!game::loadModel(key, 5000)) return;
    Ped p;
    std::string why;
    const bool made = vspawn::ped(key, below(), 0, &p, &why);  // seen by nobody until it's shown
    game::releaseModel(key);
    if (!made || !p.valid()) return util::log("limbs: no stand-in: %s", why.c_str());
    bodyshape::noneOfIt(metaped::pedObject(p));  // whatever happens, a whole person is never seen there
    ENTITY::FREEZE_ENTITY_POSITION(p, TRUE);
    ENTITY::SET_ENTITY_COLLISION(p, FALSE, FALSE, FALSE);
    ENTITY::SET_ENTITY_AS_MISSION_ENTITY(p, TRUE, TRUE);
    PED::SET_BLOCKING_OF_NON_TEMPORARY_EVENTS(p, TRUE);
    PED::SET_PED_CAN_RAGDOLL(p, FALSE);
    TASK::TASK_STAND_STILL(p, -1);
    // Who lives blinks, looks about and may greet you: a head on the ground did (gta6-mods.fr, 2026-12-25). So it's dead from the start, face and all; how it lies
    // doesn't matter, as a limb is held the way its owner held it.
    AUDIO::STOP_PED_SPEAKING(p, TRUE);
    ENTITY::SET_ENTITY_HEALTH(p, 0, Entity{}, FALSE, FALSE);
    ENTITY::SET_ENTITY_INVINCIBLE(p, TRUE);
    // The game takes a limb that lies there for somebody dead: you could put it over your shoulder, and then what you carried was a whole body, only not to be seen
    // (LibertyCity, 2026-12-27). 1 to 47: all that may be done with who can be carried; the first says that there's something to say at all.
    for (int flag = 1; flag < 48; ++flag) ENTITY::_SET_ENTITY_CARRYING_FLAG(p, flag, FALSE);
    Spare s{p, metaped::pedObject(p), woman, {}};
    // What sticks out at the cut. What draws an object may be there a frame or two after it. Without them it does without.
    const uint64_t mesh = util::modelKey(gibs::kObject);
    std::vector<Object> made3;
    if (gibs::ready() && wounds::spare() > 40 && game::loadModel(mesh, 3000)) {
        game::createObjects(std::vector<uint64_t>(kCut, mesh), below(), &made3);
        game::releaseModel(mesh);
        for (const Object& o : made3) gibs::rest(o);  // all at once, before the first is waited for
    }
    for (int i = 0; i < kCut && i < int(made3.size()); ++i) {
        if (!made3[size_t(i)].valid()) continue;
        ENTITY::SET_ENTITY_COLLISION(made3[size_t(i)], FALSE, FALSE, FALSE);
        if (waits(made3[size_t(i)], kShown[i].piece)) s.cut[i] = made3[size_t(i)];
        else game::deleteEntity(made3[size_t(i)]);
    }
    g_stockLater.went();
    if (era != g_era) return remove(s.p, s.obj, s.cut);
    ENTITY::SET_ENTITY_VISIBLE(s.p, FALSE);  // (till showSpares)
    g_spares.push_back(s);
}
void stockBones(int n) {  // worker fiber
    const int era = g_era;
    const uint64_t mesh = util::modelKey(gibs::kObject);
    std::vector<Object> all;
    g_bonesLater.failed();
    if (!gibs::ready() || wounds::spare() < 40 || !game::loadModel(mesh, 3000)) return;
    game::createObjects(std::vector<uint64_t>(size_t(n), mesh), below(), &all);
    game::releaseModel(mesh);
    for (const Object& o : all) gibs::rest(o);
    for (Object& o : all) {
        if (!o.valid()) continue;
        ENTITY::SET_ENTITY_COLLISION(o, FALSE, FALSE, FALSE);
        const bool on = waits(o, gibs::BoneLong);
        if (on) g_bonesLater.went();
        if (on && era == g_era) g_ready.push_back(o);
        else game::deleteEntity(o);
    }
}
// Whom you aim at, and whom you aimed at before: the first is most likely hit next. low: at a thigh or the neck.
double g_fastAt = -100;  // when you last drove fast enough to take limbs off
struct Want { Ped p; uint64_t obj = 0; bool woman = false, low = false; double at = 0, later = 0; };
std::vector<Want> g_want;
bool womanOf(const Ped& p) {
    const char body = wearlook::bodyOf(game::modelOf(p));
    return body == 'f' || body == 'F';
}
// Somebody who may lose something in a moment: to the front. False: nobody who may.
bool wanted(const Ped& p, uint64_t obj, double now) {
    auto w = std::find_if(g_want.begin(), g_want.end(), [&](const Want& x) { return x.obj == obj && x.p == p; });
    if (w == g_want.end()) {
        if (!obj || !wounds::may(p) || PED::IS_PED_IN_ANY_VEHICLE(p, FALSE, FALSE, FALSE)) return false;
        Want n;
        n.p = p, n.obj = obj, n.woman = womanOf(p);
        g_want.insert(g_want.begin(), n);
        if (g_want.size() > 2) g_want.resize(2);
    } else if (w != g_want.begin()) {
        std::rotate(g_want.begin(), w, w + 1);
    }
    g_want.front().at = now;
    return true;
}
void lookAhead(double now) {
    g_want.erase(std::remove_if(g_want.begin(), g_want.end(), [now](const Want& w) { return now - w.at > 6 || !game::exists(w.p) || metaped::pedObject(w.p) != w.obj; }), g_want.end());
    const Ped me = game::me();
    static double gunAt = -1;
    static bool gun = false;
    if (now - gunAt > 0.3 || now < gunAt) gunAt = now, gun = wounds::takesLimbs(engine::weapon::held(toHandle(me))) != 0;
    if (!gun) return;
    Entity e = game::aimedEntity();  // right under the crosshair, dead or not; else whoever game::trackAim found near it
    if (!e.valid() && (PLAYER::IS_PLAYER_FREE_AIMING(game::player()) || PED::IS_PED_SHOOTING(me))) game::trackAim(now), e = game::lastAim().ped;
    if (!e.valid() || !game::isPed(e) || is(e)) return;
    const Ped p = e;
    if (!wanted(p, metaped::pedObject(p), now)) return;
    const Vector3 from = CAM::GET_GAMEPLAY_CAM_COORD(), way = game::rotToDir(CAM::GET_GAMEPLAY_CAM_ROT(2)), c = game::coords(p);
    const float high = from.z + way.z * ((c.x - from.x) * way.x + (c.y - from.y) * way.y + (c.z - from.z) * way.z) - c.z;
    g_want.front().low = high > 0.48f || (high < -0.08f && high > -0.5f);
}
// A stand-in puts on the look of whoever you aim at before you fire: then what comes off them is there in the very frame that they are hit. The game takes about a tenth
// of a second to dress somebody; one at a time.
void dressAhead(double now) {
    static double next = 0;
    bool busy = false;
    for (Spare& s : g_spares) {
        if (s.dress != kPutsOn && s.dress != kTakesOff) continue;
        std::vector<metaped::Component> look;
        if (now - s.since > 1.5 || !metaped::look(s.p, &look)) {
            for (Want& w : g_want)
                if (w.obj == s.asObj) w.later = now + 5;  // it won't go on: not over and over while you aim at them
            s.dress = kPlain, s.asObj = 0;
            continue;
        }
        busy = true;
        if (s.dress == kPutsOn) {
            if (!metaped::differs(s.before, look)) continue;
            s.off.clear();
            for (const metaped::Component& c : look)
                if (stays(c.cat, s.low ? 11 : 5)) s.off.push_back(c.cat);
            s.dress = !s.off.empty() && metaped::remove(s.p, s.off) ? kTakesOff : kWorn;
        } else if (std::none_of(look.begin(), look.end(), [&s](const metaped::Component& c) { return std::find(s.off.begin(), s.off.end(), c.cat) != s.off.end(); })) {
            s.dress = kWorn;
        }
    }
    lookAhead(now);
    if (busy || now < next || std::any_of(g_limbs.begin(), g_limbs.end(), [](const Limb& l) { return l.state == kDresses; })) return;
    const auto has = [](const Spare& s, const Want& w) { return s.asObj == w.obj && s.as == w.p; };
    for (size_t i = 0; i < g_want.size(); ++i)
        for (int k = 0; k < (i ? 1 : 2); ++k) {  // of the first both kinds, the likelier first
            const Want& w = g_want[i];
            const bool low = (k == 0) == w.low;
            Spare* best = nullptr;
            bool there = false;
            for (Spare& s : g_spares) {
                if (has(s, w) && s.low == low) s.wanted = now, there = true;
                if (s.woman != w.woman || std::any_of(g_want.begin(), g_want.end(), [&](const Want& x) { return has(s, x); })) continue;
                if (!best || (s.dress == kPlain) > (best->dress == kPlain) || ((s.dress == kPlain) == (best->dress == kPlain) && s.wanted < best->wanted)) best = &s;
            }
            if (there || !best || now < w.later) continue;
            next = now + 0.05;
            best->dress = kPlain, best->asObj = 0;
            if (!metaped::look(best->p, &best->before) || !metaped::copyLook(w.p, best->p)) return void(next = now + 0.5);
            best->dress = kPutsOn, best->as = w.p, best->asObj = w.obj, best->low = low, best->since = best->wanted = now;
            return;
        }
}
// Those that wait stay near you: one of them is looked at every now and then, not all in one frame (every question to the game costs, on some layers 25 us:
// standing about, that was a longer frame twice a second). Taking more of them than needed and what is gone out of the list is keepReady's.
void stayNear(double now) {
    static double next = 0;
    static size_t turn = 0;
    const size_t all = g_spares.size() + g_ready.size();
    if (now < next || !all) return;
    next = now + 0.4 / double(all);
    const size_t i = turn++ % all;
    const Vector3 at = below();
    if (i < g_spares.size()) {
        Spare& s = g_spares[i];
        if (!game::exists(s.p) || metaped::pedObject(s.p) != s.obj) {
            remove(s.p, s.obj, s.cut);
            g_spares.erase(g_spares.begin() + long(i));
        } else if (game::dist(game::coords(s.p), at) >= 25.f) {
            ENTITY::SET_ENTITY_COORDS_NO_OFFSET(s.p, at, FALSE, FALSE, FALSE, -1.0f);
            for (Object& o : s.cut)
                if (o.valid()) ENTITY::SET_ENTITY_COORDS_NO_OFFSET(o, at, FALSE, FALSE, FALSE, -1.0f), gibs::rest(o);
        }
    } else {
        const size_t k = i - g_spares.size();
        Object& o = g_ready[k];
        if (!game::exists(o)) drop(o), g_ready.erase(g_ready.begin() + long(k));
        else if (game::dist(game::coords(o), at) > 25.f) ENTITY::SET_ENTITY_COORDS_NO_OFFSET(o, at, FALSE, FALSE, FALSE, -1.0f), gibs::rest(o);
    }
}
// Whoever has all bones hidden isn't quite gone: cloth that hangs loose doesn't go by them, and a knot of it stays where the stand-in waits. In free fall the user saw
// that beside them all the time (2026-12-29). So while no ground is between you and them they aren't shown at all. The game draws somebody only some frames after
// they're shown: a limb that is needed then (flies) waits these frames.
constexpr int kTillDrawn = 4;
void showSpares(double now) {
    static double look = 0;
    static bool solid = false;
    if (g_spares.empty()) return;
    if (now >= look || now < look - 1) {
        look = now + 0.3;
        const Vector3 me = game::coords(game::me());
        float z = 0;
        Vec up;
        solid = wounds::ground({me.x, me.y, me.z + 0.2f}, &z, &up) && me.z - z < 4.f;
    }
    for (Spare& s : g_spares)
        if (s.shown != solid) ENTITY::SET_ENTITY_VISIBLE(s.p, s.shown = solid);
}
void keepReady(double now) {
    static double look = 0;
    stayNear(now);
    if (now < look) return;
    look = now + 0.4;
    if (const int n = wounds::takesLimbs(engine::weapon::held(toHandle(game::me())))) g_wantedAt = now, g_atOnce = n;
    if (now - g_fastAt < 1) g_wantedAt = now, g_atOnce = std::max(g_atOnce, 2);
    const bool wanted = now - g_wantedAt < kKept || now - g_lostAt < kKept;
    if (!wanted && !g_spares.empty()) {
        for (Spare& s : g_spares) remove(s.p, s.obj, s.cut);
        g_spares.clear();
    }
    if ((!wanted || g_bones <= 0) && !g_ready.empty()) {
        for (Object& o : g_ready) drop(o);
        g_ready.clear();
    }
    int have[2] = {};
    for (const Spare& s : g_spares) ++have[s.woman];
    if (!wanted || jobs::queued() > 0) return;
    if (g_bones > 0 && !g_boning && int(g_ready.size()) < kReady && gibs::ready() && now >= g_bonesLater.at) {
        g_boning = true;
        if (!jobs::post("Enhanced Gore", [] { stockBones(kReady - int(g_ready.size())); g_boning = false; })) g_boning = false;
        return;
    }
    if (g_making || !g_on || !bodyshape::holdsCopies() || now < g_stockLater.at) return;
    if (now - g_lostAt < 0.5 && have[0] && have[1]) return;  // the game makes or dresses one person at a time: who loses the next one goes first
    for (const Limb& l : g_limbs)
        if (l.state == kDresses) return;  // that goes first: the game makes one person at a time
    const int want = now - g_lostAt < 20 ? 3 : std::max(2, g_atOnce), first = g_want.empty() ? have[1] < have[0] : g_want[0].woman;
    for (const int woman : {first, 1 - first})
        if (have[woman] < want) {
            g_making = true;
            if (!jobs::post("Enhanced Gore", [woman] { stock(woman != 0); g_making = false; })) g_making = false;
            return;
        }
}
#endif
}  // namespace

bool on() { return g_on; }
bool ready(const Ped& p) {
#if defined(_WIN32) && defined(_MSC_VER)
    if (!g_on || g_most <= 0 || !wounds::staysFor() || !bodyshape::holdsCopies() || PED::IS_PED_IN_ANY_VEHICLE(p, FALSE, FALSE, FALSE)) return false;
    const char body = wearlook::bodyOf(game::modelOf(p));
    const bool woman = body == 'f' || body == 'F';
    for (const Spare& x : g_spares)
        if (x.woman == woman && game::exists(x.p) && metaped::pedObject(x.p) == x.obj) return true;
#else
    (void)p;
#endif
    return false;
}
bool is(const Entity& e) {
#if defined(_WIN32) && defined(_MSC_VER)
    for (const Limb& l : g_limbs)
        if (l.copy == e) return true;
    for (const Spare& x : g_spares)
        if (x.p == e) return true;
#else
    (void)e;
#endif
    return false;
}
// Detached arms, legs, hands and feet can be shot apart like the head:
// burst the lying/flying copy and remove the piece. The detached head keeps its
// existing explosion path (part == 1 is never handled here).
#if defined(_WIN32) && defined(_MSC_VER)
static void apart(size_t i, const char* how, Vec middle) {
    Limb& l = g_limbs[i];
    const int part = l.part;
    const Vector3 mc = game::coords(game::me());
    const Vec pos = middle, out = wound::unit(pos - Vec{mc.x, mc.y, mc.z}, {0, 0, 1});
    const int tier = l.part % 3;  // 0 hand/foot, 1 forearm/calf, 2 upper arm/thigh
    const float sz = std::max(0.75f, std::min(1.30f, l.size));
    const float scale = (tier == 0 ? 0.50f : tier == 1 ? 0.60f : 0.70f) * sz;
    const float splash = (tier == 0 ? 1.00f : tier == 1 ? 1.50f : 2.00f) * sz;
    bleed(l, middle, turnAt(l, l.t), 0.f, splash);
    wounds::burstDetached(l.copy, pos, out, tier, scale);
    remove(l.copy, l.obj, l.cut);
    g_limbs.erase(g_limbs.begin() + long(i));
}
#endif
bool shot(const Ped& p, const float at[3], uint64_t shooter, double now) {
#if defined(_WIN32) && defined(_MSC_VER)
    (void)at;
    for (size_t i = 0; i < g_limbs.size(); ++i) {
        Limb& l = g_limbs[i];
        if (!(l.copy == p)) continue;
        if (l.part == 1) return false;
        if (l.state < kThere) return false;
        apart(i, shooter == metaped::pedObject(game::me()) ? "hit" : "hit-npc", Vec{at[0], at[1], at[2]});
        return true;
    }
#else
    (void)p, (void)shooter, (void)now;
#endif
    return false;
}
void expect(const Ped* p, uint64_t obj, double now) {
    if (!on()) return;
    g_fastAt = now;
    if (p) wanted(*p, obj, now);
}
bool headOff(const Ped& p, uint64_t obj) {
#if defined(_WIN32) && defined(_MSC_VER)
    for (const Limb& l : g_limbs)
        if (l.fromObj == obj && l.part == 1 && l.from == p) return true;
#endif
    return !wounds::hasHead(p);
}
bool waits(uint64_t obj, int part) {
#if defined(_WIN32) && defined(_MSC_VER)
    for (const Limb& l : g_limbs)
        if (l.ours && l.state < kFlies && l.fromObj == obj && l.part / 3 == part / 3) return true;
#else
    (void)obj, (void)part;
#endif
    return false;
}
#if defined(_WIN32) && defined(_MSC_VER)
namespace {
bool flies(const Ped& p, uint64_t obj, int part, wound::Vec way, wound::Vec speed, uint64_t had, const Ped* by, double now) {
    if (!partOf(part) || !ready(p)) return false;  // (more at once than there are stand-ins)
    if (part == 1 && headOff(p, obj)) return false;  // (another stand-in may still wear the look with a head)
    // The best there is: one that has their look, one that is getting it, one with nobody's, one with somebody else's. (One for a thigh has no sleeves.)
    const bool woman = womanOf(p);
    size_t s = g_spares.size();
    int best = 0;
    for (size_t i = 0; i < g_spares.size(); ++i) {
        const Spare& x = g_spares[i];
        if (x.woman != woman || !game::exists(x.p) || metaped::pedObject(x.p) != x.obj) continue;
        const bool theirs = x.asObj == obj && x.as == p && (!x.low || part == 1 || part >= 9), busy = x.dress == kPutsOn || x.dress == kTakesOff;
        const int is = theirs ? (x.dress == kWorn ? 8 : 6) + (x.low == waist(part)) : busy ? 0 : x.dress == kPlain ? 3 : 2;
        if (is > best || (is && is == best && x.wanted < g_spares[s].wanted)) best = is, s = i;
    }
    if (!best) return false;
    Spare& x = g_spares[s];
    Limb l;
    if (!x.shown) ENTITY::SET_ENTITY_VISIBLE(x.p, TRUE), x.shown = true, l.unseen = kTillDrawn;
    std::string why;
    if (!bodyshape::held(obj, &l.held)) return util::log("limbs: part %d: no way to see how it's held", part), false;
    if (best >= 6) l.before = x.before, l.off = x.off, l.worn = x.dress != kPutsOn, l.dressedAt = l.worn ? now : 0;
    else if (!metaped::look(x.p, &l.before) || !metaped::copyLook(p, x.p, &why)) return util::log("limbs: part %d: no copy: %s", part, why.c_str()), false;
    if (x.dress == kPutsOn) l.off.clear();
    l.copy = x.p, l.obj = x.obj, l.from = p, l.fromObj = obj, l.part = part, l.seed = g_seed += 7, l.knocked = way, l.speed = speed, l.lostAt = now;
    if (by) l.ours = true, l.by = *by;
    for (int q = part - 1; part > 2 && q >= part - part % 3 && !l.less; --q)
        if (had >> q & 1) l.less = partOf(q)->bone[0];
    const float thick = float(int(partOf(part)->thick[0] * l.held.size * 200 + 0.5f)) / 200;  // (in steps: each size keeps some memory for good)
    for (int i = 0; i < kCut; ++i) {
        l.cut[i] = x.cut[i];
        if (l.cut[i].valid() && !objsize::set(l.cut[i], kShown[i].size * thick)) game::deleteEntity(l.cut[i]), l.cut[i] = Object{};  // now: it takes a frame
    }
    g_spares.erase(g_spares.begin() + long(s));
    while (!g_limbs.empty() && int(g_limbs.size()) >= g_most) {
        Limb& oldest = g_limbs.front();
        if (oldest.state < kFlies) gone(oldest, now);
        remove(oldest.copy, oldest.obj, oldest.cut);
        g_limbs.erase(g_limbs.begin());
    }
    // One that hasn't their look yet takes a tenth of a second or more, and they'd run on with it that long (LibertyCity, 2026-12-27: limbs come off late, most of all
    // off people who move). So theirs goes now.
    if (l.ours && !l.worn && wounds::comesOff(p, obj, part, way, l.by)) l.ours = false, l.early = true;
    g_limbs.push_back(std::move(l));
    return true;
}
}  // namespace
#endif
bool lost(const Ped& p, uint64_t obj, int part, wound::Vec way, wound::Vec speed, uint64_t had, const Ped* by) {
#if defined(_WIN32) && defined(_MSC_VER)
    const double now = util::now();
    g_lostAt = now;
    const bool bony = part > 2 && wound::Dice(g_seed += 7).roll() * 100 < float(g_bones);
    if (!bony && flies(p, obj, part, way, speed, had, by, now)) return true;
    if (bony || g_on) bare(p, obj, part, now);
    return false;
#else
    (void)p, (void)obj, (void)part, (void)way, (void)speed, (void)had, (void)by;
    return false;
#endif
}
void tick(double now) {
#if defined(_WIN32) && defined(_MSC_VER)
    if (g_on || g_bones > 0) keepReady(now);
    if (g_on && !g_spares.empty()) dressAhead(now), showSpares(now);
    if (!g_bared.empty()) bones(now);
    if (g_limbs.empty()) return;
    // The bullet hit list does not expose hits on the invisible stand-in copies, so use
    // independent signals: native damage flags on the copy, free-aim-at-entity on the
    // player's crosshair, and a camera-cone test while the player is firing.
    {
        const Ped me = game::me();
        if (game::exists(me)) {
            static double shotUntil = 0;
            const bool shooting = PED::IS_PED_SHOOTING(me) != 0;
            if (shooting) shotUntil = now + 0.30;
            const bool fired = now <= shotUntil;
            const int pidx = PLAYER::GET_PLAYER_INDEX();
            const Vector3 cam = CAM::GET_GAMEPLAY_CAM_COORD();
            const Vector3 fwd = game::rotToDir(CAM::GET_GAMEPLAY_CAM_ROT(2));
            for (size_t i = g_limbs.size(); i-- > 0;) {
                Limb& l = g_limbs[i];
                if (l.part == 1 || l.state < kThere) continue;
                if (!l.copy.valid() || ENTITY::DOES_ENTITY_EXIST(l.copy) == 0) continue;
                const Vec mid = l.way.at(l.t) + l.slid;  // visible limb centre, not the hidden copy root
                const double age = now - l.lostAt;
                if (age < 0.45) continue;  // same shot that just detached it must not gib it again
                bool hit = false;
                const char* how = "damage";
                if (ENTITY::HAS_ENTITY_BEEN_DAMAGED_BY_ENTITY(l.copy, me, TRUE, FALSE) != 0) {
                    hit = true;
                    ENTITY::CLEAR_ENTITY_LAST_DAMAGE_ENTITY(l.copy);
                } else if (fired && PLAYER::IS_PLAYER_FREE_AIMING_AT_ENTITY(pidx, l.copy) != 0) {
                    hit = true; how = "aim";
                } else if (fired) {
                    const float dx = mid.x - cam.x, dy = mid.y - cam.y, dz = mid.z - cam.z;
                    const float d = std::sqrt(dx * dx + dy * dy + dz * dz);
                    if (d > 0.3f && d < 60.f) {
                        const float dot = (dx * fwd.x + dy * fwd.y + dz * fwd.z) / d;
                        const float tol = 1.f - 0.5f * (0.50f / d) * (0.50f / d);
                        if (dot >= tol) { hit = true; how = "cone"; }
                    }
                }
                if (hit) { apart(i, how, mid); break; }
            }
        }
    }
    const float dt = std::min(0.1f, std::max(0.f, MISC::GET_FRAME_TIME()));
    for (size_t i = g_limbs.size(); i-- > 0;)
        if (!step(g_limbs[i], now, dt, int(i))) {
            remove(g_limbs[i].copy, g_limbs[i].obj, g_limbs[i].cut);
            g_limbs.erase(g_limbs.begin() + long(i));
        }
#else
    (void)now;
#endif
}
void leave() {
#if defined(_WIN32) && defined(_MSC_VER)
    for (size_t i = g_leaving.size(); i-- > 0;) {
        Leaving& l = g_leaving[i];
        const bool there = l.p.valid() && game::exists(l.p) && metaped::pedObject(l.p) == l.obj;
        if (++l.frames < 6 || (there && l.frames < 600)) {
            if (there && l.frames % 60 == 0) game::deleteEntity(l.p);
            continue;
        }
        bodyshape::allOfIt(l.obj);
        goreskin::set(l.obj, nullptr, 0);
        g_leaving.erase(g_leaving.begin() + long(i));
    }
#endif
}
void clear() {
#if defined(_WIN32) && defined(_MSC_VER)
    ++g_era;
    for (Limb& l : g_limbs) remove(l.copy, l.obj, l.cut);
    for (Spare& s : g_spares) remove(s.p, s.obj, s.cut);
    for (Bared& b : g_bared) drop(b.o);
    for (Object& o : g_ready) drop(o);
    g_limbs.clear(), g_spares.clear(), g_bodies.clear(), g_bared.clear(), g_ready.clear(), g_want.clear();
    g_bodiesAt = -1;
    g_wantedAt = g_lostAt = -1000;
#endif
}
void settingsRows(ui::Menu& m) {
    m.toggle("Limbs Stay", &g_on, "An arm, a leg, a hand or a foot that a gun takes off flies away and lies there, in its sleeve or its shoe, as long as flesh stays. Shot through the neck, the whole head falls. Without this they're just gone.", [] { if (!g_on) clear(); })
        .integer("Limbs at Once", &g_most, 2, 24, 2, "%d", "How many may lie about. Each is one more person for the game to draw; the oldest goes for a new one.")
        .integer("Limbs Fly", &g_far, 1, 10, 1, "%d m", "About how far an arm flies before it lies there. A hand goes further, a leg or a head not so far.")
        .integer("Down to the Bone", &g_bones, 0, 100, 10, "%d%%", "How often a gun shoots the flesh off an arm or a leg instead: the hand or the foot is gone, nothing falls, and the bare bone stays on the body. 0: never.");
}
}  // namespace limbs
