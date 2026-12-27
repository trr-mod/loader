# TR Mod Loader

Carica più mod in **Tomb Raider I-III Remastered**: basta copiare una DLL nella cartella `mods` e accenderla dal menu di
gioco. Le mod fatte con l'SDK hanno anche una pagina nel menu, tutte con la stessa grafica: descrivono soltanto le loro voci,
al resto pensa il loader.

Versione 0.16.0.

## Giochi

| Gioco | Cartella | Lanciatore: carica le DLL di `mods` | Menu e mod fatte con l'SDK |
|---|---|---|---|
| Tomb Raider I | `1` | sì, provato nel gioco | sì, provati nel gioco (versione 0.6.0) |
| Tomb Raider II | `2` | sì, provato nel gioco | sì, provati nel gioco (versione 0.7.0) |
| Tomb Raider III | `3` | sì, provato nel gioco | sì, provati nel gioco (versione 0.9.0) |

Menu e mod fatte con l'SDK funzionano con la build Steam 25209630.

Ogni gioco è una DLL a parte nella sua cartella, quindi ha la sua installazione, il suo `loader.ini` e le sue mod: si può
installare il loader anche in uno solo. Si può passare da un gioco all'altro senza chiudere: menu e mod di un gioco si fermano
quando se ne apre un altro.

## Mod

| Repository | Cosa aggiunge |
|---|---|
| `tr-mod-map` | mappa e minimappa dei luoghi già visti |
| `tr-mod-cheats` | cheat da accendere dal menu |

Per crearne una nuova: [Scrivere una mod](#scrivere-una-mod).

## File

In `dist\` c'è una cartella per gioco, come nel gioco:

| File | A cosa serve |
|---|---|
| `tomb1.dll`, `tomb2.dll`, `tomb3.dll` | il lanciatore: carica le DLL accese e poi avvia il gioco originale (`tomb1_orig.dll`...), senza modificarlo |
| `trml.dll` | ciò che serve alle mod fatte con l'SDK e al menu: impostazioni, tasti, chiamate a ogni passo del gioco |
| `loader.ini` | elenco e ordine delle DLL, tasto e lingua del menu |
| `mods\menu.dll` | il menu, l'unica DLL accesa in partenza |

## Installare

Scarica lo zip dell'ultima versione dalle [Release](../../releases/latest) ed estrailo in una cartella qualsiasi, non in quella del gioco.

A gioco chiuso, per ogni gioco che ti interessa. Qui i nomi sono quelli di Tomb Raider I; per il secondo sono `2` e
`tomb2.dll`, per il terzo `3` e `tomb3.dll`.

1. Nella cartella `1` del gioco, se non c'è già `tomb1_orig.dll`, rinomina `tomb1.dll` (l'originale) in `tomb1_orig.dll`.
2. Copia lì **tutto** il contenuto di `dist\1`: `tomb1.dll`, `trml.dll`, `loader.ini` e la cartella `mods`. Se stai
   aggiornando il loader, non copiare `loader.ini`: perderesti il tuo elenco.

Se F11 non apre il menu, guarda `loader.log`: "copy all the files of the loader" significa che è stato
copiato solo `tomb1.dll`.

Per disinstallare cancella `tomb1.dll`, `trml.dll`, `loader.ini`, `loader.log`, `loader.1.log` e `mods`, poi rinomina
`tomb1_orig.dll` in `tomb1.dll`.

Un aggiornamento del gioco rimette il suo `tomb1.dll`: in quel caso `tomb1_orig.dll` è quello vecchio e va sostituito.

Il menu e le mod fatte con l'SDK funzionano solo con la build indicata sopra. Con un'altra restano spenti e `loader.log` lo
spiega; le altre DLL vengono caricate lo stesso.

## Aggiungere una mod

1. Copia la DLL nella cartella `mods` del gioco per cui è fatta e avvialo: viene aggiunta all'elenco, spenta.
2. Apri il menu con F11, pagina "Loader e mod": accendila e, se serve, spostala.
3. Riavvia il gioco. Le DLL vengono caricate dall'alto verso il basso.

Sotto l'elenco si leggono, per la mod scelta, il nome del file, se è caricata, la versione, l'autore e la sua descrizione. Una mod che qui non
può funzionare (è per un altro gioco, le serve un loader più recente, non è una DLL a 64 bit) non si può accendere, e il motivo è scritto lì.
Una mod cancellata dalla cartella `mods` sparisce dall'elenco al riavvio del gioco; le sue impostazioni (`mods\<id>.ini`) restano.

Lo stesso si può fare a mano, a gioco chiuso, nella sezione `[mods]` di `loader.ini`:

    [mods]
    menu.dll=1
    map.dll=1
    altra.dll=0

Con `menu.dll=0` il menu non c'è e le mod funzionano lo stesso: si accendono da `loader.ini` e si regolano da
`mods\<id>.ini`, dove al primo avvio senza menu compaiono tutte le loro impostazioni. Con tutto a `0` non viene caricato nulla
e il gioco resta quello originale.

- Può essere caricata qualunque DLL a 64 bit che si attiva da sola. Se non usa l'SDK compare nell'elenco ma non ha una pagina.
- Una mod che *sostituisce* `tomb1.dll`, come Tomb Raider Remastered Remastered, non funziona da `mods`.
- Le sottocartelle di `mods` non vengono lette: una mod può tenerci i propri file.
- Una mod dell'SDK che va in errore viene di solito spenta per quella sessione, e il motivo compare nel menu e in
  `loader.log`. Un'altra DLL difettosa può invece chiudere il gioco: l'ultima riga "loading" di `loader.log` indica quale,
  e basta metterla a `0`.
- Una mod è un programma con gli stessi permessi del gioco: installa solo quelle di cui ti fidi.

## Usare il menu

| | Tastiera | Controller (nomi Xbox) |
|---|---|---|
| Aprire e chiudere | F11 | LS + RS: le due levette premute insieme |
| Muoversi e cambiare un valore | frecce | croce direzionale o levetta sinistra |
| Confermare | Invio o Spazio | A |
| Indietro | Esc | B |
| Spostare una mod nell'elenco | Shift + su / giù | LB / RB |
| Valori predefiniti della pagina | R | Y |
| Scegliere il tasto (o il pulsante) di una pagina, nell'elenco principale | Shift | Y |
| Toglierlo, nell'elenco principale | Canc | X |
| Cambiare il tasto (o il pulsante) di una voce | Invio, poi il tasto | A, poi il pulsante |
| Toglierlo da una voce | Invio, poi Canc | X |

Ogni pagina può avere un tasto che la apre direttamente; in partenza ce l'ha solo "Loader e mod", Shift+F11. Si sceglie
dall'elenco principale: Shift sulla voce, poi il tasto (Esc annulla); Canc lo toglie. Il tasto compare accanto al nome, apre la
pagina durante il gioco o dall'elenco, e la richiude; se la pagina è stata aperta così durante il gioco, anche Esc chiude il menu.
Se lo usa già qualcos'altro, il menu lo scrive in rosso; tra il menu e una mod vince il menu. Mentre è aperta la schermata di una
mod, come la mappa, questi tasti non aprono nulla. Ogni gioco ha i suoi, salvati in `mods\<id>.ini` (`page-key`), o in `loader.ini`
per "Loader e mod".

Un tasto può essere una combinazione con Ctrl, Shift e Alt, come Ctrl+L o Ctrl+Shift+F5: vale per le pagine, per il menu e per i
tasti delle mod. Tieni premuti quelli e premi l'altro; nell'elenco, dove Shift serve a iniziare, lascialo prima di comporre la
combinazione. Se L e Ctrl+L sono usati da due cose diverse, Ctrl+L attiva solo la seconda; se c'è solo L, funziona anche mentre tieni
Ctrl per giocare. Il gioco vede comunque i tasti che premi: se Ctrl è un suo comando, Lara lo esegue.

### Controller

Funzionano i controller Xbox e quelli che Windows o Steam presentano come tali; DualShock 4 e DualSense anche direttamente, con il cavo o in
Bluetooth, come nel gioco. Per gli altri serve Steam Input. Se ce n'è più di uno collegato vale quello che stai usando.

Ogni tasto del menu e delle mod può avere anche un pulsante del controller, accanto a quello della tastiera: non serve che la mod lo preveda.
Può essere uno solo o una combinazione fino a tre, come LB + Y: si tengono premuti insieme e vale quando li lasci; B da solo annulla. Se
LB + Y e Y sono usati da due cose diverse, LB + Y attiva solo la prima. In partenza c'è solo quello del menu, LS + RS, che si cambia dalla
voce "Tasto del menu".

Il menu mostra i tasti della tastiera o i pulsanti del controller a seconda di quello che stai usando, e cambia appena passi all'altro. I nomi
sono quelli del tuo controller, Xbox o PlayStation; con Steam Input sembrano tutti Xbox, e allora si scelgono dalla voce "Nomi dei pulsanti"
nella pagina "Loader e mod".

Un pulsante assegnato a una mod o al menu non arriva anche al gioco, quindi una combinazione con la croce direzionale non fa usare un
medipack. Fanno eccezione i movimenti di Lara e quello che tieni premuto per primo: con LB + Y il gioco vede LB finché non premi Y.

I pulsanti sono salvati accanto ai tasti, in `mods\<id>.ini` e in `loader.ini`: `pad-<voce>` e, per la pagina, `pad-page-key`. Nei file i nomi
sono sempre `LS RS LB RB LT RT View Menu Up Down Left Right A B X Y`, uniti da `+`.

### Mouse, colori e grafica

Funziona anche il mouse. Durante un livello il gioco resta fermo finché il menu è aperto.

I colori sono quelli del gioco: oro in Tomb Raider I, verde nel II, azzurro e arancione nel III.

Se giochi con la grafica classica, il menu e le pagine di tutte le mod prendono l'aspetto dei menu originali: le lettere del gioco, i suoi
riquadri e barre come quelle di Lara. Con la grafica moderna restano come sono. Cambia da solo con la grafica del gioco, non c'è niente da
scegliere. Le lettere vengono lette dalla cartella del gioco (`TEX`), che non viene modificata; se i file non sono quelli attesi, il menu
resta quello moderno. Le poche lettere che al gioco mancano sono quelle di Windows.

## Lingue

Menu, mappa e cheat sono tradotti nelle 20 lingue del gioco e seguono quella scelta nelle opzioni del gioco, anche se la cambi
mentre giochi. Per averne una diversa c'è la voce "Lingua" nella pagina "Loader e mod" (o `language` in `loader.ini`).

I testi sono in `lang\`, un file per lingua con righe `inglese = traduzione`; quelli di una mod sono nella sua cartella `lang`.
Vengono messi nelle DLL quando si compila, quindi una correzione vale dopo `.\build.ps1`, che controlla anche che non manchi
nessun testo. Le traduzioni non sono ancora state rilette da chi parla quelle lingue. `loader.log` resta in inglese.

## Compilare

Serve solo PowerShell 7. La prima volta viene scaricato il compilatore in `.toolchain\` (circa 180 MB, 700 su disco): non
installa nulla e per toglierlo basta cancellare la cartella.

    .\build.ps1          # crea dist\
    .\build.ps1 -Test    # crea dist\ ed esegue le prove

Le prove lavorano su copie in `build\run-...`; la cartella del gioco viene solo letta. Se il gioco non c'è, quelle che ne hanno
bisogno vengono saltate; se è altrove, indicala con `-Game`. `build\` si può cancellare quando si vuole.

## Pubblicare una versione

1. Cambia la versione in `common\util.h`, in `menu\menu.rc` (due volte) e in questo README ("Versione ..."): se non coincidono, `build.ps1` si ferma e lo dice.
2. Prova con `.\build.ps1 -Test` e nel gioco: su GitHub il gioco non c'è, e le prove che ne hanno bisogno vengono saltate.
3. Fai il commit e il push su `main`.

GitHub compila, esegue le altre prove e pubblica la versione tra le [Release](../../releases), con il tag `v<versione>`, lo zip di
`dist` e l'elenco dei commit dalla versione precedente. Un push che non cambia la versione non pubblica nulla. Il lavoro è in
[release.yml](.github/workflows/release.yml); lo stesso zip si fa qui con `.\tools\package.ps1`, che lo mette in `build\`.

## Scrivere una mod

    .\tools\new-mod.ps1 -Name torcia -Title 'Torcia' -Author 'io'

crea accanto a questa la repository `tr-mod-torcia`, a partire da [template](template): una mod che si compila subito, con una
pagina nel menu, un interruttore e un contatore, più le prove, l'SDK e un README da completare. Poi, lì dentro:
`.\build.ps1 -Test`. Il nome può avere solo a-z, 0-9 e _; una cartella che esiste già non viene toccata.

Per una prova veloce senza repository basta `mods\<nome>\<nome>.cpp` qui: `build.ps1` ne fa `<nome>.dll` nelle
cartelle `mods` di `dist\1`, `dist\2` e `dist\3`.

Una mod minima:

```cpp
#include "../../sdk/trml.hpp"

TRML_MOD("hello", "Hello", "1.0", "io", TRML_GAME_TR1)

static trml::Value on;

bool mod_init(trml::Mod& mod) {
    mod.page("Hello", "Says hello");
    on = mod.toggle("on", "Active", true);
    mod.on_tick([](int phase) {
        if (phase == TRML_TICK_POST && on) { /* 30 volte al secondo, sul thread del gioco */ }
    });
    return true;
}
```

Controlli: `toggle`, `choice`, `slider`, `key`, `button`, `info`, più `heading` per i titoletti. Con `.session = true` il valore
non viene salvato. `mod.subpage(...)` aggiunge una voce che apre una pagina a parte, con le voci create nella sua funzione: per un elenco
lungo o per impostazioni che si usano di rado. Esc riporta alla pagina della mod. I loro parametri sono in [sdk/trml.hpp](sdk/trml.hpp); le regole complete sono in
[sdk/trml.h](sdk/trml.h), l'interfaccia C per chi non usa C++20. Un file `.rc` come [quello del template](template/src/NAME.rc)
dà la descrizione che il menu mostra nell'elenco delle mod.

I testi si scrivono in inglese e il menu li mostra nella lingua del gioco: le traduzioni stanno in un file per lingua, come
[template/lang/it.txt](template/lang/it.txt), aggiunto alla DLL con una riga del file `.rc`. Un testo senza traduzione resta
in inglese. Quello che una mod disegna o compone da sé lo chiede con `trml::tr("...")`.

Mentre si gioca una mod può cambiare il testo di una voce `info` con `.text(...)`, la descrizione di qualsiasi voce con `.desc(...)` e
spegnerla con `.enable(false)`. `trml::page_desc(...)` cambia il testo sotto il titolo della pagina, che può avere fino a quattro righe
(nell'elenco delle mod si legge solo quello che viene prima del primo a capo). Quando la voce scelta non ha una descrizione, un elenco lungo
usa anche quello spazio.

`mod.hook(...)` mette una funzione della mod al posto di una del gioco, dopo aver controllato che i suoi primi byte siano
quelli attesi. `tr-mod-cheats` lo usa per il fuoco, i pendii e gli spari.

Una mod può anche disegnare sopra il gioco: `mod.hud(...)` per un riquadro durante il gioco, `mod.screen(...)` per una
schermata intera. Il loader pensa a finestre, tasti, mouse e controller e tiene fermo il livello; la mod riempie solo i pixel.
Queste funzioni girano sul thread di disegno, non su quello del gioco. `tr-mod-map` le usa entrambe.

I colori del menu in ogni gioco sono in [sdk/trml.h](sdk/trml.h) (`trml_theme`): una mod che disegna da sé li chiede con
`trml::theme()`, così resta intonata al resto. Una pagina senza colore proprio (`TRML_GOLD`) ha quello del gioco.

Una mod non si occupa di caratteri né di stile: la sua pagina segue da sola la grafica classica o moderna. Se disegna qualcosa da sé può
fare lo stesso (dal loader 0.15.0):

```cpp
if (trml::classic()) {                                   // si gioca con la grafica classica?
    trml::box(f, {10, 10, 300, 60});                     // un riquadro come quelli del gioco (anche TRML_TITLE, TRML_SELECTED)
    trml::write(f, trml::tr("Hello"), 160, 40,           // un testo con le lettere del gioco; 40 è la metà delle cifre
                {.digit = 20, .colour = trml::classic_theme().title, .align = TRML_CENTRE, .edge = 2});
}
```

`f` è il `TrmlFrame` ricevuto per disegnare, `trml::written_width(...)` dice quanto è largo un testo. La grafica può cambiare in qualsiasi
momento: chi ridisegna solo quando serve deve farlo anche quando cambia `trml::classic()`.

Gli indirizzi del gioco non fanno parte dell'SDK: ogni mod tiene i propri, uno per gioco. La stessa DLL va bene per tutti i
giochi: `tr-mod-map` e `tr-mod-cheats` hanno una tabella di indirizzi per gioco e scelgono all'avvio. L'ultimo valore di
`TRML_MOD` dice per quali giochi è fatta (`TRML_GAME_TR1 | TRML_GAME_TR2 | TRML_GAME_TR3`): dichiara solo quelli
per cui la mod ha gli indirizzi. Quale sta girando lo dice `trml::game()`.

## Cartelle

| | |
|---|---|
| `sdk` | l'interfaccia tra loader e mod |
| `common` | gli indirizzi dei giochi e altro codice condiviso |
| `loader` | il lanciatore: `tomb1.dll`, `tomb2.dll`, `tomb3.dll` |
| `core` | `trml.dll` |
| `menu` | `menu.dll` |
| `lang` | le traduzioni del loader e del menu |
| `mods` | non c'è in partenza: per le prove veloci, ogni cartella qui dentro diventa una DLL |
| `template` | da cui `tools\new-mod.ps1` crea una mod nuova |
| `tests` | le prove |
| `tools` | il compilatore, il controllo delle traduzioni, la versione e lo zip, `new-mod.ps1` |

## Crediti

L'ispirazione viene da [Tomb Raider Remastered Remastered](https://github.com/linerec/tr1-remastered-remastered) di
[linerec](https://github.com/linerec): da lì arrivano il menu unico per tutte le funzioni, il suo stile, gli agganci al gioco e gli indirizzi di Tomb Raider I.
Grazie per averlo pubblicato come progetto open source.

## Licenza

MIT. Gli indirizzi del gioco, gli agganci e lo stile del menu derivano da Tomb Raider Remastered Remastered di linerec (MIT).
