// SPDX-License-Identifier: PolyForm-Noncommercial-1.0.0
// Required Notice: Copyright (c) 2026 ChuangHoward902 (https://github.com/ChuangHoward902/gta6-enhanced-gore)
// Enhanced Gore as a plugin of its own: where its settings are.
//
// The rows are the very ones of the changed Kerosene (wounds::settingsRows, and NPC Health's). They're shown in four places, all of them the same
// values:
//   its own     a menu of this plugin (panel.cpp): nothing else is needed for it.
//   Kerosene    the original one takes plugins beside it as addons (include/kerosene_addon.h): a page "Enhanced Gore" under Addons.
//   ViceMenu    ViceHook keeps a list of plugins' pages, which its menu shows under Plugins (ViceHook 0.12.0 and later).
//   a file      EnhancedGore.ini beside EnhancedGore.asi. Changed and saved while the game runs, it counts at once.
#include "kerosene.h"
#include "own.h"

#include <cstdarg>
#include <ctime>

// ---- Kerosene's menu page, as far as the rows use it: only the list of them --------------------------
namespace ui {
namespace {
Item& addItem(Menu& m, Type t, std::string label, std::string desc) {
    m.items.emplace_back();
    Item& it = m.items.back();
    it.type = t, it.key = label, it.label = i18n::tr(label), it.desc = desc;
    return it;
}
std::vector<Menu>& menus() {
    static std::vector<Menu> all(1);
    return all;
}
}  // namespace
Menu& Menu::action(std::string l, std::string d, std::function<void()> f) { return addItem(*this, Type::Action, std::move(l), std::move(d)).fn = std::move(f), *this; }
Menu& Menu::toggle(std::string l, bool* v, std::string d, std::function<void()> c) {
    Item& it = addItem(*this, Type::Toggle, std::move(l), std::move(d));
    it.b = v, it.fn = std::move(c);
    return *this;
}
Menu& Menu::integer(std::string l, int* v, int mn, int mx, int step, const char* f, std::string d, std::function<void()> c) {
    Item& it = addItem(*this, Type::Int, std::move(l), std::move(d));
    it.i = v, it.imin = mn, it.imax = mx, it.istep = step, it.fmt = f, it.fn = std::move(c);
    return *this;
}
Menu& Menu::real(std::string l, float* v, float mn, float mx, float step, const char* f, std::string d, std::function<void()> c) {
    Item& it = addItem(*this, Type::Float, std::move(l), std::move(d));
    it.f = v, it.fmin = mn, it.fmax = mx, it.fstep = step, it.fmt = f, it.fn = std::move(c);
    return *this;
}
Menu& Menu::list(std::string l, int* idx, std::vector<std::string> o, std::string d, std::function<void()> c) {
    Item& it = addItem(*this, Type::List, std::move(l), std::move(d));
    it.i = idx, it.opts = std::move(o), it.fn = std::move(c);
    return *this;
}
Menu& Menu::link(std::string l, int target, std::string d, std::function<void()> before) {
    Item& it = addItem(*this, Type::Link, std::move(l), std::move(d));
    it.target = target, it.fn = std::move(before);
    return *this;
}
Menu& Menu::info(std::string l, std::string d, std::function<std::string()> v) { return addItem(*this, Type::Info, std::move(l), std::move(d)).value = std::move(v), *this; }
Menu& Menu::exp() { return *this; }
int create(const char*, const char*) { return 0; }  // Body Shape's pages aren't in this plugin
Menu& get(int) { return menus()[0]; }
void refresh() {}
int menuCount() { return 0; }
int currentMenu() { return -1; }
}  // namespace ui

namespace own {
namespace {
using ui::Type;
struct Row {
    ui::Item it;
    std::string name;   // in the file
    int standard = 0;
    KeroItem inKerosene = 0;
    int inViceMenu = -1;
};
std::vector<Row> g_rows;
struct More { const char *name, *standard, *what; std::string v; };
More g_more[] = {{"menu_key", "Delete", "The key that opens and closes the menu: a letter, a digit, F1 to F24, Delete, Home, End, PageUp, PageDown and others."},
                 {"menu_pad", "1", "RB and the d-pad down together open and close this menu."},
                 {"language", "en-US", "The language of these texts. Automatic: Kerosene's, or else Windows'."},
                 {"menu_seen", "0", "1 once the menu has been open. Until then, its key is shown at every start."}};
const KeroseneApiV1* g_api = nullptr;
int g_page = 0;                      // ViceHook's
double g_saveAt = 0;                 // when what was changed goes to the file; 0: nothing to save
FILETIME g_seen{};                   // the file as we wrote or read it last

std::wstring file() { return util::moduleDir() + L"EnhancedGore.ini"; }
bool holds(const ui::Item& it) { return it.type == Type::Toggle || it.type == Type::Int || it.type == Type::List; }
int most(const ui::Item& it) { return it.type == Type::Toggle ? 1 : it.type == Type::List ? int(it.opts.size()) - 1 : it.imax; }
int least(const ui::Item& it) { return it.type == Type::Int ? it.imin : 0; }
int value(const ui::Item& it) { return it.type == Type::Toggle ? int(*it.b) : *it.i; }
// Another value: what the row does then, and the other places show it. From: 0 the file, 1 Kerosene, 2 ViceMenu, 3 our own menu.
void set(size_t i, int v, int from) {
    Row& r = g_rows[i];
    v = std::min(most(r.it), std::max(least(r.it), v));
    const bool other = v != value(r.it);
    if (other) {
        if (r.it.type == Type::Toggle) *r.it.b = v != 0;
        else *r.it.i = v;
        if (r.it.fn) r.it.fn();
        if (from) g_saveAt = util::now() + 1;
    }
    if (g_api && r.inKerosene && from != 1) {
        void* const c = g_api->context;
        if (r.it.type == Type::Toggle) g_api->item_set_toggle(c, r.inKerosene, v);
        else if (r.it.type == Type::List) g_api->item_set_list(c, r.inKerosene, v);
        else g_api->item_set_int(c, r.inKerosene, v);
    }
    static const auto setItem = reinterpret_cast<BOOL (*)(int, int, int)>(reinterpret_cast<void*>(GetProcAddress(GetModuleHandleW(L"ViceHook.dll"), "menuItemSet")));
    if (g_page > 0 && r.inViceMenu >= 0 && from != 2 && setItem) setItem(g_page, r.inViceMenu, v);
}
std::string nameOf(const std::string& label) {  // "Limbs at Once" -> limbs_at_once
    std::string s;
    for (char c : label) {
        if (c >= 'A' && c <= 'Z') c = char(c + 32);
        if ((c >= 'a' && c <= 'z') || (c >= '0' && c <= '9')) s += c;
        else if (c == ' ' && !s.empty()) s += '_';
    }
    return s;
}
void makeRows() {
    if (!g_rows.empty()) return;
    ui::Menu m;
    wounds::settingsRows(m);
    m.list("NPC Health", npchealth::index(), {"Normal", "2x", "3x", "5x", "10x", "20x"},
           "What it takes to bring people down: that many times their own health, for everybody within 80 m, the ones you spawn too. "
           "Most have 150 and a stab costs 45. No single stab or blow floors them any more either. Never you, your guards or your partner.", [] { npchealth::changed(); });
    for (ui::Item& it : m.items) {
        Row r;
        r.name = nameOf(it.key);
        if (holds(it)) r.standard = value(it);
        r.it = std::move(it);
        g_rows.push_back(std::move(r));
    }
}
FILETIME written() {
    WIN32_FILE_ATTRIBUTE_DATA a{};
    return GetFileAttributesExW(file().c_str(), GetFileExInfoStandard, &a) ? a.ftLastWriteTime : FILETIME{};
}
void wrap(std::string* out, const std::string& text) {  // as a comment, in lines that fit a window
    const auto wide = [](const std::string& s) {  // a sign of Chinese is as wide as two letters
        size_t n = 0;
        for (const char c : s) n += (c & 0xC0) != 0x80 ? ((c & 0xF0) == 0xE0 ? 2 : 1) : 0;
        return n;
    };
    std::string line;
    const auto put = [&] { *out += "# " + util::trim(line) + "\r\n", line.clear(); };
    for (const std::string& p : pieces(text)) {
        if (!line.empty() && wide(line + util::trim(p)) > 110) put();
        line += p;
    }
    if (!line.empty()) put();
}
std::string told(const char* text, ...) {  // that text in the language of the menu, filled in
    char b[600];
    va_list a;
    va_start(a, text);
    vsnprintf(b, sizeof b, i18n::tr(text).c_str(), a);
    va_end(a);
    return b;
}
void save() {
    g_saveAt = 0;
    std::string out = "# Enhanced Gore " GORE_VERSION_STRING "\r\n";
    wrap(&out, told("All of this can be changed in the game, too: %s opens the menu.", more("menu_key").c_str()));
    wrap(&out, told("Change a number here, save this file, and it counts in the running game within two seconds."));
    wrap(&out, told("Delete this file to have everything as it was at first."));
    const char* const colon = i18n::tr("Default: %s").find("：") != std::string::npos ? "：" : ": ";
    for (const Row& r : g_rows) {
        if (!holds(r.it)) continue;
        out += "\r\n";
        wrap(&out, r.it.label + colon + i18n::tr(r.it.desc));
        std::string range;
        if (r.it.type == Type::Toggle) range = told("0 off, 1 on");
        else if (r.it.type == Type::List)
            for (size_t i = 0; i < r.it.opts.size(); ++i) range += (i ? ", " : "") + std::to_string(i) + " " + i18n::tr(r.it.opts[i]);
        else range = told("from %d to %d", r.it.imin, r.it.imax);
        wrap(&out, range + " (" + told("Default: %s", std::to_string(r.standard).c_str()) + ")");
        out += r.name + "=" + std::to_string(value(r.it)) + "\r\n";
    }
    for (const More& m : g_more) {
        out += "\r\n";
        wrap(&out, told(m.what));
        std::string range = !strcmp(m.name, "menu_pad") ? told("0 off, 1 on") : std::string();
        if (!strcmp(m.name, "language")) {
            range = "auto, en-US " + languageName("en-US");
            for (const char* c : i18n::codes()) range += std::string(", ") + c + " " + languageName(c);
        }
        if (!range.empty()) wrap(&out, range);
        out += std::string(m.name) + "=" + m.v + "\r\n";
    }
    const std::wstring temp = file() + L".new";
    FILE* f = _wfopen(temp.c_str(), L"wb");
    const bool ok = f && fwrite(out.data(), 1, out.size(), f) == out.size();
    if (f) fclose(f);
    if (!ok || !MoveFileExW(temp.c_str(), file().c_str(), MOVEFILE_REPLACE_EXISTING)) {
        static bool told = false;
        if (!told) told = true, util::log("EnhancedGore.ini can't be written here (error %lu): the settings last until the game ends", GetLastError());
        DeleteFileW(temp.c_str());
    }
    g_seen = written();
}
std::string languageNow() {
    if (more("language") != "auto") return more("language");
    util::Ini ini;
    if (ini.load(util::moduleDir() + L"Kerosene\\settings.ini"))
        if (const std::string l = ini.get("language"); !l.empty()) return l == "zh-CN" ? "zh-TW" : l;  // the one Chinese here
    const LANGID id = GetUserDefaultUILanguage();
    switch (PRIMARYLANGID(id)) {
    case LANG_CHINESE: return "zh-TW";
    case LANG_FRENCH: return "fr-FR";
    case LANG_GERMAN: return "de-DE";
    case LANG_ITALIAN: return "it-IT";
    case LANG_POLISH: return "pl-PL";
    case LANG_SPANISH: return "es-MX";
    case LANG_PORTUGUESE: return "pt-BR";
    case LANG_RUSSIAN: return "ru-RU";
    case LANG_TURKISH: return "tr-TR";
    default: return "en-US";
    }
}
void translate() {
    i18n::setLanguage(languageNow());
    for (Row& r : g_rows) r.it.label = i18n::tr(r.it.key);
}
bool read(bool first) {
    util::Ini ini;
    if (!ini.load(file())) return false;
    g_seen = written();
    for (size_t i = 0; i < g_rows.size(); ++i)
        if (holds(g_rows[i].it)) {
            const int was = value(g_rows[i].it);
            set(i, ini.geti(g_rows[i].name, was), 0);
            if (const int is = value(g_rows[i].it); !first && is != was) util::log("%s is %d now (EnhancedGore.ini)", g_rows[i].it.key.c_str(), is);
        }
    const std::string language = more("language");
    for (More& m : g_more) {
        const std::string v = ini.get(m.name);
        m.v = !v.empty() ? v : m.v.empty() ? m.standard : m.v;
    }
    if (!first && more("language") != language) translate();
    return true;
}
// Whoever had the changed Kerosene (1.0 to 1.2) keeps what they had chosen there: "remember.<page>.<label>=<number>|<words>".
bool fromKerosene() {
    util::Ini ini;
    if (!ini.load(util::moduleDir() + L"Kerosene\\settings.ini")) return false;
    int n = 0;
    for (size_t i = 0; i < g_rows.size(); ++i) {
        const Row& r = g_rows[i];
        if (!holds(r.it)) continue;
        const std::string v = ini.get(std::string(r.it.key == "NPC Health" ? "remember.world." : "remember.sandbox_wounds.") + r.it.key);
        if (v.empty()) continue;
        set(i, v == "true" ? 1 : v == "false" ? 0 : atoi(v.c_str()), 0);
        ++n;
    }
    if (n) util::log("%d settings of the Enhanced Gore inside Kerosene taken over", n);
    return n > 0;
}
// ---- Kerosene's page ---------------------------------------------------------------------------------
size_t rowOf(void* user) { return reinterpret_cast<size_t>(user); }
void onValue(void* user, int32_t v) {
    if (rowOf(user) < g_rows.size()) set(rowOf(user), v, 1);
}
void onAction(void* user) {
    if (rowOf(user) < g_rows.size() && g_rows[rowOf(user)].it.fn) g_rows[rowOf(user)].it.fn();
}
void onText(void* user, char* out, uint32_t capacity) {
    const std::string s = rowOf(user) < g_rows.size() && g_rows[rowOf(user)].it.value ? g_rows[rowOf(user)].it.value() : std::string();
    snprintf(out, capacity, "%s", s.c_str());
}
// ---- ViceMenu's -----------------------------------------------------------------------------------------
void onViceMenu(int, int, int v, void* user) {
    const size_t i = rowOf(user);
    if (i >= g_rows.size()) return;
    if (holds(g_rows[i].it)) set(i, v, 2);
    else if (g_rows[i].it.fn) g_rows[i].it.fn();
}
struct PageItem {  // ViceHook's VhMenuItem (its SDK's main.h)
    uint32_t size;
    int kind;
    const char *label, *options;
    int value, least, most, step, link;
    void (*callback)(int page, int item, int value, void* ctx);
    void* ctx;
};
}  // namespace

std::string languageCode() {
    static std::string chosen, code;  // (automatic looks into a file: only when another one is chosen)
    if (chosen != more("language")) chosen = more("language"), code = languageNow();
    return code;
}
std::string languageName(const std::string& code) {
    static const std::pair<const char*, const char*> names[] = {{"en-US", "English"}, {"zh-TW", "繁體中文"}, {"fr-FR", "Français"}, {"de-DE", "Deutsch"},
        {"it-IT", "Italiano"}, {"pl-PL", "Polski"}, {"es-MX", "Español"}, {"pt-BR", "Português"}, {"ru-RU", "Русский"}, {"tr-TR", "Türkçe"}};
    for (const auto& n : names)
        if (code == n.first) return n.second;
    return i18n::tr("Automatic");
}
std::vector<std::string> pieces(const std::string& s) {
    std::vector<std::string> out;
    std::string word;
    const auto ends = [](uint32_t c) { return c == 0x3001 || c == 0x3002 || c == 0xFF0C || c == 0xFF1A || c == 0xFF1B || c == 0xFF01 || c == 0xFF1F || c == 0xFF09 || c == 0x300D; };
    for (size_t i = 0; i < s.size();) {
        const unsigned char b = static_cast<unsigned char>(s[i]);
        const size_t n = b < 0x80 ? 1 : b < 0xE0 ? 2 : b < 0xF0 ? 3 : 4;
        const std::string one = s.substr(i, n);
        const uint32_t c = n == 3 && i + 2 < s.size() ? uint32_t(b & 15) << 12 | uint32_t(s[i + 1] & 63) << 6 | uint32_t(s[i + 2] & 63) : b;
        i += n;
        if (c >= 0x2E80 && !ends(c)) {
            if (!word.empty()) out.push_back(word);
            word = one;
        } else {
            word += one;
            if (one == " ") out.push_back(word), word.clear();
        }
    }
    if (!word.empty()) out.push_back(word);
    return out;
}
std::string more(const char* name) {
    for (const More& m : g_more)
        if (!strcmp(m.name, name)) return m.v.empty() ? m.standard : m.v;
    return {};
}
void setMore(const char* name, const std::string& v) {
    for (More& m : g_more)
        if (!strcmp(m.name, name) && m.v != v) m.v = v, g_saveAt = util::now() + 1;
    if (!strcmp(name, "language")) translate();
}
void load() {
    if (!g_rows.empty()) return;
    makeRows();
    for (More& m : g_more) m.v = m.standard;
    const bool there = read(true);
    if (!there) fromKerosene();
    translate();
    save();  // (an older file has fewer lines)
}
int rowCount() { return int(g_rows.size()); }
const ui::Item& row(int i) { return g_rows[size_t(i)].it; }
int rowValue(int i) { return holds(row(i)) ? value(row(i)) : 0; }
int rowStandard(int i) { return g_rows[size_t(i)].standard; }
void rowSet(int i, int v) { set(size_t(i), v, 3); }
std::string shown(int i, int v) {
    const ui::Item& it = row(i);
    if (it.type == Type::Toggle) return i18n::tr(v ? "On" : "Off");
    if (it.type == Type::List) return v >= 0 && v < int(it.opts.size()) ? i18n::tr(it.opts[size_t(v)]) : std::string();
    char b[64];
    snprintf(b, sizeof b, it.fmt ? it.fmt : "%d", v);
    return b;
}
void resetRows() {
    for (int i = 0; i < rowCount(); ++i)
        if (holds(row(i))) rowSet(i, rowStandard(i));
}
static uint32_t keroseneState() { return g_api && KEROSENE_API_HAS(g_api, get_state) ? g_api->get_state(g_api->context) : 0; }
bool keroseneMenuOpen() { return (keroseneState() & KEROSENE_STATE_MENU_OPEN) != 0; }
bool cleanMode() { return (keroseneState() & KEROSENE_STATE_CLEAN_MODE) != 0; }
void pages() {
    const HMODULE vh = GetModuleHandleW(L"ViceHook.dll");
    const auto pageAdd = reinterpret_cast<int (*)(HMODULE, const char*)>(reinterpret_cast<void*>(GetProcAddress(vh, "menuPageAdd")));
    const auto itemAdd = reinterpret_cast<int (*)(int, const PageItem*)>(reinterpret_cast<void*>(GetProcAddress(vh, "menuItemAdd")));
    if (g_page > 0 || !pageAdd || !itemAdd || (g_page = pageAdd(g_module, "Enhanced Gore")) <= 0) return;
    for (size_t i = 0; i < g_rows.size(); ++i) {
        const ui::Item& it = g_rows[i].it;
        if (it.type == Type::Info || it.type == Type::Link) continue;  // (a line there can't change)
        std::string label = it.label, options;
        for (const std::string& o : it.opts) options += (options.empty() ? "" : "\n") + i18n::tr(o);
        if (it.type == Type::Int && it.fmt) {  // the unit, which a number has none of there: "%d m"
            std::string unit = util::trim(std::string(it.fmt).substr(2));
            if (unit == "%%") unit = "%";
            if (!unit.empty()) label += " (" + unit + ")";
        }
        PageItem p{};
        p.size = sizeof p;
        p.kind = it.type == Type::Action ? 0 : it.type == Type::Toggle ? 1 : it.type == Type::List ? 2 : 3;
        p.label = label.c_str(), p.options = options.c_str();
        p.value = holds(it) ? value(it) : 0, p.least = least(it), p.most = holds(it) ? most(it) : 0, p.step = it.type == Type::Int ? it.istep : 1;
        p.callback = &onViceMenu, p.ctx = reinterpret_cast<void*>(i);
        g_rows[i].inViceMenu = itemAdd(g_page, &p);
    }
}
void tick(double now) {
    static double next = 0;
    if (g_saveAt > 0 && now >= g_saveAt) save();
    if (now < next || g_saveAt > 0) return;
    DWORD whose = 0;
    GetWindowThreadProcessId(GetForegroundWindow(), &whose);
    next = now + (whose == GetCurrentProcessId() ? 10 : 2);  // (who changes it is in another window)
    const FILETIME t = written();
    if ((t.dwLowDateTime || t.dwHighDateTime) && CompareFileTime(&t, &g_seen)) read(false);
}
void say(const char* text) {
    if (g_api) g_api->notify(g_api->context, text);
}
// The changed Kerosene has the name of the variable in it by which it keeps account of the game's programs; the original hasn't.
bool builtIn() {
    static int state = 0;  // 1 yes, -1 no; asked again while there's no Kerosene
    if (state) return state > 0;
    const auto* base = reinterpret_cast<const uint8_t*>(GetModuleHandleW(L"Kerosene.asi"));
    if (!base) return false;
    state = -1;
    char mark[] = "LEROSENE_GORE_PROGRAMS";  // (not to be found in this very file as it is looked for)
    --mark[0];
    __try {
        const auto* nt = reinterpret_cast<const IMAGE_NT_HEADERS64*>(base + reinterpret_cast<const IMAGE_DOS_HEADER*>(base)->e_lfanew);
        const IMAGE_SECTION_HEADER* s = IMAGE_FIRST_SECTION(nt);
        for (int i = 0; i < nt->FileHeader.NumberOfSections && state < 0; ++i) {
            if (s[i].Characteristics & IMAGE_SCN_MEM_EXECUTE || s[i].Misc.VirtualSize < sizeof mark || !(s[i].Characteristics & IMAGE_SCN_CNT_INITIALIZED_DATA)) continue;
            const uint8_t *at = base + s[i].VirtualAddress, *end = at + s[i].Misc.VirtualSize - sizeof mark;
            while (at <= end && (at = static_cast<const uint8_t*>(memchr(at, mark[0], size_t(end - at) + 1)))) {
                if (!memcmp(at, mark, sizeof mark - 1)) { state = 1; break; }
                ++at;
            }
        }
    } __except (EXCEPTION_EXECUTE_HANDLER) {
    }
    return state > 0;
}
}  // namespace own

// ---- what Kerosene asks its addons -----------------------------------------------------------------------
KEROSENE_ADDON_MANIFEST(GORE_ID, "Enhanced Gore", GORE_VERSION_STRING, 0);
extern "C" KEROSENE_EXPORT int32_t KEROSENE_CALL kerosene_addon_info(KeroseneAddonInfoV1* out) {
    if (!out || out->size < sizeof(KeroseneAddonInfoV1)) return KEROSENE_BAD_ARG;
    out->abi_major = KEROSENE_ADDON_ABI_MAJOR, out->abi_minor = 0, out->flags = 0;
    snprintf(out->id, sizeof out->id, "%s", GORE_ID);
    snprintf(out->name, sizeof out->name, "Enhanced Gore");
    snprintf(out->version, sizeof out->version, "%s", GORE_VERSION_STRING);
    return KEROSENE_OK;
}
extern "C" KEROSENE_EXPORT int32_t KEROSENE_CALL kerosene_addon_init(const KeroseneApiV1* api) {
    using namespace own;
    if (!api || api->abi_major != KEROSENE_ADDON_ABI_MAJOR) return KEROSENE_UNSUPPORTED_ABI;
    void* const c = api->context;
    const KeroMenu page = api->menu_create(c, "Enhanced Gore");
    if (!page) return KEROSENE_ERROR;
    if (builtIn()) {
        api->add_info(c, page, "Built into this Kerosene already", "Sandbox > Enhanced Gore. EnhancedGore.asi leaves it to that one.", nullptr, nullptr);
        return KEROSENE_OK;
    }
    load();
    g_api = api;
    for (size_t i = 0; i < g_rows.size(); ++i) {
        Row& r = g_rows[i];
        const ui::Item& it = r.it;
        void* const u = reinterpret_cast<void*>(i);
        const std::string d = i18n::tr(it.desc);
        switch (it.type) {
        case Type::Toggle: r.inKerosene = api->add_toggle(c, page, it.label.c_str(), d.c_str(), value(it), &onValue, u); break;
        case Type::Int: r.inKerosene = api->add_int(c, page, it.label.c_str(), d.c_str(), value(it), it.imin, it.imax, it.istep, it.fmt, &onValue, u); break;
        case Type::List: {
            std::vector<std::string> words;
            std::vector<const char*> p;
            for (const std::string& o : it.opts) words.push_back(i18n::tr(o));
            for (const std::string& w : words) p.push_back(w.c_str());
            r.inKerosene = api->add_list(c, page, it.label.c_str(), d.c_str(), p.data(), uint32_t(p.size()), value(it), &onValue, u);
            break;
        }
        case Type::Action: r.inKerosene = api->add_action(c, page, it.label.c_str(), d.c_str(), &onAction, u); break;
        case Type::Info: r.inKerosene = api->add_info(c, page, it.label.c_str(), d.c_str(), &onText, u); break;
        default: break;
        }
    }
    return KEROSENE_OK;
}
extern "C" KEROSENE_EXPORT void KEROSENE_CALL kerosene_addon_shutdown() {
    own::g_api = nullptr;
    for (own::Row& r : own::g_rows) r.inKerosene = 0;
}
