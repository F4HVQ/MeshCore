# mc_rly_ctrl (MeshCore Relays Controller)

Firmware MeshCore (base `simple_secure_chat` / `BaseChatMesh`) pour Heltec WiFi LoRa 32 V3 : commande d'une carte relais 4 voies (GPIO 7, 6, 5, 4, actifs à l'état bas) par messages privés LoRa.

## Compilation et flashage

1. Appliquer le patch sur le fork, branche `main` : `git apply mc_rly_ctrl.patch`
2. `cp examples/mc_rly_ctrl/platformio.local.ini.example platformio.local.ini`, puis renseigner les mots de passe, la position et la clé publique du CTBN (fichier ignoré par git).
3. `pio run -e mc_rly_ctrl_heltec_v3` puis `pio run -e mc_rly_ctrl_heltec_v3 -t upload`

Sans `platformio.local.ini`, la compilation s'arrête avec un `#error` qui nomme le paramètre manquant.

Tests de la logique, sur PC, sans PlatformIO :
`g++ -std=c++11 -Wall -Wextra -fsanitize=address,undefined examples/mc_rly_ctrl/tests/test_logic.cpp -o /tmp/t && /tmp/t`

## Fichiers

| Fichier | Rôle |
|---|---|
| `main.cpp` | Liaison MeshCore, OLED, flash (NVS), séquences GPIO, notifications CTBN |
| `mc_rly_ctrlLogic.h` | Logique pure : grammaire, droits, séquences, anti-rejeu, compteur d'échecs, file de notifications |
| `mc_rly_ctrlMessages.h` | Tous les textes envoyés (réponses, `help`, notifications) |
| `mc_rly_ctrlConfig.h` | Paramètres de compilation et valeurs par défaut |
| `variants/heltec_v3/platformio.ini` | Environnement `mc_rly_ctrl_heltec_v3` (ajouté en fin de fichier) |

## Interprétations à confirmer

- **`help`** seul renvoie le message de l'administrateur (`get raw_status, set passwd ..., get ctbn, set ctbn`) à qui connaît le mot de passe administrateur, et celui de l'utilisateur (`help, ping, on, off, advert`) à qui connaît le mot de passe utilisateur. Un administrateur ne voit donc pas les commandes utilisateur dans son aide : c'est ce que dit le cahier des charges, à confirmer.
- **`help <commande>`** renvoie le texte du tableau 5.2 du cahier des charges tel quel (par exemple `help on` répond `OK ; Relais AD78 actif`). Ces textes ressemblent aux réponses des commandes plutôt qu'à une aide : ils sont à modifier dans `mc_rly_ctrlMessages.h` (`MSG_HELP_*`).
- **`set passwd ...`** répond `OK` (sections 5.7 et 5.8) ; le tableau 5.2 donne `OK ; mot de passe ... modifié`.
- **Niveau des séquences** : `SEQ_ON` / `SEQ_OFF` sont exprimés en état logique du relais (1 = relais actif) ; `RELAY_ACTIVE_LOW` inverse le niveau électrique. Après `on` : relais 2 et 3 actifs ; après `off` : relais 1 actif.
- **Mot de passe** sensible à la casse ; la commande est insensible à la casse.
- **Compteur d'échecs** : 5 échecs d'un même correspondant en moins d'une heure (la fenêtre n'est pas dans le cahier des charges). Le compteur est remis à zéro après un succès ou après la notification.
- **Anti-rejeu** : un message authentifié dont l'horodatage n'est pas strictement supérieur au précédent du même correspondant est ignoré sans réponse. Le tableau (16 correspondants) est conservé en flash.
- **Droits insuffisants** (utilisateur qui envoie une commande admin) : réponse `Droits insuffisants`. Commande inconnue avec un bon mot de passe : `Commande inconnue (help)`.
- **Ligne basse de l'écran** : `id ACTION` sans date, car la carte n'a pas d'horloge fiable.
- **Hash Prefix 2 octets** : tous les envois en flood (adverts, messages, ACK) utilisent un hash de chemin de 2 octets (`PATH_HASH_BYTES`, 1 à 3). Les paquets reçus gardent leur propre taille.
- **Relayage** : le module ne relaie pas les paquets des autres (`ALLOW_FORWARD 0`) et limite son émission à 10 % (`AIRTIME_BUDGET_FACTOR 9`). Les deux se règlent par `-D` dans `platformio.ini`.

## Horloge

La Heltec V3 n'a pas de RTC et MeshCore fait rejeter un advert dont l'horodatage n'est pas plus récent que le précédent. Le firmware avance donc son horloge sur l'horodatage des messages authentifiés, la sauvegarde en flash toutes les 10 minutes et repart au démarrage de cette valeur + 15 minutes.

## Réinitialisation

Appui long de 3 s sur PRG : mots de passe et CTBN reviennent aux valeurs du build, et le tableau anti-rejeu est vidé. L'identité du nœud, les contacts et l'heure sont conservés.

## Limites connues

- Les contacts doivent s'être annoncés (advert) avant que leurs commandes soient acceptées. La table est conservée en flash.
- Le patch a été vérifié par compilation syntaxique contre les headers réels de MeshCore (avec des stubs pour le matériel) et par les tests PC. Il n'a pas été compilé avec la chaîne PlatformIO complète ni testé sur la carte.