<p align="center"><img src="assets/icon-256.png" width="128" alt="Logo de PintaCast"></p>

# PintaCast

**Envía vídeos, música, imágenes y enlaces del PC a los televisores de la red local.**
PintaCast funciona con cualquier TV o receptor compatible con UPnP AV / DLNA, y ofrece
funciones extra cuando el receptor es [PintaTV](https://github.com/carlosperezco/PintaTV).
Forma parte de [DonatellaTech](https://donatellatech.com/).

[English](README.md) · [Italiano](README.it.md) · Página: <https://donatellatech.com/Pinta/>

---

## Qué hace

- Encuentra los televisores y receptores de la red (SSDP) y reconoce PintaTV.
- Envía archivos locales sin copiarlos: PintaCast los sirve por HTTP con rangos, así que se
  puede avanzar, pausar y reanudar.
- Envía enlaces (HTTP, HLS `.m3u8`).
- **Cola de reproducción**: arrastrar y soltar, añadir carpetas enteras en orden natural
  (episodio 2 antes que 10), abrir y guardar listas `.m3u`, reordenar, quitar, paso
  automático al siguiente.
- Subtítulos externos (`.srt`, `.vtt`, `.ass`) que estén junto al vídeo.
- Con PintaTV: pistas de audio y subtítulos, tamaño y retraso de subtítulos, velocidad,
  apagado programado y *fin del contenido* real (un Stop desde otro aparato no salta al
  siguiente).
- **Cola compartida:** varios PintaCast (PC o Android) que envían al mismo PintaTV ven y
  manejan la misma cola.
- **Enviar a varios:** marque «También» en otros dispositivos y reproducirán lo mismo que el
  elegido, siguiendo sus órdenes. Con PintaTV se mantienen sincronizados (décimas de segundo)
  ajustando la velocidad poco a poco; con otros televisores, solo se corrigen diferencias de más de 2 s.
- Interfaz en español, inglés e italiano.

<p align="center"><img src="screenshots/pintacast.png" width="720" alt="PintaCast enviando un vídeo a PintaTV"></p>

## Descarga

El instalador para Windows está en la página de
[Releases](https://github.com/carlosperezco/PintaCast/releases/latest)
(`PintaCast-X.Y.Z-win64.exe`). Se instala en *Archivos de programa\DonatellaTech\PintaCast*
y puede añadir una regla del Firewall de Windows limitada a **redes privadas**, necesaria
para que el TV descargue los archivos del PC.

Cada versión incluye `licenses/` (todas las licencias de terceros) y, cuando hace falta, el
código fuente de las bibliotecas de terceros incluidas.

## Compilar

PintaCast usa el núcleo compartido del repositorio de PintaTV, incluido como **submódulo
de git** en `external/PintaTV`.

### Windows (MSYS2, terminal *UCRT64*)

```bash
pacman -S --needed git mingw-w64-ucrt-x86_64-toolchain mingw-w64-ucrt-x86_64-cmake \
    mingw-w64-ucrt-x86_64-ninja mingw-w64-ucrt-x86_64-pkgconf mingw-w64-ucrt-x86_64-gtk3
git clone --recurse-submodules https://github.com/carlosperezco/PintaCast.git
cd PintaCast
cmake -S . -B build -G Ninja && cmake --build build
./build/pintacast.exe
```

Si clonó sin `--recurse-submodules`, ejecute `git submodule update --init`.

Instalador: `./empaquetar_windows.sh --fuentes --instalador` (necesita
`pacman -S zip mingw-w64-ucrt-x86_64-nsis`). El resultado queda en `instalador/`.

### Linux (Debian/Ubuntu)

```bash
sudo apt install build-essential cmake ninja-build pkg-config libgtk-3-dev git
git clone --recurse-submodules https://github.com/carlosperezco/PintaCast.git
cd PintaCast
cmake -S . -B build -G Ninja && cmake --build build
./build/pintacast
```

### Línea de órdenes

```
pintacast --list                               lista los TV y receptores
pintacast --device "Salón" --send <archivo|carpeta|lista.m3u|enlace>...
pintacast --control --next | --previous | --play-index N | --pause | --play
pintacast --help                               todas las opciones
```

## Privacidad: lo mínimo indispensable

Sin cuentas, nube, telemetría ni publicidad. PintaCast solo se comunica con dispositivos de
su red local.

- **No guarda la cola, el historial ni nada sobre lo que se envía.** Una lista solo se guarda
  cuando usted elige *Guardar lista*, en el archivo que usted elige.
- Un archivo solo es accesible mientras está en la cola, por una dirección con un código
  aleatorio.
- Su único archivo es `settings.conf` (`%APPDATA%\DonatellaTech\PintaCast\` o
  `~/.config/donatellatech/pintacast/`). Contiene el idioma, el último TV usado, la última
  carpeta abierta y el puerto.

## Arquitectura

```
external/PintaTV/core   vtvcore + vtvsender (submódulo): red, protocolos, cola, servidor de archivos
app/                    punto de entrada, ajustes, línea de órdenes
gui/                    ventana GTK 3 (sin lógica de negocio)
packaging/              instalador NSIS y plantillas de winget
empaquetar_windows.sh   dist/ con DLL, recursos de GTK y licencias; instalador
```

Descripción completa: [ARQUITECTURA.md](ARQUITECTURA.md). El prefijo interno `vtv`
(`vtvcore`, `vtv::`) viene del nombre de trabajo del proyecto, *VirtualTV*; se conserva para
no renombrar todos los archivos.

*DLNA® es una marca de la Digital Living Network Alliance. PintaCast no está certificado por
DLNA; es compatible con dispositivos UPnP AV / DLNA.*

## El nombre

*Pinta* rinde homenaje a *Chelonoidis abingdonii*, la tortuga gigante de la isla Pinta, en
Galápagos. El logo de PintaCast es la tortuga de PintaTV con la pantalla roja.

## Licencia

[MIT](LICENSE) — Copyright (c) 2026 Carlos N. Perez-Montenegro (DonatellaTech).
Bibliotecas de terceros: [THIRD_PARTY_NOTICES.md](THIRD_PARTY_NOTICES.md).

## Apoyar el proyecto

Si PintaCast le resulta útil, puede [invitar a un café](https://buymeacoffee.com/carlosnperezm).
Es una donación voluntaria: no da derecho a soporte ni prioridad ni funciones nuevas, y no
se entiende como pago ni como suscripción a un servicio.

Errores y sugerencias: [issues](https://github.com/carlosperezco/PintaCast/issues) ·
contacto: contacto@donatellatech.com
