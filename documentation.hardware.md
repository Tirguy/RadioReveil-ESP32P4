# Documentation matérielle — WT9932P4C61-TINY

## 1. Identification

Le kit utilisé par ce projet est le **WT9932P4C61-TINY**, une carte de développement
compacte de Wireless-Tag, basée sur le module **WT01P461-S1**. La carte mesure
environ **33 × 69 mm** et rassemble deux circuits Espressif :

- **ESP32-P4** : processeur principal, jusqu'à 400 MHz. Il assure notamment
  l'affichage, le traitement d'image, l'USB et les périphériques.
- **ESP32-C61** : coprocesseur offrant le Wi-Fi 6 et le Bluetooth LE. La
  communication avec le P4 et l'usage du Wi-Fi dépendent du logiciel
  ESP-Hosted et de sa configuration.

La carte possède une mémoire PSRAM, nécessaire notamment aux tampons d'image
importants. La capacité exacte et les caractéristiques de la révision livrée
doivent être vérifiées dans la fiche du module ou le guide correspondant à la
révision de la carte.

> **Important :** le nom Tiny désigne la carte de développement, pas un écran
> intégré. Le PCB expose un connecteur MIPI DSI pour un module écran externe.

## 2. Écran

Le module écran documenté pour le WT9932P4C61-TINY est un écran portrait de
**2,8 pouces**, **480 × 640 pixels**, piloté par le contrôleur **ST7102** via
**MIPI DSI à deux lignes**. Il se connecte au connecteur **J1**.

Le module écran est un accessoire séparé de la carte. **Celui de ce kit est
tactile** (vérifié sur la carte avec `test/TactileST7123`) : un contrôleur
**ST7123** répond à l'adresse I²C **0x55** (SDA = IO7, SCL = IO8, 100 kHz), via
la même nappe J1. Ce bus est partagé avec la caméra ; **IO0** (alimentation
caméra) doit être à l'état haut, sinon la caméra peut bloquer les lectures.
Le pilote `WirelessTagTouch` renvoie des coordonnées natives portrait
(480 × 640), que LVGL fait pivoter comme l'affichage.

### Connecteur écran J1

J1 est un connecteur FPC MIPI DSI à 15 contacts, au pas de 1,0 mm :

| Contact | Signal | Fonction |
| ---: | --- | --- |
| 1 | GND | Masse |
| 2 | DSI_DATAN1 | Données DSI, voie 1 négative |
| 3 | DSI_DATAP1 | Données DSI, voie 1 positive |
| 4 | GND | Masse |
| 5 | DSI_CLKN | Horloge DSI négative |
| 6 | DSI_CLKP | Horloge DSI positive |
| 7 | GND | Masse |
| 8 | DSI_DATAN0 | Données DSI, voie 0 négative |
| 9 | DSI_DATAP0 | Données DSI, voie 0 positive |
| 10 | GND | Masse |
| 11 | IO8 | I²C SCL |
| 12 | IO7 | I²C SDA |
| 13 | GND | Masse |
| 14 | VCC | Sortie 3,3 V |
| 15 | VCC | Sortie 3,3 V |

La carte n'expose pas de ligne dédiée de réinitialisation de l'écran ni de
commande PWM de rétroéclairage sur ce FPC. Le BSP pilote la réinitialisation
logicielle et la luminosité par des commandes DSI destinées au ST7102.

### Précautions FPC

La disposition des contacts du câble dépend de la carte. Pour le
WT9932P4C61-TINY, le câble associé au module a ses contacts du **même côté aux
deux extrémités**. Une inversion ou un câble inadapté peut endommager le
matériel. Couper l'alimentation avant de brancher ou retirer le FPC et confirmer
le sens dans le schéma et le guide de la révision exacte.

Lors de la mise en service de ce kit, l'écran est resté noir parce que sa nappe
était inversée. Les appels du pilote retournaient pourtant un succès, car ils
ne détectent pas la présence du panneau. Après correction de l'orientation, le
test des six bandes puis l'horloge se sont affichés correctement.

## 3. Caméra

Le connecteur caméra **J2** accepte un module MIPI CSI externe, avec un FPC
15 contacts au pas de 1,0 mm. Le guide de la carte associe les voies CSI au
capteur **SC2336** pour le module caméra correspondant. Le capteur n'est pas
soudé sur la carte.

| Contact | Signal | Fonction |
| ---: | --- | --- |
| 1 | GND | Masse |
| 2 | CSI_DATAN0 | Données CSI, voie 0 négative |
| 3 | CSI_DATAP0 | Données CSI, voie 0 positive |
| 4 | GND | Masse |
| 5 | CSI_DATAN1 | Données CSI, voie 1 négative |
| 6 | CSI_DATAP1 | Données CSI, voie 1 positive |
| 7 | GND | Masse |
| 8 | CSI_CLKN | Horloge CSI négative |
| 9 | CSI_CLKP | Horloge CSI positive |
| 10 | GND | Masse |
| 11 | IO1 | Réinitialisation caméra |
| 12 | IO0 | Non utilisé selon le brochage publié |
| 13 | IO8 | I²C SCL |
| 14 | IO7 | I²C SDA |
| 15 | VCC | Sortie 3,3 V |

Le câble du module caméra est à vérifier séparément : sa disposition de contacts
est documentée comme différente de celle du câble écran. Ne pas déduire le sens
de montage du FPC caméra à partir du FPC écran.

La capture caméra et l'affichage simultané ont été vérifiés sur le kit avec le
capteur SC2336 et l'exemple `CameraDisplay` de WirelessTagTiny 1.0.0. L'aperçu
vidéo était visible lorsque le panneau était tourné en paysage. Cet essai valide
le chemin caméra CSI → P4 ISP → tampon d'affichage DSI pour cette configuration ;
il ne valide pas encore la détection de présence ni la diffusion réseau.

## 4. Connecteurs USB et programmation

La carte propose deux connecteurs USB-C qui n'ont pas le même rôle :

- **FUSB / J9** : USB 2.0 Full-Speed, utilisé pour alimenter la carte, programmer
  et déboguer l'ESP32-P4. C'est le port correspondant au port série
  `/dev/ttyACM0` indiqué pour ce projet.
- **HUSB / J10** : USB 2.0 High-Speed relié au contrôleur USB du P4. Le guide
  Wireless-Tag l'utilise notamment pour la programmation et le débogage séparés
  de l'ESP32-C61 après préparation du firmware de pont sur le P4.

Pour le développement de l'application principale, utiliser FUSB. Ne pas
confondre le port de programmation de l'ESP32-P4 avec celui utilisé pour
l'ESP32-C61.

## 5. Carte microSD

Le connecteur **J11** est un lecteur microSD push-push en mode SDIO quatre bits.
Les signaux documentés sont IO39, IO40, IO41, IO42, IO43 et IO44, avec
**LDO_VO4** comme alimentation de la carte et des lignes concernées. Le
brochage d'extension indique également IO45 à IO48 dans le groupe de GPIO
associé à cette alimentation.

LDO_VO4 peut être configurée pour une alimentation de 1,8 V. Ces lignes ne
doivent donc pas être considérées automatiquement comme des GPIO 3,3 V
ordinaires. Avant d'y raccorder un périphérique ou de configurer la carte SD,
vérifier le schéma électrique et les paramètres du BSP correspondant à la
révision matérielle.

### Lecture de la carte et fonds d'écran météo

La variante Arduino monte la carte en **SPI** (CLK IO43, MOSI IO44, MISO IO39,
CS IO42) avec `Tiny.beginSD()` ; cela a été vérifié sur notre carte, Wi-Fi actif.

L'horloge affiche en fond l'image de la racine de la carte qui porte le nom de la
condition météo Home Assistant : `sunny.jpg`, `clear-night.jpg`, `cloudy.jpg`,
`partlycloudy.jpg`, `rainy.jpg`, `snowy-rainy.jpg`, `pouring.jpg`, `snowy.jpg`,
`hail.jpg`, `lightning.jpg`, `lightning-rainy.jpg`, `fog.jpg`, `windy.jpg`,
`windy-variant.jpg`. Si la météo est inconnue ou le fichier absent :
`inconnu.jpg`, sinon fond bleu uni.

**Fonds depuis une URL** : le champ « Fond d'écran météo » de l'onglet Système
accepte un dossier (`https://serveur/fonds`, avec les mêmes noms de fichiers) ou
une image unique (adresse terminée par `.jpg`). L'URL est prioritaire : pour la
météo en cours, l'ordre est URL, SD, puis `inconnu.jpg` sur l'URL, puis sur la SD.

- L'URL est relue dès que le réseau est disponible, puis toutes les 10 minutes.
- `http://` ou `https://`. En HTTPS, le certificat doit venir d'une autorité
  publique, sauf pour le serveur Home Assistant, qui utilise le certificat
  saisi dans l'onglet Home Assistant.
- Avec HA, déposer les images dans `config/www/fonds` puis saisir
  `https://<adresse HA>:8123/local/fonds` (dossier accessible sans jeton).
- Test sur la carte avec un serveur sur le PC :
  [lancer.sh](./test/fonds_materiel/lancer.sh).

- Format : JPEG (progressif accepté), idéalement 640 × 480 ; 1280 × 960 et 2 Mio
  au maximum. Les autres proportions sont complétées par des bandes noires.
- L'image est assombrie à 55 % pour garder les textes lisibles
  (`LUMINOSITE_FOND` dans [FondEcran.cpp](./RadioReveil/src/FondEcran.cpp)).
- La carte est montée au démarrage : redémarrer après l'avoir insérée ou modifiée.
- Le décodeur JPEG matériel du P4 ne lisant pas le JPEG progressif, le décodage
  est fait par [stb_image](https://github.com/nothings/stb) (domaine public ou
  MIT), dans une tâche séparée (environ 0,4 s par image).

Contrôle du contenu de la carte :
[ListerSD.ino](./test/fonds_materiel/ListerSD/ListerSD.ino).

## 6. Boutons, voyants et GPIO

- **RESET / EN** : redémarre la carte.
- **BOOT** : bouton de démarrage/téléchargement, associé à **IO35** ; cette
  broche est aussi un GPIO après le démarrage, mais c'est une broche de
  configuration au reset.
- **LED RGB WS2812** : connectée à **IO51**.
- **J3 et J4** : rangées d'extension à pas de 2,54 mm qui exposent plusieurs
  GPIO du P4 et des broches du C61.

La carte ne fournit pas, d'après le brochage publié, un ensemble de boutons
utilisateur pour naviguer dans l'interface. La navigation peut se faire avec
l'écran tactile ; les boutons physiques d'arrêt et de report d'alarme, ainsi que
les autres périphériques, ont leurs GPIO réservés dans le
[plan de câblage](#plan-de-câblage-des-périphériques-externes).

## 7. Réseau sans fil

Le Wi-Fi et le Bluetooth sont fournis par le **C61**, pas par le P4. Le
fonctionnement du réseau depuis une application exécutée sur le P4 passe par
la solution **ESP-Hosted** de Wireless-Tag, incluant le firmware du C61 et le
lien de communication entre les deux processeurs.

La bibliothèque Arduino **WirelessTagTiny 1.0.0** fournit `TinyWiFi::prepare()`
pour préparer ESP-Hosted et les broches SDIO du C61 avant les appels à
`WiFi.begin()`. Cette prise en charge dépend d'Arduino-ESP32 4.0.0 et d'un
firmware ESP-Hosted compatible sur le C61 ; elle ne configure pas le Bluetooth
et ne remplace pas la vérification du réseau sur la carte réelle.

## 8. Périphériques du radio-réveil qui restent externes

Les éléments suivants ne sont pas intégrés à la carte d'après les ressources
matérielles publiées :

- écran LCD (tactile sur ce kit), module séparé ;
- caméra ;
- microphone INMP441 ;
- convertisseur/amplificateur audio I²S tel que UDA1334A, GY-PCM5102 ou
  MAX98357 ;
- capteur de luminosité (photorésistance LDR) ;
- encodeur rotatif de volume et boutons d'arrêt et de report.

### Plan de câblage des périphériques externes

Ce plan **réserve les GPIO** de tous les périphériques prévus. Seule la sortie
audio est déjà programmée ; le micro, les boutons, l'encodeur et la LDR ne sont
pas encore gérés par le firmware, et **aucun de ces câblages n'a encore été
testé**. Tous les signaux sont en **3,3 V** : ne jamais appliquer 5 V à un GPIO.

| Périphérique | Broche du module | GPIO (P4) | Connecteur | Réglage |
| --- | --- | ---: | --- | --- |
| DAC I²S (sortie son) | BCK | 20 | J3-24 | Déjà dans le firmware |
| DAC I²S | LRCK / LCK | 21 | J3-25 | Déjà dans le firmware |
| DAC I²S | DIN | 22 | J3-26 | Déjà dans le firmware |
| Micro INMP441 | SCK | 28 | J4-16 | Second port I²S |
| Micro INMP441 | WS | 29 | J4-15 | Second port I²S |
| Micro INMP441 | SD | 30 | J4-19 | Entrée |
| Encodeur RE12 | A | 3 | J3-17 | Entrée, résistance de tirage interne |
| Encodeur RE12 | B | 4 | J3-18 | Entrée, résistance de tirage interne |
| Encodeur RE12 | Poussoir | 5 | J3-19 | Entrée, résistance de tirage interne |
| Bouton « Arrêt alarme » | Contact | 9 | J3-21 | Entrée, résistance de tirage interne |
| Bouton « Report alarme » | Contact | 10 | J3-22 | Entrée, résistance de tirage interne |
| Photorésistance LDR | Point milieu | 23 | J3-27 | Entrée analogique (ADC1) |

Masses : J3-1, 2 ou 3. Alimentation 3,3 V : J3-8 ou 9 (ce sont des **sorties**,
ne rien y injecter). Avant de souder, vérifier que le numéro `IOxx` sérigraphié
sur la carte correspond au tableau, surtout sur J4 : le
[guide Wireless-Tag](https://res.8ms.xyz/wiki_assets/WT9932P4C61-TINY/WT9932P4C61-TINY_UserGuide_V1.1.pdf)
contient des erreurs dans ses descriptions. Couper l'alimentation avant de
câbler.

```text
J3                                         J4
 1-3  GND ─── masse commune                 15  IO29 ── INMP441 WS
 8-9  3V3 ─── alimentation des modules      16  IO28 ── INMP441 SCK
 17   IO3 ─── encodeur A                    19  IO30 ── INMP441 SD
 18   IO4 ─── encodeur B
 19   IO5 ─── encodeur, poussoir
 21   IO9 ─── bouton Arrêt
 22   IO10 ── bouton Report
 24   IO20 ── DAC BCK
 25   IO21 ── DAC LRCK
 26   IO22 ── DAC DIN
 27   IO23 ── LDR (point milieu)
```

#### Micro INMP441

| INMP441 | Raccordement |
| --- | --- |
| VDD | 3,3 V (**jamais 5 V**) |
| GND | Masse |
| L/R | Masse (le micro émet sur le canal gauche) |
| SCK, WS, SD | IO28, IO29, IO30 |

Le micro utilise un port I²S distinct de celui du DAC : sa fréquence
d'échantillonnage reste ainsi indépendante de la musique jouée.

#### Boutons d'arrêt et de report

Boutons poussoirs à contact normalement ouvert, chacun entre son GPIO et la
masse, sans résistance externe (`INPUT_PULLUP`) : la broche lit `LOW` quand le
bouton est appuyé.

#### Encodeur rotatif RE12 (volume)

Côté 3 broches : la broche **centrale (C) à la masse**, les deux autres (A et B)
sur IO3 et IO4. Côté 2 broches (poussoir) : une sur IO5, l'autre à la masse. Si
le volume varie à l'envers, échanger A et B. En cas de rebonds, ajouter un
condensateur de 10 nF entre A et la masse et entre B et la masse. Le rôle du
poussoir reste à définir (proposition : couper ou rétablir le son).

Ces données supposent un encodeur nu à 5 broches ; un module sur circuit imprimé
(`CLK`, `DT`, `SW`, `+`, `GND`) se câble avec `CLK` = A, `DT` = B et son `+`
sur 3,3 V.

#### Photorésistance LDR

La LDR n'a que 2 broches : il faut ajouter une résistance pour former un pont
diviseur.

```text
3,3 V ── LDR ──┬── IO23
               │
             10 kΩ
               │
              GND
```

La tension lue augmente avec la lumière. 10 kΩ est une valeur de départ ; 47 kΩ
donne plus de précision dans une chambre sombre. Le seuil « il fait noir » sera
à régler sur place.

#### Broches à ne pas utiliser

| GPIO | Raison |
| --- | --- |
| 0, 1, 7, 8 | Caméra, écran tactile et bus I²C |
| 13 à 19 | Liaison avec le Wi-Fi (C61) |
| 26, 27 | Déclarées pour l'écran par la variante Arduino |
| 34 à 38 | Broches de démarrage (strapping) et port série |
| 39 à 48 | Carte SD et alimentation `LDO_VO4` |
| 51 | LED RGB |

Restent disponibles pour la suite : IO6, IO11 (J3), IO31 à IO33, IO49 et IO50
(J4).

### Sortie audio retenue : PCM5102A

Le choix pour la sortie stéréo est un module **GY-PCM5102 / PCM5102A**, avec
un amplificateur stéréo et des haut-parleurs adaptés, ou des enceintes actives.
Sa sortie analogique est de niveau ligne : ne pas y brancher directement un
haut-parleur passif ni supposer qu'elle peut alimenter un casque.

Le brochage suivant est **proposé, non encore testé sur le matériel**. Le guide
[Wireless-Tag](https://res.8ms.xyz/wiki_assets/WT9932P4C61-TINY/WT9932P4C61-TINY_UserGuide_V1.1.pdf)
documente les GPIO 20 à 22 sur J3 ; ils ne sont pas utilisés par l'écran ni
par le lien ESP-Hosted déclarés dans la variante Arduino actuelle.

| Carte Tiny, P4 | Module PCM5102A | Rôle |
| --- | --- | --- |
| J3-24, GPIO20 | BCK | Horloge des bits I²S |
| J3-25, GPIO21 | LRCK / LCK | Sélection des canaux I²S |
| J3-26, GPIO22 | DIN | Données audio I²S |
| J3-1, 2 ou 3 | GND | Masse commune |
| Sortie 3,3 V J3-8 ou 9 | Alimentation | **À confirmer selon le module reçu**, sa tension d'entrée et son courant |

La photographie du modèle envisagé montre `VIN`, `GND`, `BCK`, `DIN`,
`LRCK`, `SCK`, `XSMT`, `FMT` et des ponts de configuration. Elle ne permet pas
de confirmer leur câblage interne, l'alimentation `VIN` ou la position des
ponts : vérifier le schéma et la continuité du module réel avant de l'alimenter.
Le [PCM5102A de Texas Instruments](https://www.ti.com/lit/gpn/PCM5102A) peut
utiliser son horloge interne lorsque SCK est au niveau bas, et nécessite les
niveaux de configuration appropriés pour I²S et la sortie active. Ne pas
relier arbitrairement SCK, XSMT ou FMT sans avoir vérifié les ponts existants.
Respecter la tension logique 3,3 V du P4 ; ne jamais appliquer 5 V à ses GPIO
ni injecter de tension dans les sorties 3,3 V de J3. Couper l'alimentation avant
le câblage et vérifier la masse et la consommation disponibles.

Le sketch isolé [AudioPCM5102](./test/AudioPCM5102/AudioPCM5102.ino) émet,
sur commande série `t`, un son faible à gauche puis à droite. Il remplace
temporairement le firmware du réveil lors de son téléversement : horloge,
portail et alarmes ne fonctionneront pas pendant cet essai. Commencer au
volume minimal de l'amplificateur. Ce test a été compilé mais ne peut pas être
validé acoustiquement avant réception du module et de l'amplification.
Depuis la racine du projet, après vérification du câblage :

```sh
arduino-cli compile --fqbn esp32:esp32:wt9932p4c61_tiny test/AudioPCM5102
arduino-cli upload -p /dev/ttyACM0 --fqbn esp32:esp32:wt9932p4c61_tiny test/AudioPCM5102
arduino-cli monitor -p /dev/ttyACM0 -c baudrate=115200
```

Envoyer `t` dans le moniteur série pour déclencher le test, puis fermer le
moniteur et retéléverser le projet `RadioReveil` pour rétablir le réveil.

### Music Assistant et Sendspin

Le réveil se présente comme un lecteur
[Sendspin](https://www.music-assistant.io/player-support/sendspin/) nommé
`RadioReveil`, et pilote Music Assistant (MA) par son
[API](https://www.music-assistant.io/api/) pour chercher la musique des alarmes.
Ces fonctions **compilent mais n'ont pas encore été testées** avec un serveur MA,
ni avec le DAC. L'écran, le Wi-Fi et la caméra n'ont pas non plus été revalidés
avec le nouveau SDK. Sendspin est un aperçu technique de MA.

**Prérequis :** Music Assistant **2.10.7 ou 2.11.0b4** au minimum (connexion
chiffrée), sur le même réseau local que la carte.

#### Compiler le firmware

Le SDK Arduino d'origine ne contient pas Sendspin. Le projet utilise un SDK
ESP32-P4 reconstruit, placé dans `outils/sdk-p4-sendspin` (environ 440 Mo).
Il faut compiler avec le script, et non avec `arduino-cli compile` seul :

```sh
outils/compiler.sh            # compilation
outils/compiler.sh --upload   # compilation puis téléversement
```

La recette de reconstruction est conservée dans `outils/recette-sdk` :
[esp32-lib-builder](https://github.com/espressif/esp32-lib-builder) au commit
`1088015c61d6a2e24c1e32e1d88640ec95e4507e`, ESP-IDF 6.1.1, sendspin-cpp au
commit `a10289a838a0c3e777efdd73b8ad19506b8f2bc9`, le composant `noise-c` adapté,
`defconfig.sendspin` (à placer dans `configs/`) et `idf_component.yml` (dans
`main/`). `construire-sdk.py` est le script utilisé sur la machine d'origine :
ses chemins d'outils sont à adapter avant réutilisation.

#### Mise en service

1. Onglet **Musique** du portail : saisir l'adresse (`http://IP:8095`) et un
   jeton longue durée créé dans le profil MA (sécurité).
2. Dans MA, ajouter le lecteur détecté et saisir le code à six chiffres affiché
   par le réveil (écran et portail). Après trop d'erreurs, autoriser un nouvel
   essai depuis le portail.
3. Rechercher une chanson, un artiste, une liste, un album ou une radio, puis
   l'associer à une alarme avec son volume et sa montée progressive.

#### Comportement de l'alarme

Sans musique choisie, ou si MA n'est pas connecté, un bip local démarre aussitôt.
Si le flux n'arrive pas en 15 secondes, ou s'interrompt 10 secondes, le bip
prend le relais. Il n'existe **pas encore de bouton physique** : l'arrêt et le
report se font depuis le portail. Sans DAC câblé, l'alarme reste inaudible.
**Ne pas l'utiliser comme réveil fiable avant validation sur le matériel.**

L'identité Sendspin (dont sa clé privée) et le jeton MA sont stockés en clair
dans le NVS. Le portail et une adresse MA en `http://` ne chiffrent pas le
jeton : réseau de confiance uniquement. L'effacement « Music Assistant » de
l'onglet Système supprime adresse, jeton, musiques et appairage.

## 9. Compatibilité logicielle connue

Le constructeur maintient **WT_BSP** et documente les fonctions d'affichage
ST7102, caméra, stockage et autres périphériques sous **ESP-IDF**. La
bibliothèque Arduino **WirelessTagTiny 1.0.0** apporte également un pilote
`WirelessTagDisplay` pour l'écran ST7102 480 × 640 des variantes P4, P4X et
P4C61. Il initialise l'écran, copie des rectangles RGB888 en ordre B, G, R,
permet de régler la luminosité et utilise un tampon d'image en PSRAM.

Le registre Espressif propose aussi `kevincoooool/esp_lcd_st7102` (version
1.0.4), un composant **ESP-IDF** nécessitant ESP-IDF 5.5 ou supérieur. Sa
documentation cible principalement un écran MIPI DSI de 480 × 800 pixels et
ne fournit pas de profil prêt à l'emploi pour le module 480 × 640 de ce kit.
Ce n'est pas une bibliothèque Arduino directement installable avec
`arduino-cli lib install` ; le projet conserve donc WirelessTagTiny.

Les variantes Wireless-Tag TINY sont intégrées au core officiel
**Arduino-ESP32 4.0.0**. Pour ce projet, sélectionner **WT9932P4C61-TINY**
(FQBN `esp32:esp32:wt9932p4c61_tiny`) et garder la PSRAM activée (elle est
activée par défaut pour cette variante). Installer séparément
**WirelessTagTiny 1.0.0** et **LVGL 8.4.x**. Avec Arduino CLI :

```sh
arduino-cli core install esp32:esp32@4.0.0 \
  --additional-urls https://espressif.github.io/arduino-esp32/package_esp32_index.json
arduino-cli lib install WirelessTagTiny@1.0.0
arduino-cli lib install lvgl@8.4.0
```

Le sketch conserve LVGL pour l'interface et transmet ses rectangles de rendu au
pilote officiel.
Le tactile ST7123 est déclaré à LVGL comme pointeur
([Tactile.cpp](./RadioReveil/src/Tactile.cpp)).

#### Pages de l'écran

Trois boutons en bas de l'horloge ouvrent :

- **Menu** : luminosité (5 à 100 %, mémorisée), volume du lecteur et état des
  connexions. La luminosité atténue les couleurs de toute l'image par logiciel :
  elle ne réduit pas nécessairement le rétroéclairage ni la consommation, et
  l'écran noir peut rester lumineux dans une pièce sombre. L'adresse du portail
  et son mot de passe y sont aussi affichés. Les réglages détaillés restent dans
  le portail web.
- **Radios** : les 24 premières radios de la bibliothèque Music Assistant ; un
  appui lance la lecture. À droite : actualiser, arrêter, volume + et −.
- **Caméras** : images des caméras Home Assistant choisies dans le portail
  (onglet Home Assistant, après une recherche des entités). 1 caméra : plein
  écran ; 2 : l'une au-dessus de l'autre ; 3 ou 4 : grille 2 × 2. À partir de
  2 caméras, toucher une image l'affiche en plein écran (640 × 480, rafraîchie
  plus souvent) ; le bouton « Mosaique » revient à l'ensemble.
- **Prévisions** (toucher l'icône météo de l'horloge) : aujourd'hui et les 5
  jours suivants avec icône, temps, températures minimale et maximale de
  l'entité météo choisie. La carte appelle le service Home Assistant
  `weather.get_forecasts` (prévisions quotidiennes, sinon deux fois par jour ou
  horaires, résumées par jour), puis garde le résultat 30 minutes.
  Test PC : [test_mesures.cpp](./test/home_assistant/test_mesures.cpp). Les
  icônes de 48 px sont dans `PoliceMeteo48.c` (Font Awesome, comme celles de
  l'horloge).

« Retour » revient à l'horloge, automatiquement après 1 minute sans appui (5
minutes pour les caméras) ou dès qu'une alarme sonne. La valise des vacances
reste visible sur toutes les pages.

L'onglet **Système** du portail permet d'activer le mode DEBUG, mémorisé après
redémarrage. Activé, l'horloge affiche les secondes ainsi que l'adresse et le
mot de passe du portail. Désactivé (par défaut), elle les masque ; l'accès reste
affiché dans le menu tactile.

##### Caméras : ce que le matériel permet

Le ESP32-P4 a un décodeur JPEG matériel mais pas de décodeur H.264 : la page
affiche des **instantanés** (`/api/camera_proxy`) rafraîchis en boucle, pas de
la vidéo fluide. Cadences mesurées sur la carte avec un faux serveur HA sur le
réseau local ([test/cameras_materiel](./test/cameras_materiel/lancer.sh)) :

| Affichage | Images par seconde et par caméra |
|---|---|
| 4 caméras | environ 1 |
| 2 caméras | environ 1,6 |
| 1 caméra (source 640 × 360) | environ 5,8 |
| 1 caméra (source 1920 × 1080) | environ 2,4 |

Avec un vrai Home Assistant, la cadence dépend aussi du temps que met chaque
caméra à fournir son image. Limites : JPEG non progressif, 1920 × 1080 et 1 Mio
au maximum ; HTTPS obligatoire, comme pour les capteurs.

#### Mode vacances

Le bouton « valise » en bas à droite est gris au repos. Un appui le passe au
rouge : aucune alarme ne sonne, l'alarme en cours et les reports sont annulés,
et le portail affiche un bandeau. Le portail permet aussi d'activer le mode
(onglet Alarmes) et de le désactiver (tous les onglets). Les réglages des alarmes ne sont pas
modifiés : la désactivation les rétablit tels quels. L'état est conservé après
redémarrage. Un horaire passé pendant les vacances n'est pas rattrapé.
L'effacement « Alarmes » désactive aussi le mode vacances.

### Première interface du projet

Le premier sketch est dans [RadioReveil/](./RadioReveil/). Il utilise le pilote
ST7102 de [WirelessTagTiny](https://github.com/Wireless-TAG-Maker/WirelessTagTiny)
et LVGL 8 pour l'interface en paysage. Tourner physiquement le panneau d'un
quart de tour dans le sens horaire.
Le rendu LVGL est converti en RGB888 puis copié à l'écran par la bibliothèque
constructeur.

### Connexion Wi-Fi et heure

Utiliser un réseau 2,4 GHz et connecter l'antenne. Les identifiants enregistrés
depuis le portail ont la priorité. À défaut, le sketch utilise `WIFI_SSID` et
`WIFI_MOT_DE_PASSE` du fichier local privé `RadioReveil/wifi_prive.h`, ignoré par
Git ; le modèle est [wifi_prive.exemple.h](./RadioReveil/wifi_prive.exemple.h).
Si aucune configuration n'est disponible ou si le réseau est inaccessible,
la carte tente d'ouvrir le point d'accès `RadioReveil`.

L'écran indique en haut à gauche l'adresse du portail HTTP, suivie entre
parenthèses du code temporaire à huit chiffres du compte `admin` (identifiant
toujours identique, non affiché). Ce code est également la clé du point d'accès WPA2
et change à chaque démarrage de la carte. Huit caractères sont le minimum WPA2 ;
ce code numérique est moins robuste qu'un mot de passe aléatoire plus long.
Depuis un téléphone connecté au point d'accès,
ouvrir l'adresse affichée, généralement `http://192.168.4.1/`. Lorsque la carte
est connectée au Wi-Fi, son adresse locale permet aussi d'accéder au portail.
Le point d'accès s'arrête après connexion et redémarre si celle-ci est perdue.
Le mode point d'accès du C61 reste à valider sur cette carte.

Le portail recherche les réseaux Wi-Fi visibles et propose les 32 premiers
dans une liste ; le bouton de recherche permet d'actualiser cette liste. Une
recherche peut échouer pendant une tentative de connexion : réessayer ensuite.
Les réseaux masqués ne sont pas proposés.
Après validation du réseau, le portail suit la connexion et revient à l'accueil
si son adresse reste accessible. L'accueil indique le réseau connecté ou
l'échec de la dernière tentative. Si l'adresse change ou si le téléphone perd
la connexion, rejoindre le nouveau réseau ou le point d'accès de secours, puis
ouvrir l'adresse indiquée sur l'écran.

Le portail et le stockage NVS standard ne sont pas chiffrés : utiliser uniquement
un réseau de confiance et ne pas exposer le portail sur Internet. Une personne
ayant accès à la flash peut lire la clé Wi-Fi enregistrée. Les identifiants du
fichier privé sont intégrés dans le binaire et le cache de compilation : ne pas
partager ces fichiers ni communiquer les identifiants dans la conversation.

Le portail comporte les rubriques **Alarmes**, **Wi-Fi**, **Home Assistant**,
**MQTT** et **Système**. Cette dernière indique la version du firmware
**1.00 du 28 décembre 2026**, la mémoire, la fréquence, la flash et le temps
depuis le démarrage.

Dans **Système**, choisir l'effacement du Wi-Fi, de Home Assistant et MQTT, ou
des huit alarmes, puis cocher la confirmation. L'opération redémarre la carte,
interrompt les alarmes et reports en cours et renouvelle le code du portail.
Après effacement Wi-Fi, rejoindre le point d'accès `RadioReveil` avec le nouveau
code affiché : les identifiants éventuellement compilés ne sont pas repris.
En cas d'erreur, l'effacement peut être partiel : le portail le signale et la
carte redémarre pour relire l'état enregistré. Vérifier les réglages et
recommencer si nécessaire.

Cet effacement retire les réglages utilisés par l'application, mais n'est pas
un effacement sécurisé des anciennes données de la flash. Les identifiants
éventuellement compilés dans le firmware restent dans le binaire.

### Paramétrage Home Assistant et MQTT

Dans **Home Assistant**, saisir l'adresse HTTPS du serveur et un jeton d'accès
longue durée, puis enregistrer avant de lancer **Rechercher les entités HA**.
Le champ de certificat CA peut rester vide si le certificat du serveur dépend
d'une autorité publique présente dans le magasin intégré. Pour une autorité
privée ou absente de ce magasin, récupérer son certificat racine PEM auprès de
son administrateur ou du site officiel de l'autorité ; ne jamais fournir de clé
privée. Un certificat CA personnalisé remplace le magasin intégré pour HA.
La carte vérifie le certificat et le nom du serveur, sans désactiver TLS.
L'horloge doit être synchronisée pour vérifier les dates des certificats.
La recherche s'exécute en arrière-plan et ne modifie pas les alarmes.

Après une recherche authentifiée réussie, les listes déroulantes chambre et
jardin proposent les entités `sensor.*`, et celle de météo les `weather.*`.
Les capteurs sont affichés par pages de 100 : enregistrer les sélections avant
de changer de page. Le filtre recherche une chaîne dans les identifiants
`sensor.*`, sans tenir compte des majuscules ASCII ; un filtre vide affiche tous
les capteurs. Chaque recherche ou changement de page interroge à nouveau HA. Les 32
premières entités météo sont proposées et un message précise s'il y en a plus.
Les attributs sont lus en flux pour limiter la mémoire ; la recherche est limitée
à 10 000 entités examinées et 2 Mio par entité. Les listes ne sont pas conservées
après redémarrage : relancer la recherche si nécessaire. Les identifiants
sélectionnés restent enregistrés même lorsque les listes ne sont pas affichées.

Les températures de la chambre et du jardin ainsi qu'un pictogramme dérivé de
la condition `weather.*` s'affichent sur l'écran. Les états des trois entités
sont lus directement en HTTPS auprès de HA, en arrière-plan, toutes les
5 minutes. Chaque dernière valeur valide est conservée au maximum 10 minutes
depuis sa lecture réussie, y compris en cas d'erreur ou de perte Wi-Fi. Après
reconnexion, une nouvelle lecture est demandée immédiatement. Un changement
de configuration HA efface le cache. Les températures conservent leur unité HA
(`°C`, `°F` ou `K`). Sans valeur valide en cache, une entité inconnue ou
indisponible, une unité non prise en charge ou une erreur réseau apparaît sous
la forme `--` pour la température ou `?` pour la météo ; le diagnostic est
consultable dans l'onglet Home Assistant. Les pictogrammes représentent les
conditions météo courantes ; une condition non reconnue donne `?`.

Dans **MQTT**, configurer l'hôte, le port, MQTT ou MQTTS, l'utilisateur,
le mot de passe et, pour une future connexion MQTTS, le certificat CA PEM.
Les ports courants sont 1883 et 8883, mais restent modifiables. À ce stade,
les réglages MQTT sont uniquement enregistrés : la connexion MQTT n'est pas
encore implémentée.

Le jeton HA enregistré est prérempli dans un champ masqué ; un indicateur rouge
signale sa présence. Le bouton en forme d'œil permet de l'afficher ou de le
masquer à nouveau ; il est masqué par défaut. Le champ est accessible en clair depuis le navigateur et
le jeton est transmis lors de l'ouverture de l'onglet HA. Pour le remplacer,
saisir une nouvelle valeur ; pour l'effacer, cocher la case correspondante.
Laisser le champ vide le conserve. Les mots de passe MQTT et certificats ne
sont pas réaffichés. Le jeton et le mot de passe MQTT sont conservés en clair
dans le NVS et transitent en clair entre le navigateur et ce portail HTTP :
réseau de confiance uniquement, jamais d'exposition sur Internet. La recherche
HA, elle, utilise HTTPS et vérifie le certificat avec les autorités intégrées
ou le certificat CA personnalisé.

La compilation nécessite la bibliothèque ArduinoJson 7.4.2, installable avec
`arduino-cli lib install ArduinoJson@7.4.2`, en plus des dépendances existantes.

La carte tente de se reconnecter automatiquement en cas de perte du Wi-Fi.
L'économie d'énergie du modem Wi-Fi est désactivée pour essayer d'améliorer la
réactivité du portail ; cela augmente la consommation et ne garantit pas la
stabilité d'un réseau ou d'un point d'accès.
L'onglet **Système** affiche le niveau de signal Wi-Fi en dBm lorsqu'il est
disponible ; cette mesure permet de diagnostiquer la liaison sans garantir à
elle seule la qualité du réseau.
En haut à droite de l'écran, le pictogramme Wi-Fi indique aussi le signal de
1/4 à 4/4 : `X` signifie déconnecté et `?` que la mesure est indisponible.
La mesure est mise à jour toutes les 15 secondes, en arrière-plan ; elle
représente la réception radio et non la disponibilité du portail ou de HA.
Après connexion, elle synchronise son horloge avec `pool.ntp.org` et
`time.cloudflare.com` et applique le fuseau Europe/Paris, avec ses changements
d'heure d'été et d'hiver. Avant la première synchronisation, l'heure reste
`--:--:--`. Après une perte de réseau, elle continue de tourner mais l'état
Wi-Fi est affiché ; sans RTC externe, elle doit être resynchronisée après
chaque redémarrage. L'état « NTP indisponible » indique une attente prolongée ;
les nouvelles tentatives NTP restent automatiques. Le jour et la date locale
sont affichés sous l'heure.

### Alarmes locales

Le portail permet de configurer huit alarmes : activation, heure, minute, jours
et report de 1 à 120 minutes. Chaque déclenchement est signalé à l'écran ; le
portail permet de l'arrêter ou de le reporter. Le son est décrit dans la section
« Music Assistant et Sendspin » ; il n'y a pas encore de bouton physique de commande.
La section des alarmes indique l'état de synchronisation de l'horloge et, pour
chaque alarme active, si un déclenchement est déjà mémorisé pour le jour courant.

Les réglages et le dernier jour de déclenchement sont conservés ensemble dans
le NVS ; les anciennes configurations sont relues et migrées à leur prochaine
écriture. Une alarme inchangée ne se déclenche qu'une fois par jour local, même
lors du passage à l'heure d'hiver. Modifier son heure ou ses jours, ou la
désactiver puis la réactiver, permet de la déclencher à nouveau le même jour.
Si elle est réarmée pendant la minute programmée, elle se déclenche aussitôt.
Modifier uniquement le report ne la réarme pas. Un report utilise le temps écoulé et n'est pas conservé après
redémarrage. Si l'horloge n'a pas encore été synchronisée après un démarrage,
aucune alarme ne se déclenche. Une minute manquée lors d'un arrêt ou d'un saut
de l'horloge n'est pas rattrapée. Ce premier prototype n'est pas encore validé
comme réveil fiable sur matériel.

## 10. Sources

Informations consultées le 28 décembre 2026 :

1. [Wireless-Tag — ressources matérielles du WT9932P4C61-TINY](https://wiki.wireless-tag.com/docs/en/WT9932P4C61-TINY/board_resources.html)
2. [Wireless-Tag — caractéristiques et brochage du WT9932P4C61-TINY](https://wiki.wireless-tag.com/docs/en/WT9932P4C61-TINY/board_features.html)
3. [Wireless-Tag — guide de développement WT9932P4C61-TINY](https://wiki.wireless-tag.com/docs/en/WT9932P4C61-TINY/development_guide.html)
4. [Wireless-Tag — dépôt WT_BSP, exemples d'affichage LVGL/DSI](https://github.com/Wireless-TAG-Maker/WT_BSP)
5. [Wireless-Tag — bibliothèque Arduino WirelessTagTiny](https://github.com/Wireless-TAG-Maker/WirelessTagTiny)
6. [Espressif — cartes Wireless-Tag TINY pour Arduino-ESP32](https://docs.espressif.com/projects/arduino-esp32/en/latest/boards/wireless-tag-tiny.html)
7. [Espressif Component Registry — pilote ESP-IDF ST7102 de kevincoooool](https://components.espressif.com/components/kevincoooool/esp_lcd_st7102)

Les caractéristiques physiques et brochages ci-dessus sont ceux publiés par le
fabricant. Avant tout raccordement, le schéma électrique et le guide de la
révision exacte de la carte et des modules doivent prévaloir.
