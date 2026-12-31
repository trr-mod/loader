// The loader's own texts. In the other languages: lang\*.txt (core/lang.h).
#pragma once
#include <string>

namespace trml {

enum Str {
    S_HUB_SUB, S_SELECT, S_OPEN, S_CLOSE, S_BACK, S_CHANGE, S_DEFAULTS, S_ON, S_OFF, S_NONE_KEY, S_PRESS_KEY, S_KEY_HELP,
    S_KEY_CLASH, S_SETTINGS, S_SETTINGS_DESC, S_MENU_KEY, S_MENU_KEY_DESC, S_LANGUAGE, S_LANGUAGE_DESC, S_LANG_AUTO,
    S_PAD_NAMES, S_PAD_NAMES_DESC, S_PAD_AUTO, S_INSTALLED, S_MOD_LOADED, S_MOD_OFF, S_MOD_VERSION, S_MOD_AUTHOR, S_MOD_GENERIC, S_MOD_MENU, S_MOD_FAILED,
    S_RESTART, S_MOVE, S_N_LOADED, S_N_FAILED, S_MODS, S_CRASHED,
    S_KEY, S_PAGE_KEY, S_KEY_ASK, S_CANCEL, S_DELETE, S_REMOVE,
    S_PAD_KEY, S_PAD_ASK, S_PAD_HELP, S_PAD_CLASH, S_COUNT
};

inline const wchar_t* const kEnglish[S_COUNT] = {
    L"Choose a page",
    L"Select",
    L"Open",
    L"Close",
    L"Back",
    L"Change",
    L"Defaults",
    L"on",
    L"off",
    L"None",
    L"Press a key…",
    L"Esc keeps the current key, Delete removes it.",
    L"This key is also used by:",
    L"Loader and mods",
    L"The menu's key and language, the mods found",
    L"Menu key",
    L"Opens and closes this menu.",
    L"Language",
    L"The language of the menu and the mods. It changes at once.",
    L"As in the game",
    L"Names of the buttons",
    L"What the menu calls the buttons of the controller. With Steam Input every controller looks like an Xbox one: in that case, choose the names here.",
    L"Automatic",
    L"Mods in the mods folder",
    L"Loaded",
    L"Not loaded",
    L"Version:",
    L"Author:",
    L"It does not use this menu, so it has no page here.",
    L"Once it is off, only loader.ini brings it back: core-menu.dll=1 under [mods].",
    L"Not running:",
    L"Start the game again to apply the changes.",
    L"Move",
    L"Loaded: %d",
    L"With errors: %d",
    L"Mods",
    L"it crashed",
    L"Key",
    L"Key for this page",
    L"Press the key that will open this page. Esc cancels.",
    L"Cancel",
    L"Delete",
    L"Remove",
    L"Button",
    L"Press a button…",
    L"One button or up to three together, then let go. %s cancels.",
    L"This button is also used by:",
};

const std::wstring& str(Str s);   // in the language now (lang.cpp)

}  // namespace trml
