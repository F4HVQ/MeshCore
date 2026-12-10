# mc_rly_ctrl (MeshCore Relays Controller)

Firmware MeshCore (base `simple_secure_chat` / `BaseChatMesh`) pour Heltec WiFi LoRa 32 V3 : bascule séquencée entre deux équipements radio (MRPS et AD78, avec commutation d'un relais coax) par messages privés LoRa. Carte relais 4 voies sur GPIO 7, 6, 5, 4, actifs à l'état bas.

## Compilation et flashage

1. Appliquer le patch sur la branche `relays_controller` : `git apply mc_rly_ctrl_v3.patch`
2. `cp examples/mc_rly_ctrl/platformio.local.ini.example platformio.local.ini`, puis renseigner les mots de passe, la position et la clé publique du CTBN (fichier ignoré par git).
3. `pio run -e mc_rly_ctrl_heltec_v3` puis `pio run -e mc_rly_ctrl_heltec_v3 -t upload`

Sans `platformio.local.ini`, la compilation s'arrête avec un `#error` qui nomme le paramètre manquant. Des `static_assert` refusent aussi deux mots de passe identiques, un mot de passe hors 5 à 16 caractères et une clé CTBN qui ne fait pas 64 caractères. Les anciens noms (`PASSWD_ADM`, `PASSWD_USER`, `LATITUDE`, `LONGITUDE`, `CTBN`) restent acceptés.

Tests de la logique, sur PC, sans PlatformIO :
`g++ -std=c++11 -Wall -Wextra -fsanitize=address,undefined examples/mc_rly_ctrl/tests/test_logic.cpp -o /tmp/t && /tmp/t`

## Fichiers

| Fichier | Rôle |
|---|---|
| `main.cpp` | Liaison MeshCore, OLED, flash (NVS, SPIFFS), relais, watchdog, notifications CTBN, commandes de test (`MRC_TEST`) |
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

Une seule notion : les **favoris MeshCore** (`flags & 0x01`) sont le CTBN et les contacts ayant fourni un mot de passe valide.

- Contact temporaire : ajouté automatiquement à réception d'un advert (type chat). Non conservé : vide à chaque démarrage. Au plus `MC_MAX_CONTACTS` (100) ; au-delà, le plus ancien (`lastmod`) est effacé. Le CDC écrit `MC_MAX_CONCTACTS` (faute de frappe) : les deux orthographes sont acceptées.
- Favori : jamais écrasé par MeshCore. Au plus `MC_MAX_FAVORITES` (50, CTBN compris). Au-delà, le favori le plus ancien (hors CTBN) redevient un contact ordinaire (donc temporaire, soumis au plafond ci-dessus). L'ancienneté est `lastmod`, mis à jour à chaque authentification valide (un advert le met aussi à jour).
- Les favoris sont conservés en flash (`/favorites`, sauvegarde au plus toutes les 30 s).
- Table MeshCore : `MAX_CONTACTS=150` (≥ `MC_MAX_FAVORITES` + `MC_MAX_CONTACTS`, vérifié par `static_assert`).
- Les anciens fichiers `/contacts` et `/whitelist` sont supprimés au premier démarrage : chaque utilisateur doit renvoyer un advert une fois, et le CTBN s'appelle `CTBN` jusqu'à son prochain advert.

## Advert

Flood au démarrage, toutes les `MC_FLOOD_ADVERT_INTERVAL_H` heures et sur commande `advert`. Avec `MC_ADVERT_WITH_LOCATION=false` (défaut) seul le nom est envoyé ; avec `true`, la position `RLY_CTRL_LATITUDE` / `RLY_CTRL_LONGITUDE` est ajoutée (ces deux paramètres ne sont alors obligatoires que dans ce cas).

## Environnement de test

`pio run -e mc_rly_ctrl_heltec_v3_test -t upload` (jamais en production). Limites réduites : 3 favoris, 3 temporaires, table de 6. Commandes (mot de passe admin) :

| Commande | Effet |
|---|---|
| `test wdt` | répond, puis bloque `loop()` 3 s plus tard : reset watchdog attendu ~30 s après (`mc_rly_ctrl démarré (watchdog)`) |
| `test panic` | plantage volontaire : cause `panic` |
| `test fill tmp N` | ajoute N faux contacts temporaires |
| `test fill fav N` | ajoute N faux favoris (authentifiés) |
| `get contacts` | `fav 2/3 \| tmp 3/3 \| table 5/6` |
| `get contacts all` | liste `C` (CTBN), `F` (favori), `T` (temporaire) avec nom et 4 hex de clé |

Scénarios : `test fill tmp 10` (temporaires plafonnés à 3, CTBN conservé) ; `test fill fav 5` (favoris plafonnés à 3, le plus ancien redevient temporaire puis est effacé) ; `reboot` puis `get contacts all` (temporaires vides, favoris restaurés) ; un vrai téléphone qui envoie un mot de passe valide entre en favori et fait sortir le plus ancien.

## Notifications au CTBN

Démarrage (avec la cause : `normal`, `reboot`, `watchdog`, `panic`, `brownout`), 5 mauvais mots de passe, `ad78`, `mrps`, `advert`, `set passwd`, `set ctbn` (à l'ancien et au nouveau CTBN), `factory_reset`, `reboot`. Pas de notification quand l'expéditeur est le CTBN.

Premier envoi direct (si le chemin est connu), puis réessais en flood. Au plus 5 essais, avec une attente croissante de 5 s, 10 s, 15 s… Pour `reboot`, le redémarrage attend l'ACK de la notification pendant au plus 20 s.

## Sécurité

- Mot de passe invalide : jamais de réponse. Le CTBN est notifié après 5 échecs du même correspondant en moins d'une heure.
- Anti-rejeu : un horodatage non strictement croissant pour un correspondant est ignoré. Le tableau (32 correspondants) est conservé en flash.
- Watchdog matériel (task watchdog ESP32, `WDT_TIMEOUT_S=30`).
- Erreur radio au démarrage : nouvel essai (redémarrage) après 60 s.

## Horloge

La Heltec V3 n'a pas de RTC. MeshCore fait rejeter un advert dont l'horodatage n'est pas plus récent que le précédent, donc l'heure ne doit pas redescendre sous celle du dernier advert émis.

- Sauvegarde en flash toutes les 10 minutes. Au démarrage : le plus grand de l'heure sauvegardée et de l'heure du dernier advert émis + 1 s. Aucune marge n'est ajoutée (une marge de 15 min ajoutée à chaque redémarrage se cumulait : 7 redémarrages = 1 h 45 d'avance).
- Chaque message authentifié recale l'horloge sur son horodatage, de 15 minutes au plus par message (`CLOCK_MAX_ADVANCE_S`), en avance comme en retard. Un retard de l'émetteur inférieur à 60 s est ignoré (`CLOCK_BACK_TOLERANCE_S`).
- Un recul de l'horloge efface l'heure du dernier advert : les pairs ignorent alors les adverts du module jusqu'à ce que l'heure rattrape l'ancienne valeur. Les messages privés ne sont pas concernés.
- Après une longue coupure ou une horloge très décalée, il faut donc plusieurs messages authentifiés (par exemple `ping`) pour rattraper l'heure réelle.

## Limites connues

- Le patch a été vérifié par compilation syntaxique (C++11) contre les headers réels de MeshCore, avec des stubs pour le matériel, et par les tests PC. Il n'a pas été compilé avec la chaîne PlatformIO complète ni testé sur la carte.
- Le maintien des broches pendant un reset logiciel (`gpio_hold_en`) est à vérifier sur la carte. S'il ne tient pas, les relais retombent brièvement pendant le reset puis reviennent à l'état mémorisé. Dans ce cas, mettre `RLY_GPIO_HOLD=0` pour rejouer la séquence complète depuis `RLY_SEQ_INIT`.
