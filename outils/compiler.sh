#!/usr/bin/env bash
# Compile le firmware avec le SDK ESP32-P4 qui contient Sendspin.
# Usage : outils/compiler.sh            compile seulement
#         outils/compiler.sh --upload   compile puis téléverse sur la carte
# Variable optionnelle PORT : port série de la carte (par défaut /dev/ttyACM0).
set -euo pipefail

racine="$(cd "$(dirname "$0")/.." && pwd)"
sdk="$racine/outils/sdk-p4-sendspin"
build="$racine/outils/build"
carte="esp32:esp32:wt9932p4c61_tiny"
port="${PORT:-/dev/ttyACM0}"

if [[ ! -f "$sdk/flags/includes" ]]; then
    echo "SDK Sendspin absent : voir documentation.hardware.md (dossier attendu : $sdk)." >&2
    exit 1
fi

arduino-cli compile --fqbn "$carte" --build-path "$build" \
    --build-property "compiler.sdk.path=$sdk" "$racine/RadioReveil"

if [[ "${1:-}" == "--upload" ]]; then
    arduino-cli upload --fqbn "$carte" --port "$port" --input-dir "$build" "$racine/RadioReveil"
fi
