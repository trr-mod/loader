// A mod for the tests: one row of every kind, and nothing that changes the game. It is not part of dist\.
#include "../../sdk/trml.hpp"

TRML_MOD("rows", "Rows", "1.0", "TRR Mod Loader", TRML_GAME_TR1 | TRML_GAME_TR2 | TRML_GAME_TR3, TRML_BUILD_STEAM | TRML_BUILD_GOG)

static trml::Value counting, speed, volume, ticks_text, key_text;
static int ticks = 0, presses = 0;

static void show_presses() {
    char b[32];
    snprintf(b, sizeof b, "%d", presses);
    key_text.text(b);
}

// Runs on the game's thread, before and after the game moves Lara. Not while the menu is open.
static void on_tick(int phase) {
    if (phase != TRML_TICK_POST || !counting) return;
    const int each = speed.index() == 0 ? 30 : speed.index() == 1 ? 15 : 1;
    if (++ticks % each) return;
    char b[32];
    snprintf(b, sizeof b, "%d", ticks);
    ticks_text.text(b);
}

// What a mod draws itself, for the pages test, which calls it by its name. Returns how wide the text is, 0 with the new graphics.
extern "C" __declspec(dllexport) int rows_draw(const TrmlFrame* f) {
    if (!trml::classic()) return 0;
    const TrmlTheme& c = trml::classic_theme();
    const char* const text = "Ctrl+M: \xE2\x86\x91 12";
    trml::box(*f, {10, 10, f->w - 20, f->h - 20});
    trml::box(*f, {20, f->h - 50, f->w - 40, 30}, TRML_SELECTED, 255);
    const int w = trml::write(*f, text, f->w / 2, 40, {.digit = 20, .colour = c.title, .align = TRML_CENTRE, .edge = 2});
    return w == trml::written_width(text, 20) ? w : -1;
}

bool mod_init(trml::Mod& mod) {
    mod.page("Rows", "One of every control", TRML_MOSS);

    mod.heading("Saved settings");
    counting = mod.toggle("counting", "Count the ticks", true,
                          {.desc = "The game moves 30 times a second; the count below shows that the mod is called.",
                           .changed = [](double on) { speed.enable(on != 0); }});
    speed = mod.choice("speed", "Show the count",
                       {"Every second", "Twice a second",
                        "Every tick"}, 0,
                       {.desc = "Greyed while nothing is counted."});
    volume = mod.slider("volume", "A slider", {0, 100, 5, 0, "%"}, 50,
                        {.desc = "Changes nothing: its value goes to loader.log.",
                         .changed = [](double v) { trml::log("volume %g", v); }});
    mod.slider("scale", "With decimals", {0.5, 2, 0.05, 2, "x"}, 1);
    mod.key("hello_key", "A key", 'K',
            {.desc = "Pressed while playing it counts one more below. Enter changes it.",
             .pressed = [] {
                 ++presses;
                 show_presses();
             }});

    mod.subpage("more", "Open the other page", "The other page", {.desc = "A page in the page: Esc goes back to the first one."}, [&] {
        mod.toggle("inside", "A switch in there", true, {.desc = "Saved like the others."});
        mod.heading("Only to read");
        for (const char* id : {"line_1", "line_2"}) mod.info(id, "A line", "1:23");
    });
    mod.heading("This session only");
    mod.toggle("cheat", "Off again at every start", false,
               {.desc = "Never saved: meant for cheats.",
                .session = true,
                .changed = [](double on) { trml::log("session switch %s", on != 0 ? "on" : "off"); }});
    ticks_text = mod.info("ticks", "Ticks counted", "0");
    key_text = mod.info("presses", "Key presses", "0");
    mod.button("reset", "Start again from zero", "Reset", {.pressed = [] {
                   ticks = presses = 0;
                   ticks_text.text("0");
                   show_presses();
               }});

    speed.enable(static_cast<bool>(counting));
    mod.on_tick(on_tick);
    return true;
}
