// SPDX-License-Identifier: PolyForm-Noncommercial-1.0.0
// Required Notice: Copyright (c) 2026 ChuangHoward902 (https://github.com/ChuangHoward902/gta6-enhanced-gore)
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
constexpr int kOpens = 2;           // how many places of somebody open: one, on the side that was hit; on who is down the other side as well, if it's hit
constexpr float kSecond = 0.7f;     // the size of that second one, of the first's: two alike look odd
constexpr int kWounds = 8;          // on one side of a body, from hits: one past these goes to the nearest there
constexpr int kMostDents = 24;      // of one body in the renderer's table, which has room for 40 like that

struct Dent { Vec at, in; float r = 0, d = 0, flat = 0; };

// Whether a part (counted as BodyPlace does: 0 the head, 1 the neck, 3 to 14 the arms and legs, a hand or a foot first of three) comes off by what has hit
// it, in pistol hits. any: that very part; strong: what strong guns did to the whole arm or leg it belongs to. after: how many of a strong gun's an arm or a
// leg takes. A hand, a foot or a neck comes off by any gun's, and by less than half as many: with 1 and 2 by one bullet. A head that is shot itself bursts by two of a strong gun's or four of any,
// whatever was chosen: that is about what flies off.
// dead: whoever was dead before this hit. Their head bursts by one of any gun.
inline bool comesOff(int part, float strong, float any, int after, bool dead = false) {
    if (part <= 0) return dead || strong >= 2.f || any >= 4.f;
    return strong >= float(after) || ((part == 1 || part % 3 == 0) && any >= float(after) * 0.44f);
}
struct Wound {
    Vec at, in;       // on the skin, and straight into the body from there
    float weight = 0; // what hit it, in pistol hits
    float strong = 0; // of that, what can open a wound
    bool open = false;
    bool second = false;  // the one that opened later, on the other side: smaller
};

inline Dent dentOf(const Wound& w, int after) {
    if (w.second) return {w.at, w.in, kMost.r, kMost.d};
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
    int opened = 0;

    int nearest(Vec at, Vec in, float* away, int* there) const {  // of those on the side that `in` leads into; how many there are
        int best = -1;
        *away = 1e9f, *there = 0;
        for (int i = 0; i < int(wounds.size()); ++i) {
            if (dot(wounds[size_t(i)].in, in) < 0) continue;
            const float d = length(wounds[size_t(i)].at - at);
            ++*there;
            if (d < *away) *away = d, best = i;
        }
        return best;
    }
    // One hit; `after`: the pistol hits before a wound opens; `strong`: this one counts towards that (others only make it
    // deeper); `opens`: nothing opens with this one, however many there were; `down`: they lie there, dead or not. Returns the
    // wound it went into; *openedNow: the one that opened with this hit, or -1. That's the one with the most hits: somebody who is
    // shot sinks down, and the last hits land higher than the rest. With one open, only hits on the other side of who is down open another.
    int hit(Vec at, Vec in, float weight, int after, int* openedNow = nullptr, bool strong = true, bool opens = true, bool down = false) {
        float bestD = 0;
        int there = 0, best = nearest(at, in, &bestD, &there);
        const float reach = best >= 0 && wounds[best].open ? std::max(kMerge, 0.7f * kOpen.r) : kMerge;
        if (best < 0 || (bestD > reach && there < kWounds)) {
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
        if (openedNow) *openedNow = -1;
        if (!opens || !strong || w.open || opened >= kOpens || (opened && !down)) return best;
        const Wound* first = nullptr;
        for (const Wound& o : wounds)
            if (o.open) first = &o;
        const auto counts = [first](const Wound& o) { return !o.open && (!first || dot(o.in, first->in) < 0); };
        if (!counts(w)) return best;
        float sum = first ? 0 : total;
        Wound* most = &w;
        for (Wound& o : wounds) {
            if (!counts(o)) continue;
            if (first) sum += o.strong;
            if (o.strong > most->strong + 0.01f) most = &o;
        }
        if (sum < float(after)) return best;
        most->second = first != nullptr, most->open = true, ++opened;
        if (openedNow) *openedNow = int(most - wounds.data());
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

// Where somebody opens who was hit in the belly: in its middle, a little higher or lower, on the side that was hit, the front or the
// back, and off the flank, where an arm hangs. `at` and `in` go there; `neck`: how high the neck begins. Returns how high up it is then
// (0 at the root, 1 at the neck).
constexpr float kChest = 0.52f;                        // above this much of the neck's height a hit is one in the chest, which doesn't open
constexpr float kBellyLow = 0.24f, kBellyTop = 0.34f;  // where a belly opens, of the neck's height
constexpr float kFlank = 0.6f;                         // of a torso's half width
inline float intoBelly(Vec* at, Vec* in, float neck) {
    if (neck < 0.1f) neck = 0.5f;
    const float high = std::min(kBellyTop, std::max(kBellyLow, at->z / neck));
    float x = at->x / kWide, y = at->y / kThick;
    const float k = std::sqrt(x * x + y * y);
    if (k > 1e-3f) x /= k, y /= k;
    else x = 0, y = -1;
    if (std::fabs(x) > kFlank) x = x < 0 ? -kFlank : kFlank, y = (y > 0 ? 1.f : -1.f) * std::sqrt(1 - kFlank * kFlank);
    const float felt = 1 - 0.24f * std::max(0.f, y);  // at the back as deep under the skin as a hit there would be felt
    *at = {x * kWide * felt, y * kThick * felt, high * neck};
    toSkin(at, in, high);
    return high;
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

// How far out a thing somebody wears (or their skin) lies around a place of a torso, by the points of its model: `add` them all, in the
// standing pose. Measured from the elliptic cylinder that the place is on, which is about how a body bends. A thing covers the place when
// it has points on all four sides of it: a necklace, a beard or a shirt that is open there doesn't.
struct Cover {
    static constexpr float kReach = 0.08f;
    Vec at, out, side;
    float round = 1;  // of the place, 1 on the ellipse
    std::vector<float> off;
    int sides[4] = {};
    explicit Cover(Vec place) : at(place) {
        out = unit(Vec{at.x / (kWide * kWide), at.y / (kThick * kThick), 0}, Vec{0, -1, 0});
        side = {-out.y, out.x, 0};
        round = std::sqrt(at.x * at.x / (kWide * kWide) + at.y * at.y / (kThick * kThick));
    }
    bool add(Vec p) {  // whether it's near
        const Vec d = p - at;
        const float up = d.z, along = dot(d, side), h = dot(d, out);
        if (!(up * up + along * along < kReach * kReach) || h < -0.09f || h > 0.14f) return false;
        const float x = p.x / (kWide * kWide), y = p.y / (kThick * kThick), k = std::sqrt(x * p.x + y * p.y);
        off.push_back((k - round) * k / std::max(1e-3f, std::sqrt(x * x + y * y)));
        const float u = std::fabs(up), a = std::fabs(along);
        if (a > 0.015f && u < 1.5f * a) ++sides[along > 0];
        if (u > 0.015f && a < 1.5f * u) ++sides[2 + (up > 0)];
        return true;
    }
    bool covers() const { return sides[0] > 0 && sides[1] > 0 && sides[2] > 0 && sides[3] > 0 && off.size() > 7; }
    float height() const {  // nearly the furthest: a shirt's inside, a seam and a pocket are points as well
        std::vector<float> v = off;
        const auto k = v.begin() + std::ptrdiff_t(v.size() * 85 / 100);
        std::nth_element(v.begin(), k, v.end());
        return *k;
    }
};

// The plane that skin or clothes make around a place. Each of their points was at (x, y) from the place, to the right and up, metres, and is at
// `now`; the nearer, the more it counts. `at`: where the place is on it now; `right`, `up`: where a metre in those ways leads.
struct Plane {
    double m[6] = {}, v[3][3] = {};  // sums of w, wx, wy, wxx, wxy, wyy; and of those by the point's three numbers
    void add(float x, float y, Vec now) {
        const double r = (double(x) * x + double(y) * y) / (0.045 * 0.045), w = 1 / ((1 + r) * (1 + r)), by[3] = {w, w * x, w * y}, to[3] = {now.x, now.y, now.z};
        m[0] += w, m[1] += by[1], m[2] += by[2], m[3] += by[1] * x, m[4] += by[1] * y, m[5] += by[2] * y;
        for (int i = 0; i < 3; ++i)
            for (int j = 0; j < 3; ++j) v[i][j] += by[i] * to[j];
    }
    bool solve(Vec* at, Vec* right, Vec* up) const {
        const double a = m[3] * m[5] - m[4] * m[4], b = m[2] * m[4] - m[1] * m[5], c = m[1] * m[4] - m[2] * m[3], det = m[0] * a + m[1] * b + m[2] * c;
        if (!(std::fabs(det) > 1e-12)) return false;
        const double in[3][3] = {{a, b, c}, {b, m[0] * m[5] - m[2] * m[2], m[1] * m[2] - m[0] * m[4]}, {c, m[1] * m[2] - m[0] * m[4], m[0] * m[3] - m[1] * m[1]}};
        float out[3][3];
        for (int i = 0; i < 3; ++i)
            for (int j = 0; j < 3; ++j) out[i][j] = float((in[i][0] * v[0][j] + in[i][1] * v[1][j] + in[i][2] * v[2][j]) / det);
        *at = {out[0][0], out[0][1], out[0][2]}, *right = {out[1][0], out[1][1], out[1][2]}, *up = {out[2][0], out[2][1], out[2][2]};
        return std::isfinite(length(*at) + length(*right) + length(*up));
    }
};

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

// A hollow in one dword, for the game's own programs (goreskin.cpp): its place (to 2 mm across and 1.5 mm up), how steeply the way
// in goes down, and how deep it is: 0 to 6 as hits make it, 7 an open one, whose floor the programs make by themselves. The way in
// itself isn't there: it's that of the torso's ellipse (toSkin). Never 0.
constexpr int kPacked = 6;  // of one body, the most that fit: open ones first, then the deepest
inline uint32_t packed(const Dent& d) {
    const auto step = [](float v, float from, float by, int most) { return uint32_t(std::min(float(most), std::max(0.f, std::round((v - from) / by)))); };
    const float level = std::hypot(d.in.x, d.in.y);
    const uint32_t down = level > 1e-3f ? step(-d.in.z / level, 0, 0.65f / 3, 3) : 0u, deep = d.flat > 0 ? 7u : step(d.d, 0.015f, 0.0055f, 6);
    return step(d.at.x, -0.255f, 0.002f, 255) | step(d.at.y, -0.255f, 0.002f, 255) << 8 | step(d.at.z, -0.05f, 0.0015f, 511) << 16 | down << 25 | deep << 27;
}
struct Packed {
    uint32_t words[kPacked] = {};
    Dent dents[kPacked];
    int n = 0, open = 0;  // the open ones come first
};
inline Packed packed(const Body& b, int after) {
    std::vector<Dent> all;
    for (const Dent& d : b.dents(after))
        if (d.flat == kFlat || (d.flat <= 0 && d.d > 0.008f)) all.push_back(d);  // (not the four around an open one's middle)
    std::stable_sort(all.begin(), all.end(), [](const Dent& x, const Dent& y) { return x.flat > 0 || y.flat > 0 ? x.flat > y.flat : x.d > y.d; });
    Packed out;
    for (; out.n < kPacked && out.n < int(all.size()); ++out.n) {
        const Dent& d = out.dents[out.n] = all[size_t(out.n)];
        out.words[out.n] = packed(d), out.open += d.flat > 0;
    }
    return out;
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

// A limb that lies about, and somebody's body, as lines of some thickness (a's and b's end may differ).
struct Rod { Vec a, b; float ra = 0, rb = 0; };
// Where two lines are nearest to each other: how much of the way along each, 0 to 1.
inline void nearest(const Rod& x, const Rod& y, float* s, float* t) {
    const auto part = [](float v) { return std::min(1.f, std::max(0.f, v)); };
    const Vec u = x.b - x.a, v = y.b - y.a, w = x.a - y.a;
    const float a = dot(u, u), e = dot(v, v), f = dot(v, w), c = dot(u, w), b = dot(u, v), d = a * e - b * b;
    if (a < 1e-8f && e < 1e-8f) return *s = *t = 0, void();
    if (a < 1e-8f) return *s = 0, *t = part(f / e), void();
    if (e < 1e-8f) return *t = 0, *s = part(-c / a), void();
    *s = d > 1e-9f ? part((b * f - c * e) / d) : 0.5f;
    *t = (b * *s + f) / e;
    if (*t < 0) *t = 0, *s = part(-c / a);
    else if (*t > 1) *t = 1, *s = part((b - c) / a);
}
// Whether a limb that has moved by `by` is in any of the other lines, by more than 4 mm.
inline bool touches(const Rod* limb, int n, const Rod* body, int m, Vec by) {
    for (int i = 0; i < n; ++i)
        for (int j = 0; j < m; ++j) {
            const Rod x{limb[i].a + by, limb[i].b + by, limb[i].ra, limb[i].rb};
            float s = 0, t = 0;
            nearest(x, body[j], &s, &t);
            const Vec d = (x.a + (x.b - x.a) * s) - (body[j].a + (body[j].b - body[j].a) * t);
            const float r = x.ra + (x.rb - x.ra) * s + body[j].ra + (body[j].rb - body[j].ra) * t - 0.004f;
            if (r > 0 && dot(d, d) < r * r) return true;
        }
    return false;
}
// How deep it is in the one of them it's deepest in (metres; below 0: how far from the nearest), and which way out of that one is (length 1).
inline float deepest(const Rod* limb, int n, const Rod* body, int m, Vec* out) {
    float most = -9;
    for (int i = 0; i < n; ++i)
        for (int j = 0; j < m; ++j) {
            float s = 0, t = 0;
            nearest(limb[i], body[j], &s, &t);
            const Vec d = (limb[i].a + (limb[i].b - limb[i].a) * s) - (body[j].a + (body[j].b - body[j].a) * t);
            const float in = limb[i].ra + (limb[i].rb - limb[i].ra) * s + body[j].ra + (body[j].rb - body[j].ra) * t - length(d);
            if (in > most) most = in, *out = unit(d, {0, 0, 1});
        }
    return most;
}
// Whether what flies that way (length 1) runs into one of them: it's in it, on the side it comes from. What only brushes past one, or leaves it, flies on.
inline bool strikes(const Rod* limb, int n, const Rod* body, int m, Vec way) {
    Vec out;
    return m > 0 && deepest(limb, n, body, m, &out) > 0.015f && dot(out, way) < -0.6f;
}
// How far it has to go that way (level, length 1) till it's in none of them; `most` when that isn't enough.
inline float along(const Rod* limb, int n, const Rod* body, int m, Vec way, float most) {
    float d = 0.06f;
    while (d < most && touches(limb, n, body, m, way * d)) d += 0.06f;
    return std::min(d, most);
}
// How a limb has to move along the ground so that nothing of it is in the other lines any more: the least way out each time, over and over. Where it lies across
// one of them, to the side its middle is on; right on it, `aside`. Caught between two of them (an arm and a leg): the shortest straight way out.
inline Vec clear(const Rod* limb, int n, const Rod* body, int m, Vec aside) {
    Vec moved, middle;
    for (int i = 0; i < n; ++i) middle = middle + (limb[i].a + limb[i].b) * (0.5f / float(n));
    for (int round = 0; round < 24 && length(moved) < 2.f; ++round) {
        float most = 0.002f;
        Vec push;
        for (int i = 0; i < n; ++i)
            for (int j = 0; j < m; ++j) {
                Rod x = limb[i];
                x.a = x.a + moved, x.b = x.b + moved;
                const Rod& y = body[j];
                float s = 0, t = 0;
                nearest(x, y, &s, &t);
                const Vec on = y.a + (y.b - y.a) * t, d = x.a + (x.b - x.a) * s - on;
                const float r = x.ra + (x.rb - x.ra) * s + y.ra + (y.rb - y.ra) * t, apart = std::hypot(d.x, d.y);
                if (r <= 0 || dot(d, d) >= r * r) continue;
                const float need = std::sqrt(std::max(0.f, r * r - d.z * d.z)) - apart;
                if (need <= most) continue;
                Vec way{d.x, d.y, 0};
                if (apart < 0.02f) {  // across it
                    const Vec along = y.b - y.a, off = middle + moved - on;
                    way = {-along.y, along.x, 0};
                    if (std::hypot(way.x, way.y) < 0.02f) way = {off.x, off.y, 0};
                    if (dot(way, off) < 0) way = way * -1.f;
                }
                if (std::hypot(way.x, way.y) < 1e-4f) way = {aside.x, aside.y, 0};
                most = need, push = unit(way, {1, 0, 0}) * (need + 0.002f);
            }
        if (dot(push, push) <= 0) break;
        moved = moved + push;
    }
    if (!touches(limb, n, body, m, moved)) return moved;
    float least = 2.5f;
    for (int k = 0; k < 12; ++k) {
        const Vec way{std::cos(float(k) * 0.5236f), std::sin(float(k) * 0.5236f), 0};
        if (const float d = along(limb, n, body, m, way, least); d < least) moved = way * d, least = d;
    }
    return moved;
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
