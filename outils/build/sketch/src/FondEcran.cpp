#line 1 "/home/thierry/DEV/RadioReveil-ESP32-P4.Tiny/RadioReveil/src/FondEcran.cpp"
#include "FondEcran.h"

#include <FS.h>
#include <HTTPClient.h>
#include <NetworkClientSecure.h>
#include <WiFi.h>
#include <WirelessTagTiny.h>
#include <esp_heap_caps.h>
#include <freertos/FreeRTOS.h>
#include <freertos/semphr.h>
#include <time.h>

#include <atomic>

#include "MosaiqueCameras.h"
#include "NomFondEcran.h"

// Décodeur logiciel stb_image : le décodeur matériel du P4 refuse le JPEG progressif.
// Toute sa mémoire est prise en PSRAM.
#define STB_IMAGE_IMPLEMENTATION
#define STBI_ONLY_JPEG
#define STBI_NO_STDIO
#define STBI_NO_HDR
#define STBI_NO_LINEAR
#define STBI_MALLOC(taille) heap_caps_malloc(taille, MALLOC_CAP_SPIRAM)
#define STBI_REALLOC(ancien, taille) heap_caps_realloc(ancien, taille, MALLOC_CAP_SPIRAM)
#define STBI_FREE(pointeur) heap_caps_free(pointeur)
#include "stb/stb_image.h"

namespace {

// Pixels maximum d'une image source : au-delà, le décodage progressif demanderait
// trop de PSRAM. 1280 x 960 couvre largement l'écran de 640 x 480.
constexpr uint32_t PIXELS_SOURCE_MAX = 1280 * 960;
// Taille maximale du fichier : 2 Mio suffisent pour les images de cette taille.
constexpr size_t TAILLE_FICHIER_MAX = 2 * 1024 * 1024;
// Luminosité de l'image en pourcentage, pour garder les textes blancs lisibles
// sur les photos claires (100 : image d'origine, 40 : très sombre).
constexpr uint32_t LUMINOSITE_FOND = 55;
constexpr size_t OCTETS_IMAGE = LARGEUR_MOSAIQUE * HAUTEUR_MOSAIQUE * sizeof(uint16_t);
// Relecture périodique de l'URL, pour suivre les changements sur le serveur
// (1 à 60 minutes selon la fréquence souhaitée).
constexpr uint32_t INTERVALLE_URL_MS = 10 * 60 * 1000;
// Délais réseau ; les augmenter pour un serveur lent.
constexpr uint32_t DELAI_CONNEXION_MS = 5000;
constexpr uint16_t DELAI_LECTURE_MS = 10000;
// Avant synchronisation NTP (date antérieure à 2023), les certificats HTTPS
// seraient refusés : attendre.
constexpr time_t HEURE_MINIMALE = 1700000000;

SemaphoreHandle_t verrou = nullptr;
// Demandes de l'interface, protégées par « verrou ».
char cheminVoulu[48] = "";
String urlVoulue;
String adresseHaVoulue;
String certificatHaVoulu;
// Deux images : l'une affichée, l'autre préparée par la tâche.
uint16_t *images[2] = {nullptr, nullptr};
uint8_t affichee = 0;                   // Modifiée par l'écran quand imagePrete est vrai.
bool imageValide = false;               // Résultat publié par la tâche.
std::atomic<bool> imagePrete{false};

// Reçoit la réponse HTTP dans un tampon, sans jamais le dépasser.
class TamponReception : public Stream {
public:
    explicit TamponReception(uint8_t *destination) : donnees_(destination) {}
    size_t taille = 0;
    bool depasse = false;
    size_t write(uint8_t octet) override { return write(&octet, 1); }
    size_t write(const uint8_t *octets, size_t longueur) override
    {
        if (longueur > TAILLE_FICHIER_MAX - taille) {
            depasse = true;
            return 0;
        }
        memcpy(donnees_ + taille, octets, longueur);
        taille += longueur;
        return longueur;
    }
    int available() override { return 0; }
    int read() override { return -1; }
    int peek() override { return -1; }

private:
    uint8_t *donnees_;
};

// Lit un fichier de la carte SD dans un tampon PSRAM à libérer par l'appelant.
String lireCarte(const char *chemin, uint8_t *&jpeg, size_t &taille)
{
    fs::FS *carte = Tiny.sd();
    if (!carte) return "carte SD absente";
    File fichier = carte->open(chemin);
    if (!fichier || fichier.isDirectory()) return "fichier absent";
    taille = fichier.size();
    if (taille == 0 || taille > TAILLE_FICHIER_MAX) return "fichier vide ou de plus de 2 Mio";
    jpeg = static_cast<uint8_t *>(heap_caps_malloc(taille, MALLOC_CAP_SPIRAM));
    if (!jpeg) return "memoire insuffisante";
    if (fichier.read(jpeg, taille) != taille) return "lecture interrompue";
    return "";
}

String telecharger(const String &url, const String &adresseHA, const String &certificatHA,
                   uint8_t *&jpeg, size_t &taille)
{
    jpeg = static_cast<uint8_t *>(heap_caps_malloc(TAILLE_FICHIER_MAX, MALLOC_CAP_SPIRAM));
    if (!jpeg) return "memoire insuffisante";
    NetworkClient clientSimple;
    NetworkClientSecure clientSecurise;
    const bool securise = url.startsWith("https://");
    if (securise) {
        String racineHA = adresseHA;
        while (racineHA.endsWith("/")) racineHA.remove(racineHA.length() - 1);
        // Un certificat personnel n'est utilisé que pour le serveur HA lui-même.
        if (!certificatHA.isEmpty() && !racineHA.isEmpty() && url.startsWith(racineHA + "/")) {
            clientSecurise.setCACert(certificatHA.c_str());
        } else {
            clientSecurise.useBuiltinCACertBundle();
        }
        clientSecurise.setHandshakeTimeout(10);
    }
    HTTPClient http;
    http.setConnectTimeout(DELAI_CONNEXION_MS);
    http.setTimeout(DELAI_LECTURE_MS);
    http.setFollowRedirects(HTTPC_STRICT_FOLLOW_REDIRECTS);
    if (!http.begin(securise ? clientSecurise : clientSimple, url)) return "adresse invalide";
    const int code = http.GET();
    String erreur;
    if (code < 0) {
        erreur = "serveur injoignable ou certificat refuse";
    } else if (code != HTTP_CODE_OK) {
        erreur = "HTTP " + String(code);
    } else {
        TamponReception reception(jpeg);
        const int recu = http.writeToStream(&reception);
        if (reception.depasse) erreur = "image de plus de 2 Mio";
        else if (recu <= 0) erreur = "lecture interrompue";
        taille = reception.taille;
    }
    http.end();
    return erreur;
}

// Décode un JPEG vers destination (640 x 480) ; retourne un message d'erreur ou "".
String decoder(const uint8_t *jpeg, size_t taille, uint16_t *destination)
{
    int largeur = 0, hauteur = 0, composantes = 0;
    if (!stbi_info_from_memory(jpeg, taille, &largeur, &hauteur, &composantes)) {
        return "JPEG invalide";
    }
    if (static_cast<uint64_t>(largeur) * hauteur > PIXELS_SOURCE_MAX) {
        return "image " + String(largeur) + "x" + String(hauteur) +
               " trop grande (1280x960 maximum)";
    }
    uint8_t *rgb = stbi_load_from_memory(jpeg, taille, &largeur, &hauteur, &composantes, 3);
    if (!rgb) return String("decodage impossible : ") + stbi_failure_reason();

    // Conversion sur place en RGB565 assombri (2 octets écrits pour 3 lus).
    uint16_t *pixels = reinterpret_cast<uint16_t *>(rgb);
    const size_t nombre = static_cast<size_t>(largeur) * hauteur;
    for (size_t i = 0; i < nombre; ++i) {
        const uint32_t rouge = rgb[i * 3] * LUMINOSITE_FOND / 100;
        const uint32_t vert = rgb[i * 3 + 1] * LUMINOSITE_FOND / 100;
        const uint32_t bleu = rgb[i * 3 + 2] * LUMINOSITE_FOND / 100;
        pixels[i] = ((rouge & 0xF8) << 8) | ((vert & 0xFC) << 3) | (bleu >> 3);
    }
    // Met à l'échelle de l'écran en gardant les proportions.
    ajusterImage(pixels, largeur, hauteur, largeur, destination,
                 LARGEUR_MOSAIQUE, HAUTEUR_MOSAIQUE);
    stbi_image_free(rgb);
    return "";
}

// Nom court pour le journal, sans l'adresse complète qui pourrait contenir un secret.
String libelle(const SourceFond &source)
{
    if (!source.distante) return String("SD ") + source.adresse.c_str();
    const std::string chemin = source.adresse.substr(0, source.adresse.find_first_of("?#"));
    return String("URL ") + chemin.substr(chemin.rfind('/')).c_str();
}

void tache(void *)
{
    char traite[sizeof(cheminVoulu)] = "";
    String urlTraitee;
    String certificatTraite;
    std::string publie; // Source de l'image affichée, vide pour le fond uni.
    bool reseauPrecedent = false;
    uint32_t dernierEssai = 0;
    for (;;) {
        char chemin[sizeof(cheminVoulu)];
        xSemaphoreTake(verrou, portMAX_DELAY);
        strlcpy(chemin, cheminVoulu, sizeof(chemin));
        const String url = urlVoulue;
        const String adresseHA = adresseHaVoulue;
        const String certificatHA = certificatHaVoulu;
        xSemaphoreGive(verrou);

        const bool reseau = WiFi.status() == WL_CONNECTED && time(nullptr) > HEURE_MINIMALE;
        if (!reseau) reseauPrecedent = false;
        const bool changement = strcmp(chemin, traite) != 0 || url != urlTraitee ||
                                certificatHA != certificatTraite;
        // Relecture de l'URL : dès que le réseau revient, puis périodiquement.
        const bool rafraichir = !changement && !url.isEmpty() && reseau &&
                                (!reseauPrecedent || millis() - dernierEssai >= INTERVALLE_URL_MS);
        // Attend aussi que l'écran ait pris le résultat précédent.
        if (imagePrete.load() || (!changement && !rafraichir)) {
            vTaskDelay(pdMS_TO_TICKS(200));
            continue;
        }
        strlcpy(traite, chemin, sizeof(traite));
        urlTraitee = url;
        certificatTraite = certificatHA;
        reseauPrecedent = reseau;
        dernierEssai = millis();

        SourceFond sources[NOMBRE_SOURCES_FOND];
        const size_t nombre = sourcesFond(url.c_str(), chemin, sources);
        uint16_t *destination = images[1 - affichee];
        bool trouve = false;
        for (size_t i = 0; i < nombre && !trouve; ++i) {
            const SourceFond &source = sources[i];
            const bool courante = source.adresse == publie;
            // Une relecture ne concerne que l'URL : la carte SD ne change pas en route.
            if (source.distante ? reseau : !rafraichir) {
                const uint32_t debut = millis();
                uint8_t *jpeg = nullptr;
                size_t taille = 0;
                String erreur = source.distante
                    ? telecharger(source.adresse.c_str(), adresseHA, certificatHA, jpeg, taille)
                    : lireCarte(source.adresse.c_str(), jpeg, taille);
                if (erreur.isEmpty()) erreur = decoder(jpeg, taille, destination);
                heap_caps_free(jpeg);
                if (erreur.isEmpty()) {
                    publie = source.adresse;
                    trouve = true;
                    Serial.printf("Fond d'ecran %s charge en %lu ms.\n", libelle(source).c_str(),
                                  static_cast<unsigned long>(millis() - debut));
                } else {
                    Serial.printf("Erreur fond %s : %s\n", libelle(source).c_str(), erreur.c_str());
                }
            }
            // Une relecture ne remplace jamais l'image par une moins prioritaire.
            if (rafraichir && courante) break;
        }
        if (!trouve) {
            if (rafraichir) continue;
            publie.clear();
        }
        imageValide = trouve;
        imagePrete.store(true);
    }
}

} // Espace de noms privé.

namespace FondEcran {

bool commencer()
{
    if (!Tiny.beginSD()) {
        Serial.println("Carte SD absente ou illisible : fonds d'ecran de l'URL seulement.");
    }
    verrou = xSemaphoreCreateMutex();
    for (uint16_t *&image : images) {
        image = static_cast<uint16_t *>(heap_caps_malloc(OCTETS_IMAGE, MALLOC_CAP_SPIRAM));
    }
    demander("");
    // Pile de 16 Kio pour HTTPS et le décodeur ; priorité basse pour préserver
    // l'horloge et l'audio.
    if (!verrou || !images[0] || !images[1] ||
        xTaskCreate(tache, "fond_ecran", 16384, nullptr, 1, nullptr) != pdPASS) {
        Serial.println("Erreur : fond d'ecran indisponible (memoire).");
        return false;
    }
    return true;
}

void demander(const String &condition)
{
    if (!verrou) return;
    char chemin[sizeof(cheminVoulu)];
    cheminFondMeteo(condition.c_str(), chemin, sizeof(chemin));
    xSemaphoreTake(verrou, portMAX_DELAY);
    strlcpy(cheminVoulu, chemin, sizeof(cheminVoulu));
    xSemaphoreGive(verrou);
}

void definirSource(const String &url, const String &adresseHA, const String &certificatHA)
{
    if (!verrou) return;
    xSemaphoreTake(verrou, portMAX_DELAY);
    urlVoulue = url;
    adresseHaVoulue = adresseHA;
    certificatHaVoulu = certificatHA;
    xSemaphoreGive(verrou);
}

bool recuperer(const uint16_t *&image)
{
    if (!imagePrete.load()) return false;
    if (imageValide) affichee = 1 - affichee;
    image = imageValide ? images[affichee] : nullptr;
    imagePrete.store(false);
    return true;
}

} // namespace FondEcran
