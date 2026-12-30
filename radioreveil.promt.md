Tu dois toujours parler en français et commenter le code généré en français; le code doit etre facilement lisible.
Il sera écrait avec la librairie Arduino pour ESP32
Tout fichier de test qui doit etre générer pour tester un morceau de code, doit etre fait dans le dossier "test" situé à la racine du workspace.

Le but de cette application est de réaliser un développement autour du KIT ESP32P4C61-TINY qui est issue d'une campagne Kicstarter : l'écran sur ce kit est tactille

Le KIT sur Kicstarter était détaillé ici : https://www.kickstarter.com/projects/c-h/the-esp32p4c61-tiny/description
De la documentation semble disponible sur la page GitHub pour ce kit: https://github.com/wireless-tag-com et ses sous-pages / liens

Un autre kit un peu identique a égélement été produit sur Kickstarter sous le nom de "ESP32-P461-S1" et des informations sont dispo sur la page Kickstarter (https://www.kickstarter.com/projects/c-h/the-esp32-p461-s1/description) et également sur la meme page GitHub.
La différence avec le projet "tiny" est que ce projet contient une carte bien plus complete avec un port ethernet, un bus CAN, un bus RS485, un port USB 2 type A, un port CTP et un ecran bien plus grand en résolution mais toujours pas tactille de mémoire.

Notre KIT est accessible via le port /dev/ttyACM0

Le bianire arduino-cli est disponible sur cette machine

Sur notre Tiny, nous n'avons pas besoin de toute cette connectique, juste les 2 ESP, l'écran, la caméra et un micro de type INMP441, du lecteur de carte SD éventuellement et de quelques boutons qui seront connectés sur le bus de l'esp32-P4 pour le control des pages de l'écran et un Module DAC stéréo I2S de type UDA1334A ou GY-PCM5102 ou MAX98357; je pensais ajouter un détecteur de lumiere de façon a ce que l'écran se coupe quand une certaine heure est passée et qu'il fait noir dans la chambre (je dors).

L'idée pour utiliser de ce KIT est de produire un genre de radio réveil un peu plus évolué que l'habituel radio réveil vendu en boutique. Parmi les fonctions auquelles je pense, il y a:

- Réveil intelligent : produire un radio réveil avec ses pages de configuration qui permettent de sélectionner 8 types réveils qui incluront l'heure & minute ou le réveil doit se lancer, la staion radio souhaitée ou la musique à passer (dispo en UPNP sur le réseau), le niveau sonore ainsi que possibilité de monter le volume durant un certain temps jusqu'au volume max défini, ainsi que le ou les jours ou ce réveil doit fonctionner.
Lorsque le réveil sonne ou lance l'écoute d'une radio, l'écran dooit afficher la météo ainsi que la température d'un capteur de temperature et d'hygrometrie placé à l'exterieur et connecté sur HA
Un bouton doit etre prévu pour arréter le réveil, un autre bouton doit aussi etre prévu pour relancer le réveil dans un laps de temps prédéfini dans la gestion du réveil.

- Appareil capable d'afficher des photos aléatoire lorsque l'heure du couché n'est pas encore arrivé ou qu'il fait encore jour, je souhaite afficher des photos de certains albums de mon serveur immich : il faut donc une interface dans les pages de l'écran qui me permet de sélectionner les albums disponible sur le serveur immich et qui seront alors utilisé pour faire un slide show des photos sur l'écran.

- Durant mes périodes de sommeil, il se peut que je sois réveillé et j'aimerais que ce module comptabilise mes réveils (présence de bruit durant le début de mon sommeil - qui doit etre détecté - et la fin de mon sommeil le matin) et lévés qui pevent etre détectés par un autre capteur dans la maison : je souhaite faire un grpahique du nombre de reveils et des levés durant la nuit sur HA.

- Posséder un affichage qui permet de piloter une liste d'interupteur (a definir par l'utilisateur dans une page de configuration) et qui sont pilotés par HA

- Journal de bord : Afficher les éléments d'un ou plusieurs planning disponible dans HA

- proposer un Mode vacances	qui désactive tout réveil : s'il est activé, il doit apparaitre sur tous les écrans y compris affichage lors de l'affichage de photo

- Système audio capable de recevoir un flux audio depuis music assistant ou via DLNA

- Le micro servira pour la détection vocale et lancer des flux / commandes vers HA

- La caméra servira a détecter des personnes alors que HA indique que je ne suis pas à la maison; la détection devra etre envoyé à HA avec un flux vidéo


Coté fonctionnalités je retiens : 

- gestion des écrans via LVGL
- gestion des échanges avec Home Assistant via MQTT et bien sur du Wifi 
- développement en plusieurs étapes 

Étape	Développement
1	    Écran tactile, interface LVGL et affichage de l'heure
2	    Connexion Wi-Fi et communication MQTT avec Home Assistant
3	    Réveil, alarmes et météo
4	    Audio, radio Internet et haut-parleur
5	    Caméra et détection de présence
6	    Assistant vocal et interactions intelligentes

Sachant que les prioritées de développement sont : 
1 - Affichage de l'heure avec tempserature & hygrométrie de la chambre + temperature et météo exterieur
2 - Gestion du réveil avec ses alamrmes 
3 - Gestion des Radios et de la musique depuis différentes sources
4 - Gestion de l'écran de veille
5 - tout le reste mais par étapes et par options



Quelques sources intéressantes :

https://registry.piolabs.com/libraries/wireless-tag-maker/WirelessTagTiny

https://github.com/Wireless-TAG-Maker/WT_BSP

https://github.com/Wireless-TAG-Maker/WT_BSP/blob/main/README.md

le kit décrit dans les page de ce projet Kickstarter "https://www.kickstarter.com/projects/c-h/the-esp32p4c61-tiny/description" est bien un WT9932P4C61-TINY de Wireless-Tag




