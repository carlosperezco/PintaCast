#!/usr/bin/env bash
# =============================================================================
# PintaCast — empaquetado para Windows (MSYS2, terminal UCRT64)
#
#   ./empaquetar_windows.sh                 crea dist/ (programa + DLL + licencias)
#   ./empaquetar_windows.sh --instalador    además crea instalador/PintaCast-X.Y.Z-win64.exe
#   ./empaquetar_windows.sh --fuentes       además descarga el código fuente exacto de las
#                                           bibliotecas (L)GPL incluidas en fuentes/
#
# Estructura de dist/ (la que espera GTK para encontrar sus recursos):
#   bin/pintacast.exe + DLL
#   lib/gdk-pixbuf-2.0/2.10.0/loaders/ + loaders.cache
#   share/glib-2.0/schemas/gschemas.compiled
#   share/icons/{Adwaita,hicolor}
#   share/pintacast/{config,lang,assets}
#   licenses/<paquete>/...  +  licenses/LISTA.md  (paquete, versión, licencia, fuente)
#   LICENSE, THIRD_PARTY_NOTICES.md
# =============================================================================
set -euo pipefail

INSTALADOR=0
FUENTES=0
for a in "$@"; do
    case "$a" in
        --instalador) INSTALADOR=1 ;;
        --fuentes)    FUENTES=1 ;;
        -h|--help)    sed -n 2,20p "$0"; exit 0 ;;
        *) echo "Opción desconocida: $a" >&2; exit 2 ;;
    esac
done

[[ "${MSYSTEM:-}" == "UCRT64" ]] || { echo "Ejecute este script en la terminal 'MSYS2 UCRT64'." >&2; exit 1; }

# Herramientas necesarias, antes de empezar (así no se pierde la compilación ni las descargas)
faltan=()
command -v objdump  >/dev/null || faltan+=(mingw-w64-ucrt-x86_64-binutils)
((INSTALADOR)) && ! command -v makensis >/dev/null && faltan+=(mingw-w64-ucrt-x86_64-nsis)
if ((${#faltan[@]})); then
    echo "Faltan herramientas. Instálelas con:" >&2
    echo "  pacman -S --needed ${faltan[*]}" >&2
    exit 1
fi

RAIZ="$(cd "$(dirname "$0")" && pwd)"
cd "$RAIZ"
P="$MINGW_PREFIX"                      # /ucrt64
VERSION="$(sed -n 's/^project(PintaCast VERSION \([0-9.]*\).*/\1/p' CMakeLists.txt)"
[[ -n "$VERSION" ]] || { echo "No se encontró la versión en CMakeLists.txt" >&2; exit 1; }
echo "== PintaCast $VERSION"

# --- 1. Compilar en limpio ---------------------------------------------------
rm -rf build-dist
cmake -S . -B build-dist -G Ninja -DCMAKE_BUILD_TYPE=Release
cmake --build build-dist
EXE=build-dist/pintacast.exe
[[ -f "$EXE" ]] || { echo "No se generó $EXE" >&2; exit 1; }

# --- 2. Estructura de dist/ --------------------------------------------------
rm -rf dist
mkdir -p dist/bin dist/share/pintacast dist/licenses
cp "$EXE" dist/bin/
strip dist/bin/pintacast.exe
cp -r config lang assets dist/share/pintacast/
cp LICENSE THIRD_PARTY_NOTICES.md dist/

# Cargadores de imágenes de GTK (PNG/SVG para los iconos)
PIX="lib/gdk-pixbuf-2.0/2.10.0"
mkdir -p "dist/$PIX/loaders"
cp "$P/$PIX/loaders/"*.dll "dist/$PIX/loaders/" 2>/dev/null || true
# Esquemas de GLib (el selector de archivos de GTK los necesita)
mkdir -p dist/share/glib-2.0/schemas
cp "$P/share/glib-2.0/schemas/"*.xml dist/share/glib-2.0/schemas/ 2>/dev/null || true
glib-compile-schemas dist/share/glib-2.0/schemas
# Temas de iconos
mkdir -p dist/share/icons
cp -r "$P/share/icons/Adwaita" dist/share/icons/
mkdir -p dist/share/icons/hicolor
cp "$P/share/icons/hicolor/index.theme" dist/share/icons/hicolor/
gtk-update-icon-cache -q -f dist/share/icons/Adwaita 2>/dev/null || true

# --- 3. DLL necesarias (recorre las dependencias hasta que no aparezcan nuevas) -
# Se leen las tablas de importación con objdump (viene con el toolchain; no hace falta ldd).
# Solo se copian las DLL que están en $P/bin; las de Windows (KERNEL32, USER32…) se ignoran.
declare -A EN_PREFIJO=()          # nombre en minúsculas -> ruta real en $P/bin
for f in "$P"/bin/*.dll; do EN_PREFIJO["$(basename "${f,,}")"]="$f"; done
declare -A DLLS=()
pendientes=(dist/bin/pintacast.exe "dist/$PIX/loaders/"*.dll)
while ((${#pendientes[@]})); do
    f="${pendientes[0]}"; pendientes=("${pendientes[@]:1}")
    [[ -f "$f" ]] || continue
    while read -r nombre; do
        dll="${EN_PREFIJO[${nombre,,}]:-}"
        [[ -n "$dll" && -z "${DLLS[$dll]:-}" ]] || continue
        DLLS[$dll]=1
        cp "$dll" dist/bin/
        pendientes+=("$dll")
    done < <(objdump -p "$f" | awk '/DLL Name:/ { print $3 }' | tr -d '\r')
done
((${#DLLS[@]})) || { echo "No se encontró ninguna DLL: ¿falta objdump? (pacman -S mingw-w64-ucrt-x86_64-binutils)" >&2; exit 1; }
echo "DLL copiadas: ${#DLLS[@]}"

# Caché de cargadores con rutas relativas (GTK es "relocatable" en MSYS2)
(cd dist && "$P/bin/gdk-pixbuf-query-loaders.exe" "$PIX"/loaders/*.dll \
    | sed "s|$(cygpath -m "$RAIZ/dist")/||g; s|$RAIZ/dist/||g" > "$PIX/loaders.cache")

# --- 4. Licencias: un registro por paquete de MSYS2 --------------------------
LISTA=dist/licenses/LISTA.md
REVISAR=()
FUENTES_URL=()
{
    echo "# Bibliotecas incluidas en PintaCast $VERSION"
    echo
    echo "Generado por empaquetar_windows.sh el $(date +%Y-%m-%d). Todas se usan sin modificar,"
    echo "enlazadas dinámicamente. El código fuente exacto de cada paquete está en la columna"
    echo "*Fuente* (repositorio de MSYS2)."
    echo
    echo "| Paquete | Versión | Licencia del paquete | Licencia de la DLL incluida | Proyecto | Fuente | DLL |"
    echo "|---|---|---|---|---|---|---|"
} > "$LISTA"

# Paquetes cuya licencia declarada mezcla la de la biblioteca con la de sus herramientas o
# documentación. Aquí se indica la licencia de la DLL que realmente se incluye
# (comprobada en el código fuente de cada proyecto).
declare -A LIC_DLL=(
    [gettext-runtime]="LGPL-2.1-or-later (libintl)"
    [libiconv]="LGPL-2.1-or-later (libiconv)"
    [lcms2]="MIT (liblcms2)"
    [xz]="0BSD (liblzma)"
)

declare -A PAQ_DLL=()
for f in "${!DLLS[@]}" "$P/$PIX/loaders/"*.dll "$P/share/icons/Adwaita/index.theme"; do
    [[ -f "$f" ]] || continue
    pkg="$(pacman -Qqo "$f" 2>/dev/null || echo '?')"
    PAQ_DLL[$pkg]+="$(basename "$f") "
done

for pkg in $(printf '%s\n' "${!PAQ_DLL[@]}" | sort); do
    if [[ "$pkg" == "?" ]]; then
        echo "| (sin paquete) | | **REVISAR** | | | ${PAQ_DLL[$pkg]} |" >> "$LISTA"
        REVISAR+=("sin paquete: ${PAQ_DLL[$pkg]}")
        continue
    fi
    ver="$(pacman -Q "$pkg" | awk '{print $2}')"
    lic="$(pacman -Qi "$pkg" | sed -n 's/^Licenses *: *//p')"
    url="$(pacman -Qi "$pkg" | sed -n 's/^URL *: *//p')"
    base="$(awk '/^%BASE%/{getline; print; exit}' "/var/lib/pacman/local/$pkg-$ver/desc" 2>/dev/null || true)"
    [[ -n "$base" ]] || base="$pkg"
    src="https://repo.msys2.org/mingw/sources/$base-$ver.src.tar.zst"
    # Copiar los textos de licencia del paquete
    corto="${pkg#mingw-w64-ucrt-x86_64-}"
    if [[ -d "$P/share/licenses/$corto" ]]; then
        cp -r "$P/share/licenses/$corto" "dist/licenses/$corto"
    fi
    # GPL (no LGPL) sin excepción de enlace ni alternativa: hay que revisarlo
    licdll="${LIC_DLL[$corto]:-$lic}"
    marca=""
    if grep -Eq '(^|[^L])GPL' <<<"$licdll" && ! grep -Eq 'WITH|exception| OR |custom' <<<"$licdll"; then
        marca=" **GPL: ver nota**"
        REVISAR+=("$pkg ($licdll): ${PAQ_DLL[$pkg]}")
    fi
    # Se publica el código fuente de todo lo que tenga algo de GPL o LGPL (más de lo exigido).
    if grep -q 'GPL' <<<"$lic"; then FUENTES_URL+=("$src"); fi
    echo "| $corto | $ver | $lic | $licdll$marca | $url | [código]($src) | ${PAQ_DLL[$pkg]} |" >> "$LISTA"
done

{
    echo
    echo "Los textos completos de las licencias están en las subcarpetas de \`licenses/\`."
    if ((${#REVISAR[@]})); then
        echo
        echo "## Nota sobre bibliotecas GPL"
        echo
        echo "El paquete contiene bibliotecas con licencia GPL (por ejemplo, jbigkit, que llega"
        echo "como dependencia de libtiff → gdk-pixbuf → GTK). El código de PintaCast es MIT,"
        echo "compatible con la GPL; al distribuir el instalador se cumple la GPL ofreciendo el"
        echo "código fuente completo: el de PintaCast en GitHub y el de cada biblioteca en el"
        echo "enlace de la columna *Fuente*, que también se adjunta a la versión publicada en"
        echo "GitHub (archivo fuentes-terceros-$VERSION.zip)."
    fi
} >> "$LISTA"

echo "Lista de licencias: $LISTA"
if ((${#REVISAR[@]})); then
    echo
    echo "ATENCIÓN — bibliotecas GPL o sin paquete identificado:"
    printf '   %s\n' "${REVISAR[@]}"
    echo "   Hay que publicar su código fuente junto al instalador (use --fuentes)."
fi

# --- 5. Código fuente de las bibliotecas (L)GPL -------------------------------
if ((FUENTES)); then
    # El curl de Windows usa los certificados de Windows: funciona aunque un antivirus
    # (Avast, Kaspersky…) inspeccione HTTPS con su propio certificado. Si no existe, el de MSYS2.
    CURL=curl
    [[ -x /c/Windows/System32/curl.exe ]] && CURL=/c/Windows/System32/curl.exe
    mkdir -p fuentes
    for u in $(printf '%s\n' "${FUENTES_URL[@]}" | sort -u); do
        f="fuentes/$(basename "$u")"
        if [[ -s "$f" ]]; then echo "Ya descargado: $(basename "$u")"; continue; fi
        echo "Descargando $(basename "$u")"
        "$CURL" -fL --retry 3 -o "$f.part" "$u" || { echo "No se pudo descargar $u" >&2; exit 1; }
        mv "$f.part" "$f"
    done
    # Quitar fuentes de versiones anteriores que ya no se usan
    for f in fuentes/*.src.tar.zst; do
        printf '%s\n' "${FUENTES_URL[@]}" | grep -qF "/$(basename "$f")" || rm -f "$f"
    done
    (cd fuentes && sha256sum *.src.tar.zst > SHA256SUMS.txt)
    rm -f "fuentes-terceros-$VERSION.zip"
    # zip de MSYS2 si está; si no, el tar.exe de Windows 10/11, que también crea .zip
    if command -v zip >/dev/null; then
        (cd fuentes && zip -q -r "../fuentes-terceros-$VERSION.zip" .)
    else
        /c/Windows/System32/tar.exe -a -c -f "fuentes-terceros-$VERSION.zip" -C fuentes .
    fi
    [[ -s "fuentes-terceros-$VERSION.zip" ]] || { echo "No se pudo crear fuentes-terceros-$VERSION.zip" >&2; exit 1; }
    echo "Fuentes: fuentes-terceros-$VERSION.zip (adjuntarlo a la Release de GitHub)"
fi

# --- 6. Instalador -----------------------------------------------------------
if ((INSTALADOR)); then
    command -v makensis >/dev/null || { echo "Falta NSIS: pacman -S mingw-w64-ucrt-x86_64-nsis" >&2; exit 1; }
    if ((${#REVISAR[@]})) && [[ ! -f "fuentes-terceros-$VERSION.zip" ]]; then
        echo "Hay bibliotecas GPL: antes de crear el instalador ejecute también --fuentes." >&2
        exit 1
    fi
    mkdir -p instalador
    makensis -V2 -DVERSION="$VERSION" -DDIST="$(cygpath -w "$RAIZ/dist")" \
        -DOUTFILE="$(cygpath -w "$RAIZ/instalador/PintaCast-$VERSION-win64.exe")" \
        -DROOT="$(cygpath -w "$RAIZ")" packaging/windows/pintacast.nsi
    (cd instalador && sha256sum "PintaCast-$VERSION-win64.exe" | tee "PintaCast-$VERSION-win64.exe.sha256")
fi
echo "Listo."
