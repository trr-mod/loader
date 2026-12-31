# Writing a mod

A mod is a 64-bit DLL written in C++20 with the SDK in [`sdk`](../sdk). It describes its settings, and the loader does the rest: the page in
the menu, keyboard, mouse and controller, saving, translations, and the look of each game.

- [Start a new mod](#start-a-new-mod)
- [A minimal mod](#a-minimal-mod)
- [The settings page](#the-settings-page)
- [Translations](#translations)
- [Changing the game](#changing-the-game)
- [Drawing on the screen](#drawing-on-the-screen)
- [One DLL for three games](#one-dll-for-three-games)

The complete reference is in the headers: [sdk/trml.hpp](../sdk/trml.hpp) for C++20, and [sdk/trml.h](../sdk/trml.h) for the rules and the
plain C interface.

## Start a new mod

You need PowerShell 7 and the loader's repository, in a folder called `tr-mod-loader`: it is the name the mods look for beside their own.

    git clone https://github.com/trr-mod/loader tr-mod-loader
    cd tr-mod-loader
    .\tools\new-mod.ps1 -Name torch -Title 'Torch' -Author 'me'

This makes the repository `tr-mod-torch` beside this one, from [template](../template): a mod that builds at once, with a page in the menu, a
switch and a counter, plus its tests, the SDK, the script that publishes it on GitHub and a README to complete. Then, in there:

    .\build.ps1 -Test

The name can only have a-z, 0-9 and _, and starts with a letter. A folder that already exists is not touched.

For a quick trial you do not need a repository. Write `mods\<name>\<name>.cpp` here, and `build.ps1` makes `<name>.dll` of it in the `mods`
folders of `dist\1`, `dist\2` and `dist\3`.

## A minimal mod

```cpp
#include "../../sdk/trml.hpp"

// id, name, version, author, games, builds
TRML_MOD("hello", "Hello", "1.0", "me", TRML_GAME_TR1, TRML_BUILD_STEAM | TRML_BUILD_GOG)

static trml::Value on;

bool mod_init(trml::Mod& mod) {
    mod.page("Hello", "Says hello");
    on = mod.toggle("on", "Active", true);
    mod.on_tick([](int phase) {
        if (phase == TRML_TICK_POST && on) { /* 30 times a second, on the game's thread */ }
    });
    return true;
}
```

## The settings page

| Call | What it adds |
|---|---|
| `mod.toggle` | a switch |
| `mod.choice` | one of a list |
| `mod.slider` | a number |
| `mod.key` | a key; the player can also give it a button of the controller, and the mod has nothing to do for that |
| `mod.button` | something to press |
| `mod.info` | a text |
| `mod.heading` | a small title above a group |
| `mod.subpage` | a page inside the page, for a long list or for settings that are seldom used; Esc goes back |

Values are saved by themselves; with `.session = true` they are not. While the game runs a mod can change:

- the text of an `info` with `.text(...)`;
- the description of any row with `.desc(...)`, and whether it can be used with `.enable(false)`;
- the text under the page's title with `trml::page_desc(...)`, up to four lines. The list of mods shows only what comes before the first line
  break.

A `.rc` file like [the template's](../template/src/NAME.rc) gives the description that the menu shows in the list of mods.

## Translations

Write the texts in English: the menu shows them in the language of the game. The translations are in a file for each language, such as
[template/lang/it.txt](../template/lang/it.txt), added to the DLL with a line in the `.rc` file. A text without a translation stays in English.
For what the mod draws or puts together itself, ask with `trml::tr("...")`.

## Changing the game

`mod.hook(...)` puts a function of the mod in the place of one of the game, after checking that its first bytes are the expected ones. The
cheats use it for fire, slopes and shots. The bytes are whole instructions that do not depend on where they are; only the very first one
may read through `rip` (a `mov` or `lea` of a 64-bit register, 7 bytes), as some functions of GOG's game begin.

The addresses of the game are not in the SDK: each mod keeps its own.

**Steam and GOG.** The game of Steam and that of GOG are built from the same source, but they are not the same files: the structures are the
same, but what is at an address in one is at another address in the other, and a function may begin with other bytes. A mod that goes by
addresses keeps a table for each, and asks `trml::build()` which one runs (`TRML_BUILD_STEAM`, `TRML_BUILD_GOG`). The last value of `TRML_MOD`
names the builds the mod is made for: on another one the loader does not start it, and the menu says why. A mod that needs no address of
the game is for both. GOG's game comes with its PDB files, in its `pdb` folder: they name every function and variable.
[Another build of the game](game-builds.md) says how the addresses of one build are found in another, and what else to check where the mod
hooks the game.

## Drawing on the screen

- `mod.hud(...)` draws a rectangle over the game while you play;
- `mod.screen(...)` draws a whole screen, and the level stands still.

The loader looks after windows, keys, mouse and controller; the mod only fills in the pixels. These functions run on the drawing thread, not on
the game's. The map uses both.

**Colours.** Ask for the menu's colours in each game with `trml::theme()`, so that what you draw matches the rest. A page without a colour of its
own (`TRML_GOLD`) has the game's.

**Classic graphics.** The page in the menu follows the new or the classic graphics by itself. What the mod draws can do the same:

```cpp
if (trml::classic()) {                                   // are the classic graphics in use?
    trml::box(f, {10, 10, 300, 60});                     // a box like the game's (also TRML_TITLE, TRML_SELECTED)
    trml::write(f, trml::tr("Hello"), 160, 40,           // a text with the game's letters; 40 is the middle of its digits
                {.digit = 20, .colour = trml::classic_theme().title, .align = TRML_CENTRE, .edge = 2});
}
```

`f` is the `TrmlFrame` received for drawing, and `trml::written_width(...)` tells how wide a text is. The graphics can change at any moment: a
mod that draws again only when needed must also do so when `trml::classic()` changes.

## One DLL for three games

The same DLL can work in all three games: keep a table of addresses for each one and choose at the start with `trml::game()`. The last value of
`TRML_MOD` says which games the mod is for (`TRML_GAME_TR1 | TRML_GAME_TR2 | TRML_GAME_TR3`): name only those it has the addresses of.

A mod built with a newer SDK than the loader installed does not start, and the menu says so.
