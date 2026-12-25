# Changelog

Formato basado en [Keep a Changelog](https://keepachangelog.com/es-ES/1.1.0/); versionado semántico.

## [Sin publicar]

## [1.1.0] — 2026-12-25
- **Enviar a varios:** casilla «También» en cada dispositivo. Los marcados reproducen lo mismo que
  el elegido y siguen sus órdenes (reproducir, pausa, parar, buscar, siguiente, velocidad, pistas;
  el volumen no). Debajo de la lista se ve el desfase de cada uno.
- Sincronía con PintaTV: control proporcional sobre la velocidad (±10 % como máximo, sin cortes);
  con más de 3 s de diferencia, un salto. Con otros televisores DLNA, solo saltos cuando la
  diferencia pasa de 2 s (informan de la posición al segundo).
- Si un dispositivo del grupo se pausa o se para desde su propio mando, vuelve al estado del elegido.
- Línea de órdenes: `--also texto` (se puede repetir).
- Núcleo actualizado (submódulo PintaTV).
- Linux: snap para la Snap Store (`snap/snapcraft.yaml`, base core24, amd64 y arm64).
- Linux: paquetes para el PPA de Ubuntu (`ppa:osirisco/pinta`): carpeta `debian/` y script
  `empaquetar_ppa.sh` (incluye el núcleo del submódulo en el archivo .orig).
- Linux: entrada en el menú de aplicaciones (`packaging/linux/pintacast.desktop`), iconos en el tema
  `hicolor`, ficha AppStream y página de manual `pintacast(1)`.

## [1.0.0] — 2026-12-21
- Capturas de pantalla en `screenshots/` y en los README.
- Primera versión pública con instalador para Windows (NSIS) y plantillas para winget.
- Menú «Idioma» (sistema, English, Español, Italiano); se aplica al reiniciar.
- Logo propio: la tortuga de PintaTV con la pantalla roja.
- El núcleo se toma del submódulo `external/PintaTV` (o de `../PC/core`).
- `empaquetar_windows.sh`: DLL, recursos de GTK, licencias por paquete y código fuente de las bibliotecas (L)GPL.
- README en inglés, español e italiano; enlace a la página https://donatellatech.com/Pinta/ en «Acerca de».

### 0.0.1 — desarrollo (resumen del trabajo previo)
- Nombre definitivo: **PintaTV** (receptor) y **PintaCast** (transmisor), en honor a la tortuga de la isla Pinta (*Chelonoidis abingdonii*).
- Descubrimiento de TV y receptores DLNA (SSDP) y detección de PintaTV.
- Envío de archivos locales con servidor HTTP propio (rangos: se puede buscar, pausar y reanudar).
- Subtítulos externos automáticos (.srt, .vtt, .ass) junto al vídeo.
- Enlaces remotos.
- Cola de reproducción con paso automático al siguiente, reordenar, quitar y vaciar.
- Selección de pistas de audio y subtítulos con PintaTV.
- Interfaz GTK 3 en español, inglés e italiano; arrastrar y soltar; «Abrir con…».
- Modo línea de órdenes (--list, --send) para pruebas.
- Con PintaTV la cola solo avanza al terminar el vídeo de verdad (un Stop desde otro aparato no la hace avanzar).
- Añadir carpeta: vídeos y audios en orden natural (episodio 2 antes que 10), con subcarpetas y subtítulos.
- Abrir y guardar listas .m3u / .m3u8 (también al arrastrarlas o con «Abrir con…»).
- Cola compartida: ver y manejar la cola de otro PintaCast (PC o Android) que esté enviando al mismo TV.
- Tamaño y retraso de subtítulos y velocidad (con PintaTV), y temporizador de apagado. No se guardan.
- Línea de órdenes: --control, --next, --previous, --play-index, --remove, --clear, --speed, --subscale, --subdelay, --sleep, --save-m3u, --name.
