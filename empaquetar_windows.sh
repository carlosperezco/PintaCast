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
declare -A DLLS=()
pendientes=(dist/bin/pintacast.exe "dist/$PIX/loaders/"*.dll)
while ((${#pendientes[@]})); do
    f="${pendientes[0]}"; pendientes=("${pendientes[@]:1}")
    [[ -f "$f" ]] || continue
    while read -r dll; do
        [[ -n "$dll" && -z "${DLLS[$dll]:-}" ]] || continue
        DLLS[$dll]=1
        cp "$dll" dist/bin/
        pendientes+=("$dll")
    done < <(ldd "$f" | awk -v p="$P/bin/" 'index($3, p) == 1 { print $3 }')
done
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
    echo "| Paquete | Versión | Licencia | Proyecto | Fuente | DLL |"
    echo "|---|---|---|---|---|---|"
} > "$LISTA"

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
    marca=""
    if grep -Eq '(^|[^L])GPL' <<<"$lic" && ! grep -Eq 'WITH|exception| OR |custom' <<<"$lic"; then
        marca=" **GPL: ver nota**"
        REVISAR+=("$pkg ($lic): ${PAQ_DLL[$pkg]}")
    fi
    if grep -q 'GPL' <<<"$lic"; then FUENTES_URL+=("$src"); fi
    echo "| $corto | $ver | $lic$marca | $url | [código]($src) | ${PAQ_DLL[$pkg]} |" >> "$LISTA"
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
    rm -rf fuentes && mkdir -p fuentes
    for u in $(printf '%s\n' "${FUENTES_URL[@]}" | sort -u); do
        echo "Descargando $(basename "$u")"
        curl -fL --retry 3 -o "fuentes/$(basename "$u")" "$u"
    done
    (cd fuentes && sha256sum *.src.tar.zst > SHA256SUMS.txt)
    rm -f "fuentes-terceros-$VERSION.zip"
    (cd fuentes && zip -q -r "../fuentes-terceros-$VERSION.zip" .)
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
