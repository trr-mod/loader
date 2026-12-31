# Building TRR Mod: Loader

All you need is Windows and PowerShell 7.

    .\build.ps1          # makes dist\
    .\build.ps1 -Test    # makes dist\ and runs the tests

The first time, the compiler is downloaded into `.toolchain\` (about 180 MB, 700 on disk). It installs nothing: to get rid of it, delete the folder.

The tests work on copies in `build\run-...`; the game's folder is only read. Without the game, the tests that need it are skipped; if it is
somewhere else, say where with `-Game`. `build\` can be deleted at any time.

The game of Steam and that of GOG are not the same files, and the loader knows both: the tests run on the one `-Game` points to. To try both,
run them twice:

    .\build.ps1 -Test -Game "C:\GOG Games\Tomb Raider I-III Remastered Starring Lara Croft"

When the game is updated, or to add the game of another store, see [Another build of the game](game-builds.md).

## What is made

`dist\` has a folder for each game, as in the game's own:

| File | What it is for |
|---|---|
| `tomb1.dll`, `tomb2.dll`, `tomb3.dll` | the launcher: loads the DLLs that are switched on, then starts the original game (`tomb1_orig.dll`...) without changing it |
| `trml.dll` | what the menu and the mods made with the SDK stand on: settings, keys, calls at each step of the game |
| `loader.ini` | the list and the order of the mods, the key and the language of the menu |
| `mods\core-menu.dll` | the menu, the only DLL that is on from the beginning |

## Folders

| | |
|---|---|
| `sdk` | the interface between the loader and the mods |
| `common` | the addresses of the games, and other code that is shared |
| `loader` | the launcher |
| `core` | `trml.dll` |
| `menu` | `core-menu.dll` |
| `lang` | the translations of the loader and the menu |
| `mods` | not there at first: for quick trials, each folder in it becomes a DLL |
| `template` | what `tools\new-mod.ps1` makes a new mod from |
| `tests` | the tests |
| `tools` | the compiler, the check of the translations, the version and the zip, `new-mod.ps1`; `xmap`, for another build of the game |
| `docs` | this guide, the one for mods, the one for [another build of the game](game-builds.md), and the pictures |

## Translations

The texts are in `lang\`, a file for each language with lines `English = translation`; those of a mod are in the `lang` folder of its own
repository. They are put into the DLLs when building, so a correction needs a new build. `build.ps1` also checks that no text is missing.
`loader.log` is always in English.

## Publishing a version

1. Change the version in `common\util.h`, in `common\version.rc` (twice) and in `README.md` ("Version ..."). If they differ, `build.ps1` stops
   and says so.
2. Try it with `.\build.ps1 -Test` and in the game. GitHub does not have the game, so there the tests that need it are skipped.
3. Commit, and push to `main`.

GitHub then builds it, runs the other tests and publishes the version on the Releases page, with the tag `v<version>`, the zip of `dist` and
the commits since the last version. A push that does not change the version publishes nothing. The work is in
[release.yml](../.github/workflows/release.yml); `.\tools\package.ps1` makes the same zip here, in `build\`.
