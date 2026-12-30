#!/usr/bin/env bash
# Teste les caméras sur la carte avec un faux Home Assistant lancé sur ce PC.
# Le firmware principal est remplacé : le recharger ensuite avec outils/compiler.sh --upload.
# Variables optionnelles : PORT (série) et PYTHON (interpréteur contenant pyserial).
set -euo pipefail

ici="$(cd "$(dirname "$0")" && pwd)"
racine="$(cd "$ici/../.." && pwd)"
port="${PORT:-/dev/ttyACM0}"
python="${PYTHON:-python3}"
travail="$(mktemp -d)"
serveur=""
trap '[[ -n "$serveur" ]] && kill "$serveur" 2>/dev/null; rm -rf "$travail"' EXIT

python3 "$ici/faux_ha.py" "$travail" > "$travail/serveur.log" 2>&1 &
serveur=$!
for _ in $(seq 50); do
    grep -q "Faux HA sur" "$travail/serveur.log" && break
    sleep 0.2
done

arduino-cli compile --fqbn esp32:esp32:wt9932p4c61_tiny --build-path "$travail/build" \
    --build-property "compiler.sdk.path=$racine/outils/sdk-p4-sendspin" \
    --build-property "compiler.cpp.extra_flags=-I$racine/RadioReveil/src -I$racine/RadioReveil -I$travail" \
    "$ici/TestCameras" | tail -3
arduino-cli upload --fqbn esp32:esp32:wt9932p4c61_tiny --port "$port" \
    --input-dir "$travail/build" "$ici/TestCameras" > /dev/null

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
echo "--- journal du faux HA"
sort "$travail/serveur.log" | uniq -c
