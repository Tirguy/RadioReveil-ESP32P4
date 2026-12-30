#!/usr/bin/env python3
"""Reconstruit les bibliothèques ESP32-P4 dans le dossier isolé, sans export.sh."""

import os
import subprocess
import sys
from pathlib import Path

SESSION = Path(__file__).resolve().parent
CONSTRUCTEUR = SESSION / "esp32-lib-builder"
LOCAUX = SESSION / "outils-locaux" / "usr"

env = dict(os.environ)
env["IDF_PATH"] = str(CONSTRUCTEUR / "esp-idf")
env["IDF_TOOLS_PATH"] = str(SESSION / "idf-tools")

# Les variables sont lues comme du texte, jamais évaluées par un shell.
sortie = subprocess.run(
    [sys.executable, f"{env['IDF_PATH']}/tools/idf_tools.py", "export", "--format", "key-value"],
    env=env, check=True, capture_output=True, text=True,
).stdout
for ligne in sortie.splitlines():
    nom, _, valeur = ligne.partition("=")
    env[nom] = valeur.replace("$PATH", env["PATH"])

env["PATH"] = os.pathsep.join(
    [env["PATH"], str(SESSION / "venv-sendspin" / "bin"), str(LOCAUX / "bin")])
env["LD_LIBRARY_PATH"] = str(LOCAUX / "lib" / "x86_64-linux-gnu")
env["BISON_PKGDATADIR"] = str(LOCAUX / "share" / "bison")
# Limite la mémoire utilisée (augmenter si la machine dispose de plus de RAM).
env["CMAKE_BUILD_PARALLEL_LEVEL"] = "2"

# Annule les correctifs du passage précédent : build.sh ne sait pas les réappliquer.
subprocess.run(
    ["git", "-C", env["IDF_PATH"], "restore", "--source=HEAD", "--staged", "--worktree", "."],
    check=True,
)

sys.exit(subprocess.run(
    ["./build.sh", "-s", "-t", "esp32p4", "-b", "idf-libs",
     "qio", "80m_200m", "sendspin"],
    cwd=CONSTRUCTEUR, env=env,
).returncode)
