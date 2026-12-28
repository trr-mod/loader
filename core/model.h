// The mods and the rows they describe: values, settings files, and the changes on their way to the game thread.
// No windows, no game access (tests/menu_test.cpp).
//
// The list of mods and each mod's rows are built before the menu thread starts and keep their size and order afterwards (but
// for the files on the loader's own page, files.h); what changes later (values, enabled, info text) is behind model_lock(). A mod's
// state can be read without it.
#pragma once
#include <atomic>
#include <deque>
#include <map>
#include <string>
#include <vector>

#include "../sdk/trml.h"
#include "../common/util.h"
#include "pad.h"

namespace trml {

enum ModState { MOD_OFF, MOD_LOADED, MOD_FAILED };
enum ModKind { KIND_SDK, KIND_GENERIC, KIND_MENU };   // generic: a DLL that knows nothing of this loader

constexpr int LANGS = 20;
struct Word { std::wstring text; std::string utf8; };
using Words = std::map<std::wstring, Word>;           // from English (lang.h)

struct Row {
    int kind = TRML_INFO;
    bool session = false;      // never saved
    bool keep = false;         // "defaults" leaves it alone (the switches of the mod files)
    bool enabled = true;
    int decimals = 0;
    int page = -1;             // the TRML_PAGE row whose page it is on, -1: the mod's own
    std::string id;
    std::wstring label, desc, unit;       // (all texts as the mod gave them: say() when they are shown)
    std::vector<std::wstring> options;
    double value = 0, def = 0, saved = 0, lo = 0, hi = 1, step = 0;
    unsigned pad = 0, pad_def = 0, pad_saved = 0;   // a key's other one, on the controller (pad.h); the mod does not know of it
    TrmlChangeFn on_change = nullptr;
    TrmlPressFn on_press = nullptr;
    void* user = nullptr;
};

}  // namespace trml

struct TrmlMod {
    std::string id;
    std::wstring file, name, version, author, error;   // error: why it does not run, or could not
    std::wstring about;        // the description in the file's properties
    int kind = trml::KIND_SDK;
    std::atomic<int> state = trml::MOD_OFF;   // ModState
    bool wanted = false;       // switched on in loader.ini at this start
    bool unfit = false;        // it cannot run here, whatever is tried (another game, a newer loader...): it cannot be switched on
    bool describing = false;   // inside trml_mod_init: rows may be added
    std::wstring title, desc;
    int accent = TRML_GOLD;
    std::vector<trml::Row> rows;
    std::wstring ini;          // its settings file
    int key = 0, key_saved = 0;   // opens its page in the menu, 0 = none (page_key)
    unsigned pad = 0, pad_saved = 0;   // the same on the controller (page_pad)
    trml::Words words[trml::LANGS];
    TrmlTickFn tick = nullptr;
    void* tick_user = nullptr;
};

namespace trml {

Lock& model_lock();
std::deque<TrmlMod>& mods();   // [0] is the loader's own page

bool valid_id(const char* s);

// Adds a row and gives it its saved value. False (and why) when it makes no sense.
bool add_row(TrmlMod& m, const TrmlRow& in, std::string* why);
int find_row(const TrmlMod& m, const char* id);       // -1 = none
void load_page_key(TrmlMod& m, int def = 0);          // the saved one, once the mod has described its rows
int page_key(const TrmlMod& m);                       // the key that opens its page, 0 = none (lock held)
void set_page_key(TrmlMod& m, int key);
unsigned page_pad(const TrmlMod& m);                  // and the same for the controller
void set_page_pad(TrmlMod& m, unsigned chord);
void default_pad(TrmlMod& m, const char* id, unsigned chord);   // of a key row that was just added: until the player sets another
void change_pad(TrmlMod& m, int row, unsigned chord);           // by the player, any thread
unsigned menu_pad();                                  // opens the menu (lock held)
// A press of vk with `held`: the highest key_rank among all the keys that are set. With Ctrl+L set for something, L with Ctrl
// held is only that; else it is still L (Ctrl and Alt are keys of the game). menu: also its own keys. (lock held)
int best_rank(int vk, int held, bool menu);
int best_pad(unsigned held, unsigned fresh, bool menu);   // the same for the controller: pad_rank
double normalise(const Row& r, double v);             // inside its range, on its steps

double value_of(TrmlMod& m, const char* id);
bool set_value(TrmlMod& m, const char* id, double v);   // by the mod: no callback
bool set_text(TrmlMod& m, const char* id, const char* text);
bool set_desc(TrmlMod& m, const char* id, const char* desc);
bool set_enabled(TrmlMod& m, const char* id, bool on);

// By the player, any thread: takes effect at once, the mod hears of it from flush_events().
void change(TrmlMod& m, int row, double v);
void press(TrmlMod& m, int row);
// The game thread, between two ticks: calls the mods back. A mod that crashes is switched off.
void flush_events();
void run_ticks(int phase);
void fail(TrmlMod& m, const std::string& why);        // switched off for the rest of the session

void save_all();                                       // writes the values that changed; what cannot be written now, the next time
void write_missing(TrmlMod& m);                        // the values its file does not have yet, to be edited by hand
std::wstring value_text(const TrmlMod& m, const Row& r);   // as the menu shows it (the caller holds the lock)
// Another row with the same key: "Mod: row", else "" (lock held). row -1: its page's key; pad: on the controller.
std::wstring key_user(const TrmlMod& m, int row, bool pad = false);

}  // namespace trml
