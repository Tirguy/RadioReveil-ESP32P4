"""Faux Home Assistant pour tester les caméras sans serveur HA.

Usage : python3 faux_ha.py DOSSIER
Crée dans DOSSIER un certificat autosigné et le fichier reglages_test.h (inclus par le
croquis TestCameras), puis sert des images JPEG en HTTPS sur le port 8443.
Nécessite Pillow et openssl.
"""

import http.server
import io
import socket
import ssl
import subprocess
import sys
from pathlib import Path

from PIL import Image, ImageDraw

PORT = 8443
JETON = "jeton-de-test"
# Nom de la caméra : (largeur, hauteur, couleur centrale). Tailles de vraies caméras.
CAMERAS = {
    "camera.rouge": (640, 360, (255, 0, 0)),
    "camera.verte": (1920, 1080, (0, 255, 0)),
    "camera.bleue": (800, 600, (0, 0, 255)),
    "camera.blanche": (1280, 720, (255, 255, 255)),
}


def image_jpeg(largeur, hauteur, couleur):
    """Fond détaillé (taille réaliste) avec un centre uni pour vérifier la couleur."""
    bruit = Image.effect_noise((largeur, hauteur), 40).convert("RGB")
    dessin = ImageDraw.Draw(bruit)
    dessin.rectangle(
        (largeur // 4, hauteur // 4, 3 * largeur // 4, 3 * hauteur // 4), fill=couleur
    )
    sortie = io.BytesIO()
    bruit.save(sortie, "JPEG", quality=80, subsampling="4:2:0")
    return sortie.getvalue()


def adresse_locale():
    with socket.socket(socket.AF_INET, socket.SOCK_DGRAM) as essai:
        essai.connect(("192.168.1.1", 9))
        return essai.getsockname()[0]


def main():
    dossier = Path(sys.argv[1])
    dossier.mkdir(parents=True, exist_ok=True)
    adresse = adresse_locale()
    subprocess.run(
        ["openssl", "req", "-x509", "-newkey", "rsa:2048", "-nodes", "-days", "2",
         "-keyout", dossier / "cle.pem", "-out", dossier / "cert.pem", "-subj", "/CN=faux-ha",
         "-addext", f"subjectAltName=IP:{adresse}"],
        check=True, capture_output=True,
    )
    certificat = (dossier / "cert.pem").read_text()
    (dossier / "reglages_test.h").write_text(
        f'#define ADRESSE_TEST "https://{adresse}:{PORT}"\n'
        f'#define JETON_TEST "{JETON}"\n'
        f'#define CERTIFICAT_TEST R"PEM({certificat})PEM"\n'
    )
    images = {nom: image_jpeg(*reglages) for nom, reglages in CAMERAS.items()}
    progressive = io.BytesIO()
    Image.new("RGB", (320, 240), "gray").save(progressive, "JPEG", progressive=True)
    images["camera.progressive"] = progressive.getvalue()
    for nom, donnees in images.items():
        print(f"{nom} : {len(donnees)} octets", flush=True)

    class Gestionnaire(http.server.BaseHTTPRequestHandler):
        protocol_version = "HTTP/1.1"  # Permet de vérifier la réutilisation de la connexion.

        def setup(self):
            super().setup()
            print("Nouvelle connexion", flush=True)

        def do_GET(self):
            nom = self.path.split("?")[0].removeprefix("/api/camera_proxy/")
            if self.headers.get("Authorization") != f"Bearer {JETON}":
                code, donnees = 401, b""
            elif nom not in images:
                code, donnees = 404, b"introuvable"
            else:
                code, donnees = 200, images[nom]
            self.send_response(code)
            self.send_header("Content-Type", "image/jpeg")
            self.send_header("Content-Length", str(len(donnees)))
            self.end_headers()
            self.wfile.write(donnees)

        def log_message(self, *arguments):
            pass

    contexte = ssl.SSLContext(ssl.PROTOCOL_TLS_SERVER)
    contexte.load_cert_chain(dossier / "cert.pem", dossier / "cle.pem")
    serveur = http.server.ThreadingHTTPServer(("0.0.0.0", PORT), Gestionnaire)
    serveur.socket = contexte.wrap_socket(serveur.socket, server_side=True)
    print(f"Faux HA sur https://{adresse}:{PORT}", flush=True)
    serveur.serve_forever()


if __name__ == "__main__":
    main()
