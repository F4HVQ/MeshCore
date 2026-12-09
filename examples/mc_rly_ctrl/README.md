# mc_rly_ctrl (MeshCore Relays Controller)

Firmware MeshCore (base `simple_secure_chat` / `BaseChatMesh`) pour Heltec WiFi LoRa 32 V3 : bascule séquencée entre deux équipements radio (MRPS et AD78, avec commutation d'un relais coax) par messages privés LoRa. Carte relais 4 voies sur GPIO 7, 6, 5, 4, actifs à l'état bas.

## Compilation et flashage

1. Appliquer le patch sur la branche `relays_controller` : `git apply mc_rly_ctrl_v2.patch`
2. `cp examples/mc_rly_ctrl/platformio.local.ini.example platformio.local.ini`, puis renseigner les mots de passe, la position et la clé publique du CTBN (fichier ignoré par git).
3. `pio run -e mc_rly_ctrl_heltec_v3` puis `pio run -e mc_rly_ctrl_heltec_v3 -t upload`

Sans `platformio.local.ini`, la compilation s'arrête avec un `#error` qui nomme le paramètre manquant. Des `static_assert` refusent aussi deux mots de passe identiques, un mot de passe hors 5 à 16 caractères et une clé CTBN qui ne fait pas 64 caractères. Les anciens noms (`PASSWD_ADM`, `PASSWD_USER`, `LATITUDE`, `LONGITUDE`, `CTBN`) restent acceptés.

Tests de la logique, sur PC, sans PlatformIO :
`g++ -std=c++11 -Wall -Wextra -fsanitize=address,undefined examples/mc_rly_ctrl/tests/test_logic.cpp -o /tmp/t && /tmp/t`

## Fichiers

| Fichier | Rôle |
|---|---|
| `main.cpp` | Liaison MeshCore, OLED, flash (NVS, SPIFFS), relais, watchdog, notifications CTBN |
| `MrcLogic.h` | Logique pure : grammaire, droits, séquences, anti-rejeu, compteur d'échecs, file de notifications |
| `MrcMessages.h` | Tous les textes envoyés (réponses, `help`, notifications) |
| `MrcConfig.h` | Paramètres de compilation, valeurs par défaut et contrôles |
| `variants/heltec_v3/platformio.ini` | Environnement `mc_rly_ctrl_heltec_v3` |

## Commandes

`<mot_de_passe> <commande> [arguments]` en message privé. Commande insensible à la casse, mot de passe sensible à la casse.

| Commande | user | adm | Réponse |
|---|---|---|---|
| `help`, `help <commande>` | oui | oui | aide selon le mot de passe ; l'aide d'une commande admin est refusée à user |
| `ping` | oui | oui | `Pong !` |
| `ad78` / `mrps` | oui | oui | `Séquence en cours ...` puis `AD78 actif` / `MRPS actif` |
| `advert` | oui | oui | flood advert, `Advert envoyé` |
| `get status` | oui | oui | `AD78 actif`, `MRPS actif`, `Etat initial ...` ou `Séquence en cours ...` |
| `get raw_status` | non | oui | `1:G7 OFF ; 2:G6 ON ; ...` (état logique) |
| `get ctbn` | non | oui | `CTBN : nom (clé 12 hex)` |
| `set passwd user\|adm <mdp>` | non | oui | `OK` ; refusé si identique à l'autre mot de passe |
| `set ctbn <nom \| clé 12 hex \| clé 64 hex>` | non | oui | `OK` ; le contact doit être connu (sauf clé 64 hex) |
| `factory_reset` | non | oui | mots de passe et CTBN reviennent aux valeurs du build |
| `reboot` | non | oui | `Redémarrage ...` |

`factory_reset` est aussi accepté **sans mot de passe** quand il vient du CTBN (message réduit à `factory_reset`). C'est le moyen de récupération à distance.

Pendant une séquence, `ad78`, `mrps`, `advert` et `reboot` sont refusées (`Occupé : séquence en cours, commande refusée`).

## Séquences et redémarrage

- Le délai `RLY_SEQ_DELAY_MS` ne s'applique qu'après un changement effectif d'un relais : une étape sans effet (relais déjà dans l'état voulu, relais 4) est immédiate.
- La cible (`ad78` ou `mrps`) est mémorisée en flash **avant** la séquence, et l'état des 4 relais après chaque étape.
- Au démarrage, la dernière cible est rejouée en entier, après `RLY_SEQ_DELAY_MS`. Une séquence interrompue par une coupure est donc terminée.
- Mise sous tension ou brownout : les relais partent de `RLY_SEQ_INIT` (tous OFF) puis la séquence est rejouée.
- Reset logiciel, `reboot` ou watchdog : les broches sont maintenues par `gpio_hold_en` (`RLY_GPIO_HOLD=1`). Le firmware reprend l'état mémorisé sans impulsion, et le rejeu ne change rien.
- Premier démarrage (flash vide) : `RLY_SEQ_INIT`, aucune séquence jouée.

## Contacts

- Liste temporaire : contacts ajoutés automatiquement à réception d'un advert (type chat). Elle n'est pas conservée : elle est vide à chaque démarrage. Table pleine : le plus ancien contact non protégé est écrasé.
- Liste blanche : tout contact qui envoie un mot de passe valide y entre (au plus `MC_MAX_CONTACTS`, le plus ancien est sorti). Elle est conservée en flash (`/whitelist`) avec le CTBN. Ces contacts sont protégés contre l'écrasement.
- La table MeshCore (`MAX_CONTACTS=201`) contient les deux listes et le CTBN.
- L'ancien fichier `/contacts` (v1) est supprimé au premier démarrage. Après la mise à jour, chaque utilisateur doit s'annoncer (advert) une fois, et le CTBN s'appelle `CTBN` jusqu'à son prochain advert.

## Notifications au CTBN

Démarrage (avec la cause : `normal`, `reboot`, `watchdog`, `panic`, `brownout`), 5 mauvais mots de passe, `ad78`, `mrps`, `advert`, `set passwd`, `set ctbn` (à l'ancien et au nouveau CTBN), `factory_reset`, `reboot`. Pas de notification quand l'expéditeur est le CTBN.

Premier envoi direct (si le chemin est connu), puis réessais en flood. Au plus 5 essais, avec une attente croissante de 5 s, 10 s, 15 s… Pour `reboot`, le redémarrage attend l'ACK de la notification pendant au plus 20 s.

## Sécurité

- Mot de passe invalide : jamais de réponse. Le CTBN est notifié après 5 échecs du même correspondant en moins d'une heure.
- Anti-rejeu : un horodatage non strictement croissant pour un correspondant est ignoré. Le tableau (32 correspondants) est conservé en flash.
- Watchdog matériel (task watchdog ESP32, `WDT_TIMEOUT_S=30`).
- Erreur radio au démarrage : nouvel essai (redémarrage) après 60 s.

## Horloge

La Heltec V3 n'a pas de RTC et MeshCore fait rejeter un advert dont l'horodatage n'est pas plus récent que le précédent. Le firmware avance donc son horloge sur l'horodatage des messages authentifiés, la sauvegarde en flash toutes les 10 minutes et repart au démarrage de cette valeur + 15 minutes.

## Limites connues

- Le patch a été vérifié par compilation syntaxique (C++11) contre les headers réels de MeshCore, avec des stubs pour le matériel, et par les tests PC. Il n'a pas été compilé avec la chaîne PlatformIO complète ni testé sur la carte.
- Le maintien des broches pendant un reset logiciel (`gpio_hold_en`) est à vérifier sur la carte. S'il ne tient pas, les relais retombent brièvement pendant le reset puis reviennent à l'état mémorisé. Dans ce cas, mettre `RLY_GPIO_HOLD=0` pour rejouer la séquence complète depuis `RLY_SEQ_INIT`.
