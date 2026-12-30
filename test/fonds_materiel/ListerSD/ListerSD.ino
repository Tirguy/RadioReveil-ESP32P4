// Test matériel : liste la carte microSD et décrit chaque image JPEG (taille, type),
// avec le Wi-Fi (ESP32-C61) actif pour vérifier que les deux cohabitent.
// Remplace temporairement le firmware : le recharger avec outils/compiler.sh --upload.
#include <WiFi.h>
#include <WirelessTagTiny.h>
#include <WirelessTagWiFi.h>

// Lit l'en-tête JPEG jusqu'au marqueur SOF : dimensions, mode et sous-échantillonnage.
void decrireJpeg(File &fichier)
{
    if (fichier.read() != 0xFF || fichier.read() != 0xD8) {
        Serial.print("  (pas un JPEG)");
        return;
    }
    while (fichier.available()) {
        if (fichier.read() != 0xFF) continue;
        int marqueur = fichier.read();
        while (marqueur == 0xFF) marqueur = fichier.read();
        if (marqueur == 0x01 || (marqueur >= 0xD0 && marqueur <= 0xD8)) continue;
        const int longueur = (fichier.read() << 8) | fichier.read();
        const bool sof = marqueur >= 0xC0 && marqueur <= 0xCF && marqueur != 0xC4 &&
                         marqueur != 0xC8 && marqueur != 0xCC;
        if (sof) {
            uint8_t d[15];
            const size_t lus = fichier.read(d, sizeof(d));
            const int hauteur = (d[1] << 8) | d[2];
            const int largeur = (d[3] << 8) | d[4];
            Serial.printf("  %dx%d SOF%d composantes=%d", largeur, hauteur, marqueur - 0xC0, d[5]);
            if (lus >= 9) Serial.printf(" echantillonnage=0x%02X", d[7]);
            return;
        }
        fichier.seek(fichier.position() + longueur - 2);
    }
    Serial.print("  (SOF introuvable)");
}

void lister(fs::FS &carte, const char *chemin, int profondeur)
{
    File dossier = carte.open(chemin);
    if (!dossier || !dossier.isDirectory()) return;
    for (File entree = dossier.openNextFile(); entree; entree = dossier.openNextFile()) {
        Serial.printf("%s  %u o", entree.path(), static_cast<unsigned>(entree.size()));
        if (entree.isDirectory()) {
            Serial.println(" (dossier)");
            if (profondeur < 2) lister(carte, entree.path(), profondeur + 1);
            continue;
        }
        String nom = entree.name();
        nom.toLowerCase();
        if (nom.endsWith(".jpg") || nom.endsWith(".jpeg")) decrireJpeg(entree);
        Serial.println();
    }
}

void setup()
{
    Serial.begin(115200);
    delay(1500);
    if (!Tiny.begin()) {
        Serial.println("Carte indisponible");
        return;
    }
    const bool wifi = TinyWiFi::prepare() && WiFi.mode(WIFI_STA);
    Serial.printf("Wi-Fi C61 : %s\n", wifi ? "OK" : "ECHEC");
    if (!Tiny.beginSD()) {
        Serial.println("SD : montage impossible");
    } else {
        Serial.println("SD : montee");
        lister(*Tiny.sd(), "/", 0);
        Serial.printf("Wi-Fi apres SD : %d reseaux vus\n", WiFi.scanNetworks());
    }
    Serial.println("FIN");
}

void loop()
{
    delay(1000);
}
