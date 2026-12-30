#line 1 "/home/thierry/DEV/RadioReveil-ESP32-P4.Tiny/RadioReveil/src/Portail.cpp"
#include "Portail.h"
#include "EntitesHA.h"
#include "NomFondEcran.h"
#include "PortailOutils.h"

#include <WiFi.h>

namespace {

// Limite la mémoire utilisée par la page, même dans un environnement très dense.
constexpr int16_t NOMBRE_RESEAUX_MAX = 32;

bool hoteValide(const String &hote, const String &adresse)
{
    return adresse != "0.0.0.0" && (hote == adresse || hote == adresse + ":80");
}

void ajouterOnglet(String &page, const char *identifiant, const char *libelle, const String &actif)
{
    page += F("<a href='/?onglet=");
    page += identifiant;
    page += F("'");
    if (actif == identifiant) page += F(" aria-current='page'");
    page += F(">");
    page += libelle;
    page += F("</a>");
}

bool contientEntite(const std::vector<String> &entites, const String &valeur)
{
    for (const String &entite : entites) {
        if (entite == valeur) return true;
    }
    return false;
}

void ajouterSelectionEntite(String &page, const char *nom, const char *libelle,
                           const std::vector<String> &entites, const String &selection)
{
    page += F("<label>");
    page += libelle;
    page += F(" <select name='");
    page += nom;
    page += F("'><option value=''>Aucune</option>");
    if (!selection.isEmpty() && !contientEntite(entites, selection)) {
        page += F("<option selected value='");
        ajouterTexteHtml(page, selection);
        page += F("'>");
        ajouterTexteHtml(page, selection);
        page += F(" (absente de la liste)</option>");
    }
    for (const String &id : entites) {
        page += F("<option value='");
        ajouterTexteHtml(page, id);
        page += F("'");
        if (id == selection) page += F(" selected");
        page += F(">");
        ajouterTexteHtml(page, id);
        page += F("</option>");
    }
    page += F("</select></label><br>");
}

bool texteValide(const String &texte, size_t maximum, bool multiligne = false)
{
    if (texte.length() > maximum || texte.length() != strlen(texte.c_str())) return false;
    for (size_t i = 0; i < texte.length(); ++i) {
        const unsigned char c = static_cast<unsigned char>(texte[i]);
        if (c < 32 && !(multiligne && (c == '\r' || c == '\n'))) return false;
        if (c == 127) return false;
    }
    return true;
}

bool adresseHAValide(const String &adresse)
{
    if (adresse.isEmpty()) return true;
    if (!texteValide(adresse, 255) || !adresse.startsWith("https://")) return false;
    const int finHote = adresse.indexOf('/', 8);
    const String autorite = finHote < 0 ? adresse.substring(8) : adresse.substring(8, finHote);
    return !autorite.isEmpty() && adresse.indexOf(' ') < 0 && adresse.indexOf('@') < 0 &&
           adresse.indexOf('?') < 0 && adresse.indexOf('#') < 0 && adresse.indexOf('\\') < 0;
}

bool certificatValide(const String &certificat)
{
    return texteValide(certificat, 4096, true) &&
           (certificat.isEmpty() || (certificat.indexOf("-----BEGIN CERTIFICATE-----") >= 0 &&
                                     certificat.indexOf("-----END CERTIFICATE-----") >= 0));
}

bool entiteValide(const String &identifiant, const char *domaine)
{
    if (identifiant.isEmpty()) return true;
    if (!texteValide(identifiant, 255) || !identifiant.startsWith(domaine) ||
        identifiant.length() == strlen(domaine)) return false;
    for (size_t i = strlen(domaine); i < identifiant.length(); ++i) {
        const char c = identifiant[i];
        if (!(c >= 'a' && c <= 'z') && !(c >= '0' && c <= '9') && c != '_') return false;
    }
    return true;
}

} // Espace de noms privé.

void ajouterJeton(String &page, const String &jeton)
{
    page += F("<input type='hidden' name='jeton' value='");
    page += jeton;
    page += F("'>");
}

void ajouterTexteHtml(String &page, const String &texte)
{
    for (size_t i = 0; i < texte.length(); ++i) {
        switch (texte[i]) {
        case '&': page += F("&amp;"); break;
        case '<': page += F("&lt;"); break;
        case '>': page += F("&gt;"); break;
        case '\'': page += F("&#39;"); break;
        case '"': page += F("&quot;"); break;
        case '\n': page += F("&#10;"); break;
        case '\r': page += F("&#13;"); break;
        case '\t': page += F("&#9;"); break;
        default: page += texte[i]; break;
        }
    }
}

Portail::Portail(Alarmes &alarmes, IntegrationHA &integration, MusiqueMA &musique,
                 EnregistrerWifi wifi, EnregistrerAlarme alarme,
                 LireEtatWifi etatWifi, LireHeureLocale heureLocale, EffacerConfiguration effacer,
                 DefinirVacances vacances, LireModeDebug lireDebug, DefinirModeDebug definirDebug,
                 LireUrlFond lireUrlFond, DefinirUrlFond definirUrlFond)
    : serveur_(80), alarmes_(alarmes), integration_(integration), musique_(musique),
      enregistrerWifi_(wifi), enregistrerAlarme_(alarme),
      lireEtatWifi_(etatWifi), lireHeureLocale_(heureLocale), effacerConfiguration_(effacer),
      definirVacances_(vacances), lireModeDebug_(lireDebug), definirModeDebug_(definirDebug),
      lireUrlFond_(lireUrlFond), definirUrlFond_(definirUrlFond)
{
}

void Portail::commencer(const char *motDePasse, const char *jeton)
{
    motDePasse_ = motDePasse;
    jeton_ = jeton;
    serveur_.on("/", HTTP_GET, [this]() { afficherAccueil(); });
    serveur_.on("/wifi-etat", HTTP_GET, [this]() { afficherEtatWifi(); });
    serveur_.on("/recherche", HTTP_POST, [this]() { rechercherReseaux(); });
    serveur_.on("/ha-recherche", HTTP_POST, [this]() { rechercherEntites(); });
    serveur_.on("/ha", HTTP_POST, [this]() { modifierHA(); });
    serveur_.on("/mqtt", HTTP_POST, [this]() { modifierMQTT(); });
    serveur_.on("/wifi", HTTP_POST, [this]() { modifierWifi(); });
    serveur_.on("/alarme", HTTP_POST, [this]() { modifierAlarme(); });
    serveur_.on("/commande", HTTP_POST, [this]() { commanderAlarme(); });
    serveur_.on("/effacer", HTTP_POST, [this]() { effacerReglages(); });
    serveur_.on("/vacances", HTTP_POST, [this]() { modifierVacances(); });
    serveur_.on("/debug", HTTP_POST, [this]() { modifierDebug(); });
    serveur_.on("/fond", HTTP_POST, [this]() { modifierFond(); });
    serveur_.on("/ma", HTTP_POST, [this]() { modifierMA(); });
    serveur_.on("/ma-recherche", HTTP_POST, [this]() { rechercherMusique(); });
    serveur_.on("/ma-alarme", HTTP_POST, [this]() { modifierMusiqueAlarme(); });
    serveur_.on("/ma-test", HTTP_POST, [this]() { commanderLecteur(false); });
    serveur_.on("/ma-appairage", HTTP_POST, [this]() { commanderLecteur(true); });
    serveur_.onNotFound([this]() { serveur_.send(404, "text/plain", "Page inconnue"); });
    serveur_.begin();
}

void Portail::actualiser()
{
    serveur_.handleClient();
}

bool Portail::autoriser(bool modification)
{
    const String hote = serveur_.hostHeader();
    if (!hoteValide(hote, WiFi.softAPIP().toString()) &&
        !hoteValide(hote, WiFi.localIP().toString())) {
        serveur_.send(400, "text/plain", "Adresse invalide");
        return false;
    }
    if (!serveur_.authenticate("admin", motDePasse_.c_str())) {
        serveur_.requestAuthentication(BASIC_AUTH, "RadioReveil");
        return false;
    }
    if (modification && (!serveur_.hasArg("jeton") || serveur_.arg("jeton") != jeton_)) {
        serveur_.send(403, "text/plain", "Requete refusee");
        return false;
    }
    return true;
}

bool Portail::lireNombre(const char *nom, unsigned maximum, unsigned &valeur)
{
    if (!serveur_.hasArg(nom)) {
        return false;
    }
    const String texte = serveur_.arg(nom);
    if (texte.isEmpty() || texte.length() > 5) {
        return false;
    }
    valeur = 0;
    for (size_t i = 0; i < texte.length(); ++i) {
        if (texte[i] < '0' || texte[i] > '9') {
            return false;
        }
        valeur = valeur * 10 + static_cast<unsigned>(texte[i] - '0');
    }
    return valeur <= maximum;
}

void Portail::afficherAccueil()
{
    if (!autoriser(false)) {
        return;
    }

    const String onglet = serveur_.hasArg("onglet") ? serveur_.arg("onglet") : "alarmes";
    if (onglet != "alarmes" && onglet != "wifi" && onglet != "ha" &&
        onglet != "mqtt" && onglet != "musique" && onglet != "systeme") {
        serveur_.send(404, "text/plain", "Onglet inconnu");
        return;
    }
    if (onglet == "wifi" && !rechercheInitialisee_) {
        rechercheInitialisee_ = true;
        WiFi.scanNetworks(true);
    }
    const int16_t nombreReseaux = WiFi.scanComplete();
    const EntitesHA entites = onglet == "ha" ? integration_.entites() : EntitesHA{};
    const RechercheMA musiques = onglet == "musique" ? musique_.recherche() : RechercheMA{};
    size_t capacitePage = 16000;
    // Chaque résultat est répété dans les huit listes de choix.
    for (const ResultatMA &resultat : musiques.resultats) {
        capacitePage += (resultat.uri.size() + resultat.nom.size()) * 10 + 512;
    }
    for (const String &id : entites.capteurs) capacitePage += id.length() * 4 + 80;
    for (const String &id : entites.meteo) capacitePage += id.length() * 2 + 40;
    // Chaque caméra est répétée dans les quatre listes de choix.
    for (const String &id : entites.cameras) capacitePage += (id.length() * 2 + 40) * NOMBRE_CAMERAS_MAX;
    String page;
    if (!page.reserve(capacitePage)) {
        serveur_.send(503, "text/plain", "Memoire insuffisante pour le portail");
        return;
    }
    page += F("<!doctype html><html lang='fr'><head><meta charset='utf-8'>"
              "<meta name='viewport' content='width=device-width,initial-scale=1'>");
    if ((onglet == "wifi" && nombreReseaux == WIFI_SCAN_RUNNING) ||
        (onglet == "ha" && entites.enCours) || (onglet == "musique" && musiques.enCours)) {
        page += F("<meta http-equiv='refresh' content='3'>");
    }
    page += F("<title>Radio-reveil</title><style>"
              "*{box-sizing:border-box}body{font-family:system-ui,-apple-system,sans-serif;"
              "max-width:56rem;margin:auto;padding:1rem;color:#212529;background:#f4f6f9;line-height:1.5}"
              "h1{color:#123d53}h2{margin-top:1.4rem}fieldset{margin:1rem 0;padding:1rem;"
              "background:#fff;border:1px solid #dee2e6;border-radius:.5rem}legend{font-weight:600}"
              "label{display:inline-block;margin:.35rem}input:not([type=checkbox]),select,textarea{"
              "padding:.5rem;border:1px solid #adb5bd;border-radius:.375rem;background:#fff;"
              "font:inherit;max-width:100%}input[type=number]{width:5.5rem}"
              "input[type=checkbox]{accent-color:#0d6efd;width:1rem;height:1rem}"
              "textarea{display:block;width:100%;max-width:45rem}"
              "nav{display:flex;flex-wrap:wrap;gap:.4rem;border-bottom:1px solid #ccd4dc;padding-bottom:.6rem}"
              "nav a{padding:.55rem .8rem;border-radius:.375rem;color:#0d6efd;text-decoration:none}"
              "nav a:hover{background:#e2ebf5}nav a[aria-current=page]{background:#0d6efd;color:white}"
              "button{padding:.55rem .85rem;margin:.25rem;border:1px solid #0d6efd;"
              "border-radius:.375rem;background:#0d6efd;color:white;font:inherit;cursor:pointer}"
              "button:hover{background:#0b5ed7}a{color:#0d6efd}"
              ".champ-jeton{display:inline-flex;align-items:center;max-width:100%}"
              ".champ-jeton button{display:inline-flex;align-items:center;justify-content:center;"
              "padding:.45rem}.champ-jeton svg{width:1.4rem;height:1.4rem}"
              ".champ-jeton button[hidden]{display:none}"
              "@media(max-width:35rem){body{padding:.7rem}label{max-width:100%}"
              "select,input:not([type=checkbox]){max-width:100%}}"
              "</style></head><body><h1>Radio-reveil</h1>"
              "<p>Connexion locale non chiffree : utiliser un reseau de confiance.</p>"
              "<nav aria-label='Rubriques'>");
    ajouterOnglet(page, "alarmes", "Alarmes", onglet);
    ajouterOnglet(page, "wifi", "Wi-Fi", onglet);
    ajouterOnglet(page, "ha", "Home Assistant", onglet);
    ajouterOnglet(page, "mqtt", "MQTT", onglet);
    ajouterOnglet(page, "musique", "Musique", onglet);
    ajouterOnglet(page, "systeme", "Systeme", onglet);
    page += F("</nav>");
    // Le bandeau et le bouton de sortie sont visibles depuis tous les onglets ;
    // l'activation est proposee dans l'onglet Alarmes.
    const bool vacances = alarmes_.vacances();
    if (vacances || onglet == "alarmes") {
        page += F("<form method='post' action='/vacances'>");
        ajouterJeton(page, jeton_);
        if (vacances) {
            page += F("<p role='status' style='color:#b00020'><strong>Mode vacances actif : "
                      "aucune alarme ne sonnera.</strong></p>"
                      "<button name='actif' value='0'>Desactiver le mode vacances</button></form>");
        } else {
            page += F("<button name='actif' value='1'>Activer le mode vacances</button></form>");
        }
    }
    if (onglet == "musique") {
        ajouterOngletMusique(page, musiques);
    } else if (onglet == "wifi") {
    page += F("<h2>Wi-Fi</h2>");
    switch (lireEtatWifi_()) {
    case EtatConnexionPortail::Connecte:
        page += F("<p>Connecte au reseau : <strong>");
        ajouterTexteHtml(page, WiFi.SSID());
        page += F("</strong></p>");
        break;
    case EtatConnexionPortail::Connexion:
        page += F("<p>Connexion au reseau en cours.</p>");
        break;
    case EtatConnexionPortail::Echec:
        page += F("<p>Derniere tentative de connexion echouee ; nouveaux essais en cours.</p>");
        break;
    case EtatConnexionPortail::NonConfigure:
        page += F("<p>Aucun reseau configure.</p>");
        break;
    case EtatConnexionPortail::Erreur:
        page += F("<p>Erreur d'initialisation du Wi-Fi.</p>");
        break;
    }
    page += F("<form method='post' action='/recherche'>");
    ajouterJeton(page, jeton_);
    page += F("<button>Rechercher les reseaux</button></form>");
    if (nombreReseaux == WIFI_SCAN_RUNNING) {
        page += F("<p>Recherche des reseaux en cours ; la page va se recharger.</p>");
    } else if (nombreReseaux == WIFI_SCAN_FAILED) {
        page += F("<p>Recherche impossible. Reessayer lorsque la connexion Wi-Fi est stable.</p>");
    } else if (nombreReseaux == 0) {
        page += F("<p>Aucun reseau visible. Relancer la recherche.</p>");
    } else if (nombreReseaux > NOMBRE_RESEAUX_MAX) {
        page += F("<p>Seuls les 32 premiers reseaux detectes sont affiches.</p>");
    }
    page += F("<form method='post' action='/wifi'>");
    ajouterJeton(page, jeton_);
    page += F("<label>Nom du reseau <select name='ssid' required>"
              "<option value=''>Selectionner un reseau</option>");
    for (int16_t i = 0; i < nombreReseaux && i < NOMBRE_RESEAUX_MAX; ++i) {
        const String ssid = WiFi.SSID(static_cast<uint8_t>(i));
        if (ssid.isEmpty()) continue;
        page += F("<option value='");
        ajouterTexteHtml(page, ssid);
        page += F("'>");
        ajouterTexteHtml(page, ssid);
        page += F("</option>");
    }
    page += F("</select></label>"
              "<label>Cle <input name='cle' type='password' maxlength='63'></label>"
              "<p>Laisser la cle vide pour un reseau ouvert.</p>"
              "<button>Enregistrer et connecter</button></form>");
    } else if (onglet == "alarmes") {
    page += F("<h2>Alarmes</h2>"
              "<p>La musique de chaque alarme se choisit dans l'onglet Musique. "
              "L'heure doit avoir ete synchronisee.</p>");
    const char *jours[] = {"Dim", "Lun", "Mar", "Mer", "Jeu", "Ven", "Sam"};
    tm heureLocale = {};
    const bool heureDisponible = lireHeureLocale_(heureLocale);
    char texte[32];
    if (heureDisponible && heureLocale.tm_wday >= 0 && heureLocale.tm_wday < 7 &&
        strftime(texte, sizeof(texte), "%d/%m/%Y %H:%M:%S", &heureLocale) != 0) {
        page += F("<p>Horloge synchronisee : ");
        page += jours[heureLocale.tm_wday];
        page += F(" ");
        page += texte;
        page += F("</p>");
    } else {
        page += F("<p>Horloge non synchronisee ou indisponible : les alarmes ne se declenchent pas.</p>");
    }
    for (uint8_t i = 0; i < NOMBRE_ALARMES; ++i) {
        const ConfigurationAlarme &alarme = alarmes_.configuration(i);
        page += F("<fieldset><legend>Alarme ");
        page += String(i + 1);
        page += F("</legend>");
        if (!alarme.active) {
            page += F("<p>Alarme desactivee ; la reactiver pour permettre un nouveau declenchement.</p>");
        } else if (heureDisponible) {
            const int32_t jour = (heureLocale.tm_year + 1900) * 1000 + heureLocale.tm_yday;
            if (alarmes_.dernierJour(i) == jour) {
                page += F("<p>Declenchement deja memorise aujourd'hui.</p>");
            } else {
                page += F("<p>Aucun declenchement memorise aujourd'hui.</p>");
            }
        }
        if ((alarmes_.actives() & (1U << i)) != 0) {
            page += F("<p><strong>Alarme en cours</strong></p><form method='post' action='/commande'>");
            ajouterJeton(page, jeton_);
            page += F("<input type='hidden' name='index' value='");
            page += String(i);
            page += F("'><button name='action' value='arreter'>Arreter</button> "
                      "<button name='action' value='reporter'>Reporter</button></form>");
        }
        page += F("<form method='post' action='/alarme'>");
        ajouterJeton(page, jeton_);
        page += F("<input type='hidden' name='index' value='");
        page += String(i);
        page += F("'><label><input type='checkbox' name='active' value='1'");
        if (alarme.active) page += F(" checked");
        page += F("> Active</label><br><label>Heure <input type='number' name='heure' min='0' max='23' required value='");
        page += String(alarme.heure);
        page += F("'></label><label>Minute <input type='number' name='minute' min='0' max='59' required value='");
        page += String(alarme.minute);
        page += F("'></label><label>Report (min) <input type='number' name='report' min='1' max='120' required value='");
        page += String(alarme.reportMinutes);
        page += F("'></label><br>");
        for (uint8_t jour = 0; jour < 7; ++jour) {
            page += F("<label><input type='checkbox' name='j");
            page += String(jour);
            page += F("' value='1'");
            if ((alarme.jours & (1U << jour)) != 0) page += F(" checked");
            page += F(">");
            page += jours[jour];
            page += F("</label>");
        }
        page += F("<br><button>Enregistrer</button></form></fieldset>");
    }
    } else if (onglet == "ha") {
        const ParametresHA &ha = integration_.homeAssistant();
        const MesuresEcranHA mesures = integration_.mesures();
        page += F("<h2>Home Assistant</h2><p>HTTPS avec verification du certificat CA. "
                  "Les temperatures et la meteo selectionnees sont actualisees toutes les 5 minutes. "
                  "Les dernieres valeurs restent disponibles au maximum 10 minutes.</p><p>");
        ajouterTexteHtml(page, mesures.diagnostic);
        page += F("</p><form method='post' action='/ha'>");
        ajouterJeton(page, jeton_);
        page += F("<label>Adresse HTTPS <input name='adresse' type='url' maxlength='255' value='");
        ajouterTexteHtml(page, ha.adresse);
        page += F("'></label><br><label for='jeton-ha'>Jeton longue duree</label> "
                  "<span class='champ-jeton'><input id='jeton-ha' type='password' name='jeton_ha' "
                  "maxlength='2048' autocomplete='off' placeholder='");
        page += ha.jeton.isEmpty() ? F("Saisir un jeton") : F("Jeton enregistre");
        page += F("' value='");
        ajouterTexteHtml(page, ha.jeton);
        page += F("'><button id='visibilite-jeton' type='button' hidden "
                  "aria-label='Afficher le jeton' aria-pressed='false' title='Afficher le jeton'>"
                  "<svg viewBox='0 0 24 24' fill='none' stroke='currentColor' stroke-width='2' aria-hidden='true'>"
                  "<path d='M2 12s3.5-6 10-6 10 6 10 6-3.5 6-10 6S2 12 2 12z'/>"
                  "<circle cx='12' cy='12' r='3'/></svg></button></span>");
        page += ha.jeton.isEmpty() ? F("<p>Aucun jeton enregistre.</p>") :
                                    F("<p><strong style='color:#b00020'>Jeton enregistre</strong> ; "
                                      "laisser vide pour le conserver.</p>"
                                      "<p>Le jeton est masque mais transmis au navigateur sans chiffrement. "
                                      "Utiliser uniquement un reseau de confiance.</p>");
        page += F("<label><input type='checkbox' name='effacer_jeton'> Effacer le jeton</label>"
                  "<p>Certificat CA HTTPS (PEM) facultatif : sans certificat personnalise, "
                  "la carte verifie le serveur avec ses autorites publiques integrees. "
                  "La carte doit avoir l'heure synchronisee.</p>"
                  "<p>Pour une autorite privee, obtenir son certificat racine PEM aupres de son administrateur. "
                  "Pour une autorite publique, utiliser son site officiel, par exemple "
                  "<a href='https://letsencrypt.org/certificates/' rel='noreferrer'>les certificats Let's Encrypt</a>. "
                  "Copier le certificat, jamais une cle privee. Laisser vide pour conserver le certificat personnalise existant.</p>"
                  "<textarea name='ca_ha' rows='4' maxlength='4096'></textarea>");
        page += ha.certificat.isEmpty() ? F("<p>Autorites publiques integrees utilisees.</p>") :
                                          F("<p>Certificat CA enregistre.</p>");
        page += F("<label><input type='checkbox' name='effacer_ca'> Effacer le certificat personnalise et utiliser les autorites integrees</label>");
        if (entites.disponible && !entites.enCours) {
            page += F("<p>Selectionner les entites recuperees depuis HA :</p>");
            ajouterSelectionEntite(page, "chambre", "Temperature chambre", entites.capteurs, ha.temperatureChambre);
            ajouterSelectionEntite(page, "jardin", "Temperature jardin", entites.capteurs, ha.temperatureJardin);
            ajouterSelectionEntite(page, "meteo", "Meteo", entites.meteo, ha.meteo);
            page += F("<p>Cameras affichees sur l'ecran (une seule : plein ecran ; "
                      "plusieurs : mosaique) :</p>");
            for (uint8_t i = 0; i < NOMBRE_CAMERAS_MAX; ++i) {
                const String nom = "camera" + String(i + 1);
                const String libelle = "Camera " + String(i + 1);
                ajouterSelectionEntite(page, nom.c_str(), libelle.c_str(), entites.cameras, ha.cameras[i]);
            }
        } else {
            page += F("<p>Les listes de capteurs, de meteo et de cameras apparaitront apres une recherche HA reussie. "
                      "Les selections enregistrees restent conservees.</p>");
        }
        page += F("<br><button>Enregistrer Home Assistant</button></form>"
                  "<p>Enregistrer l'adresse et le jeton avant la recherche. "
                  "Les listes devront etre rechargees apres un redemarrage.</p>"
                  "<form method='post' action='/ha-recherche'>");
        ajouterJeton(page, jeton_);
        page += F("<label>Filtrer les identifiants des capteurs <input name='filtre' maxlength='64' value='");
        ajouterTexteHtml(page, entites.filtre);
        page += F("'></label><button>Rechercher les entites HA</button></form>"
                  "<p>Laisser le filtre vide pour afficher tous les capteurs. "
                  "La recherche ignore les majuscules et minuscules.</p><p>");
        ajouterTexteHtml(page, entites.message);
        page += F("</p>");
        if (entites.disponible && !entites.enCours && entites.totalCapteursCorrespondants == 0) {
            page += F("<p>Aucun capteur ne correspond au filtre.</p>");
        } else if (entites.disponible && !entites.enCours) {
            page += F("<p>Capteurs ");
            page += String(entites.debutCapteurs + 1);
            page += F(" a ");
            page += String(entites.debutCapteurs + entites.capteurs.size());
            page += F(" sur ");
            page += String(entites.totalCapteursCorrespondants);
            if (!entites.filtre.isEmpty()) {
                page += F(" correspondant au filtre (");
                page += String(entites.totalCapteurs);
                page += F(" au total)");
            }
            page += F(". Enregistrer les selections avant de changer de page.</p>");
            if (entites.debutCapteurs > 0) {
                page += F("<form method='post' action='/ha-recherche'>");
                ajouterJeton(page, jeton_);
                page += F("<input type='hidden' name='debut' value='");
                page += String(entites.debutCapteurs >= NOMBRE_CAPTEURS_PAR_PAGE
                                   ? entites.debutCapteurs - NOMBRE_CAPTEURS_PAR_PAGE : 0);
                page += F("'><input type='hidden' name='filtre' value='");
                ajouterTexteHtml(page, entites.filtre);
                page += F("'><button>Capteurs precedents</button></form>");
            }
            if (entites.debutCapteurs + entites.capteurs.size() < entites.totalCapteursCorrespondants) {
                page += F("<form method='post' action='/ha-recherche'>");
                ajouterJeton(page, jeton_);
                page += F("<input type='hidden' name='debut' value='");
                page += String(entites.debutCapteurs + entites.capteurs.size());
                page += F("'><input type='hidden' name='filtre' value='");
                ajouterTexteHtml(page, entites.filtre);
                page += F("'><button>Capteurs suivants</button></form>");
            }
        }
    } else if (onglet == "mqtt") {
        const ParametresMQTT &mqtt = integration_.mqtt();
        page += F("<h2>MQTT</h2><p>Configuration enregistree uniquement : la connexion MQTT "
                  "n'est pas encore implementee. Ports habituels : 1883 pour MQTT, "
                  "8883 pour MQTTS ; le port reste modifiable.</p><form method='post' action='/mqtt'>");
        ajouterJeton(page, jeton_);
        page += F("<label>Serveur <input name='serveur' maxlength='253' value='");
        ajouterTexteHtml(page, mqtt.serveur);
        page += F("'></label><label>Port <input type='number' name='port' min='1' max='65535' required value='");
        page += String(mqtt.port);
        page += F("'></label><label>Protocole <select name='protocole'><option value='mqtt'");
        if (!mqtt.tls) page += F(" selected");
        page += F(">MQTT</option><option value='mqtts'");
        if (mqtt.tls) page += F(" selected");
        page += F(">MQTTS</option></select></label><br><label>Utilisateur <input name='utilisateur' maxlength='255' value='");
        ajouterTexteHtml(page, mqtt.utilisateur);
        page += F("'></label><label>Mot de passe <input type='password' name='motdepasse' maxlength='1024' autocomplete='new-password'></label>");
        page += mqtt.motDePasse.isEmpty() ? F("<p>Aucun mot de passe enregistre.</p>") :
                                           F("<p>Mot de passe enregistre ; laisser vide pour le conserver.</p>");
        page += F("<label><input type='checkbox' name='effacer_mdp'> Effacer le mot de passe</label>"
                  "<p>Certificat CA MQTTS (PEM), laisser vide pour le conserver.</p>"
                  "<textarea name='ca_mqtt' rows='4' maxlength='4096'></textarea>");
        page += mqtt.certificat.isEmpty() ? F("<p>Aucun certificat CA enregistre.</p>") :
                                            F("<p>Certificat CA enregistre.</p>");
        page += F("<label><input type='checkbox' name='effacer_ca'> Effacer le certificat CA</label>"
                  "<br><button>Enregistrer MQTT</button></form>");
    } else {
        page += F("<h2>Systeme</h2><p>Firmware : 1.00 du 28 decembre 2026</p>"
                  "<p>Modele : ESP32-P4 / WT9932P4C61-TINY</p><p>Version ESP-IDF : ");
        ajouterTexteHtml(page, ESP.getSdkVersion());
        page += F("</p><p>CPU : "); page += String(ESP.getCpuFreqMHz());
        page += F(" MHz</p><p>Memoire interne libre / totale : "); page += String(ESP.getFreeHeap());
        page += F(" / "); page += String(ESP.getHeapSize());
        page += F(" octets</p><p>PSRAM libre / totale : "); page += String(ESP.getFreePsram());
        page += F(" / "); page += String(ESP.getPsramSize());
        page += F(" octets</p><p>Flash : "); page += String(ESP.getFlashChipSize());
        page += F(" octets</p><p>Signal Wi-Fi : ");
        if (WiFi.status() == WL_CONNECTED) {
            const int signal = WiFi.RSSI();
            if (signal < 0 && signal >= -127) {
                page += String(signal);
                page += F(" dBm");
            } else {
                page += F("indisponible");
            }
        } else {
            page += F("non connecte");
        }
        page += F("</p><p>Temps depuis demarrage : "); page += String(millis() / 1000);
        page += F(" secondes (compteur remis a zero apres debordement).</p>"
                  "<fieldset><legend>Mode DEBUG</legend>"
                  "<p>Affiche les secondes ainsi que l'adresse et le mot de passe du portail sur l'horloge. "
                  "Ils restent toujours visibles dans le menu tactile.</p>"
                  "<form method='post' action='/debug'>");
        ajouterJeton(page, jeton_);
        page += F("<label>Mode DEBUG <select name='actif'><option value='0'");
        if (!lireModeDebug_()) page += F(" selected");
        page += F(">Desactive</option><option value='1'");
        if (lireModeDebug_()) page += F(" selected");
        page += F(">Active</option></select></label><button>Enregistrer</button></form></fieldset>"
                  "<fieldset><legend>Fond d'ecran meteo</legend>"
                  "<p>URL prioritaire sur la carte SD. Soit un dossier contenant des images nommees "
                  "comme la meteo (sunny.jpg, rainy.jpg..., inconnu.jpg), soit une seule image "
                  "(adresse terminee par .jpg). Relue toutes les 10 minutes. Vide : carte SD seule.</p>"
                  "<p>Exemple avec Home Assistant (fichiers dans config/www/fonds) : "
                  "https://homeassistant.local:8123/local/fonds</p>"
                  "<form method='post' action='/fond'>");
        ajouterJeton(page, jeton_);
        page += F("<label>URL <input type='url' name='url' maxlength='200' value='");
        ajouterTexteHtml(page, lireUrlFond_());
        page += F("'></label><button>Enregistrer</button></form></fieldset>"
                  "<fieldset><legend>Effacer une configuration</legend>"
                  "<p>Chaque action redemarre le reveil et interrompt toute alarme ou tout report en cours. "
                  "Un effacement est irreversible.</p>"
                  "<p>Wi-Fi : la carte oublie le reseau et ouvre son point d'acces de secours. "
                  "Reconnectez-vous avec le nouveau code affiche sur l'ecran.</p>"
                  "<p>Home Assistant et MQTT : les adresses, identifiants, certificats et selections sont effaces.</p>"
                  "<p>Alarmes : les huit alarmes et leurs musiques sont desactivees et effacees.</p>"
                  "<p>Music Assistant : adresse, jeton, musiques des alarmes et appairage sont effaces.</p>"
                  "<form method='post' action='/effacer'>");
        ajouterJeton(page, jeton_);
        page += F("<label for='configuration-effacer'>Configuration a effacer</label>"
                  "<select id='configuration-effacer' name='cible' required>"
                  "<option value=''>Selectionner</option>"
                  "<option value='wifi'>Wi-Fi</option>"
                  "<option value='ha-mqtt'>Home Assistant et MQTT</option>"
                  "<option value='alarmes'>Toutes les alarmes</option>"
                  "<option value='ma'>Music Assistant</option></select>"
                  "<br><label><input type='checkbox' name='confirmation' value='oui' required> "
                  "Je confirme l'effacement et le redemarrage</label>"
                  "<br><button>Effacer la configuration selectionnee</button></form></fieldset>");
    }
    if (onglet == "ha") {
        page += F("<script nonce='");
        page += jeton_;
        page += F("'>const champ=document.getElementById('jeton-ha');"
                  "const bouton=document.getElementById('visibilite-jeton');"
                  "bouton.hidden=false;"
                  "bouton.addEventListener('click',function(){"
                  "const visible=champ.type==='password';"
                  "champ.type=visible?'text':'password';"
                  "const libelle=visible?'Masquer le jeton':'Afficher le jeton';"
                  "bouton.setAttribute('aria-label',libelle);bouton.title=libelle;"
                  "bouton.setAttribute('aria-pressed',String(visible));});</script>");
    }
    page += F("</body></html>");
    serveur_.sendHeader("Cache-Control", "no-store");
    serveur_.sendHeader("Content-Security-Policy",
                        String("default-src 'none'; style-src 'unsafe-inline'; script-src 'nonce-") + jeton_ +
                        "'; form-action 'self'; base-uri 'none'");
    serveur_.sendHeader("X-Content-Type-Options", "nosniff");
    serveur_.send(200, "text/html; charset=utf-8", page);
}

void Portail::effacerReglages()
{
    if (!autoriser(true)) return;
    if (!serveur_.hasArg("confirmation") || serveur_.arg("confirmation") != "oui") {
        serveur_.send(400, "text/plain; charset=utf-8", "Confirmation de l'effacement requise.");
        return;
    }
    const String cible = serveur_.arg("cible");
    ConfigurationAEffacer choix;
    if (cible == "wifi") choix = ConfigurationAEffacer::Wifi;
    else if (cible == "ha-mqtt") choix = ConfigurationAEffacer::HomeAssistantEtMqtt;
    else if (cible == "alarmes") choix = ConfigurationAEffacer::Alarmes;
    else if (cible == "ma") choix = ConfigurationAEffacer::MusicAssistant;
    else {
        serveur_.send(400, "text/plain; charset=utf-8", "Configuration a effacer invalide.");
        return;
    }
    const bool resultat = effacerConfiguration_(choix);
    serveur_.sendHeader("Cache-Control", "no-store");
    if (resultat) {
        serveur_.send(200, "text/plain; charset=utf-8",
                      "Configuration effacee. Le reveil redemarre ; utilisez le code affiche sur son ecran.");
    } else {
        serveur_.send(500, "text/plain; charset=utf-8",
                      "Effacement impossible ou incomplet. Verifiez la configuration apres redemarrage.");
    }
}

void Portail::afficherEtatWifi()
{
    if (!autoriser(false)) return;
    const EtatConnexionPortail etat = lireEtatWifi_();
    const char *reponse = "connexion";
    if (etat == EtatConnexionPortail::Connecte) reponse = "connecte";
    else if (etat == EtatConnexionPortail::Echec || etat == EtatConnexionPortail::Erreur ||
             etat == EtatConnexionPortail::NonConfigure) reponse = "echec";
    serveur_.sendHeader("Cache-Control", "no-store");
    serveur_.send(200, "text/plain", reponse);
}

void Portail::rechercherReseaux()
{
    if (!autoriser(true)) return;
    if (WiFi.scanComplete() != WIFI_SCAN_RUNNING &&
        WiFi.scanNetworks(true) == WIFI_SCAN_FAILED) {
        serveur_.send(503, "text/plain", "Recherche impossible ; reessayer dans quelques instants");
        return;
    }
    serveur_.sendHeader("Location", "/?onglet=wifi");
    serveur_.send(303);
}

void Portail::rechercherEntites()
{
    if (!autoriser(true)) return;
    unsigned debut = 0;
    if (serveur_.hasArg("debut") && !lireNombre("debut", 10000, debut)) {
        serveur_.send(400, "text/plain", "Page de capteurs invalide.");
        return;
    }
    String filtre = serveur_.hasArg("filtre") ? serveur_.arg("filtre") : "";
    if (!texteValide(filtre, 64)) {
        serveur_.send(400, "text/plain", "Filtre de capteurs invalide.");
        return;
    }
    filtre.trim();
    if (!integration_.rechercherEntites(debut, filtre)) {
        serveur_.send(409, "text/plain; charset=utf-8",
                      "Recherche impossible : verifier le Wi-Fi, l'adresse HTTPS et le jeton, ou attendre la lecture HA en cours.");
        return;
    }
    serveur_.sendHeader("Location", "/?onglet=ha");
    serveur_.send(303);
}

void Portail::modifierHA()
{
    if (!autoriser(true)) return;
    const EntitesHA entites = integration_.entites();
    if (entites.enCours) {
        serveur_.send(409, "text/plain", "Attendre la fin de la recherche avant de modifier la configuration.");
        return;
    }
    const char *champs[] = {"adresse", "jeton_ha", "ca_ha"};
    for (const char *champ : champs) {
        if (!serveur_.hasArg(champ)) {
            serveur_.send(400, "text/plain", "Champ Home Assistant manquant");
            return;
        }
    }
    ParametresHA configuration = integration_.homeAssistant();
    configuration.adresse = serveur_.arg("adresse");
    const String jeton = serveur_.arg("jeton_ha");
    const String certificat = serveur_.arg("ca_ha");
    const bool choixEntites = serveur_.hasArg("chambre") || serveur_.hasArg("jardin") ||
                              serveur_.hasArg("meteo");
    if (choixEntites) {
        if (!entites.disponible || !serveur_.hasArg("chambre") || !serveur_.hasArg("jardin") ||
            !serveur_.hasArg("meteo")) {
            serveur_.send(400, "text/plain", "Liste des entites indisponible ou incomplete.");
            return;
        }
        const String chambre = serveur_.arg("chambre");
        const String jardin = serveur_.arg("jardin");
        const String meteo = serveur_.arg("meteo");
        if ((!chambre.isEmpty() && chambre != configuration.temperatureChambre &&
             !contientEntite(entites.capteurs, chambre)) ||
            (!jardin.isEmpty() && jardin != configuration.temperatureJardin &&
             !contientEntite(entites.capteurs, jardin)) ||
            (!meteo.isEmpty() && meteo != configuration.meteo &&
             !contientEntite(entites.meteo, meteo))) {
            serveur_.send(400, "text/plain", "Entite absente de la liste HA.");
            return;
        }
        configuration.temperatureChambre = chambre;
        configuration.temperatureJardin = jardin;
        configuration.meteo = meteo;
        for (uint8_t i = 0; i < NOMBRE_CAMERAS_MAX; ++i) {
            const String nom = "camera" + String(i + 1);
            if (!serveur_.hasArg(nom)) {
                serveur_.send(400, "text/plain", "Liste des entites indisponible ou incomplete.");
                return;
            }
            const String camera = serveur_.arg(nom);
            if ((!camera.isEmpty() && camera != configuration.cameras[i] &&
                 !contientEntite(entites.cameras, camera)) || !entiteValide(camera, "camera.")) {
                serveur_.send(400, "text/plain", "Camera absente de la liste HA.");
                return;
            }
            configuration.cameras[i] = camera;
        }
    }
    if (!adresseHAValide(configuration.adresse) || !texteValide(jeton, 2048) ||
        !certificatValide(certificat) ||
        !entiteValide(configuration.temperatureChambre, "sensor.") ||
        !entiteValide(configuration.temperatureJardin, "sensor.") ||
        !entiteValide(configuration.meteo, "weather.") ||
        (serveur_.hasArg("effacer_jeton") && !jeton.isEmpty() && jeton != configuration.jeton) ||
        (serveur_.hasArg("effacer_ca") && !certificat.isEmpty())) {
        serveur_.send(400, "text/plain; charset=utf-8",
                      "Configuration HA invalide : verifier HTTPS, certificat PEM et identifiants sensor./weather.");
        return;
    }
    if (serveur_.hasArg("effacer_jeton")) configuration.jeton = "";
    else if (!jeton.isEmpty()) configuration.jeton = jeton;
    if (serveur_.hasArg("effacer_ca")) configuration.certificat = "";
    else if (!certificat.isEmpty()) configuration.certificat = certificat;
    if (!integration_.enregistrerHA(configuration)) {
        serveur_.send(500, "text/plain", "Enregistrement Home Assistant impossible ; verifier le stockage.");
        return;
    }
    serveur_.sendHeader("Location", "/?onglet=ha");
    serveur_.send(303);
}

void Portail::modifierMQTT()
{
    if (!autoriser(true)) return;
    const char *champs[] = {"serveur", "port", "protocole", "utilisateur", "motdepasse", "ca_mqtt"};
    for (const char *champ : champs) {
        if (!serveur_.hasArg(champ)) {
            serveur_.send(400, "text/plain", "Champ MQTT manquant");
            return;
        }
    }
    unsigned port;
    ParametresMQTT configuration = integration_.mqtt();
    configuration.serveur = serveur_.arg("serveur");
    configuration.utilisateur = serveur_.arg("utilisateur");
    const String protocole = serveur_.arg("protocole");
    const String motDePasse = serveur_.arg("motdepasse");
    const String certificat = serveur_.arg("ca_mqtt");
    if (!lireNombre("port", 65535, port) || port == 0 ||
        (protocole != "mqtt" && protocole != "mqtts") ||
        !texteValide(configuration.serveur, 253) ||
        configuration.serveur.indexOf(' ') >= 0 || configuration.serveur.indexOf('/') >= 0 ||
        configuration.serveur.indexOf('@') >= 0 ||
        !texteValide(configuration.utilisateur, 255) || !texteValide(motDePasse, 1024) ||
        !certificatValide(certificat) ||
        (serveur_.hasArg("effacer_mdp") && !motDePasse.isEmpty()) ||
        (serveur_.hasArg("effacer_ca") && !certificat.isEmpty())) {
        serveur_.send(400, "text/plain", "Configuration MQTT invalide");
        return;
    }
    configuration.port = static_cast<uint16_t>(port);
    configuration.tls = protocole == "mqtts";
    if (serveur_.hasArg("effacer_mdp")) configuration.motDePasse = "";
    else if (!motDePasse.isEmpty()) configuration.motDePasse = motDePasse;
    if (serveur_.hasArg("effacer_ca")) configuration.certificat = "";
    else if (!certificat.isEmpty()) configuration.certificat = certificat;
    if (!integration_.enregistrerMQTT(configuration)) {
        serveur_.send(500, "text/plain", "Enregistrement MQTT impossible ; verifier le stockage.");
        return;
    }
    serveur_.sendHeader("Location", "/?onglet=mqtt");
    serveur_.send(303);
}

void Portail::modifierWifi()
{
    if (!autoriser(true)) return;
    if (!serveur_.hasArg("ssid") || !serveur_.hasArg("cle")) {
        serveur_.send(400, "text/plain", "Reseau ou cle manquant");
        return;
    }
    const String ssid = serveur_.arg("ssid");
    const String cle = serveur_.arg("cle");
    if (ssid.isEmpty() || ssid.length() > 32 || cle.length() > 63 ||
        (!cle.isEmpty() && cle.length() < 8) ||
        ssid.length() != strlen(ssid.c_str()) || cle.length() != strlen(cle.c_str())) {
        serveur_.send(400, "text/plain", "SSID ou cle invalide");
        return;
    }
    String page;
    if (!page.reserve(1800)) {
        serveur_.send(503, "text/plain", "Memoire insuffisante pour le suivi Wi-Fi");
        return;
    }
    page += F("<!doctype html><html lang='fr'><head><meta charset='utf-8'>"
              "<meta name='viewport' content='width=device-width,initial-scale=1'>"
              "<title>Connexion Wi-Fi</title></head><body><h1>Connexion Wi-Fi</h1>"
              "<p id='etat'>Configuration enregistree. Connexion en cours...</p>"
              "<p>Si la page ne revient pas, reconnectez votre telephone au reseau choisi "
              "ou au point d'acces de secours, puis ouvrez l'adresse affichee sur la carte.</p>"
              "<p><a href='/?onglet=wifi'>Retour au portail</a></p><script nonce='");
    page += jeton_;
    page += F("'>function suivre(){fetch('/wifi-etat',{cache:'no-store'})"
              ".then(function(r){if(!r.ok)throw new Error();return r.text();})"
              ".then(function(e){if(e==='connecte'||e==='echec'){location.replace('/?onglet=wifi');return;}"
              "document.getElementById('etat').textContent='Connexion en cours...';"
              "setTimeout(suivre,3000);})"
              ".catch(function(){document.getElementById('etat').textContent="
              "'Portail temporairement inaccessible ; nouvelle tentative...';"
              "setTimeout(suivre,3000);});}setTimeout(suivre,3000);</script></body></html>");
    if (!enregistrerWifi_(ssid, cle)) {
        serveur_.send(500, "text/plain", "Enregistrement Wi-Fi impossible");
        return;
    }
    serveur_.sendHeader("Cache-Control", "no-store");
    serveur_.sendHeader("Content-Security-Policy",
                        String("default-src 'none'; script-src 'nonce-") + jeton_ +
                        "'; connect-src 'self'; base-uri 'none'");
    serveur_.send(200, "text/html; charset=utf-8", page);
}

void Portail::modifierAlarme()
{
    if (!autoriser(true)) return;
    unsigned index, heure, minute, report;
    if (!lireNombre("index", NOMBRE_ALARMES - 1, index) ||
        !lireNombre("heure", 23, heure) || !lireNombre("minute", 59, minute) ||
        !lireNombre("report", 120, report) || report == 0) {
        serveur_.send(400, "text/plain", "Parametres invalides");
        return;
    }
    uint8_t jours = 0;
    for (uint8_t jour = 0; jour < 7; ++jour) {
        if (serveur_.hasArg(String("j") + jour)) jours |= 1U << jour;
    }
    const ConfigurationAlarme configuration = {
        serveur_.hasArg("active"), static_cast<uint8_t>(heure),
        static_cast<uint8_t>(minute), jours, static_cast<uint8_t>(report)
    };
    if (!Alarmes::configurationValide(configuration)) {
        serveur_.send(400, "text/plain", "Selectionner au moins un jour pour une alarme active");
        return;
    }
    if (!enregistrerAlarme_(static_cast<uint8_t>(index), configuration)) {
        serveur_.send(500, "text/plain", "Enregistrement de l'alarme impossible");
        return;
    }
    serveur_.sendHeader("Location", "/");
    serveur_.send(303);
}

void Portail::modifierVacances()
{
    if (!autoriser(true)) return;
    unsigned actif;
    if (!lireNombre("actif", 1, actif)) {
        serveur_.send(400, "text/plain", "Commande invalide");
        return;
    }
    if (!definirVacances_(actif == 1)) {
        serveur_.send(500, "text/plain", "Enregistrement du mode vacances impossible");
        return;
    }
    serveur_.sendHeader("Location", "/");
    serveur_.send(303);
}

void Portail::modifierDebug()
{
    if (!autoriser(true)) return;
    unsigned actif;
    if (!lireNombre("actif", 1, actif)) {
        serveur_.send(400, "text/plain", "Commande invalide");
        return;
    }
    if (!definirModeDebug_(actif == 1)) {
        serveur_.send(500, "text/plain", "Enregistrement du mode DEBUG impossible");
        return;
    }
    serveur_.sendHeader("Location", "/?onglet=systeme");
    serveur_.send(303);
}

void Portail::modifierFond()
{
    if (!autoriser(true)) return;
    String url = serveur_.arg("url");
    url.trim();
    if (!serveur_.hasArg("url") || url.length() != strlen(url.c_str()) ||
        !urlFondValide(url.c_str())) {
        serveur_.send(400, "text/plain", "URL invalide : http(s)://..., sans espace, 200 caracteres maximum");
        return;
    }
    if (!definirUrlFond_(url)) {
        serveur_.send(500, "text/plain", "Enregistrement de l'URL impossible");
        return;
    }
    serveur_.sendHeader("Location", "/?onglet=systeme");
    serveur_.send(303);
}

void Portail::commanderAlarme()
{
    if (!autoriser(true)) return;
    unsigned index;
    if (!lireNombre("index", NOMBRE_ALARMES - 1, index) || !serveur_.hasArg("action")) {
        serveur_.send(400, "text/plain", "Commande invalide");
        return;
    }
    const String action = serveur_.arg("action");
    bool succes = false;
    if (action == "arreter") succes = alarmes_.arreter(static_cast<uint8_t>(index));
    else if (action == "reporter") succes = alarmes_.reporter(static_cast<uint8_t>(index), millis());
    if (!succes) {
        serveur_.send(409, "text/plain", "Alarme inactive ou commande inconnue");
        return;
    }
    serveur_.sendHeader("Location", "/");
    serveur_.send(303);
}
