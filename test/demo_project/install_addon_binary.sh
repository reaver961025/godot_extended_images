#!/usr/bin/env bash
# Descarga el binario del addon desde el release oficial y lo instala en
# addons/godot_extended_images/bin/ — los binarios no se versionan en git,
# así que ejecuta esto una vez antes de abrir el proyecto.
#
#   ./install_addon_binary.sh                 # última versión usada en el test
#   GODOT_EXTENDED_IMAGES_VERSION=v1.2.1 ./install_addon_binary.sh
set -euo pipefail

VERSION="${GODOT_EXTENDED_IMAGES_VERSION:-v1.2.1}"
ROOT="$(cd "$(dirname "$0")" && pwd)"
DEST="$ROOT/addons/godot_extended_images/bin"
TMP="$(mktemp -d)"
trap 'rm -rf "$TMP"' EXIT

URL="https://github.com/reaver961025/godot_extended_images/releases/download/${VERSION}/godot_extended_images_addon.zip"
echo "Descargando ${URL} ..."
curl -sL "$URL" -o "$TMP/addon.zip"

echo "Instalando binarios en addons/godot_extended_images/bin/ ..."
unzip -o -q "$TMP/addon.zip" -d "$TMP/addon"
mkdir -p "$DEST"
cp -r "$TMP/addon/godot_extended_images/bin/." "$DEST/"

echo
echo "OK: addon ${VERSION} instalado."
echo "Abre este proyecto con Godot 4.3+ y ejecuta la escena"
echo "  scenes/image_gallery.tscn"
echo "o el juego completo (main scene: la demo oficial de plataformas)."
