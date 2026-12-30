#line 1 "/home/thierry/DEV/RadioReveil-ESP32-P4.Tiny/RadioReveil/src/LecteurSendspin.cpp"
#include "LecteurSendspin.h"

#include <ESPmDNS.h>
#include <Preferences.h>
#include <WiFi.h>
#include <driver/i2s_std.h>
#include <freertos/FreeRTOS.h>
#include <freertos/semphr.h>
#include <math.h>

#include <algorithm>
#include <atomic>
#include <string>

#if !__has_include(<sendspin/client.h>)
#error "Sendspin absent du SDK : compiler avec outils/compiler.sh (voir documentation.hardware.md)."
#endif

// Arduino.h définit une macro DISPLAY qui casse l'énumération du même nom de sendspin-cpp.
#undef DISPLAY

#include <sendspin/client.h>
#include <sendspin/metadata_role.h>
#include <sendspin/player_role.h>

namespace {

using namespace sendspin;

// 8 tampons de 240 trames = 40 ms à 48 kHz ; plus grand tolère mieux les à-coups mais retarde.
constexpr uint32_t NOMBRE_TAMPONS_DMA = 8;
constexpr uint32_t TRAMES_PAR_TAMPON_DMA = 240;
// Fréquence initiale ; elle suit ensuite celle du flux (44,1 ou 48 kHz).
constexpr uint32_t FREQUENCE_INITIALE = 48000;
// Stéréo 16 bits : 2 canaux de 2 octets.
constexpr size_t OCTETS_PAR_TRAME = 4;
// Taille des blocs dont le volume est ajusté avant écriture.
constexpr size_t TRAMES_PAR_BLOC = 240;
// Bip de secours à 880 Hz, audible sans être strident ; 440 à 1500 Hz conviennent.
constexpr float FREQUENCE_BIP = 880.0f;
// Amplitude maximale du bip sur 32767 : environ -6 dB pour éviter la saturation.
constexpr float AMPLITUDE_BIP = 16000.0f;
// Volume minimal du bip de secours, pour qu'un réglage trop bas ne rende pas l'alarme muette.
constexpr uint8_t VOLUME_MINIMAL_SECOURS = 20;
// Volume au démarrage (0 à 100), volontairement modéré.
constexpr uint8_t VOLUME_INITIAL = 30;
// Durée du test sonore déclenché depuis le portail.
constexpr uint32_t DUREE_TEST_MS = 3000;

i2s_chan_handle_t canal = nullptr;
SemaphoreHandle_t verrouSortie = nullptr; // Partagé entre le flux et le son de secours.
uint32_t frequence = FREQUENCE_INITIALE;
std::atomic<uint32_t> tamponsEnvoyes{0};  // Incrémenté par l'interruption DMA.
uint32_t tramesEcrites = 0;
uint32_t baseEnvoyees = 0;                // Compense les silences émis quand le tampon est vide.

std::atomic<uint8_t> volumeCourant{VOLUME_INITIAL};
std::atomic<bool> sourdine{false};
std::atomic<bool> secoursActif{false};
std::atomic<bool> testDemande{false};
std::atomic<bool> fluxRecu{false};
std::atomic<uint32_t> dernierFluxMs{0};

SendspinClient *client = nullptr;
EtatLecteurSendspin etatCourant;

bool IRAM_ATTR tamponEnvoye(i2s_chan_handle_t, i2s_event_data_t *, void *)
{
    tamponsEnvoyes.fetch_add(1, std::memory_order_relaxed);
    return false;
}

// Nombre de trames encore dans les tampons DMA ; le verrou de sortie doit être pris.
uint32_t tramesEnAttente()
{
    const uint32_t envoyees = tamponsEnvoyes.load() * TRAMES_PAR_TAMPON_DMA - baseEnvoyees;
    const int32_t attente = static_cast<int32_t>(tramesEcrites - envoyees);
    if (attente >= 0) return static_cast<uint32_t>(attente);
    baseEnvoyees += static_cast<uint32_t>(-attente);
    return 0;
}

bool configurerFrequence(uint32_t nouvelle)
{
    if (nouvelle == frequence) return true;
    const i2s_std_clk_config_t horloge = I2S_STD_CLK_DEFAULT_CONFIG(nouvelle);
    if (i2s_channel_disable(canal) != ESP_OK) return false;
    const bool reussi = i2s_channel_reconfig_std_clock(canal, &horloge) == ESP_OK;
    if (i2s_channel_enable(canal) != ESP_OK || !reussi) return false;
    frequence = nouvelle;
    tramesEcrites = tamponsEnvoyes.load() * TRAMES_PAR_TAMPON_DMA - baseEnvoyees;
    return true;
}

// Gain quadratique en Q15 : proche de la perception de l'oreille.
int32_t gain(uint8_t valeur)
{
    return static_cast<int32_t>(valeur) * valeur * 32768 / 10000;
}

// Retourne le nombre de trames acceptées et l'instant prévu de fin de lecture.
size_t ecrireSortie(const int16_t *echantillons, size_t trames, uint32_t delaiMs, int64_t &fin)
{
    size_t octets = 0;
    i2s_channel_write(canal, echantillons, trames * OCTETS_PAR_TRAME, &octets, delaiMs);
    const size_t ecrites = octets / OCTETS_PAR_TRAME;
    tramesEcrites += ecrites;
    fin = SendspinClient::now_us() +
          static_cast<int64_t>(tramesEnAttente()) * 1000000 / frequence;
    return ecrites;
}

void tacheBip(void *)
{
    static int16_t bloc[TRAMES_PAR_BLOC * 2];
    float phase = 0.0f;
    uint32_t finTest = 0;
    for (;;) {
        if (testDemande.exchange(false)) finTest = millis() + DUREE_TEST_MS;
        const bool test = static_cast<int32_t>(finTest - millis()) > 0;
        if (!secoursActif.load() && !test) {
            vTaskDelay(pdMS_TO_TICKS(50));
            continue;
        }
        // Deux bips courts par seconde : 200 ms de son, 100 ms de silence, 200 ms de son.
        const uint32_t position = millis() % 1000;
        const bool audible = position < 200 || (position >= 300 && position < 500);
        const float amplitude = audible
            ? AMPLITUDE_BIP * gain(std::max(volumeCourant.load(), VOLUME_MINIMAL_SECOURS)) / 32768.0f
            : 0.0f;
        xSemaphoreTake(verrouSortie, portMAX_DELAY);
        const float pas = 2.0f * PI * FREQUENCE_BIP / frequence;
        for (size_t i = 0; i < TRAMES_PAR_BLOC; ++i) {
            const int16_t valeur = static_cast<int16_t>(amplitude * sinf(phase));
            bloc[2 * i] = valeur;
            bloc[2 * i + 1] = valeur;
            phase = fmodf(phase + pas, 2.0f * PI);
        }
        int64_t fin;
        ecrireSortie(bloc, TRAMES_PAR_BLOC, 100, fin);
        xSemaphoreGive(verrouSortie);
        // Laisse la main aux autres tâches même si l'écriture n'a pas bloqué.
        vTaskDelay(1);
    }
}

class SortieSendspin : public PlayerRoleListener {
public:
    // Appelé par la tâche de synchronisation de la bibliothèque.
    size_t on_audio_output(std::span<const uint8_t> pcm, const AudioFormat &format,
                           uint32_t delaiMs) override
    {
        dernierFluxMs.store(millis());
        fluxRecu.store(true);
        // Seuls les formats stéréo 16 bits sont annoncés au serveur.
        if (format.channels != 2 || format.bits_per_sample != 16) return pcm.size();
        static int16_t bloc[TRAMES_PAR_BLOC * 2];
        const size_t trames = std::min(pcm.size() / OCTETS_PAR_TRAME, TRAMES_PAR_BLOC);
        if (xSemaphoreTake(verrouSortie, pdMS_TO_TICKS(delaiMs)) != pdTRUE) return 0;
        if (!configurerFrequence(format.sample_rate)) {
            xSemaphoreGive(verrouSortie);
            return 0;
        }
        const int32_t facteur = sourdine.load() ? 0 : gain(volumeCourant.load());
        for (size_t i = 0; i < trames * 2; ++i) {
            int16_t echantillon;
            memcpy(&echantillon, pcm.data() + i * sizeof(echantillon), sizeof(echantillon));
            bloc[i] = static_cast<int16_t>((echantillon * facteur) >> 15);
        }
        int64_t fin = 0;
        const size_t ecrites = ecrireSortie(bloc, trames, delaiMs, fin);
        xSemaphoreGive(verrouSortie);
        if (ecrites > 0) client->player()->notify_audio_played(ecrites, fin);
        return ecrites * OCTETS_PAR_TRAME;
    }

    void on_volume_changed(uint8_t valeur) override { volumeCourant.store(valeur); }
    void on_mute_changed(bool coupe) override { sourdine.store(coupe); }
};

class Metadonnees : public MetadataRoleListener {
public:
    void on_track_metadata(const TrackMetadata &donnees) override
    {
        if (donnees.title) etatCourant.titre = std::string(*donnees.title).c_str();
        if (donnees.artist) etatCourant.artiste = std::string(*donnees.artist).c_str();
    }

    void on_metadata_clear() override
    {
        etatCourant.titre = "";
        etatCourant.artiste = "";
    }
};

class Evenements : public SendspinClientListener {
public:
    void on_pairing_code(std::string_view code, SendspinPairingCodeFormat) override
    {
        etatCourant.codeAppairage = std::string(code).c_str();
        etatCourant.fenetreDemandee = false;
    }

    void on_clear_pairing_code() override { etatCourant.codeAppairage = ""; }
    void on_open_pairing_window() override { etatCourant.fenetreDemandee = true; }
    void on_close_pairing_window() override { etatCourant.fenetreDemandee = false; }
    void on_paired(std::string_view) override { Serial.println("Sendspin : appairage reussi."); }

    void on_pairing_aborted(std::string_view, SendspinPairAbortReason raison) override
    {
        etatCourant.codeAppairage = "";
        Serial.printf("Sendspin : appairage abandonne, raison %d.\n", static_cast<int>(raison));
    }
};

class Reseau : public SendspinNetworkProvider {
public:
    bool is_network_ready() override { return WiFi.status() == WL_CONNECTED; }
};

// La clé privée et les appairages restent dans un espace NVS séparé.
class Memoire : public SendspinPersistenceProvider {
public:
    Preferences nvs;

    std::optional<size_t> read_blob(std::string_view cle, std::span<uint8_t> sortie) override
    {
        const std::string nom(cle);
        if (!nvs.isKey(nom.c_str())) return std::nullopt;
        const size_t taille = nvs.getBytesLength(nom.c_str());
        if (taille > sortie.size() ||
            nvs.getBytes(nom.c_str(), sortie.data(), taille) != taille) return std::nullopt;
        return taille;
    }

    bool write_blob(std::string_view cle, std::span<const uint8_t> donnees) override
    {
        const std::string nom(cle);
        if (donnees.empty()) return !nvs.isKey(nom.c_str()) || nvs.remove(nom.c_str());
        const bool reussi =
            nvs.putBytes(nom.c_str(), donnees.data(), donnees.size()) == donnees.size();
        if (!reussi) Serial.println("Erreur : enregistrement Sendspin impossible.");
        return reussi;
    }
};

SortieSendspin sortieSendspin;
Metadonnees metadonnees;
Evenements evenements;
Reseau reseau;
Memoire memoire;
bool memoireOuverte = false;

bool ouvrirMemoire()
{
    if (!memoireOuverte) memoireOuverte = memoire.nvs.begin("sendspin", false);
    return memoireOuverte;
}

bool demarrerClient()
{
    if (!ouvrirMemoire()) return false;
    SendspinClientConfig configuration;
    configuration.name = NOM_LECTEUR_SENDSPIN;
    configuration.product_name = "Radio-reveil ESP32-P4";
    configuration.manufacturer = "Projet personnel";
    configuration.software_version = "1.00";
    // Appairage par code à six chiffres affiché sur l'écran.
    configuration.pairing_code_out_channels = {SendspinPairingCodeChannel::DISPLAY};
    configuration.pairing_code_formats = {SendspinPairingCodeFormat::DIGITS};

    client = new SendspinClient(std::move(configuration));
    client->set_persistence_provider(&memoire);
    client->set_network_provider(&reseau);
    client->set_listener(&evenements);
    // L'accès sans appairage reste désactivé (valeur par défaut de la bibliothèque).

    PlayerRoleConfig lecteur;
    lecteur.audio_formats = {
        {SendspinCodecFormat::FLAC, 2, 48000, 16},
        {SendspinCodecFormat::FLAC, 2, 44100, 16},
        {SendspinCodecFormat::OPUS, 2, 48000, 16},
        {SendspinCodecFormat::PCM, 2, 48000, 16},
        {SendspinCodecFormat::PCM, 2, 44100, 16},
    };
    PlayerRole &role = client->add_player(std::move(lecteur));
    role.set_listener(&sortieSendspin);
    role.set_volume_adjustable(true);
    role.set_mute_adjustable(true);
    role.update_volume(volumeCourant.load());
    client->add_metadata().set_listener(&metadonnees);

    if (!client->start()) {
        delete client;
        client = nullptr;
        return false;
    }
    etatCourant.identifiant = client->client_id().c_str();

    // Annonce mDNS : Music Assistant découvre ainsi le lecteur sur le réseau local.
    if (!MDNS.begin("radioreveil") || !MDNS.addService("sendspin", "tcp", 8928)) {
        Serial.println("Erreur : annonce mDNS du lecteur Sendspin impossible.");
    } else {
        MDNS.addServiceTxt("sendspin", "tcp", "path", "/sendspin");
        MDNS.addServiceTxt("sendspin", "tcp", "name", NOM_LECTEUR_SENDSPIN);
    }
    Serial.println("Lecteur Sendspin demarre.");
    return true;
}

} // Espace de noms privé.

namespace LecteurSendspin {

bool commencer()
{
    verrouSortie = xSemaphoreCreateMutex();
    if (verrouSortie == nullptr) return false;

    i2s_chan_config_t configurationCanal = I2S_CHANNEL_DEFAULT_CONFIG(I2S_NUM_AUTO, I2S_ROLE_MASTER);
    configurationCanal.dma_desc_num = NOMBRE_TAMPONS_DMA;
    configurationCanal.dma_frame_num = TRAMES_PAR_TAMPON_DMA;
    // Émet du silence quand aucune donnée n'arrive, au lieu de répéter le dernier tampon.
    configurationCanal.auto_clear = true;
    if (i2s_new_channel(&configurationCanal, &canal, nullptr) != ESP_OK) return false;

    i2s_std_config_t configuration = {};
    configuration.clk_cfg = I2S_STD_CLK_DEFAULT_CONFIG(FREQUENCE_INITIALE);
    configuration.slot_cfg =
        I2S_STD_PHILIPS_SLOT_DEFAULT_CONFIG(I2S_DATA_BIT_WIDTH_16BIT, I2S_SLOT_MODE_STEREO);
    // Le PCM5102A génère sa propre horloge maître (MCLK inutile).
    configuration.gpio_cfg.mclk = I2S_GPIO_UNUSED;
    configuration.gpio_cfg.bclk = static_cast<gpio_num_t>(BROCHE_AUDIO_BCK);
    configuration.gpio_cfg.ws = static_cast<gpio_num_t>(BROCHE_AUDIO_LRCK);
    configuration.gpio_cfg.dout = static_cast<gpio_num_t>(BROCHE_AUDIO_DIN);
    configuration.gpio_cfg.din = I2S_GPIO_UNUSED;

    i2s_event_callbacks_t rappels = {};
    rappels.on_sent = tamponEnvoye;
    if (i2s_channel_init_std_mode(canal, &configuration) != ESP_OK ||
        i2s_channel_register_event_callback(canal, &rappels, nullptr) != ESP_OK ||
        i2s_channel_enable(canal) != ESP_OK ||
        xTaskCreate(tacheBip, "son_secours", 4096, nullptr, 4, nullptr) != pdPASS) {
        return false;
    }
    etatCourant.sortiePrete = true;
    return true;
}

void actualiser(bool wifiConnecte)
{
    if (!etatCourant.sortiePrete) return;
    if (client == nullptr) {
        // Un échec de démarrage est retenté toutes les 30 secondes.
        static uint32_t dernierEssai = 0;
        static bool dejaEssaye = false;
        if (!wifiConnecte || (dejaEssaye && millis() - dernierEssai < 30000)) return;
        dejaEssaye = true;
        dernierEssai = millis();
        if (!demarrerClient()) {
            Serial.println("Erreur : demarrage du lecteur Sendspin impossible.");
            return;
        }
    }
    client->loop();
}

EtatLecteurSendspin etat()
{
    EtatLecteurSendspin copie = etatCourant;
    if (client != nullptr) {
        copie.demarre = client->is_started();
        copie.appaire = client->is_paired();
        copie.connecte = client->is_connected();
    }
    return copie;
}

bool fluxRecent()
{
    return fluxRecu.load() && millis() - dernierFluxMs.load() < 2000;
}

uint8_t volume()
{
    return volumeCourant.load();
}

void definirVolume(uint8_t valeur)
{
    valeur = std::min<uint8_t>(valeur, 100);
    volumeCourant.store(valeur);
    sourdine.store(false);
    if (client != nullptr && client->player() != nullptr) {
        client->player()->update_volume(valeur);
        client->player()->update_muted(false);
    }
}

void activerSecours(bool actif)
{
    secoursActif.store(actif);
}

void testerSon()
{
    testDemande.store(true);
}

void autoriserAppairage()
{
    if (client != nullptr) client->confirm_pairing_window();
    etatCourant.fenetreDemandee = false;
}

bool oublierAppairages()
{
    return ouvrirMemoire() && memoire.nvs.clear();
}

} // namespace LecteurSendspin
