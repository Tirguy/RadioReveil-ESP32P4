#line 1 "/home/thierry/DEV/RadioReveil-ESP32-P4.Tiny/RadioReveil/src/MusiqueMA.cpp"
#include "MusiqueMA.h"

#include <HTTPClient.h>
#include <NetworkClientSecure.h>

#include <new>

namespace {

// Délais réseau ; une recherche sur plusieurs services peut prendre quelques secondes.
constexpr int32_t DELAI_CONNEXION_MS = 5000;
constexpr uint16_t DELAI_LECTURE_MS = 15000;
// Quatre demandes en attente suffisent (lecture, arrêt, recherche).
constexpr UBaseType_t TAILLE_FILE = 4;

// Envoie une commande ; la réponse JSON filtrée est placée dans « reponse » si demandée.
bool appelerMA(const ParametresMA &parametres, const JsonDocument &commande,
               JsonDocument *reponse, const JsonDocument *filtre, String &erreur)
{
    NetworkClient clientSimple;
    NetworkClientSecure clientSecurise;
    const bool tls = parametres.adresse.startsWith("https://");
    if (tls) clientSecurise.useBuiltinCACertBundle();

    String url = parametres.adresse;
    while (url.endsWith("/")) url.remove(url.length() - 1);
    url += "/api";

    HTTPClient http;
    http.setConnectTimeout(DELAI_CONNEXION_MS);
    http.setTimeout(DELAI_LECTURE_MS);
    // HTTP/1.0 évite le découpage en blocs et permet l'analyse directe du flux.
    http.useHTTP10(true);
    if (!http.begin(tls ? clientSecurise : clientSimple, url)) {
        erreur = "adresse Music Assistant invalide";
        return false;
    }
    http.addHeader("Authorization", String("Bearer ") + parametres.jeton);
    http.addHeader("Content-Type", "application/json");

    String corps;
    serializeJson(commande, corps);
    const int code = http.POST(corps);
    bool reussi = false;
    if (code == 401 || code == 403) {
        erreur = "jeton refuse (HTTP " + String(code) + ")";
    } else if (code < 0) {
        erreur = "serveur injoignable (code " + String(code) + ")";
    } else if (code != HTTP_CODE_OK) {
        erreur = "Music Assistant a repondu HTTP " + String(code);
    } else if (reponse == nullptr) {
        reussi = true;
    } else {
        const DeserializationError analyse = deserializeJson(
            *reponse, http.getStream(), DeserializationOption::Filter(*filtre),
            DeserializationOption::NestingLimit(20));
        reussi = !analyse;
        if (analyse) erreur = String("reponse illisible : ") + analyse.c_str();
    }
    http.end();
    return reussi;
}

void cleAlarme(uint8_t index, char (&cle)[8])
{
    snprintf(cle, sizeof(cle), "ma_a%u", static_cast<unsigned>(index));
}

} // Espace de noms privé.

bool MusiqueMA::commencer(Preferences &stockage)
{
    stockage_ = &stockage;
    verrou_ = xSemaphoreCreateMutex();
    file_ = xQueueCreate(TAILLE_FILE, sizeof(Demande *));
    if (verrou_ == nullptr || file_ == nullptr ||
        xTaskCreate(tache, "music_assist", 12288, this, 1, nullptr) != pdPASS) return false;

    if (stockage.isKey("ma_url")) parametres_.adresse = stockage.getString("ma_url");
    if (stockage.isKey("ma_jeton")) parametres_.jeton = stockage.getString("ma_jeton");
    bool valide = true;
    for (uint8_t i = 0; i < NOMBRE_ALARMES; ++i) {
        char cle[8];
        cleAlarme(i, cle);
        if (!stockage.isKey(cle)) continue;
        MusiqueAlarme lue;
        if (stockage.getBytesLength(cle) != sizeof(lue) ||
            stockage.getBytes(cle, &lue, sizeof(lue)) != sizeof(lue) || lue.version != 1 ||
            lue.volume > 100 || lue.monteeSecondes > MONTEE_MAXIMALE_S) {
            valide = false;
            continue;
        }
        lue.uri[TAILLE_URI_MA] = '\0';
        lue.nom[TAILLE_NOM_MA] = '\0';
        alarmes_[i] = lue;
    }
    return valide;
}

bool MusiqueMA::enregistrerParametres(const ParametresMA &parametres)
{
    if (stockage_ == nullptr) return false;
    const char *cles[] = {"ma_url", "ma_jeton"};
    const String *valeurs[] = {&parametres.adresse, &parametres.jeton};
    for (size_t i = 0; i < 2; ++i) {
        if (valeurs[i]->isEmpty()) {
            if (stockage_->isKey(cles[i]) && !stockage_->remove(cles[i])) return false;
        } else if (stockage_->putString(cles[i], *valeurs[i]) != valeurs[i]->length()) {
            return false;
        }
    }
    parametres_ = parametres;
    return true;
}

bool MusiqueMA::enregistrerAlarme(uint8_t index, const MusiqueAlarme &musique)
{
    if (stockage_ == nullptr || index >= NOMBRE_ALARMES) return false;
    char cle[8];
    cleAlarme(index, cle);
    if (stockage_->putBytes(cle, &musique, sizeof(musique)) != sizeof(musique)) return false;
    alarmes_[index] = musique;
    return true;
}

bool MusiqueMA::deposer(Demande *demande)
{
    if (demande != nullptr && file_ != nullptr && xQueueSend(file_, &demande, 0) == pdTRUE) {
        return true;
    }
    delete demande;
    publierDiagnostic("Demande impossible : memoire ou file d'attente pleine.");
    return false;
}

bool MusiqueMA::rechercher(const String &type, const String &texte)
{
    if (!configuree() || trouverTypeMediaMA(type.c_str()) == nullptr) return false;
    xSemaphoreTake(verrou_, portMAX_DELAY);
    const bool occupee = recherche_.enCours;
    if (!occupee) {
        recherche_ = RechercheMA{};
        recherche_.enCours = true;
        recherche_.type = type;
        recherche_.texte = texte;
        recherche_.message = "Recherche en cours.";
    }
    xSemaphoreGive(verrou_);
    if (occupee) return false;
    if (deposer(new (std::nothrow) Demande{Action::Rechercher, parametres_, type, texte, ""})) {
        return true;
    }
    xSemaphoreTake(verrou_, portMAX_DELAY);
    recherche_.enCours = false;
    recherche_.message = "Recherche impossible a demarrer.";
    xSemaphoreGive(verrou_);
    return false;
}

bool MusiqueMA::jouer(const String &uri, const String &identifiantLecteur)
{
    if (!configuree() || uri.isEmpty() || identifiantLecteur.isEmpty()) return false;
    return deposer(new (std::nothrow) Demande{Action::Jouer, parametres_, "", uri, identifiantLecteur});
}

bool MusiqueMA::arreter(const String &identifiantLecteur)
{
    if (!configuree() || identifiantLecteur.isEmpty()) return false;
    return deposer(new (std::nothrow) Demande{Action::Arreter, parametres_, "", "", identifiantLecteur});
}

RechercheMA MusiqueMA::recherche()
{
    if (verrou_ == nullptr) return RechercheMA{};
    xSemaphoreTake(verrou_, portMAX_DELAY);
    RechercheMA copie = recherche_;
    xSemaphoreGive(verrou_);
    return copie;
}

bool MusiqueMA::listerRadios()
{
    if (!configuree() || verrou_ == nullptr) return false;
    xSemaphoreTake(verrou_, portMAX_DELAY);
    const bool occupee = radios_.enCours;
    if (!occupee) {
        radios_.enCours = true;
        radios_.message = "Chargement des radios...";
        ++radios_.revision;
    }
    xSemaphoreGive(verrou_);
    if (occupee) return true;
    if (deposer(new (std::nothrow) Demande{Action::ListerRadios, parametres_, "", "", ""})) return true;
    xSemaphoreTake(verrou_, portMAX_DELAY);
    radios_.enCours = false;
    radios_.message = "Chargement impossible a demarrer.";
    ++radios_.revision;
    xSemaphoreGive(verrou_);
    return false;
}

RadiosMA MusiqueMA::radios()
{
    if (verrou_ == nullptr) return RadiosMA{};
    xSemaphoreTake(verrou_, portMAX_DELAY);
    RadiosMA copie = radios_;
    xSemaphoreGive(verrou_);
    return copie;
}

String MusiqueMA::diagnostic()
{
    if (verrou_ == nullptr) return "Initialisation Music Assistant impossible.";
    xSemaphoreTake(verrou_, portMAX_DELAY);
    String copie = diagnostic_;
    xSemaphoreGive(verrou_);
    return copie;
}

void MusiqueMA::publierDiagnostic(const String &message)
{
    if (verrou_ == nullptr) return;
    xSemaphoreTake(verrou_, portMAX_DELAY);
    diagnostic_ = message;
    xSemaphoreGive(verrou_);
}

void MusiqueMA::tache(void *argument)
{
    MusiqueMA *musique = static_cast<MusiqueMA *>(argument);
    for (;;) {
        Demande *demande = nullptr;
        if (xQueueReceive(musique->file_, &demande, portMAX_DELAY) == pdTRUE && demande != nullptr) {
            musique->traiter(*demande);
            delete demande;
        }
    }
}

void MusiqueMA::traiter(const Demande &demande)
{
    String erreur;
    JsonDocument commande;
    commande["message_id"] = "radioreveil";

    if (demande.action == Action::ListerRadios) {
        commande["command"] = "music/radios/library_items";
        commande["args"]["limit"] = RADIOS_MA_MAX;
        commande["args"]["order_by"] = "sort_name";
        JsonDocument reponse, filtre;
        preparerFiltreRadiosMA(filtre);
        const bool reussi = appelerMA(demande.parametres, commande, &reponse, &filtre, erreur);
        std::vector<ResultatMA> liste;
        if (reussi) liste = extraireRadiosMA(reponse.as<JsonVariantConst>());
        xSemaphoreTake(verrou_, portMAX_DELAY);
        radios_.enCours = false;
        radios_.message = !reussi ? "Liste impossible : " + erreur
                          : liste.empty() ? String("Aucune radio dans la bibliotheque Music Assistant.")
                                          : String(liste.size()) + " radio(s).";
        radios_.radios = std::move(liste);
        ++radios_.revision;
        xSemaphoreGive(verrou_);
        return;
    }

    if (demande.action == Action::Rechercher) {
        const TypeMediaMA *type = trouverTypeMediaMA(demande.type.c_str());
        commande["command"] = "music/search";
        commande["args"]["search_query"] = demande.valeur;
        commande["args"]["media_types"].add(type->type);
        commande["args"]["limit"] = RESULTATS_MA_MAX;
        JsonDocument reponse, filtre;
        preparerFiltreRechercheMA(filtre, *type);
        const bool reussi = appelerMA(demande.parametres, commande, &reponse, &filtre, erreur);
        std::vector<ResultatMA> resultats;
        if (reussi) resultats = extraireResultatsMA(reponse.as<JsonVariantConst>(), *type);
        xSemaphoreTake(verrou_, portMAX_DELAY);
        recherche_.enCours = false;
        recherche_.message = !reussi ? "Recherche impossible : " + erreur
                             : resultats.empty() ? String("Aucun resultat.")
                                                 : String(resultats.size()) + " resultat(s).";
        recherche_.resultats = std::move(resultats);
        xSemaphoreGive(verrou_);
        return;
    }

    // Retrouve la file de lecture, qui peut appartenir à un lecteur parent.
    String file = demande.identifiant;
    {
        JsonDocument liste, reponse, filtre;
        liste["message_id"] = "radioreveil";
        liste["command"] = "players/all";
        preparerFiltreLecteursMA(filtre);
        if (appelerMA(demande.parametres, liste, &reponse, &filtre, erreur)) {
            const std::string trouvee = trouverFileLectureMA(reponse.as<JsonVariantConst>(),
                                                             demande.identifiant.c_str());
            if (trouvee.empty()) {
                publierDiagnostic("Lecteur RadioReveil absent de Music Assistant : verifier l'appairage.");
                return;
            }
            file = trouvee.c_str();
        }
    }

    const bool lecture = demande.action == Action::Jouer;
    if (lecture) {
        commande["command"] = "player_queues/play_media";
        commande["args"]["queue_id"] = file;
        commande["args"]["media"] = demande.valeur;
    } else {
        commande["command"] = "players/cmd/stop";
        commande["args"]["player_id"] = file;
    }
    if (appelerMA(demande.parametres, commande, nullptr, nullptr, erreur)) {
        publierDiagnostic(lecture ? "Lecture demandee a Music Assistant."
                                  : "Arret demande a Music Assistant.");
    } else {
        publierDiagnostic(String(lecture ? "Lecture impossible : " : "Arret impossible : ") + erreur);
        Serial.println("Erreur : commande Music Assistant refusee ou impossible.");
    }
}
