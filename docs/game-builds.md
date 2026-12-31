# Another build of the game

The loader and the mods find things in the game by their addresses, and those hold for one file only. After an update of the game, or with
the game of another store, the DLLs are other files: the loader does not know them, starts no mod and writes the SHA-256 of the file in
`loader.log`. This page is about making them known. It is how GOG's game was added beside Steam's.

The new file is built from much the same source as one that is known. So the work is to find, for every address that the loader and the mods
have, where the same thing is in the new file, and then to make sure that what was put there still fits. `tools\xmap.ps1` does the finding.

## 1. Find the addresses

    .\tools\xmap.ps1 -From <known game> -To <new game> -Game 1 -Addresses '299D0 lara_control', '33EA90 lara_item'

`-From` and `-To` are the folders of the two games (or one file each), `-Game` is `1`, `2`, `3`, or `exe` for `tomb123.exe`. The addresses are
those of the known build, each with a name of your choice after it; `-File` reads them from a file instead, a line each. Nothing is written in
the games' folders: the listings of their code are kept in `build\xmap`.

    !! wardrobe      0A0260 -> 0x9FE90   do_outfit_selector  [code order~ CHANGED sim=0.76 fn=0A0260+0->09FE90+0 bytes16: 4C 8B DC 56 ...]  refs 0/1/0

Each line is an address, where it is in the new build, what that is called there if the game comes with its PDB files (GOG's does, in its
folder `pdb`; `-Names` gives another one), and how it was found. What stands in front says how far to trust it:

| | |
|---|---|
| nothing | sure: the same instructions, or data that all the code using it agrees on |
| `~` | the same instructions, but other bytes among the first 16. They are addresses inside the instructions, as a rule; the bytes that a hook expects there may have to change |
| `!!` | look at it. `CHANGED`: the function is not the same in the two builds. `GUESS`: nothing uses the address, it was placed by its neighbours. `ODD`: it moved otherwise than its neighbours. `OTHER COUNT`: see below. `SECTION DIFFERS`: it is in another part of the file |
| `??` | not found |

`-Code` shows the instructions around each address of the code, those of the two builds side by side: that settles most `!!`. A name from the
PDB that is not what you expected settles the rest. `-Stats` says how much of the code was matched at all (nine units in ten, between Steam
and GOG), and which larger pieces were not.

For an address in the code, `refs` is how often it is called, jumped to and used otherwise. When the two builds do not agree (`OTHER COUNT`),
one of them has the function inlined somewhere: a hook on it would miss that place.

## 2. Check what is hooked

A function that a mod hooks needs more than its address.

**Its first bytes.** `hook` is given the bytes that the function begins with, and refuses when they are others. The line of xmap shows the
first 16 of the new build when they differ. They must be whole instructions that do not depend on where they are; only the very first may
read through `rip` ([Writing a mod](writing-mods.md#changing-the-game)). A build may save other registers first, so that the instructions end
elsewhere: `-Code` shows them one by one.

**The registers its callers keep.** The game is compiled as a whole. Where the compiler knows that a function leaves a register alone, a
caller may keep a value in it across the call, also in one that every function is free to change (`rcx`, `rdx`, `r8`-`r11`, `xmm0`-`xmm5`).
One or two calls in a hundred do, and not the same ones in every build. This asks which (`-All` instead of the addresses counts them in the
whole file):

    .\tools\xmap.ps1 -Kept -In <game> -Game 2 -Addresses 68150

      068150 call at 0254FD: kept xmm0
      068150 call at 0256FC: kept r11
      068150 call at 025FF3: kept r11
      068150 call at 068104: kept r11 xmm0

`trml::Mod::hook` is safe from this: the loader calls the mod's function through a piece of code that puts all those registers back. Only a
function put there with `hook_bare`, which is a plain jump for functions written in assembly, has to leave alone what its callers keep.

**In the middle of a function.** An address that is not the beginning of a function (an instruction that a mod changes, the place of a call)
is found like any other, but only `-Code` tells whether the instructions around it are still the ones the mod counts on: which register holds
what is not always the same.

## 3. Make it known

- **The loader**: an entry in [common/games.h](../common/games.h) with the SHA-256 of the file (`Get-FileHash`), and the start of it in the
  `$supported` of `build.ps1` and of `template\build.ps1`. A build of another store also gets a `TRML_BUILD_...` in
  [sdk/trml.h](../sdk/trml.h), which every mod then names in its `TRML_MOD`.
- **Each mod**: a table of its own for the build beside the ones it has, chosen with `trml::game()` and `trml::build()`; the bytes of its hooks
  where they differ; the same start of the SHA-256 in its `build.ps1`; and, if it has a `tests\build.h`, how its tests tell the builds apart.
- **The pages**: the builds named in `README.md`.

An update replaces the build of its store: once nobody has the old files any more, its entries can go.

## 4. Try it

    .\build.ps1 -Test -Game <new game>

runs every test on the new files, here and in each mod. They run the game's own code, so a wrong address or an expected byte that is not
there shows up at once. They do not show the game itself: after them, play with each mod on.

## How xmap finds them

[tools/xmap](../tools/xmap) is a program of its own, built by `tools\xmap.ps1` when it is first used. It reads the two files and the listings
of their code that `llvm-objdump` writes, and takes out of every instruction what depends on where things are, so that the same code is the
same text in both builds. Then it pairs the functions: first those that are the only ones of their kind in both, then what two paired
functions call at the same place, then those that lie between two pairs in the same order. Inside a pair, every address that the two use at
the same place is a vote for where that address went; data is found by these votes. [match.h](../tools/xmap/match.h) has the details, and
`tests\xmap_test.ps1` tries it on two builds of a small program of its own, without the game.
