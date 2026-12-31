# TRR Mod: Loader

A mod loader for **Tomb Raider I-III Remastered**. Run as many mods as you like together and set them all up from one menu inside the game:
copy a mod into a folder, press **F11** and switch it on. It works with keyboard, mouse and controller, in 20 languages, and no game file is
modified.

<p align="center"><img src="docs/menu.gif" width="720" alt="The menu opened in The Great Wall: choosing a page and switching on two cheats"></p>

Version 1.1.0. For the Steam and GOG versions of the game on Windows (Steam build 25209630, GOG build 60089001912254513).

**[Download](https://github.com/trr-mod/loader/releases/latest)** · [Install](#install) · [Mods](#mods) · [Using the menu](#using-the-menu) · [Troubleshooting](#troubleshooting) · [Write a mod](docs/writing-mods.md)

## What it does

- **Many mods together.** Any number of them, in the order you like, each with its own switch.
- **One menu for all.** Every mod has a page with its settings, usable with keyboard, mouse or controller.
- **Your keys and buttons.** Every key can be changed, combined with Ctrl, Shift or Alt, and paired with a controller button.
- **It looks like the game.** Each game has its own colours, and when you switch to the classic graphics the menu takes on the look of the
  original games.
- **20 languages**, following the one chosen in the game.
- **No game file is modified.** One file is renamed when you install, and gets its name back when you uninstall.

## Mods

| Mod | What it adds |
|---|---|
| [TRR Mod: Map](https://github.com/trr-mod/map) | a map and a minimap that fill in as Lara explores |
| [TRR Mod: Cheats](https://github.com/trr-mod/cheats) | god mode, flying, infinite ammo and more, each with its switch |
| [TRR Mod: Flashlight](https://github.com/trr-mod/flashlight) | a lamp on Lara's backpack that really lights up the level |
| [TRR Mod: HUD Enhanced](https://github.com/trr-mod/hud-enhanced) | clock, best times, counters, numbers on the bars, damage numbers |
| [TRR Mod: Level Selector](https://github.com/trr-mod/level-selector) | starts any level you have completed, from its beginning |
| [TRR Mod: Outfits Extended](https://github.com/trr-mod/outfits-extended) | all of the game's outfits at any time, and new ones beside them |

Each one is a separate download. To make your own, see [Writing a mod](docs/writing-mods.md).

## Install

The three games are in three folders, `1`, `2` and `3`, inside the game's folder, and each needs its own copy of the loader: install it only
for the games you want. To open the game's folder from Steam: right click the game, *Manage*, *Browse local files*. From GOG Galaxy: the game's
page, the settings button beside *Play*, *Manage installation*, *Show folder*.

1. Close the game. Download the zip from [Releases](https://github.com/trr-mod/loader/releases/latest) and extract it anywhere outside the
   game's folder.
2. In the game's folder `1`, rename `tomb1.dll` to `tomb1_orig.dll`. (Skip this if `tomb1_orig.dll` is already there.)
3. Copy **everything** from `dist\1` into the folder `1`.
4. Start the game and press **F11**: the menu opens.

For the other two games do the same with `2` and `tomb2.dll`, `3` and `tomb3.dll`.

| | |
|---|---|
| **Update the loader** | Copy the new files over the old ones, but not `loader.ini`: it holds your settings and your list of mods. |
| **After a game update** | The game has put its own `tomb1.dll` back. Delete the old `tomb1_orig.dll` and install again from step 2. |
| **Uninstall** | Delete `tomb1.dll`, `trml.dll`, `loader.ini`, `loader.log`, `loader.1.log` and the folder `mods`, then rename `tomb1_orig.dll` back to `tomb1.dll`. |

## Add a mod

1. Copy its DLL into the `mods` folder of the game (`1\mods`, `2\mods` or `3\mods`).
2. In the game press **F11**, open **Loader and mods** and switch it on.
3. Restart the game.

<p align="center"><img src="docs/loader-page.png" width="430" alt="The page Loader and mods, with a switch for each mod"></p>

Mods are loaded from the top of the list down; to move one, hold Shift and press the up or down arrow. Below the list you can read the file,
version, author and description of the selected mod or, if it cannot run, the reason why.

> [!WARNING]
> A mod is a program, with the same permissions as the game. Install only those you trust.

## Using the menu

| | Keyboard | Controller (Xbox names) |
|---|---|---|
| Open and close | F11 | LS + RS (press both sticks) |
| Move, change a value | arrows | D-pad or left stick |
| Confirm | Enter or Space | A |
| Back | Esc | B |
| Reset a page to its defaults | R | Y |
| Move a mod in the list | Shift + up / down | LB / RB |
| Give a page its own key or button (main list) | Shift | Y |
| Remove it (main list) | Delete | X |
| Change the key or button of a setting | Enter, then the key | A, then the button |
| Remove it | Enter, then Delete | X |

The mouse works too. The game is paused while the menu is open.

### A key for each page

Any page can have a key of its own that opens it straight from the game. In the main list, select the page, press Shift and then the key you
want. Combinations such as `Ctrl+L` or `Ctrl+Shift+F5` work everywhere: for pages, for the menu itself and for the mods' own keys. By default
only **Loader and mods** has one, `Shift+F11`. If a key is already taken, the menu tells you in red.

<p align="center"><img src="docs/key.gif" width="480" alt="Taking the key off the page Level Selector and giving it Shift+L"></p>

### Controller

Every key can also have a controller button, or up to three pressed together, such as LB + Y: hold them, then let go. The menu shows keys or
buttons depending on what you are using, with the button names of your own controller.

<p align="center"><img src="docs/controller.gif" width="400" alt="The same page with keyboard, Xbox and PlayStation names"></p>

- Xbox controllers work, and so does whatever Windows or Steam presents as one. DualShock 4 and DualSense are also read directly, by cable or
  Bluetooth. For others, use Steam Input.
- With Steam Input every controller looks like an Xbox one: choose the names yourself with *Names of the buttons*, in **Loader and mods**.
- A button given to a mod does not reach the game as well, except for Lara's movements and for the button you hold first.

### Looks

The menu takes the colours of the game you are playing. When you switch to the classic graphics, the menu and the pages of all the mods change
to the look of the original games by themselves.

<p align="center"><img src="docs/looks.png" width="800" alt="The menu in the three games, with the new and with the classic graphics"></p>

### Languages

The menu and the mods are available in the game's 20 languages and follow the one chosen in the game's options. To use a different one, see
*Language* in **Loader and mods**. The translations have not been reviewed by native speakers yet: [corrections](docs/building.md#translations) are welcome.

<p align="center"><img src="docs/languages.gif" width="400" alt="The map's page in ten languages"></p>

## Troubleshooting

The file `loader.log`, next to `loader.ini` in the folder `1`, `2` or `3`, lists what was loaded, what was not, and why.

| Problem | What to do |
|---|---|
| F11 does nothing | Look in `loader.log`. "copy all the files of the loader" means that only `tomb1.dll` was copied. |
| The menu is gone after a game update | The menu and the mods need one of the game builds named at the top of this page. With any other build they stay off, and the game runs as usual. |
| A mod cannot be switched on | The reason is below the list: it is for another game, it needs a newer loader, or it is not a 64-bit DLL. |
| The game closes while starting | The last line with "loading" in `loader.log` names the mod: set it to `0` in `loader.ini`. |
| A mod stopped while playing | A mod that crashes is usually switched off until the next start; the menu and `loader.log` say why. |

<details>
<summary><b>Settings by hand: loader.ini</b></summary>

With the game closed, you can do the same in `loader.ini`:

```ini
[mods]
core-menu.dll=1
map.dll=1
other.dll=0
```

- With `core-menu.dll=0` there is no menu, and the mods still work: their settings are in `mods`, in an `.ini` file for each.
- With everything at `0` nothing is loaded and the game is the original one.
- The settings of a mod you delete stay in its `.ini` file, in case you put it back.
- Buttons are written `LS RS LB RB LT RT View Menu Up Down Left Right A B X Y`, joined with `+`, whatever controller you have.

</details>

<details>
<summary><b>Other DLLs, and other mod projects</b></summary>

- Any 64-bit DLL that starts by itself can be loaded from `mods`. If it was not made for this loader it is in the list, but it has no page.
- A mod that *replaces* `tomb1.dll`, such as Tomb Raider Remastered Remastered, does not work from `mods`.
- Folders inside `mods` are not searched: a mod may keep its own files there.

</details>

## For developers

- [Writing a mod](docs/writing-mods.md): the SDK, from a first page in the menu to drawing on the screen.
- [Building the loader](docs/building.md): build, tests, translations, publishing a version.

## Credits

This project was inspired by [Tomb Raider Remastered Remastered](https://github.com/linerec/tr1-remastered-remastered) by
[linerec](https://github.com/linerec). The idea of one menu for everything, its style, the way of hooking into the game and the addresses of
Tomb Raider I come from there. Thank you for publishing it as open source!

## Licence

[MIT](LICENSE). Not affiliated with or endorsed by the publishers and developers of the game. No file of the game is included.
