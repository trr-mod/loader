# @TITLE@

(Cosa fa la mod, in una o due frasi.) È una mod per TR Mod Loader e **Tomb Raider I-III Remastered**.

Versione 0.1.

## Giochi

| Gioco | Cartella | Stato |
|---|---|---|
| Tomb Raider I | `1` | da provare nel gioco |
| Tomb Raider II | `2` | da provare nel gioco |
| Tomb Raider III | `3` | da provare nel gioco |

## Installare

Scarica lo zip dell'ultima versione dalle [Release](../../releases/latest) ed estrailo in una cartella qualsiasi, non in quella del gioco.

Serve prima **TR Mod Loader @LOADER@ o successivo** (repository `tr-mod-loader`). Poi, a gioco chiuso:

1. copia il contenuto di `dist\1` nella cartella `1` del gioco per Tomb Raider I, quello di `dist\2` nella `2` per il II
   e quello di `dist\3` nella `3` per il III: `@NAME@.dll` finisce in `mods`;
2. avvia il gioco, premi F11, apri "Loader e mod" e accendi `@NAME@.dll`;
3. riavvia il gioco.

## Usare

(Le voci della pagina "@TITLE@" del menu, e i tasti.)

## Lingue

Nel codice i testi sono in inglese; le traduzioni sono in `lang\`, un file per lingua con righe `inglese = traduzione` (c'è già
l'italiano). Il loader li mostra nella lingua del gioco; quelli senza traduzione restano in inglese. Per aggiungere una lingua
servono il suo file e la sua riga in fondo a `src\@NAME@.rc`. `build.ps1` controlla che i testi corrispondano al codice.

## Compilare

Serve solo PowerShell 7.

    .\build.ps1          # crea @NAME@.dll in dist\1\mods, dist\2\mods e dist\3\mods
    .\build.ps1 -Test    # la crea ed esegue le prove

Il compilatore è quello di `tr-mod-loader`, se quella repository è nella cartella accanto e l'ha già scaricato; altrimenti
viene scaricato in `.toolchain\` (circa 180 MB, 700 su disco). Non installa nulla: per toglierlo basta cancellare la cartella.

La prova carica la mod nel loader compilato, accanto a una copia del gioco che non viene avviata. Le servono il gioco
(la sua cartella viene solo letta) e `tr-mod-loader` compilato; se manca qualcosa viene saltata.

`sdk\` è una copia di quella del loader. Per aggiornarla, con le due repository affiancate: `.\tools\update-sdk.ps1`. Una mod
compilata con un SDK più nuovo del loader installato non parte, e il menu lo dice.

## Pubblicare una versione

1. Cambia la versione in `src\@NAME@.cpp` (`TRML_MOD`), in `src\@NAME@.rc` (due volte) e in questo README ("Versione ..."): se non coincidono, `build.ps1` si ferma e lo dice.
2. Prova con `.\build.ps1 -Test` e nel gioco: su GitHub il gioco non c'è, e le prove che ne hanno bisogno vengono saltate.
3. Fai il commit e il push su `main`.

GitHub compila, esegue le altre prove e pubblica la versione tra le [Release](../../releases), con il tag `v<versione>`, lo zip di
`dist` e l'elenco dei commit dalla versione precedente. Un push che non cambia la versione non pubblica nulla. Il lavoro è in
[release.yml](.github/workflows/release.yml); lo stesso zip si fa qui con `.\tools\package.ps1`, che lo mette in `build\`.

## Cartelle

| | |
|---|---|
| `src` | la mod |
| `lang` | le traduzioni |
| `sdk` | l'interfaccia con il loader |
| `tests` | le prove |
| `tools` | il compilatore, il controllo delle traduzioni, la versione e lo zip, `update-sdk.ps1` |

## Licenza

(Da scegliere.) I file di `sdk` vengono da TR Mod Loader e sono MIT: vedi `sdk\LICENSE`.
