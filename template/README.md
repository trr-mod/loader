# TRR Mod: @TITLE@

(What the mod does for **Tomb Raider I-III Remastered**, in a sentence or two: 300 characters at most, so that it also fits a mod site's
short description. A picture or a GIF below it helps.) Requires [TRR Mod: Loader](https://github.com/trr-mod/loader).

Version 0.1. For the Steam and GOG versions of the game on Windows (Steam build 25209630, GOG build 60089001912254513).

## Install

You need [TRR Mod: Loader](https://github.com/trr-mod/loader) **@LOADER@ or later** installed first. Then, with the game closed:

1. Download the zip from [Releases](../../releases/latest) and extract it anywhere outside the game's folder.
2. Copy the contents of `dist\1` into the game's folder `1` for Tomb Raider I, `dist\2` into `2` for II and `dist\3` into `3` for III: you only
   need the games you play. `@NAME@.dll` ends up in their `mods` folder.
3. Start the game, press **F11**, open **Loader and mods** and switch on `@NAME@.dll`.
4. Restart the game.

## Use

(The settings of the page "@TITLE@" in the menu, and the keys.)

## For developers

<details>
<summary><b>Building</b></summary>

All you need is PowerShell 7.

    .\build.ps1          # makes @NAME@.dll in dist\1\mods, dist\2\mods and dist\3\mods
    .\build.ps1 -Test    # makes it and runs the tests

The first time, the compiler is downloaded into `.toolchain\` (about 180 MB, 700 on disk). It installs nothing: to get rid of it, delete the folder.

The loader's repository is not needed to build. If it is beside this one, in a folder called exactly `tr-mod-loader`, its compiler is used when it
already has it, and once it is built the tests that need it run too:

    git clone https://github.com/trr-mod/loader tr-mod-loader

The test loads the mod in the loader, beside a copy of the game that is never started. It needs the game (its folder is only read) and
`tr-mod-loader`, built; if something is missing it is skipped.

`sdk\` is a copy of the loader's. To update it, with the two repositories side by side: `.\tools\update-sdk.ps1`.

</details>

<details>
<summary><b>Translations</b></summary>

The texts are in English in the code; the translations are in `lang\`, a file for each language with lines `English = translation` (Italian is
already there). Texts without one stay in English. A new language needs its file, and its line at the end of `src\@NAME@.rc`. `build.ps1` checks
that the texts match the code.

</details>

<details>
<summary><b>Publishing a version</b></summary>

1. Change the version in `src\@NAME@.cpp` (`TRML_MOD`), in `src\@NAME@.rc` (twice) and in this README ("Version ..."). If they differ,
   `build.ps1` stops and says so.
2. Try it with `.\build.ps1 -Test` and in the game: GitHub does not have the game, so there the tests that need it are skipped.
3. Commit, and push to `main`.

GitHub then builds it, runs the other tests and publishes the version on the Releases page, with the tag `v<version>`, the zip of `dist` and
the commits since the last version. A push that does not change the version publishes nothing. `.\tools\package.ps1` makes the same zip here, in
`build\`.

</details>

<details>
<summary><b>Folders</b></summary>

| | |
|---|---|
| `src` | the mod |
| `lang` | the translations |
| `sdk` | the interface with the loader |
| `tests` | the tests |
| `tools` | the compiler, the check of the translations, the version and the zip, `update-sdk.ps1` |

</details>

## Licence

(To be chosen.) The files in `sdk` come from TRR Mod: Loader and are MIT: see `sdk\LICENSE`.
