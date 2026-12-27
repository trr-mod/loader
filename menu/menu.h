// The menu: which screen is open, what is selected, what a key or a click does, and what is to be drawn. No windows and
// no game access (tests/menu_test.cpp); window.cpp feeds it and shows it, draw.cpp paints a View.
#pragma once
#include <string>
#include <vector>

#include "../core/model.h"

namespace trml {

enum Screen { SCREEN_NONE, SCREEN_HUB, SCREEN_PAGE };
enum Nav { NAV_UP, NAV_DOWN, NAV_LEFT, NAV_RIGHT, NAV_ENTER, NAV_BACK, NAV_DEFAULTS, NAV_MENU, NAV_RAISE, NAV_LOWER, NAV_KEY, NAV_UNKEY,
           NAV_UNPAD };            // UNKEY, UNPAD: takes away the key, or the button of the controller, of what is selected

struct HubItem {
    std::wstring name, desc, status;
    std::wstring key;          // that opens it, shown beside the name (empty: none); on the controller, while that is used
    std::wstring warn;         // in red instead of desc
    bool bound = false;        // it has a key
    bool waiting = false;      // for that key to be pressed
    int accent = TRML_GOLD;
    bool gap = false;          // a line before it
    bool operator==(const HubItem&) const = default;
};
struct RowView {
    int kind = TRML_INFO;
    std::wstring label, value;
    bool on = false, enabled = true, waiting = false;   // waiting: for the key to be pressed
    float frac = 0;            // a slider's bar
    bool movable = false;      // a mod file: it can be moved up and down the list
    bool bound = false;        // a key row that has a button on the controller
    bool operator==(const RowView&) const = default;
};
struct View {
    Screen screen = SCREEN_NONE;
    int lang = 0;              // the language of its texts (core/lang.h)
    bool in_level = false;
    uint32_t game = TRML_GAME_TR1;   // whose colours it has
    bool classic = false;      // and the look of its old graphics (core/classic.h, which is told which game it is)
    int accent = TRML_GOLD;
    int pad = NAMES_NONE;      // the player uses a controller, with these names on it: its buttons are shown, not the keys
    std::wstring eyebrow, title, sub;
    std::vector<HubItem> hub;
    std::vector<RowView> rows;
    int sel = 0;
    int anchor = 0;            // the row a long list scrolls to show
    std::wstring desc, warn;   // of the selected row; warn: in red after it
    bool plain = false;        // no row of the page has either
    bool waiting = false;
    bool direct = false;       // a page opened by its own key: Esc closes it
    bool operator==(const View&) const = default;
};

enum HitWhat { HIT_NONE, HIT_PANEL, HIT_ITEM, HIT_NAV };
enum HitPart { PART_ROW, PART_LESS, PART_MORE, PART_BAR, PART_RAISE, PART_LOWER };
struct Hit {
    int what = HIT_NONE, index = -1, part = PART_ROW;
    float x0 = 0, x1 = 0;      // PART_BAR: the bar's ends
};

class Menu {
public:
    Screen screen() const { return screen_; }
    bool waiting() const { return waiting_; }      // the next key pressed goes to key(), the next buttons to button()
    void nav(Nav n);
    void key(int vk);                              // while waiting(): the key pressed
    void button(unsigned chord);                   // or what was pressed on the controller
    void device(int names) { pad_ = names; }       // what the player is using: a controller (PadNames), or NAMES_NONE
    void close();
    void open_by_key(int vk);                      // a page's own key: opens it, or closes it when it is the one open
    void open_by_pad(unsigned chord);              // the same for its button on the controller
    void hover(const Hit& h);
    void click(const Hit& h);
    void drag(int place, float frac);              // Hit.index of its slider
    void wheel(int notches);                       // + = away from the player
    View view(bool in_level);

private:
    TrmlMod& mod() { return mods()[page_]; }
    template <class F> void open_direct(F is_its);   // the page of the first mod that this is true for
    void open_hub();
    void open_page(int mod, int sub = -1);         // sub: the row whose page it is, -1: the mod's own
    void leave_sub();                              // back to that row
    std::vector<int> shown();                      // the rows of the page that is open, as indexes into the mod's; a View and a Hit have their places in this
    void step(int dir);                            // -1 / +1, 0 = Enter
    void move(int dir);
    bool selectable(int row);                      // (rows of the mod, here and below)
    bool file(int row) { return page_ == 0 && mod().rows[row].user; }   // the row stands for a file of the mods folder
    int row_at(int place);                         // of a Hit; -1 = none
    void set(int row, double v);
    std::vector<int> hub_mods() const;             // indexes into mods(), in the hub's order

    Screen screen_ = SCREEN_NONE;
    int hub_sel_ = 0, page_ = 0, sub_ = -1;
    int sel_ = 0;                                  // a row of the mod
    int anchor_ = 0;                               // a place in shown()
    bool waiting_ = false;
    bool direct_ = false;                          // opened by its key, not from the hub: back closes the menu
    int pad_ = NAMES_NONE;
};

}  // namespace trml
