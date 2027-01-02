// SPDX-License-Identifier: PolyForm-Noncommercial-1.0.0
// Required Notice: Copyright (c) 2026 ChuangHoward902 (https://github.com/ChuangHoward902/gta6-enhanced-gore)
// Enhanced Gore as a plugin of its own: its settings, its pages in other mods' menus, and its version.
#pragma once
#include "gore_version.h"

#include <string>
#include <vector>

extern HMODULE g_module;

namespace own {
void load();                      // EnhancedGore.ini, made when there is none (no natives)
// The settings, for whoever shows them. A row's value: 0 or 1, a number, or the place in its list.
int rowCount();
const ui::Item& row(int i);
int rowValue(int i);
int rowStandard(int i);           // as it is at first
void rowSet(int i, int v);
std::string shown(int i, int v);  // a value as a menu writes it: "4 m", "Strong Guns"
void resetRows();
// What else is in the file: the own menu's key, its pad combo, the language ("auto" or a code), whether the menu has been open.
std::string more(const char* name);
void setMore(const char* name, const std::string& v);
std::string languageCode();       // the one the texts are in now: "zh-TW"
std::string languageName(const std::string& code);  // in that language itself; "auto": the word for automatic
// A text in pieces that a line may end between: words, and the signs of Chinese; none begins with a sign that ends something.
std::vector<std::string> pieces(const std::string& text);
bool keroseneMenuOpen();
bool cleanMode();                 // Kerosene's: nothing on the screen but what the player asks for
// The plugin's own menu (panel.cpp).
namespace panel {
void start();
void tick(double now);
void stop();                      // DllMain detach (no natives)
}  // namespace panel
void pages();                     // a page in ViceHook's list of plugins' pages (ViceMenu shows them)
void tick(double now);            // the file saved after a change in a menu, and read again after a change in an editor
void say(const char* text);       // a message in the corner, when there's a Kerosene to show it
bool builtIn();                   // a Kerosene with this gore inside is in the game too: this plugin leaves it to that one
}  // namespace own

namespace i18n {
std::vector<const char*> codes();  // the languages there are texts in, besides English
}
namespace game {
void learnRotationUnits();
void trackAim(double now);
bool isLead(const Ped& p);
}  // namespace game
