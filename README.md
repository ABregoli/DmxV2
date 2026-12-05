# DMX V2 — luci DMX512 dal PC con adattatore USB-RS485

Il PC genera direttamente il segnale DMX512 e lo invia ai proiettori PAR tramite un
adattatore **USB → RS485** (FT232RL o CH340 + transceiver MAX485/SP485 con direzione
automatica). Non serve ESP32: basta l'adattatore e un cavo XLR.

Funziona su **Windows 10/11, macOS e Linux**. È scritto in C++17 + FLTK 1.4, come l'app desktop delle versioni precedenti.

![Schermata Luci](docs/screenshot.png)

## Contenuto

| Percorso | Cosa contiene |
|---|---|
| `src/core/` | porta seriale multipiattaforma (250000 baud 8N2 + BREAK), generatore di frame DMX in un thread, modello proiettori/scenari/dissolvenze, JSON |
| `src/gui/` | app grafica `DmxV2` (FLTK) |
| `src/cli/dmxcli.cpp` | strumento da riga di comando per provare l'adattatore |
| `tests/core_test.cpp` | test del core (senza hardware) |
| `profiles.json` | profili canali personalizzati (esempio) |

## Collegamenti

```
PC ──USB──► [adattatore USB-RS485]  A ──► XLR pin 2 (Data−)   ← su questo modulo FT232RL A/B sono invertiti
                                     B ──► XLR pin 3 (Data+)
                                   GND ──► XLR pin 1 (massa / schermo)

adattatore ─► PAR 1 (DMX IN) ─► PAR 1 (DMX OUT) ─► PAR 2 (DMX IN) ─► … ─► ultimo PAR
```

- La sigla A/B non è uniforme fra i produttori. Sul modulo FT232RL usato qui (verificato con l'U`King ZQ01061) il collegamento che funziona è **A → pin 2, B → pin 3**. Con un altro modulo, se le luci fanno cose a caso, inverti A e B.
- **Terminatore da 120 Ω: con questo modulo di solito è meglio non metterlo.** Il modulo a direzione automatica pilota attivamente solo i bit a 0; i bit a 1 sono tenuti da resistenze deboli sulla scheda, e un carico da 120 Ω li schiaccia. Con pochi PAR e qualche decina di metri di cavo si lavora senza. Se ti serve (linee lunghe), si mette fra i pin 2 e 3 dell'ultimo PAR.
- Il ponticello "5 V" sul modulo va **inserito**: nelle prove, è con il ponticello inserito che i PAR hanno ricevuto i dati.
- Su ogni PAR imposta la modalità DMX con il numero di canali (es. 7CH) e l'indirizzo iniziale (A001, A008, A015…). Lo stesso indirizzo va inserito nell'app.
- **Modulo solo TTL→RS485** (senza USB): serve un adattatore USB-TTL (FT232, CH340 o CP2102) collegato così: TX → DI/TXD, GND → GND, 5 V → VCC. Il software è lo stesso. Evita i cloni PL2303.

### Driver
- **FT232**: Windows 10/11 e macOS lo riconoscono da soli (eventualmente driver VCP di FTDI). Linux: incluso nel kernel.
- **CH340**: su Windows si installa da Windows Update o con il driver WCH CH341SER. Su macOS recenti c'è già un driver integrato. Linux: incluso nel kernel.
- **Linux**: aggiungi l'utente al gruppo `dialout` (`sudo usermod -aG dialout $USER`) e rientra nella sessione.

## Se i PAR non rispondono

| Sintomo | Causa probabile |
|---|---|
| Nessun frame, o errori in aumento nell'app | porta COM sbagliata o driver mancante |
| Il LED TX del modulo lampeggia, RX spento | normale: il DMX va in una sola direzione |
| Il PAR non reagisce | il PAR non è in modalità DMX, indirizzo o numero di canali diversi da quelli dell'app, massa non sul pin 1, ponticello del modulo |
| Il PAR fa cose a caso, con il Blackout cambia colore invece di spegnersi | A e B invertiti: scambia i pin 2 e 3 (è stato il caso del modulo FT232RL); se non basta, *Break: Cambio baud* |
| Lampeggia o va in automatico | profilo sbagliato: un canale strobo o funzione riceve un valore diverso da 0 |

Prova di riferimento con un solo PAR all'indirizzo 1: con il Blackout il PAR si spegne, con il fader 1 della scheda Canali si accende il primo colore e resta fisso.

### PAR provati
- **U`King ZQ01061** (18 LED RGBW), modalità DMX a 4 o a 8 canali. Il menu del PAR imposta la modalità (4CH o 8CH) e l'indirizzo.
  - **4 canali** → profilo `uking4` (o `rgbw4`): R G B W. Indirizzi 1, 5, 9, 13.
  - **8 canali** → profilo `uking8` (o `par8`): Dimmer R G B W Strobo Funzione Velocità. Indirizzi 1, 9, 17, 25.
  - Per passare tutti i PAR da 4 a 8 canali: *Luci → Cambia profilo e indirizzi…*, scegli `uking8` e parti dal canale 1. L'app mostra gli indirizzi da impostare sui PAR (A001, A009, A017, A025).

## Compilazione

Serve CMake ≥ 3.16 e FLTK 1.4.

### Windows (Visual Studio 2022, con il tuo FLTK)
```bat
cd C:\Progetti\ProgettiVari\DMX\V2\SW
cmake -S . -B build -G "Visual Studio 17 2022" -A x64 ^
      -DFLTK_DIR=C:/AB_Project/ABLib/fltk-1.4.2_VS2022_X64/fltk-1.4.2_VS2022_X64
cmake --build build --config Release
build\Release\DmxV2.exe
```
`FLTK_DIR` è la cartella che contiene `FLTKConfig.cmake`. Puoi anche aprire `build\DmxV2.sln` in Visual Studio.

### macOS
```sh
brew install cmake fltk
cmake -S . -B build -DCMAKE_BUILD_TYPE=Release
cmake --build build
open build/DmxV2.app
```

### Linux
```sh
sudo apt install cmake g++ libfltk1.4-dev   # oppure FLTK 1.4 compilato da sorgente (-DFLTK_DIR=...)
cmake -S . -B build -DCMAKE_BUILD_TYPE=Release
cmake --build build
./build/DmxV2
```

Solo core e CLI (senza FLTK): `-DDMXV2_BUILD_GUI=OFF`.

### Installare su Linux

**Con un comando** (Ubuntu, Debian, Mint, Fedora, Arch… su PC x86_64): apri il terminale e incolla
```bash
curl -fsSL https://raw.githubusercontent.com/ABregoli/DmxV2/main/scripts/get-dmxv2.sh | bash
```
Il comando scarica l'ultima versione dalle [Release](https://github.com/ABregoli/DmxV2/releases), installa DMX V2 nel menu delle applicazioni e propone di aggiungerti al gruppo `dialout`, che serve per l'adattatore USB. Se il sistema è troppo vecchio per il pacchetto pronto, o il PC non è x86_64, compila da solo dai sorgenti (con Ubuntu/Debian e simili).
- Per tutti gli utenti: `... | bash -s -- --system`
- Forzare la compilazione dai sorgenti: `... | bash -s -- --source`
- Disinstallare: `... | bash -s -- --uninstall`

Oppure, a mano, due strade a seconda che tu abbia il pacchetto già pronto o i sorgenti.

**A) Pacchetto pronto** `DmxV2-linux-x64.tar.gz`, preso dagli Artifacts di GitHub (vedi sotto) o compilato da te:
```bash
tar xzf DmxV2-linux-x64.tar.gz
cd DmxV2
bash install.sh            # solo per il tuo utente, in ~/.local (senza sudo)
# oppure: bash install.sh --system   -> per tutti gli utenti, in /usr/local
```
Lo script:
- copia `DmxV2` e `dmxcli` nella cartella `bin` e `profiles.json` in `share/dmxv2`;
- mette **DMX V2** nel menu delle applicazioni, con la sua icona;
- propone di aggiungerti al gruppo `dialout` (`uucp` su Arch), che serve per usare l'adattatore `/dev/ttyUSB0`. Dopo, esci e rientra nella sessione.

Per toglierlo: `bash install.sh --uninstall` (aggiungi `--system` se l'avevi installato per tutti). Show e impostazioni restano in `~/.config/dmxv2`.

Il pacchetto di GitHub è compilato su Ubuntu recente, con FLTK incluso nell'eseguibile, e usa solo le librerie X11 presenti in qualsiasi desktop Linux. Su distribuzioni più vecchie potrebbe chiedere una libc più recente: in quel caso usa la strada B.

**B) Dai sorgenti**, su qualsiasi Ubuntu/Debian, anche dentro WSL:
```bash
bash scripts/setup-wsl.sh            # una volta: compilatore, librerie, FLTK 1.4
bash scripts/build-linux.sh release  # compila
bash scripts/install-linux.sh        # installa (oppure: cmake --install out/build/linux-release --prefix ~/.local)
```

### Linux da Visual Studio (WSL)
Visual Studio 2022 compila e fa partire la versione Linux dentro **WSL**, cioè Ubuntu installato in Windows, usando i preset di `CMakePresets.json`.

**Preparazione (una volta sola):**
1. **WSL con Ubuntu**: apri PowerShell come amministratore, esegui `wsl --install -d Ubuntu`, riavvia e crea utente e password di Ubuntu.
2. **Visual Studio Installer → Modifica**: aggiungi il carico di lavoro *Linux and embedded development with C++*, il cui nome in italiano parla di sviluppo Linux con C++.
3. **Librerie e FLTK in Ubuntu**: apri il terminale di Ubuntu e lancia:
   ```bash
   bash /mnt/c/Progetti/ProgettiVari/DMX/V2/SW/scripts/setup-wsl.sh
   ```
   Lo script installa compilatore e librerie X11 e compila FLTK 1.4.5 in `/opt/fltk-1.4/build`. Ci vogliono 5–10 minuti.

**Compilare dalla soluzione di Windows (`DmxV2.sln`):**
Nella soluzione c'è il progetto **DmxV2_Linux**, accanto a DmxV2, dmxcli e agli altri.
1. Dopo aver aggiornato i sorgenti, la prima compilazione rigenera da sola la soluzione tramite ZERO_CHECK: Visual Studio chiede di ricaricarla e compare DmxV2_Linux.
2. Clic destro su **DmxV2_Linux → Compila**. Viene usata la configurazione scelta in alto: *Debug* compila `linux-debug`, *Release* compila `linux-release`. Nella finestra Output vedi la compilazione che avviene in Ubuntu. I file Linux finiscono in `SW\out\build\linux-debug\` o `linux-release\`.
3. Per avviarla: clic destro su DmxV2_Linux → *Imposta come progetto di avvio*, poi ▶ / F5. La finestra Linux si apre sul desktop tramite WSLg.
4. Il progetto non fa parte di "Compila soluzione": la compilazione normale per Windows non richiede WSL. Lo stesso comando si può lanciare anche dal terminale di Ubuntu: `bash scripts/build-linux.sh debug` (o `release`).

WSL usa la distribuzione predefinita: se ne hai più di una, rendi predefinita Ubuntu con `wsl --set-default Ubuntu`.

**In alternativa, aprendo la cartella con i preset CMake:**
1. In Visual Studio usa *File → Apri → Cartella…* e scegli `V2\SW`.
2. Nella barra in alto scegli il sistema di destinazione **WSL: Ubuntu** e la configurazione **Linux Debug (WSL)** o **Linux Release (WSL)**.
3. *Compila → Compila tutto*. I file finiscono in `SW\out\build\linux-debug\`: `DmxV2`, `dmxcli` e `dmxcore_test`.
4. Scegli `DmxV2` come elemento di avvio e premi ▶. Su Windows 11 la finestra Linux si apre direttamente sul desktop, tramite WSLg.

Per tornare a Windows dalla stessa cartella scegli **Computer locale** e **Windows Debug/Release**: questi preset usano il tuo FLTK in `ABLib`.

**Usare l'adattatore USB-RS485 dalla versione Linux in WSL:** WSL non vede le periferiche USB finché non le "colleghi".
```powershell
winget install usbipd                 # una volta sola
usbipd list                           # trova il BUSID dell'FT232 (es. 2-3)
usbipd bind --busid 2-3               # una volta sola, PowerShell da amministratore
usbipd attach --wsl --busid 2-3       # ogni volta che lo vuoi usare in Ubuntu
```
In Ubuntu l'adattatore compare come `/dev/ttyUSB0`. La prima volta esegui anche `sudo usermod -aG dialout $USER` e riapri il terminale. Mentre è collegato a WSL, l'adattatore non è disponibile per la versione Windows: `usbipd detach --busid 2-3` lo restituisce a Windows.

### App per Mac compilata da Windows (GitHub Actions)
Da Windows non si può compilare direttamente un'app per macOS: servono gli strumenti Apple, che girano solo su un Mac. Il file `.github/workflows/build.yml` fa compilare il programma a GitHub, che a ogni push usa un Mac, un PC Windows e un PC Linux virtuali.
1. Su github.com crea un repository nuovo, anche privato, per esempio `DmxV2`.
   Il workflow è già in `.github/workflows/build.yml`. Nella cartella locale di Windows si trova anche in `ci\build.yml`, che va copiato lì se carichi i file a mano.
2. Carica il contenuto di questa cartella (`SW`) nel repository. Il `.gitignore` esclude da solo i file generati da Visual Studio e CMake. Il modo più semplice è **GitHub Desktop**: *File → Add local repository →* scegli la cartella `SW`, crea il repository, poi *Publish repository*. Da riga di comando:
   ```bat
   cd C:\Progetti\ProgettiVari\DMX\V2\SW
   git init -b main
   git add .
   git commit -m "DMX V2"
   git remote add origin https://github.com/<tuo-utente>/DmxV2.git
   git push -u origin main
   ```
3. Apri la scheda **Actions** del repository: la compilazione parte da sola e richiede circa 5–10 minuti. Puoi rilanciarla con *Run workflow*.
   Per pubblicare una **Release**, cioè i pacchetti scaricabili da chiunque e usati dal comando di installazione Linux, crea un tag di versione: `git tag v2.0.1` e poi `git push origin v2.0.1`. In alternativa, su GitHub: *Releases → Draft a new release → Choose a tag*.
4. Al termine, in fondo alla pagina dell'esecuzione, nella sezione **Artifacts**, scarichi:
   - **DmxV2-macOS**: `DmxV2-mac.zip` (app universale per Apple Silicon e Intel, macOS 11 o successivo), più `dmxcli` e `profiles.json`;
   - **DmxV2-Windows**: `DmxV2.exe`, `dmxcli.exe` e `profiles.json` in versione Release;
   - **DmxV2-Linux**: `DmxV2-linux-x64.tar.gz` con `DmxV2` e `dmxcli`, compilati su Ubuntu.
5. Sul Mac scompatta lo zip e sposta `DmxV2.app` in Applicazioni. L'app non è firmata da Apple, quindi la prima volta va aperta con **clic destro → Apri → Apri**, oppure da Terminale con `xattr -dr com.apple.quarantine /Applications/DmxV2.app`.

Il workflow usa FLTK 1.4.5 ufficiale, scaricato e compilato ogni volta, non il fork in `ABLib`. La compilazione su Windows in locale continua a usare il tuo FLTK.

## Uso dell'app

1. Collega l'adattatore, scegli la **Porta** (FT232 compare come "USB Serial Port", CH340 come "USB-SERIAL CH340"; su macOS `/dev/cu.usbserial-…`, su Linux `/dev/ttyUSB0`) e premi **Connetti**. In alto a destra vedi i frame al secondo.
2. **Aggiungi…** i proiettori: nome, profilo canali, indirizzo. Con *Quantità* puoi aggiungerne più di uno con indirizzi consecutivi (es. 4 × PAR 7 canali → 1, 8, 15, 22). Al primo proiettore vengono create le preimpostazioni *Spento, Bianco, Bianco caldo, Rosso, Verde, Blu, Ambra, Viola, Arcobaleno*.
3. Seleziona uno o più proiettori (nessuna selezione = tutti) e regola **colore**, **bianco** e **intensità**: l'effetto è immediato. I **colori rapidi** e *Applica tutto* usano la dissolvenza impostata.
4. **Master** scala tutte le intensità. **Blackout** (Ctrl/Cmd+B) spegne tutto.
5. **Scenari**: scrivi un nome e premi *Salva* per salvare lo stato attuale. Con un doppio clic lo richiami con la dissolvenza indicata. Con *solo sel.* salvi solo i proiettori selezionati.
6. **Identifica** fa lampeggiare in bianco i proiettori selezionati, così capisci quale è quale.
7. Nella scheda **Scaletta** costruisci sequenze di passi a comando o temporizzate (vedi sotto).
8. Nella scheda **Canali** trovi 16 fader per impostare a mano qualsiasi canale (utile per scoprire a cosa servono strobo e modo di un PAR) e il monitor dei 512 canali in uscita. Il monitor funziona anche senza adattatore, come anteprima.

![Schermata Canali](docs/screenshot_canali.png)

### Effetti dei PAR a 7–8 canali (strobo, funzione, velocità)

Nella scheda **Luci**, sotto i colori rapidi, il pannello **Effetti del proiettore** comanda i canali in più dei PAR a 7–8 canali. Agisce sui proiettori selezionati, o su tutti se nessuno è selezionato:
- **Strobo**: 0 = luce fissa; valori più alti = lampeggio più veloce.
- **Funzione**: i programmi interni del PAR, cioè colore statico, salto colori, pulsazione, sfumatura e attivazione audio. Con **Nessuna** il PAR segue i colori del PC. **Valore** imposta il numero esatto del canale, perché alcuni PAR hanno più programmi dentro lo stesso intervallo.
- **Velocità**: la velocità del programma. Con "Colore statico" di solito sceglie il colore.
- **Azzera effetti** riporta tutto a 0.

Strobo, funzione e velocità vengono salvati negli **scenari** e nei **passi della scaletta**, e passano subito al nuovo valore senza dissolvenza. Nella lista dei proiettori compaiono le sigle `[FX]` (programma attivo) e `[S]` (strobo); nella timeline le etichette `FX` e `S`.

> Gli intervalli della Funzione cambiano da un modello all'altro e i valori del profilo `uking8` non sono verificati sul manuale U`King. Se un programma non corrisponde, cerca i valori giusti con i fader della scheda **Canali** (canale 7 = funzione, canale 8 = velocità) e correggi la sezione `functions` di `profiles.json`.

### Scaletta (sequenza di luci a comando o temporizzata)

Una scaletta è una lista di **passi**. Ogni passo memorizza lo stato di **tutte** le luci e ha:
- una **dissolvenza**, cioè quanto tempo impiegano le luci ad arrivare al passo;
- un **avvio del successivo**, che può essere **con GO** (aspetta un tuo comando) oppure **automatico dopo N secondi**, contati dall'inizio del passo.

Puoi mescolare i due tipi. Per esempio: "Buio sala" e "Ingresso artisti" a comando, poi tre passi automatici in ciclo, poi "Fine" a comando.

Come crearla:
1. Scheda **Scaletta** → **Nuova** e dai un nome.
2. Imposta le luci nella scheda **Luci** (colori, intensità, scenari), torna nella Scaletta e premi **Registra passo**. Il passo viene inserito dopo quello selezionato, con la dissolvenza e il tipo di avvio indicati nei campi a destra.
3. In alternativa usa **Scenario → Aggiungi** per creare un passo da uno scenario salvato.
4. Per correggere un passo: selezionalo, cambia nome, dissolvenza o avvio e premi **Salva modifiche passo**. Per sostituirne le luci con lo stato attuale premi **Aggiorna luci passo**. Con **Su**, **Giù**, **Duplica** ed **Elimina passo** riordini e sistemi la lista; con **Anteprima** vedi le luci di un passo senza avviare la scaletta.
5. **Ripeti (loop)**: dopo l'ultimo passo la scaletta riparte dal primo.

Esecuzione:
- **GO**, oppure la **barra spaziatrice** da qualunque scheda: se la scaletta è ferma parte dal passo selezionato, altrimenti passa al successivo.
- **Indietro** torna al passo precedente.
- **Pausa** congela il conteggio dei passi automatici.
- **Stop** ferma la scaletta senza cambiare le luci: per spegnere usa Blackout o lo scenario Spento.
- Un **doppio clic** su un passo ci salta subito.
- Il riquadro di esecuzione mostra il passo in corso, il successivo e i secondi che mancano, con una barra di avanzamento.

**Timeline** (in basso nella scheda Scaletta): mostra tutta la scaletta come una barra orizzontale.
- Ogni passo è un blocco largo in proporzione alla sua durata. I passi a comando hanno una larghezza indicativa (dissolvenza + 2 s) e una **bandierina gialla** dove la scaletta aspetta il GO.
- Ogni **corsia orizzontale è un proiettore**, colorata come nel passo. La **dissolvenza** appare come una sfumatura dal colore del passo precedente.
- Una **linea rossa** indica il punto di esecuzione: avanza in tempo reale e diventa gialla in pausa. Il righello in alto segna il tempo; a destra c'è la durata totale dei passi automatici.
- **Clic** seleziona il passo, **doppio clic** ci salta subito, e **trascinando il bordo destro** di un passo automatico ne cambi la durata (a passi di 0,1 s).

Le scalette vengono salvate insieme allo show.

![Scaletta in esecuzione](docs/screenshot_scaletta_auto.png)

Lo show (proiettori, scenari, porta e impostazioni) si salva da solo e viene ricaricato all'avvio:
Windows `%APPDATA%\DmxV2\ultimo_show.json`, macOS `~/Library/Application Support/DmxV2/`, Linux `~/.config/dmxv2/`.
Con *File > Salva show con nome* puoi tenere più show.

### Impostazioni di uscita
| Opzione | Default | Quando cambiarla |
|---|---|---|
| fps | 30 | Con 512 canali il massimo è circa 44. |
| Canali | 512 | Riducendoli i frame sono più corti, ma alcuni PAR economici vogliono sempre 512. |
| Break | Nativo | Se le luci non rispondono con un CH340/PL2303, prova *Cambio baud*: il BREAK viene generato inviando 0x00 a 90 kbaud. |

## Profili canali

Profili interni: `dim1`, `rgb3`, `rgbw4`, `drgb4`, `drgbw5`, `par7` (Dim R G B W Strobo Modo), `par8`, `rgbwau6`, `drgbwau7`.
Se il tuo PAR usa un ordine diverso, aggiungi un profilo in `profiles.json`. Il file va accanto all'eseguibile oppure nella cartella dati; lo stesso `key` sostituisce un profilo interno.
Tipi di canale: `dimmer red green blue white amber uv strobe fixed`. `value` è il valore fisso inviato sui canali `strobe` e `fixed` (es. "modo" = 0 → controllo manuale da DMX).

Regole di resa (le stesse del firmware ESP32): se il profilo ha un dimmer, l'intensità va sul dimmer e i colori restano pieni. Altrimenti l'intensità scala i colori. Se il profilo non ha il bianco, `W` viene sommato a R, G e B.

## dmxcli — prova dell'adattatore

```sh
dmxcli list                         # porte disponibili
dmxcli set COM5 1=255 2=255         # canale 1 e 2 al massimo (Ctrl+C per uscire)
dmxcli chase COM5 1 16              # accende un canale alla volta (trova gli indirizzi)
dmxcli rgb /dev/ttyUSB0 1 par7      # cicla rosso/verde/blu/bianco sul PAR all'indirizzo 1
dmxcli profiles
# opzioni: --fps 40  --break baud  --seconds 10
```

## Dettagli tecnici del segnale
- 250000 baud, 8 bit, nessuna parità, 2 stop bit
- BREAK ≥ 176 µs (via USB è tipicamente 1 ms circa, che rientra nello standard), MAB ≥ 16 µs, start code `0x00`, poi i canali 1…N
- Dopo ogni scrittura il thread aspetta il tempo fisico del frame (44 µs × byte): così il BREAK successivo non tronca gli ultimi byte quando il driver USB restituisce il controllo prima che siano usciti dall'UART.
- La velocità 250000 si imposta con: `DCB.BaudRate` (Windows), `IOSSIOSPEED` (macOS), `termios2/BOTHER` (Linux).

## Limiti
- Il DMX classico è unidirezionale: i proiettori non si rilevano da soli (niente RDM con un adattatore a direzione automatica) e vanno aggiunti a mano.
- Un solo universo (512 canali) per adattatore.
- Se chiudi l'app, alcuni PAR mantengono l'ultimo colore e altri si spengono: dipende dal modello. Usa *Spento* o *Blackout* prima di uscire.
