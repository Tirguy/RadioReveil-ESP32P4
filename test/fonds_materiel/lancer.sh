#!/usr/bin/env bash
# Teste sur la carte le téléchargement des fonds d'écran depuis une URL et leur priorité
# sur la carte SD (qui doit contenir sunny.jpg et rainy.jpg), avec un serveur sur ce PC.
# Le firmware principal est remplacé : le recharger ensuite avec outils/compiler.sh --upload.
# Variables optionnelles : PORT (série), PYTHON (avec pyserial) et ADRESSE_PC.
set -euo pipefail

ici="$(cd "$(dirname "$0")" && pwd)"
racine="$(cd "$ici/../.." && pwd)"
port="${PORT:-/dev/ttyACM0}"
python="${PYTHON:-python3}"
adresse="${ADRESSE_PC:-$(hostname -I | awk '{print $1}')}"
travail="$(mktemp -d)"
serveur=""
trap '[[ -n "$serveur" ]] && kill "$serveur" 2>/dev/null; rm -rf "$travail"' EXIT

# Images unies en JPEG progressif : sunny rouge, inconnu vert, photo bleue.
mkdir -p "$travail/www/fonds"
python3 - "$travail/www" <<'FIN'
import sys
from PIL import Image
for nom, couleur in (("fonds/sunny", (255, 0, 0)), ("fonds/inconnu", (0, 255, 0)), ("photo", (0, 0, 255))):
    Image.new("RGB", (640, 480), couleur).save(f"{sys.argv[1]}/{nom}.jpg", progressive=True, quality=90)
FIN
python3 -u -m http.server 8765 --directory "$travail/www" > "$travail/serveur.log" 2>&1 &
serveur=$!
echo "constexpr char URL_TEST[] = \"http://$adresse:8765\";" > "$travail/reglages_test.h"

arduino-cli compile --fqbn esp32:esp32:wt9932p4c61_tiny --build-path "$travail/build" \
    --build-property "compiler.sdk.path=$racine/outils/sdk-p4-sendspin" \
    --build-property "compiler.cpp.extra_flags=-I$racine/RadioReveil/src -I$racine/RadioReveil -I$travail" \
    "$ici/TestFondURL" | tail -3
arduino-cli upload --fqbn esp32:esp32:wt9932p4c61_tiny --port "$port" \
    --input-dir "$travail/build" "$ici/TestFondURL" > /dev/null

"$python" - "$port" <<'FIN'
import sys, time, serial
p = serial.Serial(sys.argv[1], 115200, timeout=1)
p.dtr = False; p.rts = True; time.sleep(0.2); p.rts = False
fin = time.time() + 120
while time.time() < fin:
    ligne = p.readline().decode(errors="replace").rstrip()
    if ligne:
        print(ligne, flush=True)
    if ligne == "FIN":
        break
FIN
echo "--- requêtes reçues par le serveur"
grep -o '"GET [^"]*" [0-9]*' "$travail/serveur.log"
