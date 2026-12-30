#line 1 "/home/thierry/DEV/RadioReveil-ESP32-P4.Tiny/RadioReveil/src/CamerasHA.cpp"
#include "CamerasHA.h"

#include <HTTPClient.h>
#include <NetworkClientSecure.h>
#include <WiFi.h>
#include <driver/jpeg_decode.h>
#include <esp_heap_caps.h>
#include <freertos/FreeRTOS.h>
#include <freertos/semphr.h>

#include <atomic>

namespace {

// 1 Mio accepte une photo 1080p de qualité élevée ; HA réduit souvent la taille demandée.
constexpr size_t TAILLE_JPEG_MAX = 1024 * 1024;
// Limite du décodeur et de la mémoire : 1920 x 1088 (1080p arrondi au multiple de 16).
constexpr uint32_t LARGEUR_SOURCE_MAX = 1920;
constexpr uint32_t HAUTEUR_SOURCE_MAX = 1088;
// Délais réseau ; les augmenter pour une caméra lente à fournir son image.
constexpr uint32_t DELAI_CONNEXION_MS = 5000;
constexpr uint16_t DELAI_LECTURE_MS = 5000;
// Pause entre deux images : laisse du temps à l'écran et au réseau (0 à 1000 ms).
constexpr uint32_t PAUSE_IMAGE_MS = 100;
// Après un échec, attente avant de réessayer, pour ne pas saturer HA.
constexpr uint32_t PAUSE_ECHEC_MS = 1000;

struct Session {
    String adresse;
    String jeton;
    String certificat;
    String cameras[NOMBRE_CAMERAS_MAX]; // Seulement les caméras choisies, sans trous.
    uint8_t nombre = 0;
    uint32_t numero = 0;                // Change à chaque demarrer()/arreter().
};

SemaphoreHandle_t verrou = nullptr;
Session session;                        // Protégée par « verrou ».
String messages[NOMBRE_CAMERAS_MAX];    // Protégés par « verrou ».

// L'image ajustée attend ici que l'écran la recopie : la tâche n'y écrit que si
// imagePrete est faux, l'écran ne la lit que si imagePrete est vrai.
uint16_t *imageAjustee = nullptr;
uint8_t indexPret = 0;
uint32_t numeroPret = 0;
size_t taillePrete = 0;
std::atomic<bool> imagePrete{false};

uint8_t *jpeg = nullptr;                // Image reçue.
size_t capaciteJpeg = 0;
uint16_t *decodee = nullptr;            // Image décodée en RGB565.
size_t capaciteDecodee = 0;
jpeg_decoder_handle_t decodeur = nullptr;
const char *derniereErreur = "";

// Reçoit la réponse HTTP dans le tampon, sans jamais le dépasser.
class TamponReception : public Stream {
public:
    size_t taille = 0;
    bool depasse = false;
    size_t write(uint8_t octet) override { return write(&octet, 1); }
    size_t write(const uint8_t *donnees, size_t longueur) override
    {
        if (longueur > capaciteJpeg - taille) {
            depasse = true;
            return 0;
        }
        memcpy(jpeg + taille, donnees, longueur);
        taille += longueur;
        return longueur;
    }
    int available() override { return 0; }
    int read() override { return -1; }
    int peek() override { return -1; }
};

void publier(uint32_t numero, uint8_t index, const String &message)
{
    xSemaphoreTake(verrou, portMAX_DELAY);
    if (numero == session.numero) messages[index] = message;
    xSemaphoreGive(verrou);
}

// Télécharge une image ; retourne un message d'erreur, ou une chaîne vide.
String telecharger(HTTPClient &http, NetworkClientSecure &client, const Session &choix,
                   uint8_t index, size_t &taille)
{
    const Vignette vignette = vignetteCamera(choix.nombre, index);
    String url = choix.adresse;
    while (url.endsWith("/")) url.remove(url.length() - 1);
    url += "/api/camera_proxy/" + choix.cameras[index] +
           "?width=" + String(vignette.largeur) + "&height=" + String(vignette.hauteur);
    if (!http.begin(client, url)) return "adresse HA invalide";
    http.addHeader("Authorization", String("Bearer ") + choix.jeton);
    const int code = http.GET();
    String erreur;
    if (code == 401 || code == 403) {
        erreur = "jeton refuse";
    } else if (code == 404) {
        erreur = "camera introuvable";
    } else if (code < 0) {
        erreur = "HA injoignable";
    } else if (code != HTTP_CODE_OK) {
        erreur = "HA : HTTP " + String(code);
    } else {
        TamponReception reception;
        const int recu = http.writeToStream(&reception);
        if (reception.depasse) erreur = "image trop volumineuse";
        else if (recu <= 0) erreur = "lecture interrompue";
        taille = reception.taille;
    }
    http.end();
    // Après un échec, la connexion peut contenir des restes : repartir proprement.
    if (!erreur.isEmpty()) client.stop();
    return erreur;
}

// Décode le JPEG reçu et l'ajuste à la vignette ; retourne un message d'erreur ou "".
String decoder(size_t taille, const Vignette &vignette)
{
    jpeg_decode_picture_info_t information = {};
    if (jpeg_decoder_get_info(jpeg, taille, &information) != ESP_OK) {
        return "image non JPEG ou JPEG progressif";
    }
    const uint32_t pas = (information.width + 15) & ~15U;
    const uint32_t lignes = (information.height + 15) & ~15U;
    if (information.width == 0 || pas > LARGEUR_SOURCE_MAX || lignes > HAUTEUR_SOURCE_MAX) {
        return "image trop grande (1080p maximum)";
    }
    jpeg_decode_cfg_t reglages = {};
    reglages.output_format = JPEG_DECODE_OUT_FORMAT_RGB565;
    // Ordre « BGR » : donne le RGB565 petit-boutiste attendu par LVGL.
    reglages.rgb_order = JPEG_DEC_RGB_ELEMENT_ORDER_BGR;
    reglages.conv_std = JPEG_YUV_RGB_CONV_STD_BT601;
    uint32_t produit = 0;
    if (jpeg_decoder_process(decodeur, &reglages, jpeg, taille,
                             reinterpret_cast<uint8_t *>(decodee), capaciteDecodee,
                             &produit) != ESP_OK) {
        return "decodage impossible";
    }
    // Les images 4:4:4 ou grises sont arrondies à 8 pixels et non 16.
    const uint32_t pasReel = produit / 2 / lignes >= pas ? pas : (information.width + 7) & ~7U;
    ajusterImage(decodee, information.width, information.height, pasReel,
                 imageAjustee, vignette.largeur, vignette.hauteur);
    return "";
}

void tache(void *)
{
    NetworkClientSecure client;
    HTTPClient http;
    Session choix;
    uint8_t index = 0;
    for (;;) {
        xSemaphoreTake(verrou, portMAX_DELAY);
        const bool nouvelle = choix.numero != session.numero;
        if (nouvelle) choix = session;
        xSemaphoreGive(verrou);
        if (nouvelle) {
            index = 0;
            client.stop();
            if (choix.certificat.isEmpty()) client.useBuiltinCACertBundle();
            else client.setCACert(choix.certificat.c_str());
            client.setHandshakeTimeout(10);
            http.setReuse(true); // Une seule poignée de main TLS pour toutes les images.
            http.setConnectTimeout(DELAI_CONNEXION_MS);
            http.setTimeout(DELAI_LECTURE_MS);
        }
        // Page fermée, ou image précédente pas encore affichée.
        if (choix.nombre == 0 || imagePrete.load()) {
            if (choix.nombre == 0) client.stop();
            vTaskDelay(pdMS_TO_TICKS(choix.nombre == 0 ? 200 : 20));
            continue;
        }
        size_t taille = 0;
        String erreur = WiFi.status() == WL_CONNECTED
            ? telecharger(http, client, choix, index, taille) : String("Wi-Fi indisponible");
        const Vignette vignette = vignetteCamera(choix.nombre, index);
        if (erreur.isEmpty()) erreur = decoder(taille, vignette);
        publier(choix.numero, index, erreur);
        if (erreur.isEmpty()) {
            indexPret = index;
            numeroPret = choix.numero;
            taillePrete = static_cast<size_t>(vignette.largeur) * vignette.hauteur * 2;
            imagePrete.store(true);
        } else {
            Serial.printf("Erreur camera %u : %s\n", index + 1, erreur.c_str());
        }
        index = (index + 1) % choix.nombre;
        vTaskDelay(pdMS_TO_TICKS(erreur.isEmpty() ? PAUSE_IMAGE_MS : PAUSE_ECHEC_MS));
    }
}

// Réserve une fois pour toutes les tampons et la tâche, à la première ouverture.
bool preparer()
{
    static bool pret = false;
    if (pret) return true;
    if (verrou == nullptr) verrou = xSemaphoreCreateMutex();
    jpeg_decode_memory_alloc_cfg_t entree = {};
    entree.buffer_direction = JPEG_DEC_ALLOC_INPUT_BUFFER;
    jpeg_decode_memory_alloc_cfg_t sortie = {};
    sortie.buffer_direction = JPEG_DEC_ALLOC_OUTPUT_BUFFER;
    if (jpeg == nullptr) {
        jpeg = static_cast<uint8_t *>(jpeg_alloc_decoder_mem(TAILLE_JPEG_MAX, &entree, &capaciteJpeg));
    }
    if (decodee == nullptr) {
        decodee = static_cast<uint16_t *>(jpeg_alloc_decoder_mem(
            LARGEUR_SOURCE_MAX * HAUTEUR_SOURCE_MAX * 2, &sortie, &capaciteDecodee));
    }
    if (imageAjustee == nullptr) {
        imageAjustee = static_cast<uint16_t *>(heap_caps_malloc(
            LARGEUR_MOSAIQUE * HAUTEUR_MOSAIQUE * 2, MALLOC_CAP_SPIRAM));
    }
    jpeg_decode_engine_cfg_t moteur = {};
    moteur.timeout_ms = 200; // Largement assez pour une image 1080p.
    if (decodeur == nullptr && jpeg_new_decoder_engine(&moteur, &decodeur) != ESP_OK) decodeur = nullptr;
    if (!verrou || !jpeg || !decodee || !imageAjustee || !decodeur) {
        derniereErreur = "memoire ou decodeur JPEG indisponible";
        return false;
    }
    // Pile de 12 Kio pour HTTPS ; priorité basse pour préserver l'horloge et l'audio.
    if (xTaskCreate(tache, "cameras_ha", 12288, nullptr, 1, nullptr) != pdPASS) {
        derniereErreur = "tache camera impossible a creer";
        return false;
    }
    pret = true;
    return true;
}

} // Espace de noms privé.

namespace CamerasHA {

uint8_t demarrer(const ParametresHA &configuration)
{
    derniereErreur = "";
    Session nouvelle;
    for (const String &camera : configuration.cameras) {
        if (!camera.isEmpty()) nouvelle.cameras[nouvelle.nombre++] = camera;
    }
    if (nouvelle.nombre == 0) {
        derniereErreur = "Choisir les cameras dans le portail web, onglet Home Assistant.";
        return 0;
    }
    if (configuration.adresse.isEmpty() || configuration.jeton.isEmpty()) {
        derniereErreur = "Adresse ou jeton Home Assistant manquant.";
        return 0;
    }
    if (!preparer()) return 0;
    nouvelle.adresse = configuration.adresse;
    nouvelle.jeton = configuration.jeton;
    nouvelle.certificat = configuration.certificat;
    xSemaphoreTake(verrou, portMAX_DELAY);
    nouvelle.numero = session.numero + 1;
    session = nouvelle;
    for (String &message : messages) message = "Chargement...";
    xSemaphoreGive(verrou);
    return nouvelle.nombre;
}

void arreter()
{
    if (verrou == nullptr) return;
    xSemaphoreTake(verrou, portMAX_DELAY);
    const uint32_t numero = session.numero + 1;
    session = Session{};
    session.numero = numero;
    xSemaphoreGive(verrou);
}

bool recupererImage(uint8_t &index, uint16_t *mosaique)
{
    if (!imagePrete.load()) return false;
    // Une image d'une session précédente est ignorée : sa taille peut différer.
    const bool actuelle = numeroPret == session.numero && session.nombre != 0;
    if (actuelle) {
        index = indexPret;
        // Toutes les vignettes ont la même taille et sont rangées à la suite.
        memcpy(mosaique + index * (taillePrete / 2), imageAjustee, taillePrete);
    }
    imagePrete.store(false);
    return actuelle;
}

String message(uint8_t index)
{
    if (verrou == nullptr || index >= NOMBRE_CAMERAS_MAX) return "";
    xSemaphoreTake(verrou, portMAX_DELAY);
    String copie = messages[index];
    xSemaphoreGive(verrou);
    return copie;
}

const char *erreur()
{
    return derniereErreur;
}

} // namespace CamerasHA
