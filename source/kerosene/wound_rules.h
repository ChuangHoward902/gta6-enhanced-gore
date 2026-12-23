// Enhanced Gore' rules (wounds.cpp): how hits add up to hollows in someone's body, and the table the renderer reads them
// from. No game here: tests/sim/wound_rules_test.cpp runs all of it.
//
// Places and directions are in the body's own standing pose, the one its meshes are made in: metres, x across, y towards
// the back, z up, 0 at the root. A hollow made there moves with the body, whatever pose it's in.
#pragma once
#include <algorithm>
#include <cmath>
#include <cstdint>
#include <cstring>
#include <vector>

namespace wound {

struct Vec { float x = 0, y = 0, z = 0; };
inline Vec operator+(Vec a, Vec b) { return {a.x + b.x, a.y + b.y, a.z + b.z}; }
inline Vec operator-(Vec a, Vec b) { return {a.x - b.x, a.y - b.y, a.z - b.z}; }
inline Vec operator*(Vec a, float k) { return {a.x * k, a.y * k, a.z * k}; }
inline float dot(Vec a, Vec b) { return a.x * b.x + a.y * b.y + a.z * b.z; }
inline float length(Vec a) { return std::sqrt(dot(a, a)); }
inline Vec unit(Vec a, Vec otherwise) {
    const float l = length(a);
    return l > 1e-5f ? a * (1.f / l) : otherwise;
}
inline Vec cross(Vec a, Vec b) { return {a.y * b.z - a.z * b.y, a.z * b.x - a.x * b.z, a.x * b.y - a.y * b.x}; }

// Only the torso gets wounds: the game has its own for heads and limbs, which it blows off.
enum Part { Torso, Head, Neck, Arm, Leg };

// A hollow's reach across the skin and its depth in the middle. The skin sinks by d * (1 - (r / reach)^2)^2, r across the way
// it's pushed, so what the eye takes for its edge is at about 0.7 of the reach.
//   An open one is flat as well: in its middle the skin goes to d under the place that was hit, or nearly, whatever they
// wear. So what's inside always lies on its floor, and never sticks out.
struct Size { float r, d; };
constexpr Size kOne{0.032f, 0.015f}, kWeak{0.060f, 0.045f}, kMost{0.080f, 0.048f}, kOpen{0.115f, 0.080f};  // one pistol hit; as deep as pistols make it; the last one
                                                                                                          // of a strong gun that doesn't open it; opened
constexpr float kFlat = 0.90f;      // of a skin's own height over the hit, what an open one takes away
constexpr float kMerge = 0.065f;    // a hit this near an old one makes that one deeper
constexpr float kDeepest = 0.085f;  // all the hollows of a place together that aren't open
constexpr float kUnder = 0.026f;    // how much wider than the clothes what's under them gives way
constexpr float kBelow = 0.008f;    // how much lower than the clothes' its floor is in an open one
// An open one's floor is wide: around its middle are four more hollows, this far from it and of this reach. By itself the
// one in the middle is a cone in a loose shirt, which hangs up to 10 cm off the skin, and what's inside stays under the cloth.
// They take no place deeper than its floor.
constexpr float kAside = 0.036f, kAsideReach = 0.085f;
constexpr int kOpens = 2;           // how many times somebody opens: each time where a bullet goes in and where it comes out
constexpr int kWounds = 8;          // on one body, from hits: one past these goes to the nearest
constexpr int kMostDents = 24;      // of one body in the renderer's table, which has room for 40 like that

struct Dent { Vec at, in; float r = 0, d = 0, flat = 0; };
struct Wound {
    Vec at, in;       // on the skin, and straight into the body from there
    float weight = 0; // what hit it, in pistol hits
    float strong = 0; // of that, what can open a wound
    bool open = false;
    bool out = false; // nobody was hit there: a bullet came out
};

inline Dent dentOf(const Wound& w, int after) {
    if (w.open) return {w.at, w.in, kOpen.r, kOpen.d, kFlat};
    const float t = std::min(1.f, std::max(0.f, (w.weight - 1.f) / std::max(1.f, float(after) - 1.f)));
    const float k = std::sqrt(t), small = std::min(1.f, 0.6f + 0.4f * w.weight);  // a pellet's is smaller than a pistol's
    const float s = w.weight > 0 ? std::min(1.f, w.strong / w.weight) : 0.f, r = kWeak.r + (kMost.r - kWeak.r) * s, d = kWeak.d + (kMost.d - kWeak.d) * s;
    return {w.at, w.in, (kOne.r + (r - kOne.r) * k) * small, (kOne.d + (d - kOne.d) * k) * small};
}
// How deep the hollows that aren't open are together at a place on the skin.
inline float depthAt(const std::vector<Dent>& all, Vec at) {
    float sum = 0;
    for (const Dent& d : all) {
        if (d.flat > 0) continue;
        const float h = std::max(0.f, 1.f - dot(at - d.at, at - d.at) / (d.r * d.r));
        sum += d.d * h * h;
    }
    return sum;
}

struct Body {
    std::vector<Wound> wounds;
    float total = 0;
    int opened = 0, outs = 0;

    int nearest(Vec at, float* away) const {
        int best = -1;
        *away = 1e9f;
        for (int i = 0; i < int(wounds.size()); ++i) {
            const float d = length(wounds[size_t(i)].at - at);
            if (d < *away) *away = d, best = i;
        }
        return best;
    }
    // One hit; `after`: the pistol hits before a wound opens; `strong`: this one counts towards that (others only make it
    // deeper); `opens`: nothing opens with this one, however many there were. Returns the wound it went into; *openedNow: the
    // one that opened with this hit, or -1. That's the one with the most hits: somebody who is shot sinks down, and the last
    // hits land higher than the rest.
    int hit(Vec at, Vec in, float weight, int after, int* openedNow = nullptr, bool strong = true, bool opens = true) {
        float bestD = 0;
        int best = nearest(at, &bestD);
        const float reach = best >= 0 && wounds[best].open ? std::max(kMerge, 0.7f * kOpen.r) : kMerge;
        if (best < 0 || (bestD > reach && int(wounds.size()) - outs < kWounds)) {
            wounds.push_back({at, in});
            best = int(wounds.size()) - 1;
        } else if (!wounds[best].open && bestD <= reach) {  // it grows towards the new hit; an open one stays where it is
            const float k = weight / (wounds[best].weight + weight);
            wounds[best].at = wounds[best].at + (at - wounds[best].at) * k;
            wounds[best].in = unit(wounds[best].in + (in - wounds[best].in) * k, in);
        }
        Wound& w = wounds[size_t(best)];
        w.weight += weight;
        if (strong) w.strong += weight, total += weight;
        Wound* most = w.open ? nullptr : &w;
        for (Wound& o : wounds)
            if (!w.open && !o.open && o.strong > most->strong + 0.01f) most = &o;
        const bool now = opens && most && most->strong > 0 && opened < kOpens && total >= float(after) * float(opened + 1);
        if (now) most->open = true, ++opened;
        if (openedNow) *openedNow = now ? int(most - wounds.data()) : -1;
        return best;
    }
    // A strong gun's hit that kills opens the wound with the most hits, however few those are. Returns it; -1: strong guns
    // hit nothing here, or one is open.
    int kill(int after) {
        int most = -1;
        for (int i = 0; i < int(wounds.size()); ++i) {
            if (wounds[size_t(i)].open) return -1;
            if (wounds[size_t(i)].strong > (most < 0 ? 0.f : wounds[size_t(most)].strong)) most = i;
        }
        if (most >= 0) wounds[size_t(most)].open = true, ++opened, total = std::max(total, float(after));
        return most;
    }
    // A strong gun's bullet goes right through: where it comes out opens as well, so one of the two shows whichever side
    // they fall on. Returns that wound, a new one or one that was there; -1 where one is open already.
    int through(Vec at, Vec in) {
        float away = 0;
        int i = nearest(at, &away);
        if (i >= 0 && wounds[size_t(i)].open && away < 0.1f) return -1;
        if (i < 0 || away > kMerge) {
            wounds.push_back({at, in});
            wounds.back().out = true;
            i = int(wounds.size()) - 1, ++outs;
        }
        wounds[size_t(i)].open = true;
        return i;
    }
    // What the skin does: each wound's hollow, made shallower where several together would go too deep, the open ones last
    // (each starts from what the ones before it left).
    std::vector<Dent> dents(int after) const {
        std::vector<Dent> all;
        for (const bool open : {false, true})
            for (const Wound& w : wounds)
                if (w.open == open) all.push_back(dentOf(w, after));
        std::vector<float> scale(all.size(), 1.f);
        for (size_t i = 0; i < all.size(); ++i) {
            const float sum = all[i].flat > 0 ? 0.f : depthAt(all, all[i].at);
            if (sum > kDeepest) scale[i] = kDeepest / sum;
            for (const Dent& o : all)  // beside an open one, where the skin gives way already, it's shallower
                if (o.flat > 0 && all[i].flat <= 0) scale[i] *= std::min(1.f, std::max(0.2f, (length(o.at - all[i].at) - 0.06f) / 0.1f));
        }
        for (size_t i = 0; i < all.size(); ++i) all[i].d *= scale[i];
        for (size_t i = 0, n = all.size(); i < n; ++i) {
            const Dent d = all[i];
            bool wide = d.flat > 0;  // but not two of them side by side: they'd go too deep together
            for (size_t j = 0; j < i; ++j) wide = wide && !(all[j].flat > 0 && length(all[j].at - d.at) < 0.17f);
            if (!wide) continue;
            const Vec up = unit(Vec{0, 0, 1} - d.in * d.in.z, {0, 1, 0}), right = cross(d.in, up);
            for (int k = 0; k < 4; ++k) all.push_back({d.at + right * (k % 2 ? kAside : -kAside) * 0.7071f + up * (k < 2 ? kAside : -kAside) * 0.7071f, d.in, kAsideReach, d.d, 1.f});
        }
        while (all.size() > size_t(kMostDents)) {  // the shallowest that isn't open goes
            auto least = all.end();
            for (auto d = all.begin(); d != all.end(); ++d)
                if (d->flat <= 0 && (least == all.end() || d->d < least->d)) least = d;
            if (least == all.end()) break;
            all.erase(least);
        }
        return all;
    }
};

constexpr float kWide = 0.17f, kThick = 0.135f;  // half a torso's

// The way into a torso from a place on it: across the side of an ellipse 34 cm wide and 27 cm deep, and downwards as well
// where the chest slopes up to the neck (`high`: 0 at the root, 1 where the neck begins). The game feels a hit on a simpler
// shape of its own, 2 to 6 cm under the skin (measured: fat people have the same one as thin ones), and 5 to 9 at the back,
// so there it's moved out a little. That shape is thinner towards the neck; somebody who falls while they're hit moves in it,
// up to 7 cm, so a place too far out or in is put back.
inline void toSkin(Vec* at, Vec* in, float high) {
    constexpr float a = kWide, b = kThick;
    const float k = std::sqrt(at->x * at->x / (a * a) + at->y * at->y / (b * b));
    if (k > 1e-3f) {
        const float most = high < 0.6f ? 1.07f - 0.35f * std::max(0.f, high - 0.4f) : std::max(0.6f, 1.f - 1.2f * (high - 0.6f));
        const float to = std::min(most, std::max(0.72f * most, k)) / k;
        at->x *= to, at->y *= to;
    } else {
        at->y = -b;
    }
    *in = unit(Vec{-at->x / (a * a), -at->y / (b * b), 0}, Vec{0, 1, 0});
    *at = *at - *in * (0.03f * std::max(0.f, -in->y));
    in->z = -0.65f * std::min(1.f, std::max(0.f, (high - 0.58f) / 0.27f));
    *in = unit(*in, *in);
}

// How much further out the skin is on a very heavy body (XXL): its mesh is bigger, while its bones and the shape the game
// feels hits on are everybody's. Most at the belly, less at the chest, nothing at the sides, where an arm would give way as
// well, and the back (tried on four of them).
inline float heavier(Vec in, float high) {
    const float front = std::max(0.f, in.y);
    return front * front * (0.08f - 0.03f * std::min(1.f, std::max(0.f, (high - 0.35f) / 0.2f)));
}

// Where a knife counts, wherever it went in: the front of the belly, as high up as the neck allows (a woman's torso is lower
// in the standing pose than a man's), a little to one side or the other so the wound isn't always the same. No two of these are
// further apart than kMerge: whichever comes first on somebody, the next stab goes into the same wound.
inline Vec belly(float neck, uint32_t n) {
    static constexpr float side[] = {0.f, 0.026f, -0.026f, 0.014f, -0.016f}, up[] = {0.f, -0.018f, 0.012f, 0.022f, -0.012f};
    return {side[n % 5], -kThick, 0.29f * (neck > 0.1f ? neck : 0.5f) + up[n % 5]};
}

// Whether health somebody lost is no more than their bleeding. Whoever is down (a third of the most they can have, or less)
// bleeds a two-hundredth of that most twice a second: 1 of 150, but 15 of 3000 with NPC Health at 20x. The lightest stab takes 27.
inline bool bleeding(int before, int lost, int most) { return before <= most / 3 + 1 && lost <= most / 150 + 1; }

// Where a bullet that went in there comes out: straight through and level, on the other side. `at` and `in` become that place's.
// At the back that's as deep under the skin as a hit there would be felt.
inline void across(Vec* at, Vec* in, float high) {
    const Vec d = unit({in->x, in->y, 0}, {0, 1, 0});
    const float aa = kWide * kWide, bb = kThick * kThick;
    const float a = d.x * d.x / aa + d.y * d.y / bb, b = at->x * d.x / aa + at->y * d.y / bb, c = at->x * at->x / aa + at->y * at->y / bb - 1;
    *at = *at + d * ((std::sqrt(std::max(0.f, b * b - a * c)) - b) / a);
    const float felt = 1 - 0.24f * std::max(0.f, at->y / kThick);
    at->x *= felt, at->y *= felt;
    toSkin(at, in, high);
}

// What fills an open wound, seen from outside: four pieces of brain stuck together in the middle, and around and under them,
// when everything is asked for, two kidneys, muscle, and guts in a belly or ribs in a chest. Each one's middle from the
// wound's middle (right, up and into the body, metres) and how it's turned (degrees: `turn` in the skin's plane, then
// pitch and roll). No two wounds are alike: `seed` is any number.
enum Organ { Brain1, Brain2, Brain3, Kidney, Muscle, Guts, Rib, kOrgans };
struct Lump { Organ what = Brain1; float x = 0, y = 0, deep = 0, turn = 0, pitch = 0, roll = 0; };
constexpr int kLumps = 10;
struct Dice {
    uint32_t r;
    explicit Dice(uint32_t seed) : r(seed * 2654435761u + 0x9E3779B9u) {
        if (!r) r = 1;
        for (int i = 0; i < 4; ++i) roll();
    }
    float roll() { return r ^= r << 13, r ^= r >> 17, r ^= r << 5, float(r >> 8) / 16777216.f; }  // 0 to 1
    float about(float most) { return (roll() * 2 - 1) * most; }
};
inline int fill(uint32_t seed, bool everything, bool chest, Lump (&all)[kLumps]) {
    Dice dice(seed);
    const auto roll = [&dice] { return dice.roll(); };
    const auto about = [&dice](float most) { return dice.about(most); };
    const float turn = roll() * 360.f;
    int n = 0;
    // `out` from the middle at `way` degrees, lying across that way (its long side along the rim), leaning on the wound's wall.
    const auto put = [&](Organ what, float way, float out, float deep, float own, float lean) {
        const float k = way * 0.0174532925f;
        all[n++] = {what, std::cos(k) * out, std::sin(k) * out, deep, way + own, about(8.f), -lean + about(6.f)};
    };
    const int first = int(roll() * 3);
    for (int i = 0; i < 4; ++i) put(Organ((first + i) % 3), turn + 90.f * float(i) + about(12.f), 0.024f + about(0.003f), 0.052f + about(0.003f), roll() * 360.f, 0);
    if (!everything) return n;
    for (int i = 0; i < 2; ++i) put(Kidney, turn + 45.f + 180.f * float(i) + about(10.f), 0.054f + about(0.003f), 0.034f + about(0.002f), about(15.f), 42.f);
    for (int i = 0; i < 2; ++i) put(Muscle, turn + 135.f + 180.f * float(i) + about(10.f), 0.057f + about(0.003f), 0.033f + about(0.002f), about(15.f), 42.f);
    if (!chest) all[n++] = {Guts, about(0.006f), about(0.006f), 0.070f, roll() * 360.f, 0, 0};
    else for (int i = 0; i < 2; ++i) all[n++] = {Rib, about(0.008f), i ? 0.044f + about(0.004f) : -0.044f + about(0.004f), 0.034f, 90.f + about(9.f), 0, 0};
    return n;
}

// Flesh that flies out of a wound and stays where it lands. No physics: its whole way is worked out when it leaves, as the
// pieces are drawn much smaller than what the game would bump into things with. In the world: metres, z up.
constexpr float kFalls = 9.81f;
struct Flight {
    Vec from, v;     // where from, and how fast (m/s)
    float ends = 0;  // seconds until it lands
    float yaw = 0;   // how it lies then (radians)
    float spin = 0;  // how fast it tumbles until then (radians a second)
    Vec at(float t) const { return {from.x + v.x * t, from.y + v.y * t, from.z + (v.z - 0.5f * kFalls * t) * t}; }
    // It lands where its way comes down to this height. False: it's never that high.
    bool land(float z) {
        const float d = v.z * v.z + 2 * kFalls * (from.z - z);
        if (d < 0) return false;
        ends = (v.z + std::sqrt(d)) / kFalls;
        return true;
    }
};
// Out of a wound that opens towards `out` (length 1): that way, more or less; any way when it faces the sky or the ground.
inline Flight fly(uint32_t seed, Vec from, Vec out) {
    Dice d(seed);
    const bool side = std::hypot(out.x, out.y) > 0.35f;
    const float way = side ? std::atan2(out.y, out.x) + d.about(0.85f) : d.roll() * 6.2831853f, fast = (0.35f + 1.5f * d.roll()) * (side ? 1.f : 0.6f);
    Flight f;
    f.from = from;
    f.v = {std::cos(way) * fast, std::sin(way) * fast, 0.4f + 1.4f * d.roll() + 0.6f * std::max(0.f, out.z)};
    f.yaw = d.roll() * 6.2831853f;
    f.spin = (d.roll() < 0.5f ? -1.f : 1.f) * (5.f + 9.f * d.roll());
    return f;
}
// How it's turned `left` seconds before it lands on ground that faces `up`: its own x, y and z. Its z is its thin way.
inline void lie(const Flight& f, Vec up, float left, Vec (&axes)[3]) {
    const Vec ahead{std::cos(f.yaw), std::sin(f.yaw), 0}, y = unit(ahead - up * dot(ahead, up), {0, 1, 0});
    const float a = f.spin * left, c = std::cos(a), s = std::sin(a);
    axes[0] = cross(y, up);
    axes[1] = y * c + up * s;
    axes[2] = up * c - y * s;
}

// The renderer's table: 65 heads of 16 bytes (where a person's dents begin, from the table's start, and how many), then
// 32 bytes a dent: its middle and -1 / reach^2, then the way it pushes, times its depth, and how flat it is. Person 0 and
// person 64 are nobody. Everybody's dents are there twice: for their clothes, then for what clothes cover (the game marks
// those meshes: it hides parts of them). A mesh's points are up to 3 cm apart and straight between, so at a hollow's edge a
// shirt goes a little deeper than the hollow does there: the skin under it gives way wider, or it would come through the shirt.
constexpr int kPeople = 63;
struct Row { int slot = 0; std::vector<Dent> dents; };
inline std::vector<uint8_t> table(const std::vector<Row>& rows) {
    constexpr size_t head = 65 * 16;
    size_t n = 0;
    for (const Row& r : rows)
        if (r.slot >= 1 && r.slot <= kPeople) n += r.dents.size();
    std::vector<uint8_t> out(head + n * 64, 0);
    for (size_t i = 0; i < 65; ++i) {
        const uint32_t at = uint32_t(head);
        std::memcpy(&out[i * 16], &at, 4);
    }
    size_t at = head;
    for (const Row& r : rows) {
        if (r.slot < 1 || r.slot > kPeople || r.dents.empty()) continue;
        const uint32_t h[2] = {uint32_t(at), uint32_t(r.dents.size())};
        std::memcpy(&out[size_t(r.slot) * 16], h, 8);
        for (int under = 0; under < 2; ++under)
            for (const Dent& d : r.dents) {
                const float reach = std::max(0.005f, d.r) + (under ? kUnder : 0.f), deep = std::max(0.001f, d.d) + (under && d.flat > 0 ? kBelow : 0.f);
                const float v[8] = {d.at.x, d.at.y, d.at.z, -1.f / (reach * reach), d.in.x * deep, d.in.y * deep, d.in.z * deep, d.flat};
                std::memcpy(&out[at], v, 32);
                at += 32;
            }
    }
    return out;
}

}  // namespace wound
