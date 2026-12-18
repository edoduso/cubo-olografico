# Cubo olografico di Silvi

Firmware custom per il cubo olografico **GeekMagic HelloCubic-Lite** (ESP8266, display 240×240), regalo per Silvi.

Il cubo alterna l'**orologio scritto a mano con il meteo animato** e un contenuto: le **15 scene in stile Ghibli** e le **15 scritte tremolanti**, mescolate senza ripetizioni. Riceve **messaggi a distanza** dal telefono di Edo, festeggia le **date speciali** e di notte si fa discreto.

![Biglietto di istruzioni](docs/biglietto/biglietto-carta.png)

## Cosa fa

| | Giorno (7–20) | Notte (20–7) |
|---|---|---|
| Orologio | 15–40 s a giro (~58% del tempo) | 50–90 s a giro (~85%) |
| Contenuto | 10–30 s | 8–16 s |
| Luminosità | 80% | 12% |

- **Orologio:** ore e minuti a mano con un leggero tremolio, data in italiano, icona meteo animata (sole che ruota, pioggia che cade, neve, lampi, nebbia, luna con lucciole), temperatura e descrizione in italiano.
- **Meteo:** [Open-Meteo](https://open-meteo.com) per Collio di Vobarno, senza chiave né account. Aggiornamento ogni 15 minuti.
- **Contenuti:** scene e scritte alternate, pescate da mazzi mescolati: tutte escono una volta prima di ripetersi.
- **Messaggi a distanza:** Edo scrive dall'app [ntfy](https://ntfy.sh) sul canale configurato. Il messaggio resta a tutto schermo per 5 minuti (se arriva di notte, aspetta le 7), poi per 48 ore esce un contenuto sì e uno no, e sull'orologio compare l'avviso "un messaggio per te". Il comando `/cancella` lo rimuove.
- **Date speciali:** in quei giorni il messaggio dedicato esce un contenuto sì e uno no.
- **Benvenuto:** messaggio mostrato una sola volta al primo avvio (si riattiva con "Reset Wi-Fi").
- **Wi-Fi:** se non trova la rete mostra un QR code che collega il telefono all'hotspot `Cubo-di-Silvi`, da cui si sceglie la rete di casa.
- **Gestione:** pagina web su `http://cubo.local` (stato, file, impostazioni, prova messaggio, aggiornamento firmware).

## Struttura

```
firmware/                 progetto PlatformIO
  src/core/               codice condiviso cubo + simulatore (grafica, testo, icone, ciclo)
  src/*.cpp               parte specifica del cubo (display, file, rete, web)
  include/fonts_gen.h     font a mano generati (non modificare a mano)
simulator/                anteprima nel browser: lo stesso codice compilato in WebAssembly
media/scene, media/sistema   contenuti già pronti per il cubo (240×240)
media/scritte             scritte in GIF (originali, usate dal simulatore)
media/cubo/scritte        le stesse scritte in formato .mono, da caricare sul cubo
tools/                    script: font, scritte tremolanti, immagini, biglietto, test
docs/                     progetto, impostazioni di esempio, biglietto
```

Il codice in `firmware/src/core/` non dipende dall'hardware: gira identico sul cubo, nel browser (simulatore) e sul PC (`tools/host_test.cpp`). Per questo l'anteprima del simulatore coincide pixel per pixel con quello che mostra il cubo.

## Installazione

### 1. Compilare (automatico, su GitHub)

Non serve installare niente: a ogni modifica GitHub compila da solo. In **Actions** → ultima esecuzione verde → sezione *Artifacts* ci sono due file:
- `firmware-ponte` → `ponte.bin` (~370 KB), serve solo la prima volta;
- `firmware` → `firmware.bin` (~690 KB), il firmware del cubo.

### 2. Primo caricamento (senza cavi, in due passaggi)

Il firmware originale lascia solo ~500 KB liberi per gli aggiornamenti e il nostro è più grande ("Error 4: not enough space"). Per questo si passa da un firmware ponte, piccolo, che a sua volta lascia spazio per quello vero.

1. Con il cubo ancora sul firmware originale, apri `http://<IP-del-cubo>/update` e carica **`ponte.bin`**.
2. Il cubo si riavvia e scrive **PONTE PRONTO** con un indirizzo (es. `192.168.0.145/update`). Se non trova il Wi-Fi, crea la rete aperta **Cubo-ponte**: collegati e usa `192.168.4.1/update`.
3. Apri quell'indirizzo (utente `admin`, password `cubo`) e carica **`firmware.bin`**. Sul cubo compare la barra di avanzamento.
4. Al primo avvio il filesystem è vuoto: il cubo mostra il QR. Collegati all'hotspot `Cubo-di-Silvi` e scegli la rete.
5. Apri `http://cubo.local` e carica:
   - `media/scene/*` nella cartella **/scene**
   - `media/cubo/scritte/*.mono` nella cartella **/scritte** (le GIF in `media/scritte` servono al simulatore)
   - `media/sistema/boot.jpg` nella cartella **/sys** (oppure i fotogrammi dell'animazione in **/sys/boot**)
6. Nelle **Impostazioni** inserisci canale ntfy, date speciali e benvenuto (esempio in [`docs/config.example.json`](docs/config.example.json)).

### 3. Aggiornamenti successivi

Dalla pagina del cubo → **Aggiorna firmware** (utente `admin`, password `ota_password` delle impostazioni), oppure da PlatformIO con l'ambiente `cubo_ota`.

### Tornare al firmware originale

Dalla pagina **Aggiorna firmware** carica il firmware ufficiale GeekMagic `FW-Cube-V7.1.24.bin` (repository [GeekMagicClock/HelloCubic-Lite](https://github.com/GeekMagicClock/HelloCubic-Lite)).

Se il cubo non si avviasse più, serve un adattatore USB-seriale a 3,3 V e `esptool.py` (vedi [Times-Z/GeekMagic-Open-Firmware](https://github.com/Times-Z/GeekMagic-Open-Firmware) per i contatti sulla scheda).

## Date speciali

In `special_dates` (pagina del cubo → Configurazione) ogni voce ha `date` nel formato `MM-GG`, oppure `"pasqua"` (il cubo calcola da solo la data di ogni anno), e `text`. Nel testo:
- `|` forza un a capo;
- `❤` diventa un cuore disegnato a mano (le altre emoji vengono ignorate);
- faccine e punteggiatura isolate come `:)` restano attaccate alla parola prima.

## Animazione di avvio

Se la cartella **/sys/boot** contiene dei JPG 240×240 (`00.jpg`, `01.jpg`, …), all'accensione il cubo li riproduce in ordine (110 ms a fotogramma) per circa 4 secondi. Poi resta sull'ultimo fotogramma mentre si collega al Wi-Fi. Se la cartella è vuota, mostra `/sys/boot.jpg`.

## Perché le scritte sono in formato .mono

Il decoder GIF sull'ESP8266 richiede circa 24 KB di RAM in un unico blocco, troppi con Wi-Fi e server web attivi. Le scritte sono solo bianco e nero, quindi `tools/gif2mono.py` le converte in 4 fotogrammi a 1 bit compressi: il cubo le disegna con 7 KB e il risultato è identico alla GIF. Le scene restano JPG. Una scena GIF animata a colori funziona solo se in quel momento c'è abbastanza memoria; altrimenti il cubo mostra l'orologio.

## Messaggi a distanza (ntfy)

1. Scegli un nome di canale lungo e difficile da indovinare, per esempio `cubo-silvi-7f3k9q2x`. **Chi conosce il nome può scrivere sul cubo:** non pubblicarlo e non metterlo in questo repository.
2. Sul cubo: Impostazioni → `"messages": {"topic": "cubo-silvi-7f3k9q2x"}` → Salva.
3. Sul telefono: app **ntfy** → iscriviti allo stesso canale → scrivi il messaggio e invia.

I messaggi viaggiano senza cifratura (HTTP), come il meteo: sull'ESP8266 la cifratura TLS occuperebbe la memoria che serve alle GIF.

## Simulatore

Apri `simulator/index.html` nel browser. Per rigenerarlo dopo modifiche al codice:

```bash
pip install ziglang
./simulator/build.sh && python3 simulator/make_page.py
```

## Strumenti

| Script | A cosa serve |
|---|---|
| `tools/fonts_gen.py` | rigenera i font a mano (`firmware/include/fonts_gen.h`) |
| `tools/scritte.py` | crea le GIF delle scritte tremolanti (`"CHE\|SCHIFO"`: `\|` = a capo) |
| `tools/gif2mono.py` | converte le GIF delle scritte nel formato `.mono` del cubo |
| `tools/anima_isola.py` | prepara le scene per il cubo (nero puro, 240×240, JPG baseline) |
| `tools/biglietto.py` | biglietto di istruzioni A6 da stampare |
| `tools/host_test.cpp` | test sul PC: schermate in PPM e statistiche del ciclo |

## Crediti

- Pinout e inizializzazione del pannello: [Times-Z/GeekMagic-Open-Firmware](https://github.com/Times-Z/GeekMagic-Open-Firmware)
- QR code: [ricmoo/QRCode](https://github.com/ricmoo/QRCode) (MIT)
- Font: Nanum Pen Script, Patrick Hand, Gochi Hand, Noto Emoji (SIL Open Font License)
- Librerie: Arduino_GFX, AnimatedGIF, TJpg_Decoder, ArduinoJson, WiFiManager
