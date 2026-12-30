#line 1 "/home/thierry/DEV/RadioReveil-ESP32-P4.Tiny/RadioReveil/src/PagesEcran.cpp"
#include "PagesEcran.h"

#include <WiFi.h>
#include <esp_heap_caps.h>

#include <vector>

#include "CamerasHA.h"
#include "LecteurSendspin.h"
#include "TexteEcran.h"

LV_FONT_DECLARE(police_meteo_48)

namespace {

enum class Page : uint8_t { Horloge, Menu, Radios, Cameras, Previsions };

// Retour à l'horloge sans appui : 1 minute ; 5 minutes pour regarder les caméras.
constexpr uint32_t INACTIVITE_PAGE_MS = 60000;
constexpr uint32_t INACTIVITE_CAMERAS_MS = 5 * 60000;
// Boutons de la barre : 160 x 64 pixels, faciles à toucher et laissant la place à la valise.
constexpr lv_coord_t LARGEUR_BOUTON_BARRE = 160;
constexpr lv_coord_t HAUTEUR_BOUTON_BARRE = 64;
// En dessous de 5 %, l'écran devient illisible.
constexpr int32_t LUMINOSITE_MIN = 5;
// Pas des boutons de volume des radios (1 à 20).
constexpr int PAS_VOLUME = 5;
constexpr uint32_t COULEUR_FOND = 0x101827;
constexpr uint32_t COULEUR_TEXTE = 0xF8FAFC;
constexpr uint32_t COULEUR_ACCENT = 0x83C5BE;
constexpr uint32_t COULEUR_BOUTON = 0x1F2937;

PagesEcran::Contexte contexte;
Page pageAffichee = Page::Horloge;
// Les appuis sont traités par actualiser() : on ne détruit pas une page depuis son bouton.
Page pageDemandee = Page::Horloge;
lv_obj_t *conteneur = nullptr;      // Page ouverte, détruite à sa fermeture.
lv_obj_t *etiquetteInfos = nullptr; // Informations du menu ou message des radios.
lv_obj_t *etiquetteAccesPortail = nullptr; // Adresse et code visibles dans le menu.
lv_obj_t *liste = nullptr;
std::vector<ResultatMA> radiosAffichees;
uint32_t revisionRadios = 0;
uint32_t revisionPrevisions = 0;
uint32_t dernierActualisation = 0;
String dernierDiagnostic;

// Mosaïque : une seule zone de 640 x 480 en PSRAM, découpée entre les vignettes.
uint16_t *mosaique = nullptr;
lv_img_dsc_t imagesCameras[NOMBRE_CAMERAS_MAX];
lv_obj_t *objetsImages[NOMBRE_CAMERAS_MAX];
lv_obj_t *etiquettesCameras[NOMBRE_CAMERAS_MAX];
String textesCameras[NOMBRE_CAMERAS_MAX];
String nomsCameras[NOMBRE_CAMERAS_MAX];
bool imageRecue[NOMBRE_CAMERAS_MAX];
uint8_t nombreCameras = 0;
String entitesCameras[NOMBRE_CAMERAS_MAX];
// Vue agrandie d'une caméra (à partir de 2) : elle a son propre tampon, pour que
// la mosaïque garde ses images au retour. -1 = mosaïque.
uint16_t *imagePleinEcran = nullptr;
lv_img_dsc_t descriptionPleinEcran;
lv_obj_t *vuePleinEcran = nullptr;
lv_obj_t *objetPleinEcran = nullptr;
lv_obj_t *etiquettePleinEcran = nullptr;
String textePleinEcran;
bool imagePleinRecue = false;
int8_t cameraAgrandie = -1;
int8_t cameraDemandee = -1;

lv_obj_t *creerTexte(lv_obj_t *parent, const char *texte, const lv_font_t *police, uint32_t couleur)
{
    lv_obj_t *etiquette = lv_label_create(parent);
    lv_obj_set_style_text_font(etiquette, police, LV_PART_MAIN);
    lv_obj_set_style_text_color(etiquette, lv_color_hex(couleur), LV_PART_MAIN);
    lv_label_set_text(etiquette, texte);
    return etiquette;
}

lv_obj_t *creerBouton(lv_obj_t *parent, const char *texte, lv_coord_t x, lv_coord_t y,
                      lv_coord_t largeur, lv_coord_t hauteur, lv_event_cb_t action,
                      intptr_t valeur = 0)
{
    lv_obj_t *bouton = lv_btn_create(parent);
    lv_obj_set_pos(bouton, x, y);
    lv_obj_set_size(bouton, largeur, hauteur);
    lv_obj_set_style_bg_color(bouton, lv_color_hex(COULEUR_BOUTON), LV_PART_MAIN);
    lv_obj_set_style_shadow_width(bouton, 0, LV_PART_MAIN);
    lv_obj_add_event_cb(bouton, action, LV_EVENT_CLICKED, reinterpret_cast<void *>(valeur));
    lv_obj_center(creerTexte(bouton, texte, &lv_font_montserrat_24, COULEUR_TEXTE));
    return bouton;
}

void demanderPage(lv_event_t *evenement)
{
    pageDemandee = static_cast<Page>(reinterpret_cast<intptr_t>(lv_event_get_user_data(evenement)));
}

void creerRetour()
{
    creerBouton(conteneur, LV_SYMBOL_LEFT " Retour", 8, 8, 140, 48, demanderPage,
                static_cast<intptr_t>(Page::Horloge));
}

void creerTitre(const char *texte)
{
    lv_obj_t *titre = creerTexte(conteneur, texte, &lv_font_montserrat_32, COULEUR_ACCENT);
    lv_obj_align(titre, LV_ALIGN_TOP_MID, 0, 14);
}

// --- Page Menu --------------------------------------------------------------

void reglerLuminosite(lv_event_t *evenement)
{
    const bool relache = lv_event_get_code(evenement) == LV_EVENT_RELEASED;
    contexte.definirLuminosite(lv_slider_get_value(lv_event_get_target(evenement)), relache);
}

void reglerVolume(lv_event_t *evenement)
{
    LecteurSendspin::definirVolume(lv_slider_get_value(lv_event_get_target(evenement)));
}

lv_obj_t *creerCurseur(const char *libelle, lv_coord_t y, int32_t minimum, int32_t valeur)
{
    lv_obj_t *etiquette = creerTexte(conteneur, libelle, &lv_font_montserrat_24, COULEUR_TEXTE);
    lv_obj_set_pos(etiquette, 24, y - 6);
    lv_obj_t *curseur = lv_slider_create(conteneur);
    lv_obj_set_pos(curseur, 220, y);
    lv_obj_set_size(curseur, 380, 20);
    lv_obj_set_ext_click_area(curseur, 16);
    lv_slider_set_range(curseur, minimum, 100);
    lv_slider_set_value(curseur, valeur, LV_ANIM_OFF);
    return curseur;
}

void actualiserInfosMenu()
{
    const EtatLecteurSendspin lecteur = LecteurSendspin::etat();
    const bool wifi = WiFi.status() == WL_CONNECTED;
    const ParametresHA &ha = contexte.integration->homeAssistant();
    String texte = "Wi-Fi : ";
    texte += wifi ? "connecte, " + WiFi.localIP().toString() : String("non connecte");
    texte += "\nHome Assistant : ";
    texte += ha.adresse.isEmpty() || ha.jeton.isEmpty() ? "non configure" : "configure";
    texte += "\nMusic Assistant : ";
    texte += lecteur.connecte ? "lecteur connecte" : "lecteur non connecte";
    texte += "\nFirmware 1.00 du 28 decembre 2026";
    lv_label_set_text(etiquetteInfos, texte.c_str());
    const String acces = contexte.informationsPortail();
    lv_label_set_text(etiquetteAccesPortail, acces.c_str());
}

void creerPageMenu()
{
    creerRetour();
    creerTitre("Menu");
    lv_obj_t *luminosite = creerCurseur("Luminosite", 100, LUMINOSITE_MIN, contexte.luminosite());
    lv_obj_add_event_cb(luminosite, reglerLuminosite, LV_EVENT_VALUE_CHANGED, nullptr);
    lv_obj_add_event_cb(luminosite, reglerLuminosite, LV_EVENT_RELEASED, nullptr);
    lv_obj_t *volume = creerCurseur("Volume", 160, 0, LecteurSendspin::volume());
    lv_obj_add_event_cb(volume, reglerVolume, LV_EVENT_VALUE_CHANGED, nullptr);
    etiquetteInfos = creerTexte(conteneur, "", &lv_font_montserrat_16, COULEUR_TEXTE);
    lv_obj_set_pos(etiquetteInfos, 24, 210);
    etiquetteAccesPortail = creerTexte(conteneur, "", &lv_font_montserrat_24, COULEUR_TEXTE);
    lv_obj_set_pos(etiquetteAccesPortail, 24, 315);
    actualiserInfosMenu();
}

// --- Page Radios ------------------------------------------------------------

void jouerRadio(lv_event_t *evenement)
{
    const size_t index = reinterpret_cast<uintptr_t>(lv_event_get_user_data(evenement));
    if (index >= radiosAffichees.size()) return;
    const EtatLecteurSendspin lecteur = LecteurSendspin::etat();
    String message = "Lecture : " + String(texteAscii(radiosAffichees[index].nom.c_str()).c_str());
    if (!lecteur.connecte) {
        message = "Lecteur non connecte a Music Assistant.";
    } else if (!contexte.musique->jouer(radiosAffichees[index].uri.c_str(), lecteur.identifiant)) {
        message = "Lecture impossible.";
    }
    lv_label_set_text(etiquetteInfos, message.c_str());
}

void arreterRadio(lv_event_t *)
{
    const bool demande = contexte.musique->arreter(LecteurSendspin::etat().identifiant);
    lv_label_set_text(etiquetteInfos, demande ? "Arret demande." : "Arret impossible.");
}

void changerVolume(lv_event_t *evenement)
{
    const int sens = reinterpret_cast<intptr_t>(lv_event_get_user_data(evenement));
    const int volume = constrain(LecteurSendspin::volume() + sens * PAS_VOLUME, 0, 100);
    LecteurSendspin::definirVolume(volume);
    lv_label_set_text_fmt(etiquetteInfos, "Volume : %d %%", volume);
}

void chargerRadios(lv_event_t *)
{
    if (!contexte.musique->listerRadios()) {
        lv_label_set_text(etiquetteInfos, contexte.musique->configuree()
            ? "Chargement impossible." : "Configurer Music Assistant dans le portail web.");
    }
}

void afficherRadios()
{
    const RadiosMA radios = contexte.musique->radios();
    if (radios.revision == revisionRadios) return;
    revisionRadios = radios.revision;
    radiosAffichees = radios.radios;
    lv_label_set_text(etiquetteInfos, radios.message.c_str());
    lv_obj_clean(liste);
    for (size_t i = 0; i < radiosAffichees.size(); ++i) {
        lv_obj_t *bouton = lv_list_add_btn(liste, LV_SYMBOL_AUDIO,
                                           texteAscii(radiosAffichees[i].nom.c_str()).c_str());
        lv_obj_set_style_pad_ver(bouton, 16, LV_PART_MAIN);
        // Des points plutôt qu'un défilement permanent, qui redessinerait sans cesse.
        lv_label_set_long_mode(lv_obj_get_child(bouton, 1), LV_LABEL_LONG_DOT);
        lv_obj_add_event_cb(bouton, jouerRadio, LV_EVENT_CLICKED, reinterpret_cast<void *>(i));
    }
}

void creerPageRadios()
{
    creerRetour();
    creerTitre("Radios");
    etiquetteInfos = creerTexte(conteneur, "", &lv_font_montserrat_16, COULEUR_TEXTE);
    lv_obj_set_pos(etiquetteInfos, 8, 66);
    lv_obj_set_width(etiquetteInfos, 540);
    lv_label_set_long_mode(etiquetteInfos, LV_LABEL_LONG_DOT);
    liste = lv_list_create(conteneur);
    lv_obj_set_pos(liste, 8, 92);
    lv_obj_set_size(liste, 540, 380);
    lv_obj_set_style_text_font(liste, &lv_font_montserrat_24, LV_PART_MAIN);
    // Colonne de droite au-dessus de la valise : actualiser, arrêter, volume.
    creerBouton(conteneur, LV_SYMBOL_REFRESH, 560, 92, 72, 68, chargerRadios);
    creerBouton(conteneur, LV_SYMBOL_STOP, 560, 168, 72, 68, arreterRadio);
    creerBouton(conteneur, LV_SYMBOL_VOLUME_MAX, 560, 244, 72, 68, changerVolume, 1);
    creerBouton(conteneur, LV_SYMBOL_VOLUME_MID, 560, 320, 72, 68, changerVolume, -1);
    dernierDiagnostic = contexte.musique->diagnostic();
    revisionRadios = 0;
    chargerRadios(nullptr);
}

// --- Page Caméras -----------------------------------------------------------

lv_obj_t *creerNomCamera(lv_obj_t *parent, const char *nom)
{
    lv_obj_t *etiquette = creerTexte(parent, nom, &lv_font_montserrat_16, COULEUR_TEXTE);
    lv_obj_set_style_bg_color(etiquette, lv_color_black(), LV_PART_MAIN);
    lv_obj_set_style_bg_opa(etiquette, LV_OPA_50, LV_PART_MAIN);
    return etiquette;
}

// Les appuis sont traités par actualiser(), comme pour les changements de page.
void choisirCamera(lv_event_t *evenement)
{
    cameraDemandee = reinterpret_cast<intptr_t>(lv_event_get_user_data(evenement));
}

// Affiche la mosaïque (-1) ou une seule caméra en plein écran.
void changerVueCamera(int8_t index)
{
    if (vuePleinEcran != nullptr) lv_obj_del(vuePleinEcran);
    vuePleinEcran = nullptr;
    cameraAgrandie = index;
    const ParametresHA &ha = contexte.integration->homeAssistant();
    ParametresHA choix = ha;
    for (uint8_t i = 0; i < NOMBRE_CAMERAS_MAX; ++i) {
        choix.cameras[i] = index < 0 ? entitesCameras[i] : String();
    }
    // Une seule caméra demandée : HA fournit alors une image 640 x 480.
    if (index >= 0) choix.cameras[0] = entitesCameras[index];
    CamerasHA::demarrer(choix);
    if (index < 0) return;

    // En attendant la première image, agrandit la dernière vignette reçue.
    const Vignette vignette = vignetteCamera(nombreCameras, index);
    const size_t pixels = static_cast<size_t>(vignette.largeur) * vignette.hauteur;
    ajusterImage(mosaique + index * pixels, vignette.largeur, vignette.hauteur, vignette.largeur,
                 imagePleinEcran, LARGEUR_MOSAIQUE, HAUTEUR_MOSAIQUE);
    imagePleinRecue = imageRecue[index];
    textePleinEcran = "";

    vuePleinEcran = lv_obj_create(conteneur);
    lv_obj_remove_style_all(vuePleinEcran);
    lv_obj_set_size(vuePleinEcran, LV_PCT(100), LV_PCT(100));
    // Capte les appuis : les vignettes cachées dessous ne doivent pas réagir.
    lv_obj_add_flag(vuePleinEcran, LV_OBJ_FLAG_CLICKABLE);
    lv_obj_clear_flag(vuePleinEcran, LV_OBJ_FLAG_SCROLLABLE);
    descriptionPleinEcran = {};
    descriptionPleinEcran.header.cf = LV_IMG_CF_TRUE_COLOR;
    descriptionPleinEcran.header.w = LARGEUR_MOSAIQUE;
    descriptionPleinEcran.header.h = HAUTEUR_MOSAIQUE;
    descriptionPleinEcran.data_size = LARGEUR_MOSAIQUE * HAUTEUR_MOSAIQUE * sizeof(uint16_t);
    descriptionPleinEcran.data = reinterpret_cast<const uint8_t *>(imagePleinEcran);
    lv_img_cache_invalidate_src(&descriptionPleinEcran);
    objetPleinEcran = lv_img_create(vuePleinEcran);
    lv_img_set_src(objetPleinEcran, &descriptionPleinEcran);
    etiquettePleinEcran = creerNomCamera(vuePleinEcran, nomsCameras[index].c_str());
    lv_obj_set_pos(etiquettePleinEcran, 6, HAUTEUR_MOSAIQUE - 24);
    creerBouton(vuePleinEcran, LV_SYMBOL_LEFT " Mosaique", 8, 8, 170, 48, choisirCamera, -1);
}

void creerPageCameras()
{
    cameraAgrandie = -1;
    cameraDemandee = -1;
    lv_obj_set_style_bg_color(conteneur, lv_color_black(), LV_PART_MAIN);
    const ParametresHA &ha = contexte.integration->homeAssistant();
    nombreCameras = 0;
    if (mosaique == nullptr) {
        mosaique = static_cast<uint16_t *>(heap_caps_malloc(
            LARGEUR_MOSAIQUE * HAUTEUR_MOSAIQUE * sizeof(uint16_t), MALLOC_CAP_SPIRAM));
    }
    if (mosaique != nullptr) nombreCameras = CamerasHA::demarrer(ha);
    if (nombreCameras == 0) {
        creerTitre("Cameras");
        lv_obj_t *message = creerTexte(conteneur,
            mosaique ? CamerasHA::erreur() : "Memoire insuffisante.",
            &lv_font_montserrat_24, COULEUR_TEXTE);
        lv_obj_set_width(message, 560);
        lv_obj_set_style_text_align(message, LV_TEXT_ALIGN_CENTER, LV_PART_MAIN);
        lv_obj_center(message);
        creerRetour();
        return;
    }
    memset(mosaique, 0, LARGEUR_MOSAIQUE * HAUTEUR_MOSAIQUE * sizeof(uint16_t));
    if (imagePleinEcran == nullptr) {
        imagePleinEcran = static_cast<uint16_t *>(heap_caps_malloc(
            LARGEUR_MOSAIQUE * HAUTEUR_MOSAIQUE * sizeof(uint16_t), MALLOC_CAP_SPIRAM));
    }
    uint8_t rang = 0;
    for (const String &camera : ha.cameras) {
        if (camera.isEmpty()) continue;
        entitesCameras[rang] = camera;
        nomsCameras[rang++] = camera.substring(strlen("camera."));
    }
    for (uint8_t i = rang; i < NOMBRE_CAMERAS_MAX; ++i) entitesCameras[i] = "";
    const size_t pixels = static_cast<size_t>(vignetteCamera(nombreCameras, 0).largeur) *
                          vignetteCamera(nombreCameras, 0).hauteur;
    for (uint8_t i = 0; i < nombreCameras; ++i) {
        const Vignette vignette = vignetteCamera(nombreCameras, i);
        lv_img_dsc_t &image = imagesCameras[i];
        image = {};
        image.header.cf = LV_IMG_CF_TRUE_COLOR;
        image.header.w = vignette.largeur;
        image.header.h = vignette.hauteur;
        image.data_size = pixels * sizeof(uint16_t);
        image.data = reinterpret_cast<const uint8_t *>(mosaique + i * pixels);
        objetsImages[i] = lv_img_create(conteneur);
        lv_img_set_src(objetsImages[i], &image);
        lv_obj_set_pos(objetsImages[i], vignette.x, vignette.y);
        // À partir de 2 caméras, un appui sur une image l'affiche en plein écran.
        if (nombreCameras >= 2 && imagePleinEcran != nullptr) {
            lv_obj_add_flag(objetsImages[i], LV_OBJ_FLAG_CLICKABLE);
            lv_obj_add_event_cb(objetsImages[i], choisirCamera, LV_EVENT_CLICKED,
                                reinterpret_cast<void *>(static_cast<intptr_t>(i)));
        }
        imageRecue[i] = false;
        textesCameras[i] = "";
    }
    for (uint8_t i = 0; i < nombreCameras; ++i) {
        const Vignette vignette = vignetteCamera(nombreCameras, i);
        etiquettesCameras[i] = creerNomCamera(conteneur, nomsCameras[i].c_str());
        lv_obj_set_pos(etiquettesCameras[i], vignette.x + 6, vignette.y + vignette.hauteur - 24);
    }
    creerRetour();
}

// Nom de la caméra, complété du message d'erreur ou de chargement.
void actualiserNomCamera(lv_obj_t *etiquette, String &affiche, const String &nom,
                         const String &message, bool recue)
{
    String texte = nom;
    // « Chargement... » disparaît dès la première image reçue.
    if (!message.isEmpty() && !(recue && message == "Chargement...")) texte += " : " + message;
    if (texte == affiche) return;
    affiche = texte;
    lv_label_set_text(etiquette, texte.c_str());
}

void actualiserCameras()
{
    if (nombreCameras == 0) return;
    if (cameraDemandee != cameraAgrandie) changerVueCamera(cameraDemandee);
    const bool agrandie = cameraAgrandie >= 0;
    uint8_t index = 0;
    if (CamerasHA::recupererImage(index, agrandie ? imagePleinEcran : mosaique)) {
        if (agrandie) {
            imagePleinRecue = true;
            lv_obj_invalidate(objetPleinEcran);
        } else {
            imageRecue[index] = true;
            lv_obj_invalidate(objetsImages[index]);
        }
    }
    static uint32_t derniereLecture = 0;
    if (millis() - derniereLecture < 500) return;
    derniereLecture = millis();
    if (agrandie) {
        actualiserNomCamera(etiquettePleinEcran, textePleinEcran, nomsCameras[cameraAgrandie],
                            CamerasHA::message(0), imagePleinRecue);
        return;
    }
    for (uint8_t i = 0; i < nombreCameras; ++i) {
        actualiserNomCamera(etiquettesCameras[i], textesCameras[i], nomsCameras[i],
                            CamerasHA::message(i), imageRecue[i]);
    }
}

// --- Page Prévisions --------------------------------------------------------

// Lignes des 6 jours : arrêtées avant la valise des vacances, en bas à droite.
constexpr lv_coord_t LARGEUR_LIGNE_PREVISION = 544;
constexpr lv_coord_t HAUTEUR_LIGNE_PREVISION = 64;

void afficherPrevisions()
{
    const PrevisionsEcranHA previsions = contexte.integration->previsions();
    if (previsions.revision == revisionPrevisions) return;
    revisionPrevisions = previsions.revision;
    lv_label_set_text(etiquetteInfos, previsions.message.c_str());
    lv_obj_clean(liste);
    static const char *const jours[] = {"Dim", "Lun", "Mar", "Mer", "Jeu", "Ven", "Sam"};
    const time_t maintenant = time(nullptr);
    tm local = {};
    localtime_r(&maintenant, &local);
    for (size_t i = 0; i < previsions.jours.size(); ++i) {
        const PrevisionJour &jour = previsions.jours[i];
        const lv_coord_t y = i * HAUTEUR_LIGNE_PREVISION;
        lv_obj_t *ligne = lv_obj_create(liste);
        lv_obj_remove_style_all(ligne);
        lv_obj_set_pos(ligne, 0, y);
        lv_obj_set_size(ligne, LARGEUR_LIGNE_PREVISION, HAUTEUR_LIGNE_PREVISION - 4);
        lv_obj_set_style_bg_color(ligne, lv_color_hex(COULEUR_BOUTON), LV_PART_MAIN);
        lv_obj_set_style_bg_opa(ligne, LV_OPA_COVER, LV_PART_MAIN);
        lv_obj_set_style_radius(ligne, 8, LV_PART_MAIN);
        lv_obj_clear_flag(ligne, LV_OBJ_FLAG_SCROLLABLE);

        lv_obj_t *nom = creerTexte(ligne, "", &lv_font_montserrat_24, COULEUR_TEXTE);
        const bool aujourdhui = jour.date == (local.tm_year + 1900) * 10000 +
                                             (local.tm_mon + 1) * 100 + local.tm_mday;
        if (aujourdhui) lv_label_set_text(nom, "Auj.");
        else lv_label_set_text_fmt(nom, "%s %d", jours[jour.jourSemaine],
                                   static_cast<int>(jour.date % 100));
        lv_obj_align(nom, LV_ALIGN_LEFT_MID, 12, 0);

        const char *symbole = symboleMeteoHA(jour.condition);
        lv_obj_t *icone = creerTexte(ligne, symbole,
                                     strcmp(symbole, "?") == 0 ? &lv_font_montserrat_48 : &police_meteo_48,
                                     COULEUR_ACCENT);
        lv_obj_align(icone, LV_ALIGN_LEFT_MID, 110, 0);

        lv_obj_t *libelle = creerTexte(ligne, libelleMeteoHA(jour.condition),
                                       &lv_font_montserrat_16, COULEUR_TEXTE);
        lv_obj_align(libelle, LV_ALIGN_LEFT_MID, 190, 0);

        // Minimum en bleu, maximum en orange.
        const float valeurs[] = {jour.mini, jour.maxi};
        for (uint8_t v = 0; v < 2; ++v) {
            char texte[16] = "--";
            if (!isnan(valeurs[v])) snprintf(texte, sizeof(texte), "%.0f\xC2\xB0", valeurs[v]);
            lv_obj_t *temperature = creerTexte(ligne, "", &lv_font_montserrat_24,
                                               v == 0 ? 0x93C5FD : 0xFBBF24);
            lv_label_set_text_fmt(temperature, "%s %s", v == 0 ? "min" : "max", texte);
            lv_obj_align(temperature, LV_ALIGN_LEFT_MID, v == 0 ? 320 : 430, 0);
        }
    }
}

void creerPagePrevisions()
{
    creerRetour();
    creerTitre("Previsions");
    etiquetteInfos = creerTexte(conteneur, "", &lv_font_montserrat_16, COULEUR_TEXTE);
    lv_obj_set_pos(etiquetteInfos, 8, 454);
    liste = lv_obj_create(conteneur);
    lv_obj_remove_style_all(liste);
    lv_obj_set_pos(liste, 8, 64);
    lv_obj_set_size(liste, LARGEUR_LIGNE_PREVISION,
                    NOMBRE_JOURS_PREVISION * HAUTEUR_LIGNE_PREVISION);
    contexte.integration->demanderPrevisions();
    // Force l'affichage immédiat des prévisions déjà en mémoire.
    revisionPrevisions = contexte.integration->previsions().revision - 1;
    afficherPrevisions();
}

// --- Navigation -------------------------------------------------------------

void changerPage(Page page)
{
    if (pageAffichee == Page::Cameras) CamerasHA::arreter();
    if (conteneur != nullptr) lv_obj_del(conteneur);
    conteneur = nullptr;
    etiquetteInfos = nullptr;
    etiquetteAccesPortail = nullptr;
    liste = nullptr;
    vuePleinEcran = nullptr; // Détruite avec la page.
    nombreCameras = 0;
    radiosAffichees.clear();
    pageAffichee = page;
    if (page == Page::Horloge) return;

    conteneur = lv_obj_create(lv_scr_act());
    lv_obj_remove_style_all(conteneur);
    lv_obj_set_size(conteneur, LV_PCT(100), LV_PCT(100));
    lv_obj_set_style_bg_color(conteneur, lv_color_hex(COULEUR_FOND), LV_PART_MAIN);
    lv_obj_set_style_bg_opa(conteneur, LV_OPA_COVER, LV_PART_MAIN);
    lv_obj_clear_flag(conteneur, LV_OBJ_FLAG_SCROLLABLE);
    // Capte les appuis pour qu'ils n'atteignent pas les boutons de l'horloge.
    lv_obj_add_flag(conteneur, LV_OBJ_FLAG_CLICKABLE);
    if (page == Page::Menu) creerPageMenu();
    else if (page == Page::Radios) creerPageRadios();
    else if (page == Page::Previsions) creerPagePrevisions();
    else creerPageCameras();
}

} // Espace de noms privé.

namespace PagesEcran {

void creer(lv_obj_t *horloge, const Contexte &reglages)
{
    contexte = reglages;
    const char *libelles[] = {LV_SYMBOL_LIST " Menu", LV_SYMBOL_AUDIO " Radios",
                              LV_SYMBOL_IMAGE " Cameras"};
    const Page pages[] = {Page::Menu, Page::Radios, Page::Cameras};
    for (uint8_t i = 0; i < 3; ++i) {
        creerBouton(horloge, libelles[i], 8 + i * (LARGEUR_BOUTON_BARRE + 12),
                    lv_disp_get_ver_res(nullptr) - HAUTEUR_BOUTON_BARRE - 6,
                    LARGEUR_BOUTON_BARRE, HAUTEUR_BOUTON_BARRE, demanderPage,
                    static_cast<intptr_t>(pages[i]));
    }
}

void associerMeteo(lv_obj_t *icone)
{
    lv_obj_add_flag(icone, LV_OBJ_FLAG_CLICKABLE);
    // Zone tactile élargie : l'icône « ? » est petite quand la météo est inconnue.
    lv_obj_set_ext_click_area(icone, 16);
    lv_obj_add_event_cb(icone, demanderPage, LV_EVENT_CLICKED,
                        reinterpret_cast<void *>(static_cast<intptr_t>(Page::Previsions)));
}

void actualiser(bool alarmeSonne)
{
    static bool alarmePrecedente = false;
    if (alarmeSonne && !alarmePrecedente) pageDemandee = Page::Horloge;
    alarmePrecedente = alarmeSonne;

    const uint32_t limite = pageAffichee == Page::Cameras ? INACTIVITE_CAMERAS_MS
                                                          : INACTIVITE_PAGE_MS;
    if (pageAffichee != Page::Horloge && lv_disp_get_inactive_time(nullptr) >= limite) {
        pageDemandee = Page::Horloge;
    }
    if (pageDemandee != pageAffichee) changerPage(pageDemandee);

    if (pageAffichee == Page::Cameras) {
        actualiserCameras();
        return;
    }
    if (millis() - dernierActualisation < 500) return;
    dernierActualisation = millis();
    if (pageAffichee == Page::Menu) {
        actualiserInfosMenu();
    } else if (pageAffichee == Page::Previsions) {
        contexte.integration->demanderPrevisions();
        afficherPrevisions();
    } else if (pageAffichee == Page::Radios) {
        afficherRadios();
        // Affiche le résultat des demandes de lecture ou d'arrêt.
        const String diagnostic = contexte.musique->diagnostic();
        if (diagnostic != dernierDiagnostic) {
            dernierDiagnostic = diagnostic;
            lv_label_set_text(etiquetteInfos, texteAscii(diagnostic.c_str()).c_str());
        }
    }
}

} // namespace PagesEcran
