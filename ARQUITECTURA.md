# PintaCast (PC) — Arquitectura

Envía vídeo, música, imágenes y enlaces a cualquier TV o receptor DLNA de la red.
Con **PintaTV** como receptor permite además elegir las pistas de audio y los subtítulos.

Estado: **0.0.1 (desarrollo)**.

## Qué hace

- **Descubre** los TV de la red. Busca por SSDP cada 30 s y escucha los avisos de llegada y salida de cada TV.
- **Envía archivos locales** desde un servidor HTTP propio con **rangos**, así el receptor
  puede buscar, pausar y reanudar cualquier MKV. Windows, en cambio, convierte los MKV en
  directo y por eso no se podían buscar ni reanudar.
- **Subtítulos externos:** junto a `pelicula.mkv` se añaden solos `pelicula.srt`,
  `pelicula.es.srt`, `pelicula.forced.srt` (también `.vtt`, `.ass`, `.ssa`). Se envían dentro
  del DIDL-Lite (como `<res>` adicional y con la extensión `sec:CaptionInfoEx` de Samsung).
- **Enlaces remotos** (http, https, rtsp, rtmp, mms).
- **Cola de reproducción:** al terminar un elemento pasa al siguiente. Se puede reordenar, quitar,
  vaciar y elegir cualquier elemento con doble clic. Con PintaTV solo avanza cuando el vídeo
  termina de verdad: un Stop desde cualquier aparato no la hace avanzar.
- **Carpetas en orden natural:** «Episodio 2» va antes que «Episodio 10»; entra en las
  subcarpetas (temporadas) y cada vídeo lleva sus subtítulos.
- **Listas .m3u / .m3u8:** abrir (rutas relativas o absolutas, `file://` y enlaces) y guardar la
  cola. El archivo lo guarda el usuario donde quiere; la app no guarda historial.
- **Cola compartida:** si el TV reproduce la cola de otro PintaCast (PC o Android), la lista
  muestra «Cola de …» y todo (añadir, quitar, mover, elegir, anterior/siguiente) se hace sobre
  esa cola. Los archivos que añade este equipo los sirve este equipo mientras esté abierto.
- **Ajustes de la sesión** (con PintaTV): tamaño y retraso de subtítulos y velocidad.
  **Temporizador de apagado** con cualquier TV (con PintaTV lo lleva el receptor; con otros,
  este programa mientras esté abierto). Nada de esto se guarda.
- **Pistas de audio y subtítulos** (solo con PintaTV): el receptor envía la lista por el canal
  WebSocket y el transmisor elige.
- **Control:** reproducir/pausa, detener, anterior/siguiente, barra de tiempo, volumen y silencio.

## Diseño

```
transmisorPC (GTK 3)                       PC/core (compartido)
┌────────────────────────────┐   ┌─────────────────────────────────────────────┐
│ gui/sender_window.cpp      │   │ vtvsender: vtv::sender::Sender               │
│  dispositivos, cola,       │──►│  · SSDP (M-SEARCH + NOTIFY)                  │
│  controles, pistas         │◄──│  · descripción del TV (vtv:X_RemoteControl)  │
│ app/cli.cpp (--list/--send)│   │  · SOAP AVTransport / RenderingControl       │
└────────────────────────────┘   │  · canal WebSocket con PintaTV               │
                                 │  · servidor de archivos /media/<token>/...   │
                                 │  · cola y paso automático al siguiente       │
                                 │ vtvcore: bucle de eventos, HTTP, XML, JSON…  │
                                 └─────────────────────────────────────────────┘
```

- El núcleo corre en **su propio hilo**. La ventana solo encola órdenes y recibe avisos, que
  se pasan al hilo de GTK con `g_idle_add`: la interfaz nunca se bloquea.
- **Seguridad:** solo se sirven los archivos añadidos a la cola, con un identificador aleatorio
  de 20 caracteres en la URL. Los de cargas anteriores (salvo la última) dejan de servirse.
- Si otro programa cambia el contenido del TV, el transmisor lo detecta (la URL ya no es la suya)
  y deja de avanzar la cola.
- **Cola compartida:** el mismo servidor HTTP (puerto 39530) publica la cola en el WebSocket
  `/queue`. El dueño se anuncia a PintaTV (`{"cmd":"owner",…}`); los demás PintaCast lo leen del
  estado del TV y se conectan. No hace falta abrir otro puerto. Cualquiera en la red local puede
  manejar la cola, igual que cualquiera puede controlar un TV DLNA.

## Compatibilidad

| Función | TV DLNA cualquiera | PintaTV |
|---|---|---|
| Descubrir, enviar, reproducir, pausar, detener | ✓ | ✓ |
| Buscar (barra de tiempo) | ✓ si el TV lo admite | ✓ |
| Volumen y silencio | ✓ si el TV tiene RenderingControl | ✓ |
| Cola con paso automático | ✓ | ✓ |
| Subtítulos externos | Depende del TV (algunos Samsung) | ✓ |
| Elegir pista de audio / subtítulo interno | ✗ (no hay estándar) | ✓ |
| Estado al instante | Consulta cada segundo | ✓ (WebSocket) |
| Fin real frente a Stop | Se deduce (un Stop desde otro aparato puede avanzar la cola) | ✓ |
| Tamaño y retraso de subtítulos, velocidad | ✗ | ✓ |
| Temporizador de apagado | ✓ (lo lleva PintaCast) | ✓ (lo lleva el receptor) |
| Cola compartida entre PintaCast | ✗ | ✓ |

## Compilar (MSYS2 UCRT64)

Usa el núcleo del repositorio de PintaTV, incluido como **submódulo de git** en
`external/PintaTV`. Si esa carpeta no está, busca `../PC/core`; también se puede indicar
con `-DVTV_CORE_DIR=...`.

```bash
git clone --recurse-submodules https://github.com/carlosperezco/PintaCast.git
cd PintaCast
cmake -S . -B build -G Ninja && cmake --build build
./build/pintacast.exe
```

La primera vez, Windows pregunta por el firewall: hay que **permitir redes privadas**.
Si no, el TV no podrá descargar los archivos del PC.

## Uso sin ventana (pruebas)

```bash
pintacast --list                               # TV encontrados
pintacast --send pelicula.mkv --device salón   # enviar (parte del nombre, IP o UDN)
pintacast --send a.mkv --send b.mp4 --seconds 60 --audio 2 --sub 3 --seek 120
pintacast --send "D:/Series/Serie" --save-m3u serie.m3u8    # carpeta en orden natural; guarda la lista
pintacast --send serie.m3u8 --speed 1.25 --subscale 1.2 --subdelay -0.5 --sleep after
pintacast --control --next                     # maneja la cola de otro PintaCast
pintacast --control --send extra.mkv           # añade a la cola de otro (lo sirve este equipo)
```

También acepta archivos como argumentos sueltos (`pintacast pelicula.mkv`): abre la
ventana con ellos en la cola. Es lo que usa Windows con «Abrir con…».

## Ajustes del usuario
`%APPDATA%\DonatellaTech\PintaCast\settings.conf`: último dispositivo (se vuelve a
elegir solo), última carpeta, idioma y puerto (39530 por defecto).

## Licencias
Igual que el receptor: código MIT; GTK 3 (LGPL). No usa mpv ni FFmpeg.
