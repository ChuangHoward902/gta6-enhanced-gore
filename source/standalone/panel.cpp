// SPDX-License-Identifier: PolyForm-Noncommercial-1.0.0
// Required Notice: Copyright (c) 2026 ChuangHoward902 (https://github.com/ChuangHoward902/gta6-enhanced-gore)
// Enhanced Gore as a plugin of its own: its own menu.
//
// Nothing but ViceHook is needed for it: it's drawn with ViceHook's overlay, every frame that it's open. Delete opens it (another key can be chosen, in the
// menu itself or in EnhancedGore.ini), and so does RB with the d-pad down: down alone only shows the money in this game, where up takes out the phone. While it's open, its keys are kept from the game and everything else goes on: you
// can walk about and shoot with it. When another menu is opened (Kerosene's, ViceMenu's), this one closes: two at once would both take the arrows.
//
// All sizes are in pixels of a window 1080 high; whatever is drawn starts and ends on whole pixels of the real one.
#include "kerosene.h"
#include "own.h"

#include <unordered_map>
#include <utility>

namespace own::panel {
namespace {
// ---- what newer ViceHooks have; looked up, so that older ones do without -----------------------------
template <class F>
F found(const char* name) {
    static const HMODULE vh = GetModuleHandleW(L"ViceHook.dll");
    return vh ? reinterpret_cast<F>(reinterpret_cast<void*>(GetProcAddress(vh, name))) : nullptr;
}
struct Api {
    float (*width)(const char*, float) = nullptr;
    float (*widthIn)(const char*, float, int) = nullptr;
    void (*textIn)(const char*, float, float, float, uint32_t, int, int) = nullptr;
    void (*poly)(const float*, int, uint32_t) = nullptr;
    void (*gradient)(float, float, float, float, uint32_t, uint32_t, int, float, float) = nullptr;
    int (*push)(HMODULE, const char*, uint32_t) = nullptr;
    BOOL (*pop)(int) = nullptr;
    BOOL (*isTop)(int) = nullptr;
    int (*top)(char*, int) = nullptr;
    BOOL (*holdPad)(HMODULE, const char*, uint32_t) = nullptr;
    int (*claim)(HMODULE, const char*, const int*, int, const char*) = nullptr;
    void (*release)(int) = nullptr;
    int (*hookKey)(int) = nullptr;
} g_vh;

// ---- drawing --------------------------------------------------------------------------------------
constexpr float kTall = 1080;
float g_w = 1920, g_h = 1080, g_alpha = 1;
constexpr int kPlain = 0, kTitle = 2;  // ViceHook's fonts: Segoe UI SemiBold, Bahnschrift Bold Condensed
constexpr uint32_t kGround = 0x130B0DF2, kFoot = 0x0C0708F8, kRed = 0xC82832FF, kRedDark = 0x7A141CFF, kText = 0xF2EEECFF, kSoft = 0xB9ACAAFF, kFaint = 0x857674FF,
                   kHead = 0xE08C88FF, kHair = 0xFFFFFF1C, kTrack = 0xFFFFFF2A;

float px(float u) { return std::floor(u * g_h / kTall + 0.5f); }
uint32_t seen(uint32_t c) { return (c & 0xFFFFFF00u) | uint32_t(float(c & 0xFF) * g_alpha); }
void box(float x, float y, float w, float h, uint32_t c) {
    const float l = px(x), t = px(y), r = std::max(l + 1, px(x + w)), b = std::max(t + 1, px(y + h));
    drawRect(l / g_w, t / g_h, (r - l) / g_w, (b - t) / g_h, seen(c));
}
void fade(float x, float y, float w, float h, uint32_t from, uint32_t to, bool across, float round = 0) {
    if (!g_vh.gradient) return box(x, y, w, h, across ? from : to);
    const float l = px(x), t = px(y), r = std::max(l + 1, px(x + w)), b = std::max(t + 1, px(y + h));
    g_vh.gradient(l / g_w, t / g_h, (r - l) / g_w, (b - t) / g_h, seen(from), seen(to), across, round / kTall, 0);
}
float wide(const std::string& s, float size, int font = kPlain) {  // measured once: it takes the system some 30 microseconds
    static std::unordered_map<std::string, float> known;
    static float at = 0;
    if (at != g_h || known.size() > 3000) known.clear(), at = g_h;
    const std::string key = s + char(1) + std::to_string(int(size * 8)) + char('a' + font);
    const auto i = known.find(key);
    if (i != known.end()) return i->second;
    float w = font != kPlain && g_vh.widthIn ? g_vh.widthIn(s.c_str(), size / kTall, font) : g_vh.width ? g_vh.width(s.c_str(), size / kTall) : 0;
    w = w > 0 ? w * g_w * kTall / g_h : float(util::utf8Len(s)) * size * 0.55f;
    return known[key] = w;
}
// At the middle of a line: `y` is where that is. align: 0 from x, 1 around it, 2 up to it.
void text(const std::string& s, float x, float y, float size, uint32_t c, int align = 0, int font = kPlain) {
    const float sx = px(x) / g_w, sy = px(y - size * 0.665f) / g_h;
    if (font != kPlain && g_vh.textIn) g_vh.textIn(s.c_str(), sx, sy, size / kTall, seen(c), align, font);
    else drawText(s.c_str(), sx, sy, size / kTall, seen(c), align);
}
// The same in `most` at the most: smaller, and cut in the end.
void fitted(std::string s, float x, float y, float size, uint32_t c, int align, float most) {
    float w = wide(s, size);
    if (w > most) size = std::max(size * 0.74f, size * most / w), w = wide(s, size);
    if (w > most) {
        size_t n = util::utf8Len(s);
        while (n > 3 && wide(util::utf8Prefix(s, n) + "\xE2\x80\xA6", size) > most) --n;
        s = util::utf8Prefix(s, n) + "\xE2\x80\xA6";
    }
    text(s, x, y, size, c, align);
}
void arrow(float x, float y, bool left, uint32_t c) {
    if (!g_vh.poly) return text(left ? "<" : ">", x, y, 16, c, 1);
    const float d = left ? -4.5f : 4.5f, p[6] = {px(x + d) / g_w, px(y) / g_h, px(x - d) / g_w, px(y - 6) / g_h, px(x - d) / g_w, px(y + 6) / g_h};
    g_vh.poly(p, 3, seen(c));
}
std::vector<std::string> lines(const std::string& s, float size, float most) {
    std::vector<std::string> out;
    std::string line;
    for (const std::string& p : pieces(s)) {
        if (!line.empty() && wide(util::trim(line + p), size) > most) out.push_back(util::trim(line)), line.clear();
        line += p;
    }
    if (!util::trim(line).empty()) out.push_back(util::trim(line));
    return out;
}

// ---- what is on it ----------------------------------------------------------------------------------
enum Kind { kHeading, kRow, kKey, kPad, kLanguage, kReset };
struct Line {
    Kind kind;
    int row;           // of the settings
    const char* text;  // of the others
    const char* about;
};
std::vector<Line> g_lines;
constexpr struct { const char* head; const char* rows[10]; } kGroups[] = {
    {"General", {"Enhanced Gore", "Story Characters", "NPC Health", "People With Wounds", "Clear Wounds"}},
    {"Wounds", {"Opened By", "Opens After", "What's Inside", "Blades Open the Belly", "Strike, Don't Stomp", "Blasts Tear Them Open"}},
    {"Limbs", {"Any Limb Comes Off", "Limbs Come Off After", "A Lost Leg Kills", "Vehicles Tear Limbs Off", "Vehicles: From", "Limbs Stay", "Limbs at Once", "Limbs Fly", "Down to the Bone"}},
    {"Flesh", {"Flesh Flies", "Flesh Stays", "Flesh at Once", "Flesh Sounds"}}};
void fill() {
    g_lines.clear();
    std::vector<bool> has(size_t(rowCount()), false);
    for (const auto& g : kGroups) {
        g_lines.push_back({kHeading, -1, g.head, ""});
        for (const char* name : g.rows)
            for (int i = 0; name && i < rowCount(); ++i)
                if (row(i).key == name) g_lines.push_back({kRow, i, "", ""}), has[size_t(i)] = true;
        if (&g == std::end(kGroups) - 1)
            for (int i = 0; i < rowCount(); ++i)  // one that isn't in a group yet
                if (!has[size_t(i)] && row(i).type != ui::Type::Link) g_lines.push_back({kRow, i, "", ""});
    }
    g_lines.push_back({kHeading, -1, "This Menu", ""});
    g_lines.push_back({kKey, -1, "Menu Key", "The key that opens and closes this menu. Press Enter, then the new key."});
    g_lines.push_back({kPad, -1, "Open With a Pad", "RB and the d-pad down together open and close this menu."});
    g_lines.push_back({kLanguage, -1, "Language", "The language of these texts. Automatic: Kerosene's, or else Windows'."});
    g_lines.push_back({kReset, -1, "Reset All Settings", "Everything as it was at first, but for the key and the language."});
}
// Rows that do nothing while another one is off are shown fainter.
bool idle(const Line& l) {
    if (l.kind != kRow) return false;
    const auto off = [](const char* name) {
        for (int i = 0; i < rowCount(); ++i)
            if (row(i).key == name) return rowValue(i) == 0;
        return false;
    };
    const std::string& k = row(l.row).key;
    if (k == "Enhanced Gore" || k == "NPC Health") return false;
    if (off("Enhanced Gore")) return true;
    if (k == "Limbs Come Off After" || k == "Vehicles Tear Limbs Off") return off("Any Limb Comes Off");
    if (k == "Vehicles: From") return off("Any Limb Comes Off") || off("Vehicles Tear Limbs Off");
    if (k == "Limbs at Once" || k == "Limbs Fly" || k == "Down to the Bone") return off("Limbs Stay");
    return false;
}

// ---- keys by name ------------------------------------------------------------------------------------
constexpr struct { int vk; const char* name; } kNames[] = {
    {VK_DELETE, "Delete"}, {VK_INSERT, "Insert"}, {VK_HOME, "Home"}, {VK_END, "End"}, {VK_PRIOR, "PageUp"}, {VK_NEXT, "PageDown"}, {VK_TAB, "Tab"}, {VK_SPACE, "Space"},
    {VK_PAUSE, "Pause"}, {VK_SCROLL, "ScrollLock"}, {VK_CAPITAL, "CapsLock"}, {VK_MULTIPLY, "Num*"}, {VK_ADD, "Num+"}, {VK_SUBTRACT, "Num-"}, {VK_DECIMAL, "Num."},
    {VK_DIVIDE, "Num/"}, {VK_NUMPAD1, "Num1"}, {VK_NUMPAD3, "Num3"}, {VK_NUMPAD7, "Num7"}, {VK_NUMPAD9, "Num9"}, {VK_OEM_1, ";"}, {VK_OEM_PLUS, "="}, {VK_OEM_COMMA, ","},
    {VK_OEM_MINUS, "-"}, {VK_OEM_PERIOD, "."}, {VK_OEM_2, "/"}, {VK_OEM_4, "["}, {VK_OEM_5, "\\"}, {VK_OEM_6, "]"}, {VK_OEM_7, "'"}};
std::string nameOf(int vk) {
    if (vk >= VK_F1 && vk <= VK_F24) return "F" + std::to_string(vk - VK_F1 + 1);
    if ((vk >= 'A' && vk <= 'Z') || (vk >= '0' && vk <= '9')) return std::string(1, char(vk));
    for (const auto& k : kNames)
        if (k.vk == vk) return k.name;
    return {};
}
int keyOf(std::string s) {
    s = util::lower(util::trim(s));
    s.erase(std::remove(s.begin(), s.end(), ' '), s.end());
    for (int vk = 1; vk < 256 && !s.empty(); ++vk)
        if (util::lower(nameOf(vk)) == s) return vk;
    return 0;
}

// ---- keys --------------------------------------------------------------------------------------------
enum Act { kNone, kUp, kDown, kLeft, kRight, kEnter, kBack };
Act actOf(int vk) {
    switch (vk) {
    case VK_UP: case VK_NUMPAD8: case VK_GAMEPAD_DPAD_UP: return kUp;
    case VK_DOWN: case VK_NUMPAD2: case VK_GAMEPAD_DPAD_DOWN: return kDown;
    case VK_LEFT: case VK_NUMPAD4: case VK_GAMEPAD_DPAD_LEFT: return kLeft;
    case VK_RIGHT: case VK_NUMPAD6: case VK_GAMEPAD_DPAD_RIGHT: return kRight;
    case VK_RETURN: case VK_NUMPAD5: case VK_GAMEPAD_A: return kEnter;
    case VK_BACK: case VK_NUMPAD0: case VK_ESCAPE: case VK_GAMEPAD_B: return kBack;
    default: return kNone;
    }
}
constexpr int kKeys[] = {VK_UP, VK_DOWN, VK_LEFT, VK_RIGHT, VK_RETURN, VK_BACK, VK_ESCAPE, VK_NUMPAD8, VK_NUMPAD2, VK_NUMPAD4, VK_NUMPAD6, VK_NUMPAD5, VK_NUMPAD0};
constexpr int kPadKeys[] = {VK_GAMEPAD_DPAD_UP, VK_GAMEPAD_DPAD_DOWN, VK_GAMEPAD_DPAD_LEFT, VK_GAMEPAD_DPAD_RIGHT, VK_GAMEPAD_A, VK_GAMEPAD_B};
bool g_down[256] = {}, g_ours[256] = {};  // ours: pressed for the menu, so kept from the game until it's let go, also when the menu has closed by then
std::vector<int> g_pressed;               // since the last frame
void onKey(DWORD key, WORD, BYTE, BOOL, BOOL, BOOL wasDown, BOOL up) {
    if (key == 0 || key > 255) return;
    if (!up && !wasDown && !g_down[key] && g_pressed.size() < 32) g_pressed.push_back(int(key));
    g_down[key] = !up;
    if (up) g_ours[key] = false;
}
bool padKey(int vk) { return vk >= VK_GAMEPAD_A && vk <= VK_GAMEPAD_RIGHT_THUMBSTICK_LEFT; }

bool g_started = false, g_open = false, g_waits = false, g_onPad = false;  // waits: for the new key
int g_key = VK_DELETE, g_sel = 1, g_top = 0, g_owner = 0, g_claim = 0, g_repeat = 0;
double g_openAt = 0, g_next = 0, g_since = 0, g_doneAt = -10;
float g_selY = -1;
constexpr int kShown = 14;

void take(int vk) {  // the key that opens it
    g_key = vk ? vk : VK_DELETE;
    if (g_claim && g_vh.release) g_vh.release(g_claim), g_claim = 0;
    if (g_vh.claim) g_claim = g_vh.claim(g_module, "Enhanced Gore", &g_key, 1, "opens its menu");
}
void open(bool on, double now) {
    if (on == g_open) return;
    g_open = on, g_waits = false, g_repeat = 0;
    if (on) {
        g_openAt = now, g_selY = -1;
        if (g_vh.push) g_owner = g_vh.push(g_module, "Enhanced Gore", VH_BLOCK_PAD_NAV);
        setMore("menu_seen", "1");
    } else if (g_owner && g_vh.pop) {
        g_vh.pop(g_owner), g_owner = 0;
    }
}
void move(int by) {
    const int n = int(g_lines.size());
    do g_sel = (g_sel + by + n) % n;
    while (g_lines[size_t(g_sel)].kind == kHeading);
    if (g_sel < g_top + 1) g_top = std::max(0, g_sel - 1);  // its heading, or the one before, is seen as well
    if (g_sel > g_top + kShown - 2) g_top = std::min(std::max(0, n - kShown), g_sel - kShown + 2);
}
std::vector<std::string> languageCodes() {
    std::vector<std::string> all{"auto", "en-US"};
    for (const char* c : i18n::codes()) all.push_back(c);
    return all;
}
void change(int by, bool enter, double now) {  // Left and Right, or Enter
    const Line& l = g_lines[size_t(g_sel)];
    if (l.kind == kRow) {
        const ui::Item& it = row(l.row);
        const int v = rowValue(l.row);
        if (it.type == ui::Type::Toggle) rowSet(l.row, !v);
        else if (it.type == ui::Type::Int && !enter) {
            const int to = it.istep > 1 ? (by > 0 ? (v / it.istep + 1) * it.istep : (v + it.istep - 1) / it.istep * it.istep - it.istep) : v + by;  // on the steps, wherever it was
            rowSet(l.row, std::min(it.imax, std::max(it.imin, to)));
        } else if (it.type == ui::Type::List) rowSet(l.row, (v + by + int(it.opts.size())) % int(it.opts.size()));
        else if (it.type == ui::Type::Action && enter && it.fn) it.fn(), g_doneAt = now;
    } else if (l.kind == kKey && enter) {
        g_waits = true;
    } else if (l.kind == kPad) {
        setMore("menu_pad", more("menu_pad") == "0" ? "1" : "0");
    } else if (l.kind == kLanguage) {
        const std::vector<std::string> all = languageCodes();
        const auto i = std::find(all.begin(), all.end(), more("language"));
        setMore("language", all[(size_t(i == all.end() ? 0 : i - all.begin()) + all.size() + size_t(by + int(all.size()))) % all.size()]);
    } else if (l.kind == kReset && enter) {
        resetRows(), g_doneAt = now;
    }
}
void act(Act a, double now) {
    if (a == kUp || a == kDown) move(a == kUp ? -1 : 1), g_doneAt = -10;
    else if (a == kLeft || a == kRight) change(a == kLeft ? -1 : 1, false, now);
    else if (a == kEnter) change(1, true, now);
    else if (a == kBack) open(false, now);
}

bool othersOpen() {  // another mod's menu has the keys
    return keroseneMenuOpen() || (g_vh.top && g_vh.top(nullptr, 0) > 0);
}
void input(double now) {
    std::vector<int> pressed;
    pressed.swap(g_pressed);
    const bool pad = more("menu_pad") != "0", shoulder = g_down[VK_GAMEPAD_RIGHT_SHOULDER] || g_down[VK_GAMEPAD_LEFT_SHOULDER];
    for (const int vk : pressed) {
        if (g_waits) {
            const std::string name = nameOf(vk);
            const bool hooks = g_vh.hookKey && (g_vh.hookKey(0) == vk || g_vh.hookKey(1) == vk);  // the console's, the reload's
            g_ours[vk] = true;
            if (vk == VK_ESCAPE || vk == VK_GAMEPAD_B) g_waits = false;
            else if (!name.empty() && actOf(vk) == kNone && !hooks) take(vk), setMore("menu_key", name), g_waits = false;
            continue;
        }
        const bool combo = pad && vk == VK_GAMEPAD_DPAD_DOWN && g_down[VK_GAMEPAD_RIGHT_SHOULDER];
        if (vk == g_key || combo) {
            if (g_open || !othersOpen()) open(!g_open, now), g_onPad = combo, g_ours[vk] = true;
            continue;
        }
        const Act a = actOf(vk);
        if (!g_open || a == kNone || (padKey(vk) && shoulder)) continue;  // (a shoulder held: another menu's combo)
        g_onPad = padKey(vk), g_ours[vk] = true;
        act(a, now);
        g_repeat = g_open && a <= kRight ? vk : 0, g_since = now, g_next = now + 0.36;
    }
    if (g_open && !g_waits && g_repeat && g_down[g_repeat]) {
        if (now >= g_next) act(actOf(g_repeat), now), g_next = now + (now - g_since > 1.8 && actOf(g_repeat) >= kLeft ? 0.03 : 0.075);
    } else {
        g_repeat = 0;
    }
    // Its keys don't reach the game while it's open, nor one that was pressed for it and is still held.
    bool navs = g_open;
    for (const int vk : kKeys)
        if (g_open || g_ours[vk]) blockGameKey(vk);
    if (g_ours[g_key]) blockGameKey(g_key);
    if (g_waits) blockGameInput(VH_BLOCK_KEYBOARD);
    for (const int vk : kPadKeys) navs |= g_ours[vk];
    if (navs) blockGameInput(VH_BLOCK_PAD_NAV);
    if (!g_open && pad && g_down[VK_GAMEPAD_RIGHT_SHOULDER] && g_vh.holdPad) g_vh.holdPad(g_module, "Enhanced Gore", 0x0002 /* the d-pad down */);
}

// ---- the picture ----------------------------------------------------------------------------------------
float keyCap(const std::string& name, float x, float y, float size) {  // a key as it's shown; how wide it came out
    const float w = wide(name, size) + 12;
    box(x, y - 10, w, 20, 0xFFFFFF1E);
    text(name, x + w / 2, y, size, kText, 1);
    return w;
}
constexpr float kX = 44, kY = 56, kW = 520, kHeadH = 72, kRowH = 34, kTellH = 156, kFootH = 36;
void valueOf(const Line& l, float y, bool chosen, bool faint, double now) {
    const float right = kX + kW - 20, mid = right - 92;
    const uint32_t c = faint ? kFaint : chosen ? kText : kSoft;
    const auto turned = [&](bool on) {
        const uint32_t back = on ? (faint ? kRedDark : kRed) : 0x4A3C3EFF;
        if (g_vh.gradient) {
            fade(right - 40, y - 10, 40, 20, back, back, false, 10);
            fade(right - (on ? 18 : 38), y - 8, 16, 16, kText, kText, false, 8);
        } else {
            box(right - 40, y - 9, 40, 18, back);
            box(right - (on ? 16 : 38), y - 7, 14, 14, kText);
        }
    };
    const auto between = [&](const std::string& s, bool less, bool more_) {
        arrow(right - 178, y, true, less ? c : 0xFFFFFF22);
        arrow(right - 6, y, false, more_ ? c : 0xFFFFFF22);
        fitted(s, mid, y, 18, faint ? kFaint : kText, 1, 146);
    };
    const auto press = [&] {  // something to do with Enter
        if (chosen && now - g_doneAt < 1.5) return text(i18n::tr("Done"), right, y, 18, kText, 2);
        if (chosen) keyCap(g_onPad ? "A" : "Enter", right - wide(g_onPad ? "A" : "Enter", 14) - 12, y, 14);
    };
    if (l.kind == kRow) {
        const ui::Item& it = row(l.row);
        const int v = rowValue(l.row);
        if (it.type == ui::Type::Toggle) turned(v != 0);
        else if (it.type == ui::Type::List) between(shown(l.row, v), true, true);
        else if (it.type == ui::Type::Int) {
            between(shown(l.row, v), v > it.imin, v < it.imax);
            const float from = right - 164, len = 144, all = float(std::max(1, it.imax - it.imin)), at = float(v - it.imin) / all;
            box(from, y + 13, len, 2, kTrack);
            if (at > 0) box(from, y + 13, len * at, 2, faint ? kRedDark : kRed);
            box(from + len * float(rowStandard(l.row) - it.imin) / all - 1, y + 11, 2, 6, 0xFFFFFF66);  // where it was at first
        } else if (it.type == ui::Type::Info) fitted(it.value ? it.value() : std::string(), right, y, 18, c, 2, kW - 42 - 16 - wide(it.label, 19));
        else press();
    } else if (l.kind == kKey) {
        fitted(chosen && g_waits ? i18n::tr("Press the new key") : nameOf(g_key), right, y, 18, chosen && g_waits ? kHead : c, 2, 230);
    } else if (l.kind == kPad) {
        turned(more("menu_pad") != "0");
    } else if (l.kind == kLanguage) {
        between(languageName(more("language")), true, true);
    } else if (l.kind == kReset) {
        press();
    }
}
void draw(double now) {
    static double last = now;
    const float dt = float(std::min(0.1, now - last));
    last = now;
    g_alpha = float(std::min(1.0, 0.25 + (now - g_openAt) / 0.14));
    const Line& chosen = g_lines[size_t(g_sel)];
    std::string about, standard;
    if (chosen.kind == kRow) {
        const ui::Item& it = row(chosen.row);
        about = i18n::tr(it.desc);
        if (it.type == ui::Type::Toggle || it.type == ui::Type::Int || it.type == ui::Type::List) {
            char b[160];
            snprintf(b, sizeof b, i18n::tr("Default: %s").c_str(), shown(chosen.row, rowStandard(chosen.row)).c_str());
            standard = b;
        }
    } else about = i18n::tr(chosen.about);
    const int count = std::min(kShown, int(g_lines.size()));
    const float list = float(count) * kRowH, all = kHeadH + 8 + list + 8 + kTellH + kFootH;
    // the panel and its head
    box(kX, kY, kW, all, kGround);
    fade(kX, kY, kW, kHeadH, 0x5E1017FF, 0x26090CFF, false);
    box(kX, kY + kHeadH - 3, kW, 3, kRed);
    text("ENHANCED GORE", kX + 22, kY + kHeadH / 2 - 2, 44, kText, 0, kTitle);
    text(GORE_VERSION_STRING, kX + kW - 20, kY + kHeadH / 2 + 8, 15, kHead, 2);
    // the rows
    const float top = kY + kHeadH + 8, want = top + float(g_sel - g_top) * kRowH;
    g_selY = g_selY < 0 ? want : g_selY + (want - g_selY) * std::min(1.f, dt * 24);
    if (std::fabs(want - g_selY) < 0.5f) g_selY = want;
    fade(kX, g_selY, kW, kRowH, 0xA31B25E0, 0x4A0F15A0, true);
    box(kX, g_selY, 4, kRowH, 0xFF5A62FF);
    for (int i = 0; i < count; ++i) {
        const int at = g_top + i;
        const Line& l = g_lines[size_t(at)];
        const float y = top + (float(i) + 0.5f) * kRowH;
        if (l.kind == kHeading) {
            const std::string t = i18n::tr(l.text);
            text(t, kX + 22, y + 3, 15.5f, kHead);
            box(kX + 22 + wide(t, 15.5f) + 12, y + 3, kW - 42 - wide(t, 15.5f) - 12, 1, kHair);
            continue;
        }
        const bool is = at == g_sel, faint = idle(l);
        const bool slim = l.kind == kPad || l.kind == kReset || (l.kind == kRow && (row(l.row).type == ui::Type::Toggle || row(l.row).type == ui::Type::Action));
        fitted(l.kind == kRow ? row(l.row).label : i18n::tr(l.text), kX + 22, y, 19, faint && !is ? kFaint : is ? 0xFFFFFFFF : kText, 0, slim ? kW - 110 : kW - 44 - 196);
        valueOf(l, y, is, faint, now);
    }
    if (int(g_lines.size()) > count) {  // where in the list
        const float n = float(g_lines.size());
        box(kX + kW - 4, top, 4, list, 0xFFFFFF10);
        box(kX + kW - 4, top + list * float(g_top) / n, 4, list * float(count) / n, kRed);
    }
    // what the chosen one does
    float y = top + list + 8;
    box(kX, y, kW, 1, kHair);
    float size = 16.5f;
    std::vector<std::string> told = lines(about, size, kW - 44);
    while (float(told.size()) * size * 1.33f > 112 && size > 12) size -= 0.5f, told = lines(about, size, kW - 44);  // a long one is written smaller
    float at = y + 12 + size * 0.665f;
    for (const std::string& t : told) text(t, kX + 22, at, size, kSoft), at += size * 1.33f;
    if (!standard.empty()) text(standard, kX + 22, y + kTellH - 17, 15, kFaint);
    // the keys
    const float foot = kY + all - kFootH, m = foot + kFootH / 2;
    box(kX, foot, kW, kFootH, kFoot);
    const std::pair<std::string, std::string> hints[] = {{"\xE2\x86\x91\xE2\x86\x93", i18n::tr("Choose")}, {"\xE2\x86\x90\xE2\x86\x92", i18n::tr("Change")},
                                                         {g_onPad ? "A" : "Enter", i18n::tr("Select")}, {g_onPad ? "B" : nameOf(g_key), i18n::tr("Close")}};
    float sum = 0;
    for (size = 14;; size -= 0.5f) {
        sum = 0;
        for (const auto& h : hints) sum += wide(h.first, size) + 12 + 7 + wide(h.second, size);
        if (sum + 3 * 14 <= kW - 40 || size < 10) break;
    }
    const float gap = std::min(34.f, (kW - 40 - sum) / 3);
    float x = kX + (kW - sum - 3 * gap) / 2;
    for (const auto& h : hints) {
        const float w = keyCap(h.first, x, m, size);
        text(h.second, x + w + 7, m, size, kSoft);
        x += w + 7 + wide(h.second, size) + gap;
    }
}
// Which key opens it: shown at every start until it has been open once.
void hint(double now) {
    static double from = 0, next = 0;
    if (more("menu_seen") != "0" || g_open || from < 0 || cleanMode()) return;
    if (from == 0) {
        if (now < next) return;
        next = now + 0.5;
        static double there = 0;
        const bool world = game::exists(game::me()) && !CAM::IS_SCREEN_FADED_OUT();
        there = world ? (there > 0 ? there : now) : 0;
        if (there > 0 && now - there > 4) from = now;
        return;
    }
    const double t = now - from;
    if (t > 12) return void(from = -1);
    g_alpha = float(std::min(1.0, std::min(t / 0.4, (12 - t) / 0.8)));
    char b[200];
    snprintf(b, sizeof b, i18n::tr("%s opens the Enhanced Gore menu").c_str(), nameOf(g_key).c_str());
    const float w = wide(b, 20) + 56, x = (kTall * g_w / g_h - w) / 2;
    box(x, 54, w, 48, kGround);
    box(x, 54, 4, 48, kRed);
    text(b, x + 30, 78, 20, kText);
}
void sizeOfWindow() {
    static HWND game = nullptr;
    if (!game || !IsWindow(game)) {
        game = nullptr;
        EnumWindows([](HWND h, LPARAM out) -> BOOL {
            DWORD pid = 0;
            wchar_t name[64] = {};
            RECT r{};
            GetWindowThreadProcessId(h, &pid);
            if (pid != GetCurrentProcessId() || !IsWindowVisible(h) || !GetClassNameW(h, name, 64) || wcscmp(name, L"sgaWindowClass") || !GetClientRect(h, &r) || r.right < 300) return TRUE;
            *reinterpret_cast<HWND*>(out) = h;
            return FALSE;
        }, reinterpret_cast<LPARAM>(&game));
    }
    RECT r{};
    if (game && GetClientRect(game, &r) && r.right > 0 && r.bottom > 0) g_w = float(r.right), g_h = float(r.bottom);
}
}  // namespace

void start() {
    if (g_started) return;
    g_started = true;
    g_vh.width = found<decltype(g_vh.width)>("getTextWidth"), g_vh.widthIn = found<decltype(g_vh.widthIn)>("getTextWidthFont");
    g_vh.textIn = found<decltype(g_vh.textIn)>("drawTextFont"), g_vh.poly = found<decltype(g_vh.poly)>("drawPoly");
    g_vh.gradient = found<decltype(g_vh.gradient)>("drawGradient"), g_vh.push = found<decltype(g_vh.push)>("inputOwnerPush");
    g_vh.pop = found<decltype(g_vh.pop)>("inputOwnerPop"), g_vh.isTop = found<decltype(g_vh.isTop)>("inputOwnerIsTop");
    g_vh.top = found<decltype(g_vh.top)>("inputOwnerTop");
    g_vh.holdPad = found<decltype(g_vh.holdPad)>("holdGamePad"), g_vh.claim = found<decltype(g_vh.claim)>("inputClaim");
    g_vh.release = found<decltype(g_vh.release)>("inputRelease"), g_vh.hookKey = found<decltype(g_vh.hookKey)>("getHookKey");
    fill();
    take(keyOf(more("menu_key")));
    keyboardHandlerRegister(onKey);
    util::log("%s opens the menu%s", nameOf(g_key).c_str(), more("menu_pad") != "0" ? ", and RB + d-pad down on a pad" : "");
}
void tick(double now) {
    if (!g_started) return;
    if (const int vk = keyOf(more("menu_key")); vk && vk != g_key) take(vk);  // changed in the file
    if (g_open || !g_pressed.empty() || more("menu_seen") == "0") sizeOfWindow();
    input(now);
    if (g_open && (keroseneMenuOpen() || (g_owner && g_vh.isTop && !g_vh.isTop(g_owner)))) open(false, now);
    if (g_open) draw(now);
    else hint(now);
}
void stop() {
    if (!std::exchange(g_started, false)) return;
    keyboardHandlerUnregister(onKey);
    if (g_owner && g_vh.pop) g_vh.pop(std::exchange(g_owner, 0));
}
}  // namespace own::panel
