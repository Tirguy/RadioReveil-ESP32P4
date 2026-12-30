#line 1 "/home/thierry/DEV/RadioReveil-ESP32-P4.Tiny/RadioReveil/src/PortailMusique.cpp"
// Onglet « Musique » du portail : Music Assistant, appairage Sendspin et musique des alarmes.
#include "Portail.h"
#include "LecteurSendspin.h"
#include "PortailOutils.h"

namespace {

bool adresseMAValide(const String &adresse)
{
    if (adresse.isEmpty()) return true;
    const int debut = adresse.startsWith("http://") ? 7 : adresse.startsWith("https://") ? 8 : 0;
    if (debut == 0 || adresse.length() > 200 || adresse.length() == static_cast<size_t>(debut)) {
        return false;
    }
    for (size_t i = 0; i < adresse.length(); ++i) {
        const unsigned char c = static_cast<unsigned char>(adresse[i]);
        if (c <= 32 || c >= 127 || c == '@' || c == '?' || c == '#' || c == '\\') return false;
    }
    return true;
}

// Le jeton est placé dans un en-tête HTTP : seuls les caractères visibles sont admis.
bool jetonMAValide(const String &jeton)
{
    if (jeton.length() > 2048 || jeton.length() != strlen(jeton.c_str())) return false;
    for (size_t i = 0; i < jeton.length(); ++i) {
        const unsigned char c = static_cast<unsigned char>(jeton[i]);
        if (c <= 32 || c >= 127) return false;
    }
    return true;
}

void ajouterBouton(String &page, const String &jeton, const char *chemin, const char *libelle)
{
    page += F("<form method='post' action='");
    page += chemin;
    page += F("'>");
    ajouterJeton(page, jeton);
    page += F("<button>");
    page += libelle;
    page += F("</button></form>");
}

} // Espace de noms privé.

void Portail::ajouterOngletMusique(String &page, const RechercheMA &recherche)
{
    const EtatLecteurSendspin lecteur = LecteurSendspin::etat();
    page += F("<h2>Lecteur Music Assistant (Sendspin)</h2><p>Sortie audio : ");
    page += lecteur.sortiePrete ? F("prete") : F("indisponible");
    page += F("<br>Lecteur : ");
    if (!lecteur.demarre) page += F("en attente du Wi-Fi");
    else if (!lecteur.connecte) page += F("en attente de Music Assistant");
    else if (lecteur.appaire) page += F("connecte et appaire");
    else page += F("connecte, non appaire");
    page += F("</p>");
    if (!lecteur.identifiant.isEmpty()) {
        page += F("<p>Identifiant du lecteur : <code>");
        ajouterTexteHtml(page, lecteur.identifiant);
        page += F("</code></p>");
    }
    if (!lecteur.codeAppairage.isEmpty()) {
        page += F("<p>Code d'appairage a saisir dans Music Assistant : <strong>");
        ajouterTexteHtml(page, lecteur.codeAppairage);
        page += F("</strong></p>");
    }
    if (lecteur.fenetreDemandee) {
        page += F("<p>Trop de codes errones : confirmer localement un nouvel essai.</p>");
        ajouterBouton(page, jeton_, "/ma-appairage", "Autoriser l'appairage");
    }
    page += F("<p>Music Assistant 2.10.7 ou plus recent est necessaire (connexion chiffree).</p>");
    ajouterBouton(page, jeton_, "/ma-test", "Tester la sortie audio (bip de 3 s)");

    const ParametresMA &parametres = musique_.parametres();
    page += F("<h2>Acces a la bibliotheque</h2><p>");
    ajouterTexteHtml(page, musique_.diagnostic());
    page += F("</p><form method='post' action='/ma'>");
    ajouterJeton(page, jeton_);
    page += F("<label>Adresse <input name='adresse' type='url' maxlength='200' "
              "placeholder='http://192.168.1.10:8095' value='");
    ajouterTexteHtml(page, parametres.adresse);
    page += F("'></label><br><label>Jeton longue duree <input name='jeton_ma' type='password' "
              "maxlength='2048' autocomplete='off'></label>");
    page += parametres.jeton.isEmpty()
        ? F("<p>Aucun jeton enregistre. Le creer dans Music Assistant : profil, securite.</p>")
        : F("<p><strong>Jeton enregistre</strong> ; laisser vide pour le conserver.</p>");
    page += F("<p>En http, le jeton circule sans chiffrement : reseau de confiance uniquement.</p>"
              "<label><input type='checkbox' name='effacer_jeton'> Effacer le jeton</label><br>"
              "<button>Enregistrer Music Assistant</button></form>");

    page += F("<h2>Rechercher une musique</h2>");
    if (!musique_.configuree()) {
        page += F("<p>Enregistrer d'abord l'adresse et le jeton.</p>");
    } else {
        page += F("<form method='post' action='/ma-recherche'>");
        ajouterJeton(page, jeton_);
        page += F("<label>Type <select name='type'>");
        for (const TypeMediaMA &type : TYPES_MEDIA_MA) {
            page += F("<option value='");
            page += type.type;
            page += F("'");
            if (recherche.type == type.type) page += F(" selected");
            page += F(">");
            page += type.libelle;
            page += F("</option>");
        }
        page += F("</select></label><label>Nom <input name='texte' maxlength='100' required value='");
        ajouterTexteHtml(page, recherche.texte);
        page += F("'></label><button>Rechercher</button></form><p>");
        ajouterTexteHtml(page, recherche.message);
        page += F("</p><ul>");
        for (const ResultatMA &resultat : recherche.resultats) {
            page += F("<li>");
            ajouterTexteHtml(page, resultat.nom.c_str());
            page += F("</li>");
        }
        page += F("</ul>");
    }

    page += F("<h2>Musique des alarmes</h2><p>Sans musique, ou si Music Assistant ne repond pas "
              "en 15 secondes, la carte emet un bip local.</p>");
    for (uint8_t i = 0; i < NOMBRE_ALARMES; ++i) {
        const MusiqueAlarme &choix = musique_.alarme(i);
        page += F("<fieldset><legend>Alarme ");
        page += String(i + 1);
        page += F("</legend><form method='post' action='/ma-alarme'>");
        ajouterJeton(page, jeton_);
        page += F("<input type='hidden' name='index' value='");
        page += String(i);
        page += F("'><label>Musique <select name='media'><option value='garder'>");
        if (choix.uri[0] == '\0') {
            page += F("Son local (actuel)</option>");
        } else {
            ajouterTexteHtml(page, choix.nom);
            page += F(" (actuelle)</option><option value=''>Son local</option>");
        }
        for (const ResultatMA &resultat : recherche.resultats) {
            page += F("<option value='");
            ajouterTexteHtml(page, resultat.uri.c_str());
            page += F("'>");
            ajouterTexteHtml(page, resultat.nom.c_str());
            page += F("</option>");
        }
        page += F("</select></label><br><label>Volume (0 a 100) <input type='number' name='volume' "
                  "min='0' max='100' required value='");
        page += String(choix.volume);
        page += F("'></label><label>Montee progressive (s) <input type='number' name='montee' "
                  "min='0' max='600' required value='");
        page += String(choix.monteeSecondes);
        page += F("'></label><button>Enregistrer</button></form></fieldset>");
    }
}

void Portail::modifierMA()
{
    if (!autoriser(true)) return;
    if (!serveur_.hasArg("adresse") || !serveur_.hasArg("jeton_ma")) {
        serveur_.send(400, "text/plain", "Champ Music Assistant manquant");
        return;
    }
    ParametresMA parametres = musique_.parametres();
    const String adresse = serveur_.arg("adresse");
    const String jeton = serveur_.arg("jeton_ma");
    if (!adresseMAValide(adresse) || !jetonMAValide(jeton)) {
        serveur_.send(400, "text/plain", "Adresse http:// ou https:// ou jeton invalide");
        return;
    }
    // Un jeton enregistré ne doit pas être envoyé à un autre serveur sans nouvelle saisie.
    if (adresse != parametres.adresse) parametres.jeton = "";
    parametres.adresse = adresse;
    if (serveur_.hasArg("effacer_jeton")) parametres.jeton = "";
    else if (!jeton.isEmpty()) parametres.jeton = jeton;
    if (!musique_.enregistrerParametres(parametres)) {
        serveur_.send(500, "text/plain", "Enregistrement Music Assistant impossible");
        return;
    }
    serveur_.sendHeader("Location", "/?onglet=musique");
    serveur_.send(303);
}

void Portail::rechercherMusique()
{
    if (!autoriser(true)) return;
    String texte = serveur_.arg("texte");
    texte.trim();
    if (texte.isEmpty() || texte.length() > 100 || !serveur_.hasArg("type")) {
        serveur_.send(400, "text/plain", "Recherche invalide");
        return;
    }
    if (!musique_.rechercher(serveur_.arg("type"), texte)) {
        serveur_.send(409, "text/plain",
                      "Recherche impossible : verifier la configuration ou attendre la precedente.");
        return;
    }
    serveur_.sendHeader("Location", "/?onglet=musique");
    serveur_.send(303);
}

void Portail::modifierMusiqueAlarme()
{
    if (!autoriser(true)) return;
    unsigned index, volume, montee;
    if (!lireNombre("index", NOMBRE_ALARMES - 1, index) || !lireNombre("volume", 100, volume) ||
        !lireNombre("montee", MONTEE_MAXIMALE_S, montee) || !serveur_.hasArg("media")) {
        serveur_.send(400, "text/plain", "Parametres invalides");
        return;
    }
    MusiqueAlarme choix = musique_.alarme(static_cast<uint8_t>(index));
    choix.volume = static_cast<uint8_t>(volume);
    choix.monteeSecondes = static_cast<uint16_t>(montee);
    const String media = serveur_.arg("media");
    if (media.isEmpty()) {
        memset(choix.uri, 0, sizeof(choix.uri));
        memset(choix.nom, 0, sizeof(choix.nom));
    } else if (media != "garder") {
        // Seul un résultat de la dernière recherche peut être associé.
        const RechercheMA recherche = musique_.recherche();
        const ResultatMA *selection = nullptr;
        for (const ResultatMA &resultat : recherche.resultats) {
            if (media == resultat.uri.c_str()) selection = &resultat;
        }
        if (selection == nullptr) {
            serveur_.send(409, "text/plain", "Resultat expire : relancer la recherche.");
            return;
        }
        strlcpy(choix.uri, selection->uri.c_str(), sizeof(choix.uri));
        strlcpy(choix.nom, selection->nom.c_str(), sizeof(choix.nom));
    }
    if (!musique_.enregistrerAlarme(static_cast<uint8_t>(index), choix)) {
        serveur_.send(500, "text/plain", "Enregistrement de la musique impossible");
        return;
    }
    serveur_.sendHeader("Location", "/?onglet=musique");
    serveur_.send(303);
}

void Portail::commanderLecteur(bool appairage)
{
    if (!autoriser(true)) return;
    if (appairage) LecteurSendspin::autoriserAppairage();
    else LecteurSendspin::testerSon();
    serveur_.sendHeader("Location", "/?onglet=musique");
    serveur_.send(303);
}
