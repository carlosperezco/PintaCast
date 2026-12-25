<p align="center"><img src="assets/icon-256.png" width="128" alt="Logo di PintaCast"></p>

# PintaCast

**Invia video, musica, immagini e link dal PC ai televisori della rete locale.**
PintaCast funziona con qualsiasi TV o ricevitore compatibile con UPnP AV / DLNA, e offre
funzioni in più quando il ricevitore è [PintaTV](https://github.com/carlosperezco/PintaTV).
Fa parte di [DonatellaTech](https://donatellatech.com/).

[English](README.md) · [Español](README.es.md) · Sito: <https://donatellatech.com/Pinta/>

---

## Cosa fa

- Trova i televisori e i ricevitori della rete (SSDP) e riconosce PintaTV.
- Invia file locali senza copiarli: PintaCast li serve via HTTP con intervalli di byte, così si
  può avanzare, mettere in pausa e riprendere.
- Invia link (HTTP, HLS `.m3u8`).
- **Coda di riproduzione**: trascina e rilascia, aggiunta di cartelle intere in ordine
  naturale (episodio 2 prima del 10), apertura e salvataggio di liste `.m3u`, riordino,
  rimozione, passaggio automatico al successivo.
- Sottotitoli esterni (`.srt`, `.vtt`, `.ass`) accanto al video.
- Con PintaTV: tracce audio e sottotitoli, dimensione e ritardo dei sottotitoli, velocità,
  spegnimento programmato e *fine del contenuto* reale (uno Stop da un altro dispositivo non
  passa al successivo).
- **Coda condivisa:** più PintaCast (PC o Android) che inviano allo stesso PintaTV vedono e
  gestiscono la stessa coda.
- **Invia a più dispositivi:** spunta «Anche» su altri dispositivi e riprodurranno lo stesso
  contenuto di quello scelto, seguendone i comandi. Con PintaTV restano sincronizzati (decimi di
  secondo) regolando la velocità poco a poco; con altri televisori si correggono solo differenze oltre 2 s.
- Interfaccia in italiano, inglese e spagnolo.

<p align="center"><img src="screenshots/pintacast.png" width="720" alt="PintaCast che invia un video a PintaTV"></p>

## Download

Il programma di installazione per Windows è nella pagina
[Releases](https://github.com/carlosperezco/PintaCast/releases/latest)
(`PintaCast-X.Y.Z-win64.exe`). Si installa in *Programmi\DonatellaTech\PintaCast* e può
aggiungere una regola di Windows Firewall limitata alle **reti private**, necessaria perché il
TV scarichi i file dal PC.

Ogni versione include `licenses/` (tutte le licenze di terze parti) e, quando serve, il codice
sorgente delle librerie di terze parti incluse.

## Compilare

PintaCast usa il nucleo condiviso del repository di PintaTV, incluso come **submodule git** in
`external/PintaTV`.

### Windows (MSYS2, terminale *UCRT64*)

```bash
pacman -S --needed git mingw-w64-ucrt-x86_64-toolchain mingw-w64-ucrt-x86_64-cmake \
    mingw-w64-ucrt-x86_64-ninja mingw-w64-ucrt-x86_64-pkgconf mingw-w64-ucrt-x86_64-gtk3
git clone --recurse-submodules https://github.com/carlosperezco/PintaCast.git
cd PintaCast
cmake -S . -B build -G Ninja && cmake --build build
./build/pintacast.exe
```

Se si è clonato senza `--recurse-submodules`, eseguire `git submodule update --init`.

Installatore: `./empaquetar_windows.sh --fuentes --instalador` (richiede
`pacman -S zip mingw-w64-ucrt-x86_64-nsis`). Il risultato è in `instalador/`.

### Linux (Debian/Ubuntu)

```bash
sudo apt install build-essential cmake ninja-build pkg-config libgtk-3-dev git
git clone --recurse-submodules https://github.com/carlosperezco/PintaCast.git
cd PintaCast
cmake -S . -B build -G Ninja && cmake --build build
./build/pintacast
```

### Riga di comando

```
pintacast --list                               elenca TV e ricevitori
pintacast --device "Soggiorno" --send <file|cartella|lista.m3u|link>...
pintacast --control --next | --previous | --play-index N | --pause | --play
pintacast --help                               tutte le opzioni
```

## Privacy: il minimo indispensabile

Nessun account, cloud, telemetria o pubblicità. PintaCast comunica solo con i dispositivi
della rete locale.

- **Non salva la coda, la cronologia né nulla di ciò che si invia.** Una lista viene salvata
  solo quando si sceglie *Salva lista*, nel file scelto.
- Un file è raggiungibile solo mentre è in coda, tramite un indirizzo con un codice casuale.
- Il suo unico file è `settings.conf` (`%APPDATA%\DonatellaTech\PintaCast\` o
  `~/.config/donatellatech/pintacast/`). Contiene la lingua, l'ultimo TV usato, l'ultima
  cartella aperta e la porta.

## Architettura

```
external/PintaTV/core   vtvcore + vtvsender (submodule): rete, protocolli, coda, server di file
app/                    punto di ingresso, impostazioni, riga di comando
gui/                    finestra GTK 3 (senza logica applicativa)
packaging/              installatore NSIS e modelli winget
empaquetar_windows.sh   dist/ con DLL, risorse GTK e licenze; installatore
```

Descrizione completa (in spagnolo): [ARQUITECTURA.md](ARQUITECTURA.md). Il prefisso interno
`vtv` (`vtvcore`, `vtv::`) deriva dal nome di lavoro del progetto, *VirtualTV*; è mantenuto per
non rinominare tutti i file.

*DLNA® è un marchio della Digital Living Network Alliance. PintaCast non è certificato DLNA; è
compatibile con dispositivi UPnP AV / DLNA.*

## Il nome

*Pinta* rende omaggio a *Chelonoidis abingdonii*, la tartaruga gigante dell'isola Pinta, nelle
Galápagos. Il logo di PintaCast è la tartaruga di PintaTV con lo schermo rosso.

## Licenza

[MIT](LICENSE) — Copyright (c) 2026 Carlos N. Perez-Montenegro (DonatellaTech).
Librerie di terze parti: [THIRD_PARTY_NOTICES.md](THIRD_PARTY_NOTICES.md).

## Sostenere il progetto

Se PintaCast ti è utile, puoi [offrirmi un caffè](https://buymeacoffee.com/carlosnperezm).
È una donazione volontaria: non dà diritto ad assistenza, priorità o nuove funzioni, e non è
un pagamento né un abbonamento a un servizio.

Errori e suggerimenti: [issues](https://github.com/carlosperezco/PintaCast/issues) ·
contatto: contacto@donatellatech.com
