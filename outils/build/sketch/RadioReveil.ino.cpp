#line 1 "/home/thierry/DEV/RadioReveil-ESP32-P4.Tiny/RadioReveil/RadioReveil.ino"
#include <Arduino.h>
#include <atomic>
#include <stdio.h>
#include <time.h>

#include <bootloader_random.h>
#include <esp_random.h>
#include <esp_sntp.h>
#include <lvgl.h>
#include <Preferences.h>
#include <WiFi.h>
#include <WirelessTagDisplay.h>
#include <WirelessTagTiny.h>
#include <WirelessTagWiFi.h>

#include "src/Alarmes.h"
#include "src/FondEcran.h"
#include "src/HorlogeEcran.h"
#include "src/LecteurSendspin.h"
#include "src/LuminositeEcran.h"
#include "src/MesuresHA.h"
#include "src/MusiqueMA.h"
#include "src/PagesEcran.h"
#include "src/Portail.h"
#include "src/ReveilSonore.h"
#include "src/SignalWifi.h"
#include "src/Tactile.h"
#include "src/TexteEcran.h"

extern "C" {
LV_FONT_DECLARE(police_heure_128)
LV_FONT_DECLARE(police_meteo_128)
LV_FONT_DECLARE(police_vacances_40)
}

#if __has_include("wifi_prive.h")
#include "wifi_prive.h"
#else
// Sans fichier privé, le SSID vide désactive le Wi-Fi et rend l'état visible.
#define WIFI_SSID ""
#define WIFI_MOT_DE_PASSE ""
#endif

namespace {

// Dimensions physiques du panneau, fournies par son pilote plutôt que figées ici.
constexpr uint16_t LARGEUR_ECRAN = WirelessTagDisplay::Width;
constexpr uint16_t HAUTEUR_ECRAN = WirelessTagDisplay::Height;

// Compromis mémoire / nombre de transferts LVGL ; davantage de lignes utilise plus de RAM.
constexpr uint8_t LIGNES_TAMPON = 20;

// Délais initiaux ajustables : les augmenter sur un réseau ou un serveur NTP lent.
constexpr uint32_t DELAI_CONNEXION_MS = 15000;
constexpr uint32_t DELAI_SYNCHRONISATION_MS = 30000;

// Reconnexion progressive de 1 à 32 secondes, pour éviter les tentatives trop fréquentes.
// Un plafond plus élevé réduit les sollicitations mais retarde la reconnexion.
constexpr uint32_t DELAI_REESSAI_INITIAL_MS = 1000;
constexpr uint32_t DELAI_REESSAI_MAX_MS = 32000;

// Une lecture toutes les 15 secondes limite les échanges avec le coprocesseur C61.
constexpr uint32_t INTERVALLE_SIGNAL_WIFI_MS = 15000;

// Fuseau POSIX Europe/Paris : CET en hiver, CEST en été ; à adapter pour une autre région.
constexpr char FUSEAU_HORAIRE[] = "CET-1CEST,M3.5.0/2,M10.5.0/3";
constexpr char NOM_POINT_ACCES[] = "RadioReveil";

// Bouton vacances de 72 pixels : assez grand pour le doigt sans masquer les textes ;
// 60 à 90 pixels sont envisageables.
constexpr lv_coord_t TAILLE_BOUTON_VACANCES = 72;
// Gris au repos et rouge en vacances ; toute autre couleur RGB reste possible.
constexpr uint32_t COULEUR_VACANCES_INACTIVES = 0x6B7280;
constexpr uint32_t COULEUR_VACANCES_ACTIVES = 0xEF4444;
// Ignore un second appui trop rapproché (rebond) ; 300 à 1000 ms conviennent.
constexpr uint32_t DELAI_ANTI_REBOND_MS = 600;
// Luminosité initiale en pourcentage, réglable ensuite dans le menu (5 à 100).
constexpr uint8_t LUMINOSITE_DEFAUT = 50;

// Une seule instance possède les ressources du panneau et les structures LVGL associées.
WirelessTagDisplay affichage;
lv_disp_draw_buf_t tamponDessin;
lv_disp_drv_t piloteAffichage;

// Deux tampons RGB565 pour LVGL, puis un tampon RGB888 BGR pour le pilote ST7102.
// Un seul tampon LVGL économiserait de la RAM, au prix d'une autre organisation du rendu.
lv_color_t pixelsA[LARGEUR_ECRAN * LIGNES_TAMPON];
lv_color_t pixelsB[LARGEUR_ECRAN * LIGNES_TAMPON];
uint8_t pixelsRgb888[LARGEUR_ECRAN * LIGNES_TAMPON * 3];
PaletteLuminosite paletteLuminosite;

// Image météo derrière l'horloge ; masquée tant qu'aucun fichier n'est chargé.
lv_obj_t *imageFond;
lv_img_dsc_t descriptionFond;
// Conservées entre les mises à jour pour modifier les libellés sans les recréer.
lv_obj_t *etiquetteTitre; // Nom de l'appareil, ou morceau reçu de Music Assistant.
lv_obj_t *etiquetteHeure;
lv_obj_t *etiquetteDate;
lv_obj_t *etiquetteEtat;
lv_obj_t *etiquettePortail; // Adresse et code du portail, puis code d'appairage MA.
lv_obj_t *etiquetteChambre;
lv_obj_t *etiquetteJardin;
lv_obj_t *etiquetteMeteo;
lv_obj_t *etiquetteSignalWifi;
lv_obj_t *boutonVacances;
lv_obj_t *iconeVacances;
uint8_t luminositeEcran = LUMINOSITE_DEFAUT;

Alarmes alarmes;
IntegrationHA integrationHA;
MusiqueMA musique;
// Vide hors appairage ; sinon le code est affiché sur l'horloge.
String codeAppairageAffiche;
Preferences stockage;
bool stockageDisponible = false;
bool erreurStockage = false;
// Désactivé par défaut pour conserver l'affichage habituel après mise à jour.
bool modeDebug = false;
// Dossier ou image des fonds d'écran ; vide : carte SD seule.
String urlFond;
String ssidWifi;
String cleWifi;
bool nouvelleConfigurationWifi = false;
bool pointAccesActif = false;
bool echecConnexionWifi = false;
// Le redémarrage différé laisse le temps d'envoyer le résultat au navigateur.
bool redemarrageDemande = false;
uint32_t debutRedemarrage = 0;
char codeAcces[9];
char jetonFormulaire[33];
// Zéro indique une mesure absente ; les RSSI valides sont négatifs.
std::atomic<int> signalWifiDbm{0};

bool enregistrerWifi(const String &ssid, const String &cle);
bool enregistrerAlarme(uint8_t index, const ConfigurationAlarme &configuration);
bool effacerReglages(ConfigurationAEffacer choix);
bool definirModeVacances(bool vacances);
bool lireModeDebug();
bool definirModeDebug(bool actif);
String lireUrlFond();
bool definirUrlFond(const String &url);
EtatConnexionPortail lireEtatConnexionWifi();
bool lireHeureLocalePortail(tm &heureLocale);
Portail portail(alarmes, integrationHA, musique, enregistrerWifi, enregistrerAlarme,
                lireEtatConnexionWifi, lireHeureLocalePortail, effacerReglages,
                definirModeVacances, lireModeDebug, definirModeDebug, lireUrlFond, definirUrlFond);

enum class EtatWifi { NonConfigure, Erreur, Connexion, Connecte, Attente };

// Aucun réseau n'est supposé configuré avant la lecture de la configuration locale.
EtatWifi etatWifi = EtatWifi::NonConfigure;

EtatConnexionPortail lireEtatConnexionWifi()
{
    if (nouvelleConfigurationWifi) return EtatConnexionPortail::Connexion;
    if (etatWifi == EtatWifi::Erreur) return EtatConnexionPortail::Erreur;
    if (etatWifi == EtatWifi::Connecte && WiFi.status() == WL_CONNECTED) {
        return EtatConnexionPortail::Connecte;
    }
    if (echecConnexionWifi) return EtatConnexionPortail::Echec;
    if (etatWifi == EtatWifi::NonConfigure) return EtatConnexionPortail::NonConfigure;
    return EtatConnexionPortail::Connexion;
}

// L'heure reste masquée jusqu'à une première réponse NTP, même si le réseau est connecté.
bool heureSynchronisee = false;
bool attenteNtp = false;

bool lireHeureLocalePortail(tm &heureLocale)
{
    if (!heureSynchronisee) return false;
    const time_t maintenant = time(nullptr);
    return localtime_r(&maintenant, &heureLocale) != nullptr;
}

// Repères millis() et délai courant pour les délais Wi-Fi et NTP, sans bloquer LVGL.
// La soustraction non signée reste valable lors du débordement de millis().
uint32_t debutEtatWifi = 0;
uint32_t debutAttenteNtp = 0;
uint32_t delaiReessai = DELAI_REESSAI_INITIAL_MS;

// Évite de redessiner l'heure plusieurs fois pendant la même seconde Unix.
time_t derniereHeureAffichee = 0;
const char *messageEtat = "Initialisation Wi-Fi";
uint8_t dernieresAlarmesActives = 0;

void afficherEtat(const char *message)
{
    messageEtat = message;
    if (alarmes.actives() != 0) {
        String texte = "ALARME ";
        for (uint8_t i = 0; i < NOMBRE_ALARMES; ++i) {
            if ((alarmes.actives() & (1U << i)) != 0) {
                if (texte.length() > 7) texte += ", ";
                texte += String(i + 1);
            }
        }
        lv_label_set_text(etiquetteEtat, texte.c_str());
    } else if (erreurStockage) {
        lv_label_set_text(etiquetteEtat, "Erreur stockage : voir journal");
    } else if (alarmes.vacances() && messageEtat[0] == '\0') {
        lv_label_set_text(etiquetteEtat, "Mode vacances : alarmes desactivees");
    } else {
        lv_label_set_text(etiquetteEtat, messageEtat);
    }
}

String informationsPortail()
{
    String adresse;
    if (etatWifi == EtatWifi::Connecte) {
        adresse = WiFi.localIP().toString();
    } else if (pointAccesActif) {
        adresse = WiFi.softAPIP().toString();
    }
    String texte = adresse.isEmpty() ? String("Portail indisponible") : String("http://") + adresse;
    texte += "\nMot de passe : ";
    texte += codeAcces;
    return texte;
}

void afficherAdressePortail()
{
    String adresse;
    if (etatWifi == EtatWifi::Connecte) adresse = WiFi.localIP().toString();
    else if (pointAccesActif) adresse = WiFi.softAPIP().toString();
    // Entre parenthèses : le code à huit chiffres du compte « admin » (et du point d'accès).
    String texte;
    if (pointAccesActif && etatWifi != EtatWifi::Connecte) {
        texte = String("Wi-Fi : ") + NOM_POINT_ACCES;
    }
    if (modeDebug && !adresse.isEmpty()) {
        if (!texte.isEmpty()) texte += "\n";
        texte += "http://" + adresse + " (" + codeAcces + ")";
    }
    if (!adresse.isEmpty() && !(pointAccesActif && etatWifi != EtatWifi::Connecte) &&
        !codeAppairageAffiche.isEmpty()) {
        if (!texte.isEmpty()) texte += "\n";
        texte += "Code MA : " + codeAppairageAffiche;
    }
    lv_label_set_text(etiquettePortail, texte.c_str());
}

void genererSecrets()
{
    uint8_t aleatoire[16];
    static const char chiffres[] = "0123456789ABCDEF";
    // Le P4 n'a pas de radio propre : activer temporairement la source d'entropie.
    bootloader_random_enable();
    esp_fill_random(aleatoire, sizeof(aleatoire));
    for (size_t i = 0; i < sizeof(codeAcces) - 1; ++i) {
        uint8_t valeur;
        // 250 est divisible par 10 : le rejet évite de favoriser certains chiffres.
        do {
            esp_fill_random(&valeur, sizeof(valeur));
        } while (valeur >= 250);
        codeAcces[i] = '0' + valeur % 10;
    }
    bootloader_random_disable();
    for (size_t i = 0; i < sizeof(aleatoire); ++i) {
        jetonFormulaire[i * 2] = chiffres[aleatoire[i] >> 4];
        jetonFormulaire[i * 2 + 1] = chiffres[aleatoire[i] & 15];
    }
    codeAcces[8] = '\0';
    jetonFormulaire[32] = '\0';
}

// Une écriture NVS unique conserve le réglage et son dernier jour ensemble.
bool stockerEtatAlarme(uint8_t index, const ConfigurationAlarme &configuration, int32_t jour)
{
    char cle[4];
    snprintf(cle, sizeof(cle), "a%u", static_cast<unsigned>(index));
    uint8_t donnees[5 + sizeof(jour)] = {
        static_cast<uint8_t>(configuration.active), configuration.heure,
        configuration.minute, configuration.jours, configuration.reportMinutes
    };
    memcpy(donnees + 5, &jour, sizeof(jour));
    return stockage.putBytes(cle, donnees, sizeof(donnees)) == sizeof(donnees);
}

void chargerConfiguration()
{
    ssidWifi = WIFI_SSID;
    cleWifi = WIFI_MOT_DE_PASSE;
    if (!stockage.begin("radioreveil", false)) {
        Serial.println("Erreur : stockage des parametres indisponible.");
        erreurStockage = true;
        return;
    }
    stockageDisponible = true;
    // Le mode vacances survit aux coupures de courant ; désactivé par défaut.
    alarmes.definirVacances(stockage.getBool("vacances", false));
    modeDebug = stockage.getBool("mode_debug", false);
    if (stockage.isKey("url_fond")) urlFond = stockage.getString("url_fond");
    luminositeEcran = constrain(stockage.getUChar("luminosite", LUMINOSITE_DEFAUT), 5, 100);
    if (!integrationHA.commencer(stockage)) {
        Serial.println("Erreur : chargement des parametres Home Assistant impossible.");
        erreurStockage = true;
    }
    if (!musique.commencer(stockage)) {
        Serial.println("Erreur : chargement des parametres Music Assistant impossible.");
        erreurStockage = true;
    }
    const size_t tailleWifi = stockage.getBytesLength("wifi");
    if (tailleWifi != 0) {
        WifiEnregistre wifi = {};
        if (tailleWifi == sizeof(wifi) && stockage.getBytes("wifi", &wifi, sizeof(wifi)) == sizeof(wifi) &&
            wifiEnregistreValide(wifi)) {
            ssidWifi = wifi.ssid;
            cleWifi = wifi.cle;
        } else {
            Serial.println("Erreur : configuration Wi-Fi enregistree invalide.");
            erreurStockage = true;
        }
    }
    for (uint8_t i = 0; i < NOMBRE_ALARMES; ++i) {
        char cle[4];
        snprintf(cle, sizeof(cle), "a%u", static_cast<unsigned>(i));
        const size_t taille = stockage.getBytesLength(cle);
        if (taille != 0) {
            uint8_t donnees[5 + sizeof(int32_t)] = {};
            if ((taille != 5 && taille != sizeof(donnees)) ||
                stockage.getBytes(cle, donnees, taille) != taille ||
                donnees[0] > 1 ||
                !alarmes.configurer(i, {donnees[0] == 1, donnees[1], donnees[2],
                                        donnees[3], donnees[4]})) {
                Serial.printf("Erreur : configuration alarme %u invalide.\n", i + 1);
                erreurStockage = true;
            } else if (taille == sizeof(donnees)) {
                int32_t jour;
                memcpy(&jour, donnees + 5, sizeof(jour));
                alarmes.restaurerDernierJour(i, jour);
            } else {
                // Ancien format : le dernier jour était enregistré séparément.
                snprintf(cle, sizeof(cle), "j%u", static_cast<unsigned>(i));
                if (stockage.isKey(cle)) {
                    alarmes.restaurerDernierJour(i, stockage.getInt(cle, -1));
                }
            }
        }
    }
}

bool effacerReglages(ConfigurationAEffacer choix)
{
    bool resultat = stockageDisponible && effacerConfiguration(stockage, choix);
    // L'identité et les appairages Sendspin sont conservés dans un espace séparé.
    if (choix == ConfigurationAEffacer::MusicAssistant && !LecteurSendspin::oublierAppairages()) {
        resultat = false;
    }
    if (!resultat) Serial.println("Erreur : effacement incomplet de la configuration.");
    // Même en cas d'échec partiel, recharger l'état réellement présent en NVS.
    redemarrageDemande = true;
    debutRedemarrage = millis();
    return resultat;
}

bool enregistrerWifi(const String &ssid, const String &cle)
{
    if (!stockageDisponible) return false;
    WifiEnregistre wifi = {};
    wifi.version = 1;
    memcpy(wifi.ssid, ssid.c_str(), ssid.length());
    memcpy(wifi.cle, cle.c_str(), cle.length());
    if (stockage.putBytes("wifi", &wifi, sizeof(wifi)) != sizeof(wifi)) {
        Serial.println("Erreur : enregistrement Wi-Fi impossible.");
        erreurStockage = true;
        afficherEtat(messageEtat);
        return false;
    }
    ssidWifi = ssid;
    cleWifi = cle;
    nouvelleConfigurationWifi = true;
    return true;
}

bool enregistrerAlarme(uint8_t index, const ConfigurationAlarme &configuration)
{
    if (!stockageDisponible || index >= NOMBRE_ALARMES ||
        !Alarmes::configurationValide(configuration)) return false;
    Alarmes alarmesModifiees = alarmes;
    if (!alarmesModifiees.configurer(index, configuration)) return false;
    if (!stockerEtatAlarme(index, configuration, alarmesModifiees.dernierJour(index))) {
        Serial.println("Erreur : enregistrement d'une alarme impossible.");
        erreurStockage = true;
        afficherEtat(messageEtat);
        return false;
    }
    alarmes = alarmesModifiees;
    return true;
}

void viderEcran(lv_disp_drv_t *pilote, const lv_area_t *zone, lv_color_t *pixels)
{
    // Les coordonnées de zone LVGL incluent les deux extrémités.
    const uint16_t largeur = static_cast<uint16_t>(zone->x2 - zone->x1 + 1);
    const uint16_t hauteur = static_cast<uint16_t>(zone->y2 - zone->y1 + 1);
    const size_t nombrePixels = static_cast<size_t>(largeur) * hauteur;

    for (size_t i = 0; i < nombrePixels; ++i) {
        // Convertit et atténue les couleurs ; le pilote attend les octets B, G, R.
        const uint8_t rouge5 = pixels[i].ch.red;
        const uint8_t vert6 = pixels[i].ch.green;
        const uint8_t bleu5 = pixels[i].ch.blue;
        pixelsRgb888[i * 3] = paletteLuminosite.rougeBleu[bleu5];
        pixelsRgb888[i * 3 + 1] = paletteLuminosite.vert[vert6];
        pixelsRgb888[i * 3 + 2] = paletteLuminosite.rougeBleu[rouge5];
    }

    const bool resultat = affichage.drawBitmap(
        zone->x1,
        zone->y1,
        largeur,
        hauteur,
        pixelsRgb888,
        nombrePixels * 3
    );

    if (!resultat) {
        Serial.println("Erreur : le pilote ST7102 a refuse le dessin.");
    }

    lv_disp_flush_ready(pilote);
}

void afficherBoutonVacances()
{
    const lv_color_t couleur = lv_color_hex(alarmes.vacances() ? COULEUR_VACANCES_ACTIVES
                                                               : COULEUR_VACANCES_INACTIVES);
    lv_obj_set_style_text_color(iconeVacances, couleur, LV_PART_MAIN);
    lv_obj_set_style_border_color(boutonVacances, couleur, LV_PART_MAIN);
}

// Commun au bouton de l'écran et au portail web.
bool definirModeVacances(bool vacances)
{
    // Enregistre avant d'appliquer : l'écran reflète toujours l'état conservé.
    const bool enregistre = stockageDisponible && stockage.putBool("vacances", vacances) == 1;
    if (!enregistre) {
        Serial.println("Erreur : enregistrement du mode vacances impossible.");
        erreurStockage = true;
    } else {
        alarmes.definirVacances(vacances);
        Serial.println(vacances ? "Mode vacances active." : "Mode vacances desactive.");
        afficherBoutonVacances();
    }
    afficherEtat(messageEtat);
    return enregistre;
}

bool lireModeDebug()
{
    return modeDebug;
}

bool definirModeDebug(bool actif)
{
    if (!stockageDisponible || stockage.putBool("mode_debug", actif) != 1) {
        Serial.println("Erreur : enregistrement du mode DEBUG impossible.");
        erreurStockage = true;
        afficherEtat(messageEtat);
        return false;
    }
    modeDebug = actif;
    derniereHeureAffichee = 0;
    if (!heureSynchronisee) lv_label_set_text(etiquetteHeure, actif ? "--:--:--" : "--:--");
    afficherAdressePortail();
    return true;
}

String lireUrlFond()
{
    return urlFond;
}

bool definirUrlFond(const String &url)
{
    // putString retourne 0 pour une chaîne vide : supprimer alors la clé.
    const bool enregistre = stockageDisponible &&
        (url.isEmpty() ? !stockage.isKey("url_fond") || stockage.remove("url_fond")
                       : stockage.putString("url_fond", url) == url.length());
    if (!enregistre) {
        Serial.println("Erreur : enregistrement de l'URL des fonds impossible.");
        erreurStockage = true;
        afficherEtat(messageEtat);
        return false;
    }
    urlFond = url;
    return true;
}

void basculerVacances(lv_event_t *)
{
    static uint32_t dernierAppui = 0;
    const uint32_t maintenant = millis();
    if (maintenant - dernierAppui < DELAI_ANTI_REBOND_MS) return;
    dernierAppui = maintenant;
    definirModeVacances(!alarmes.vacances());
}

uint8_t lireLuminosite()
{
    return luminositeEcran;
}

void definirLuminosite(uint8_t pourcentage, bool enregistrer)
{
    if (pourcentage != luminositeEcran) {
        luminositeEcran = pourcentage;
        paletteLuminosite.regler(pourcentage);
        // Redessine aussi les images et le bouton vacances sur la couche supérieure.
        lv_obj_invalidate(lv_scr_act());
        lv_obj_invalidate(lv_layer_top());
    }
    if (enregistrer && stockageDisponible && stockage.putUChar("luminosite", pourcentage) != 1) {
        Serial.println("Erreur : enregistrement de la luminosite impossible.");
    }
}

void creerBoutonVacances(lv_obj_t *ecran)
{
    boutonVacances = lv_btn_create(ecran);
    lv_obj_set_size(boutonVacances, TAILLE_BOUTON_VACANCES, TAILLE_BOUTON_VACANCES);
    lv_obj_align(boutonVacances, LV_ALIGN_BOTTOM_RIGHT, -6, -6);
    lv_obj_set_style_radius(boutonVacances, LV_RADIUS_CIRCLE, LV_PART_MAIN);
    lv_obj_set_style_bg_color(boutonVacances, lv_color_hex(0x1F2937), LV_PART_MAIN);
    lv_obj_set_style_border_width(boutonVacances, 3, LV_PART_MAIN);
    lv_obj_set_style_shadow_width(boutonVacances, 0, LV_PART_MAIN);
    // Élargit la zone sensible de 10 pixels autour du bouton.
    lv_obj_set_ext_click_area(boutonVacances, 10);
    lv_obj_add_event_cb(boutonVacances, basculerVacances, LV_EVENT_CLICKED, nullptr);

    iconeVacances = lv_label_create(boutonVacances);
    lv_obj_set_style_text_font(iconeVacances, &police_vacances_40, LV_PART_MAIN);
    lv_label_set_text(iconeVacances, "\xEF\x83\xB2"); // Valise, U+F0F2 en UTF-8.
    lv_obj_center(iconeVacances);
    afficherBoutonVacances();
}

void initialiserInterface()
{
    lv_init();

    lv_disp_draw_buf_init(
        &tamponDessin,
        pixelsA,
        pixelsB,
        LARGEUR_ECRAN * LIGNES_TAMPON
    );

    lv_disp_drv_init(&piloteAffichage);
    piloteAffichage.hor_res = LARGEUR_ECRAN;
    piloteAffichage.ver_res = HAUTEUR_ECRAN;
    piloteAffichage.draw_buf = &tamponDessin;
    piloteAffichage.flush_cb = viderEcran;
    // Rotation logicielle pour lire l'interface en tournant le panneau dans le sens horaire.
    // LV_DISP_ROT_270 conviendrait à une rotation physique dans le sens opposé.
    piloteAffichage.sw_rotate = 1;
    piloteAffichage.rotated = LV_DISP_ROT_90;
    if (lv_disp_drv_register(&piloteAffichage) == nullptr) {
        Serial.println("Erreur : LVGL n'a pas pu enregistrer l'ecran.");
        abort();
    }

    lv_obj_t *ecran = lv_scr_act();
    lv_obj_set_style_bg_color(ecran, lv_color_hex(0x101827), LV_PART_MAIN);
    lv_obj_set_style_bg_opa(ecran, LV_OPA_COVER, LV_PART_MAIN);

    // Créée en premier : tous les textes se dessinent par-dessus.
    imageFond = lv_img_create(ecran);
    lv_obj_set_pos(imageFond, 0, 0);
    lv_obj_add_flag(imageFond, LV_OBJ_FLAG_HIDDEN);

    etiquetteTitre = lv_label_create(ecran);
    // 600 pixels tiennent dans la largeur ; un titre trop long finit par des points.
    lv_obj_set_width(etiquetteTitre, 600);
    lv_obj_set_height(etiquetteTitre, lv_font_montserrat_24.line_height);
    lv_label_set_long_mode(etiquetteTitre, LV_LABEL_LONG_DOT);
    lv_obj_set_style_text_align(etiquetteTitre, LV_TEXT_ALIGN_CENTER, LV_PART_MAIN);
    lv_label_set_text(etiquetteTitre, "RADIO REVEIL");
    lv_obj_set_style_text_color(etiquetteTitre, lv_color_hex(0x83C5BE), LV_PART_MAIN);
    lv_obj_set_style_text_font(etiquetteTitre, &lv_font_montserrat_24, LV_PART_MAIN);
    lv_obj_align(etiquetteTitre, LV_ALIGN_CENTER, 0, -150);

    etiquetteSignalWifi = lv_label_create(ecran);
    lv_obj_set_style_text_font(etiquetteSignalWifi, &lv_font_montserrat_24, LV_PART_MAIN);
    lv_obj_set_style_text_color(etiquetteSignalWifi, lv_color_hex(0xF87171), LV_PART_MAIN);
    lv_label_set_text(etiquetteSignalWifi, LV_SYMBOL_WIFI " X");
    lv_obj_align(etiquetteSignalWifi, LV_ALIGN_TOP_RIGHT, -16, 12);

    etiquetteHeure = lv_label_create(ecran);
    lv_label_set_text(etiquetteHeure, modeDebug ? "--:--:--" : "--:--");
    lv_obj_set_style_text_color(etiquetteHeure, lv_color_hex(0xF8FAFC), LV_PART_MAIN);
    lv_obj_set_style_text_font(etiquetteHeure, &police_heure_128, LV_PART_MAIN);
    lv_obj_align(etiquetteHeure, LV_ALIGN_CENTER, 0, -65);

    etiquetteDate = lv_label_create(ecran);
    lv_label_set_text(etiquetteDate, "--/--/----");
    lv_obj_set_style_text_color(etiquetteDate, lv_color_hex(0xF8FAFC), LV_PART_MAIN);
    lv_obj_set_style_text_font(etiquetteDate, &lv_font_montserrat_24, LV_PART_MAIN);
    lv_obj_align(etiquetteDate, LV_ALIGN_CENTER, 0, 0);

    etiquetteEtat = lv_label_create(ecran);
    lv_label_set_text(etiquetteEtat, "Initialisation Wi-Fi");
    lv_obj_set_style_text_color(etiquetteEtat, lv_color_hex(0x94A3B8), LV_PART_MAIN);
    lv_obj_set_style_text_font(etiquetteEtat, &lv_font_montserrat_16, LV_PART_MAIN);
    lv_obj_align(etiquetteEtat, LV_ALIGN_CENTER, 0, 35);

    etiquetteChambre = lv_label_create(ecran);
    lv_obj_set_width(etiquetteChambre, 190);
    lv_obj_set_style_text_align(etiquetteChambre, LV_TEXT_ALIGN_CENTER, LV_PART_MAIN);
    lv_obj_set_style_text_color(etiquetteChambre, lv_color_hex(0xF8FAFC), LV_PART_MAIN);
    lv_obj_set_style_text_font(etiquetteChambre, &lv_font_montserrat_24, LV_PART_MAIN);
    lv_label_set_long_mode(etiquetteChambre, LV_LABEL_LONG_CLIP);
    lv_label_set_text(etiquetteChambre, "Chambre\n--");
    lv_obj_align(etiquetteChambre, LV_ALIGN_CENTER, -205, 115);

    etiquetteJardin = lv_label_create(ecran);
    lv_obj_set_width(etiquetteJardin, 190);
    lv_obj_set_style_text_align(etiquetteJardin, LV_TEXT_ALIGN_CENTER, LV_PART_MAIN);
    lv_obj_set_style_text_color(etiquetteJardin, lv_color_hex(0xF8FAFC), LV_PART_MAIN);
    lv_obj_set_style_text_font(etiquetteJardin, &lv_font_montserrat_24, LV_PART_MAIN);
    lv_label_set_long_mode(etiquetteJardin, LV_LABEL_LONG_CLIP);
    lv_label_set_text(etiquetteJardin, "Jardin\n--");
    lv_obj_align(etiquetteJardin, LV_ALIGN_CENTER, 205, 115);

    etiquetteMeteo = lv_label_create(ecran);
    lv_obj_set_style_text_color(etiquetteMeteo, lv_color_hex(0x83C5BE), LV_PART_MAIN);
    lv_obj_set_style_text_font(etiquetteMeteo, &lv_font_montserrat_48, LV_PART_MAIN);
    lv_label_set_text(etiquetteMeteo, "?");
    lv_obj_align(etiquetteMeteo, LV_ALIGN_CENTER, 0, 105);

    etiquettePortail = lv_label_create(ecran);
    // Blanc et 24 pixels pour lire le code sans peine ; deux lignes tiennent
    // au-dessus du titre et à gauche du signal Wi-Fi (32 pixels les chevaucherait).
    lv_obj_set_style_text_color(etiquettePortail, lv_color_hex(0xF8FAFC), LV_PART_MAIN);
    lv_obj_set_style_text_font(etiquettePortail, &lv_font_montserrat_24, LV_PART_MAIN);
    lv_obj_set_style_text_align(etiquettePortail, LV_TEXT_ALIGN_LEFT, LV_PART_MAIN);
    lv_obj_align(etiquettePortail, LV_ALIGN_TOP_LEFT, 16, 12);
    lv_label_set_text(etiquettePortail, "");

    PagesEcran::creer(ecran, {&integrationHA, &musique, lireLuminosite, definirLuminosite,
                              informationsPortail});
    PagesEcran::associerMeteo(etiquetteMeteo);
    // Couche supérieure : le mode vacances reste visible sur toutes les pages.
    creerBoutonVacances(lv_layer_top());
    if (!initialiserTactile()) {
        Serial.println("Erreur : ecran tactile indisponible.");
    }
}

void demarrerPointAcces()
{
    if (pointAccesActif) return;
    if (!WiFi.mode(WIFI_AP_STA) || !WiFi.softAP(NOM_POINT_ACCES, codeAcces)) {
        Serial.println("Erreur : demarrage du point d'acces impossible.");
        afficherEtat("Erreur point d'acces");
        debutEtatWifi = millis();
        return;
    }
    pointAccesActif = true;
    Serial.println("Point d'acces RadioReveil actif.");
    afficherAdressePortail();
}

void demarrerConnexionWifi()
{
    Serial.println("Connexion au Wi-Fi...");
    afficherEtat("Connexion Wi-Fi");
    etatWifi = EtatWifi::Connexion;
    debutEtatWifi = millis();
    signalWifiDbm.store(0);
    WiFi.begin(ssidWifi.c_str(), cleWifi.c_str());
}

void tacheSignalWifi(void *)
{
    for (;;) {
        signalWifiDbm.store(WiFi.status() == WL_CONNECTED ? WiFi.RSSI() : 0);
        vTaskDelay(pdMS_TO_TICKS(INTERVALLE_SIGNAL_WIFI_MS));
    }
}

void afficherSignalWifi()
{
    // -1 désigne une déconnexion, 0 une mesure indisponible et 1 à 4 le niveau reçu.
    const int niveau = etatWifi == EtatWifi::Connecte && WiFi.status() == WL_CONNECTED
        ? niveauSignalWifi(signalWifiDbm.load()) : -1;
    static int niveauAffiche = -2;
    if (niveau == niveauAffiche) return;
    niveauAffiche = niveau;
    if (niveau < 0) {
        lv_label_set_text(etiquetteSignalWifi, LV_SYMBOL_WIFI " X");
        lv_obj_set_style_text_color(etiquetteSignalWifi, lv_color_hex(0xF87171), LV_PART_MAIN);
    } else if (niveau == 0) {
        lv_label_set_text(etiquetteSignalWifi, LV_SYMBOL_WIFI " ?");
        lv_obj_set_style_text_color(etiquetteSignalWifi, lv_color_hex(0x94A3B8), LV_PART_MAIN);
    } else {
        lv_label_set_text_fmt(etiquetteSignalWifi, LV_SYMBOL_WIFI " %d/4", niveau);
        lv_obj_set_style_text_color(etiquetteSignalWifi,
                                    lv_color_hex(niveau <= 1 ? 0xF87171 : niveau == 2 ? 0xFBBF24 : 0x83C5BE),
                                    LV_PART_MAIN);
    }
}

void initialiserWifi()
{
    if (!TinyWiFi::prepare()) {
        Serial.println("Erreur : preparation ESP-Hosted pour le C61 impossible.");
        afficherEtat("Erreur ESP-Hosted");
        etatWifi = EtatWifi::Erreur;
        return;
    }

    WiFi.persistent(false);
    WiFi.setAutoReconnect(false);
    if (!WiFi.mode(WIFI_STA)) {
        Serial.println("Erreur : initialisation Wi-Fi impossible.");
        afficherEtat("Erreur Wi-Fi");
        etatWifi = EtatWifi::Erreur;
        return;
    }
    // Désactive l'économie d'énergie Wi-Fi pour tester la stabilité du portail au prix d'une consommation accrue.
    if (!WiFi.setSleep(false)) {
        Serial.println("Erreur : desactivation de l'economie d'energie Wi-Fi impossible.");
    }
    // Une tâche séparée évite qu'une lecture RSSI lente ne bloque l'horloge LVGL.
    if (xTaskCreate(tacheSignalWifi, "signal_wifi", 6144, nullptr, 1, nullptr) != pdPASS) {
        Serial.println("Erreur : demarrage de la mesure du signal Wi-Fi impossible.");
    }
    portail.commencer(codeAcces, jetonFormulaire);
    if (ssidWifi.isEmpty()) {
        afficherEtat("Wi-Fi non configure");
        demarrerPointAcces();
    } else {
        demarrerConnexionWifi();
    }
}

void actualiserWifi()
{
    const uint32_t maintenant = millis();
    if (etatWifi == EtatWifi::Erreur) {
        return;
    }
    portail.actualiser();
    if (nouvelleConfigurationWifi) {
        nouvelleConfigurationWifi = false;
        echecConnexionWifi = false;
        WiFi.disconnect();
        delaiReessai = DELAI_REESSAI_INITIAL_MS;
        demarrerConnexionWifi();
    }
    if (etatWifi == EtatWifi::NonConfigure) {
        if (!pointAccesActif && maintenant - debutEtatWifi >= DELAI_REESSAI_MAX_MS) {
            demarrerPointAcces();
        }
        return;
    }

    if (WiFi.status() == WL_CONNECTED) {
        if (etatWifi != EtatWifi::Connecte) {
            etatWifi = EtatWifi::Connecte;
            echecConnexionWifi = false;
            delaiReessai = DELAI_REESSAI_INITIAL_MS;
            if (pointAccesActif) {
                if (WiFi.softAPdisconnect(true)) {
                    pointAccesActif = false;
                } else {
                    Serial.println("Erreur : arret du point d'acces impossible.");
                }
            }
            afficherAdressePortail();
            Serial.println("Wi-Fi connecte ; synchronisation NTP demandee.");
            afficherEtat("Synchronisation NTP");
            configTzTime(FUSEAU_HORAIRE, "pool.ntp.org", "time.cloudflare.com");
            attenteNtp = true;
            debutAttenteNtp = maintenant;
        }

        if (sntp_get_sync_status() == SNTP_SYNC_STATUS_COMPLETED) {
            heureSynchronisee = true;
            attenteNtp = false;
            Serial.println("Heure synchronisee par NTP.");
            afficherEtat("");
        } else if (attenteNtp && maintenant - debutAttenteNtp >= DELAI_SYNCHRONISATION_MS) {
            attenteNtp = false;
            Serial.println("NTP indisponible : nouvelles tentatives automatiques.");
            afficherEtat("NTP indisponible");
        }
        return;
    }

    if (etatWifi == EtatWifi::Connecte ||
        (etatWifi == EtatWifi::Connexion &&
         maintenant - debutEtatWifi >= DELAI_CONNEXION_MS)) {
        Serial.println("Wi-Fi indisponible : nouvelle tentative programmee.");
        echecConnexionWifi = true;
        afficherEtat("Wi-Fi indisponible");
        WiFi.disconnect();
        etatWifi = EtatWifi::Attente;
        debutEtatWifi = maintenant;
        demarrerPointAcces();
    } else if (etatWifi == EtatWifi::Attente &&
               maintenant - debutEtatWifi >= delaiReessai) {
        if (delaiReessai < DELAI_REESSAI_MAX_MS) {
            delaiReessai *= 2;
        }
        demarrerConnexionWifi();
    }
}

void actualiserHeure()
{
    if (!heureSynchronisee) {
        return;
    }

    const time_t maintenant = time(nullptr);
    if (maintenant == derniereHeureAffichee ||
        (!modeDebug && derniereHeureAffichee != 0 &&
         maintenant / 60 == derniereHeureAffichee / 60)) {
        return;
    }

    // Convertit l'heure Unix UTC selon le fuseau POSIX configuré plus haut.
    struct tm heureLocale;
    if (localtime_r(&maintenant, &heureLocale) == nullptr) {
        Serial.println("Erreur : conversion de l'heure locale impossible.");
        afficherEtat("Erreur heure locale");
        return;
    }

    // Huit caractères HH:MM:SS et un octet pour le terminateur nul.
    char texte[9];
    if (!formaterHeureEcran(texte, sizeof(texte), heureLocale, modeDebug)) {
        Serial.println("Erreur : formatage de l'heure impossible.");
        afficherEtat("Erreur heure locale");
        return;
    }
    derniereHeureAffichee = maintenant;
    lv_label_set_text(etiquetteHeure, texte);
    static const char *jours[] = {"Dimanche", "Lundi", "Mardi", "Mercredi",
                                  "Jeudi", "Vendredi", "Samedi"};
    lv_label_set_text_fmt(etiquetteDate, "%s %02d/%02d/%04d",
                          jours[heureLocale.tm_wday], heureLocale.tm_mday,
                          heureLocale.tm_mon + 1, heureLocale.tm_year + 1900);
}

void actualiserAlarmes()
{
    if (heureSynchronisee) {
        const time_t maintenant = time(nullptr);
        tm heureLocale;
        if (localtime_r(&maintenant, &heureLocale) == nullptr) {
            Serial.println("Erreur : lecture de l'heure pour les alarmes impossible.");
            afficherEtat("Erreur heure locale");
            return;
        }
        const uint8_t declenchees = alarmes.actualiser(heureLocale, millis());
        for (uint8_t i = 0; i < NOMBRE_ALARMES; ++i) {
            if ((declenchees & (1U << i)) == 0) continue;
            if (!stockageDisponible ||
                !stockerEtatAlarme(i, alarmes.configuration(i), alarmes.dernierJour(i))) {
                Serial.printf("Erreur : memorisation du declenchement %u impossible.\n", i + 1);
                erreurStockage = true;
            }
        }
    }
    if (dernieresAlarmesActives != alarmes.actives()) {
        dernieresAlarmesActives = alarmes.actives();
        afficherEtat(messageEtat);
    }
}

void actualiserMesures()
{
    integrationHA.actualiserMesures(etatWifi == EtatWifi::Connecte &&
                                   WiFi.status() == WL_CONNECTED && heureSynchronisee);
    // L'écran n'a pas besoin de relire le résultat à chaque tour de boucle.
    static uint32_t derniereLecture = 0;
    static uint32_t revisionAffichee = 0;
    const uint32_t maintenant = millis();
    if (maintenant - derniereLecture < 1000) return;
    derniereLecture = maintenant;
    // Suit aussi les changements d'adresse ou de certificat HA.
    const ParametresHA &ha = integrationHA.homeAssistant();
    FondEcran::definirSource(urlFond, ha.adresse, ha.certificat);
    const MesuresEcranHA mesures = integrationHA.mesures();
    if (mesures.revision == revisionAffichee) return;
    revisionAffichee = mesures.revision;
    lv_label_set_text_fmt(etiquetteChambre, "Chambre\n%s", mesures.chambre.c_str());
    lv_label_set_text_fmt(etiquetteJardin, "Jardin\n%s", mesures.jardin.c_str());
    const char *symbole = symboleMeteoHA(mesures.condition.c_str());
    lv_obj_set_style_text_font(etiquetteMeteo,
                               strcmp(symbole, "?") == 0 ? &lv_font_montserrat_48 : &police_meteo_128,
                               LV_PART_MAIN);
    lv_label_set_text(etiquetteMeteo, symbole);
    FondEcran::demander(mesures.condition);
}

void actualiserFond()
{
    const uint16_t *image = nullptr;
    if (!FondEcran::recuperer(image)) return;
    // Le descripteur est réutilisé : vider le cache LVGL avant de le modifier.
    lv_img_cache_invalidate_src(&descriptionFond);
    if (!image) {
        lv_obj_add_flag(imageFond, LV_OBJ_FLAG_HIDDEN);
        return;
    }
    descriptionFond = {};
    descriptionFond.header.cf = LV_IMG_CF_TRUE_COLOR;
    descriptionFond.header.w = LARGEUR_MOSAIQUE;
    descriptionFond.header.h = HAUTEUR_MOSAIQUE;
    descriptionFond.data_size = LARGEUR_MOSAIQUE * HAUTEUR_MOSAIQUE * sizeof(uint16_t);
    descriptionFond.data = reinterpret_cast<const uint8_t *>(image);
    lv_img_set_src(imageFond, &descriptionFond);
    lv_obj_clear_flag(imageFond, LV_OBJ_FLAG_HIDDEN);
    lv_obj_invalidate(imageFond);
}

void actualiserAudio()
{
    LecteurSendspin::actualiser(etatWifi == EtatWifi::Connecte && WiFi.status() == WL_CONNECTED);
    actualiserReveilSonore(alarmes.actives(), musique);

    // Une lecture par seconde suffit pour le texte affiché.
    static uint32_t derniereLecture = 0;
    const uint32_t maintenant = millis();
    if (maintenant - derniereLecture < 1000) return;
    derniereLecture = maintenant;
    const EtatLecteurSendspin lecteur = LecteurSendspin::etat();
    if (lecteur.codeAppairage != codeAppairageAffiche) {
        codeAppairageAffiche = lecteur.codeAppairage;
        afficherAdressePortail();
    }
    String texte = "RADIO REVEIL";
    if (LecteurSendspin::fluxRecent() && !lecteur.titre.isEmpty()) {
        texte = lecteur.artiste.isEmpty() ? lecteur.titre : lecteur.artiste + " - " + lecteur.titre;
    }
    static String texteAffiche = "RADIO REVEIL";
    if (texte != texteAffiche) {
        texteAffiche = texte;
        lv_label_set_text(etiquetteTitre, texteAscii(texte.c_str()).c_str());
    }
}

} // Espace de noms prive.

#line 951 "/home/thierry/DEV/RadioReveil-ESP32-P4.Tiny/RadioReveil/RadioReveil.ino"
void setup();
#line 1000 "/home/thierry/DEV/RadioReveil-ESP32-P4.Tiny/RadioReveil/RadioReveil.ino"
void loop();
#line 951 "/home/thierry/DEV/RadioReveil-ESP32-P4.Tiny/RadioReveil/RadioReveil.ino"
void setup()
{
    Serial.begin(115200);
    delay(200);
    Serial.println("Demarrage de l'horloge Radio Reveil");
    genererSecrets();
    chargerConfiguration();

    if (!Tiny.begin()) {
        Serial.println("Erreur : initialisation des commandes de la carte impossible.");
        while (true) {
            delay(1000);
        }
    }

    // Rouge pendant l'initialisation ; extinction une fois l'interface prête.
    Tiny.setRGB(16, 0, 0);

    Serial.println("Initialisation du pilote ST7102...");
    if (!affichage.begin()) {
        Serial.println("Erreur : initialisation du pilote ST7102 impossible.");
        affichage.end();
        while (true) {
            delay(1000);
        }
    }

    Serial.println("Pilote ST7102 initialise.");
    // Rétroéclairage au maximum si le module accepte la commande DSI ;
    // l'atténuation de l'image fonctionne également sans cette commande.
    if (!affichage.setBrightness(100)) {
        Serial.println("Erreur : reglage de la luminosite impossible.");
        affichage.end();
        while (true) {
            delay(1000);
        }
    }

    paletteLuminosite.regler(luminositeEcran);
    initialiserInterface();
    if (!LecteurSendspin::commencer()) {
        Serial.println("Erreur : initialisation de la sortie audio impossible.");
    }
    Tiny.clearRGB();
    lv_timer_handler();
    initialiserWifi();
    FondEcran::commencer();
}

void loop()
{
    // Conserve la dernière mesure pour transmettre à LVGL le temps réellement écoulé.
    static uint32_t dernierTick = millis();
    const uint32_t maintenant = millis();
    lv_tick_inc(maintenant - dernierTick);
    dernierTick = maintenant;

    actualiserWifi();
    if (redemarrageDemande && millis() - debutRedemarrage >= 1500) ESP.restart();
    afficherSignalWifi();
    actualiserHeure();
    actualiserAlarmes();
    actualiserAudio();
    actualiserMesures();
    actualiserFond();
    PagesEcran::actualiser(alarmes.actives() != 0);
    lv_timer_handler();
    delay(5);
}

