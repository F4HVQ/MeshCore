# Cahier des charges (CDC) : mc_rly_ctrl

- [Cahier des charges (CDC) : mc\_rly\_ctrl](#cahier-des-charges-cdc--mc_rly_ctrl)
  - [Contexte](#contexte)
    - [Objectif](#objectif)
    - [Environnement](#environnement)
  - [Matériel](#matériel)
  - [Paramètres MeshCore (preset / noeud)](#paramètres-meshcore-preset--noeud)
  - [Paramètres de compilation](#paramètres-de-compilation)
    - [`platformio.local.ini`](#platformiolocalini)
    - [`platformio.ini`](#platformioini)
    - [Priorité entre build et flash](#priorité-entre-build-et-flash)
  - [Commandes radio](#commandes-radio)
    - [Grammaire](#grammaire)
    - [Droits](#droits)
    - [Description des actions / Format de réponse](#description-des-actions--format-de-réponse)
      - [help](#help)
      - [help command](#help-command)
      - [ping](#ping)
      - [ad78](#ad78)
      - [mrps](#mrps)
      - [advert](#advert)
      - [status](#status)
      - [get raw\_status](#get-raw_status)
      - [get ctbn](#get-ctbn)
      - [set ctbn args](#set-ctbn-args)
      - [set passwd user args](#set-passwd-user-args)
      - [set passwd adm args](#set-passwd-adm-args)
      - [reset\_params](#reset_params)
      - [reboot](#reboot)
  - [Configuration locale (USB série)](#configuration-locale-usb-série)
    - [Principe](#principe)
    - [Commandes](#commandes)
    - [Contrôle des valeurs](#contrôle-des-valeurs)
    - [Prise en compte et priorité](#prise-en-compte-et-priorité)
  - [Points techniques MeshCore](#points-techniques-meshcore)
    - [Contacts](#contacts)
    - [Horloge](#horloge)
    - [Anti-rejeu](#anti-rejeu)
  - [Séquences GPIO](#séquences-gpio)
    - [Etat initial](#etat-initial)
    - [Redémarrage](#redémarrage)
    - [ad78](#ad78-1)
    - [mrps](#mrps-1)
    - [divers](#divers)
  - [Notifications au CTBN](#notifications-au-ctbn)
  - [Adverts](#adverts)
  - [Affichage OLED (128×64)](#affichage-oled-12864)
  - [Sécurité](#sécurité)
  - [Livrable](#livrable)

## Contexte

| Élément            | Valeur                                                                        |
| ------------------ | ----------------------------------------------------------------------------- |
| Nom du projet      | mc_rly_ctrl (MeshCore Relays Controller)                                      |
| Dépôt de référence | [lien](https://github.com/meshcore-dev/meshcore)                              |
| branche            | main                                                                          |
| Exemple de base    | [x] simple_secure_chat / BaseChatMesh                                         |
| Fork personnel     | [lien](https://github.com/F4HVQ/MeshCore)                                     |
| Branche            | [relays_controller](https://github.com/F4HVQ/MeshCore/tree/relays_controller) |

### Objectif

Piloter l'allumage et l'extinction de 3 équipements de façon séquencée.

- Equipement 1 "MRPS"
- Equipement 2 "RLY_COAX"
- Equipement 3 "AD78"

A la réception de la commande "ad78", basculer sur l'équipement 3 "AD78" en suivant la séquence :
1. Eteindre "MRPS"
2. Attendre 2 secondes
3. Allumer "RLY_COAX"
4. Attendre 2 secondes
5. Allumer "AD78"

A la réception de la commande "mrps", basculer sur l'équipement 1 "MRPS" en suivant la séquence :
1. Eteindre "AD78"
2. Attendre 2 secondes
3. Eteindre "RLY_COAX"
4. Attendre 2 secondes
5. Allumer "MRPS"

### Environnement

Les équipements sont dans un bâtiment inaccessible physiquement (ou très difficilement)

## Matériel

| Élément                   | Référence                                                                                            | Broches utilisées | Remarques                                 |
| ------------------------- | ---------------------------------------------------------------------------------------------------- | ----------------- | ----------------------------------------- |
| Carte MCU/LoRa            | [lien](https://heltec.org/project/wifi-lora-32-v3)                                                   | par défaut        | OLED intégré                              |
| Carte relais 4 voies      | [lien](https://www.amazon.fr/-/en/Yizhet-Channels-Optocoupler-Compatible-Raspberry/dp/B0BRKBK4YR/)   | GPIO [7, 6, 5, 4] | Logique : [ ] active HIGH  [x] active LOW |
| Convertisseur 3,3 V / 5 V | [lien](https://www.amazon.co.uk/EPLZON-Converter-Bi-Directional-Compatible-Raspberry/dp/B09R1QG957/) |                   | bi-directionnel                           |

## Paramètres MeshCore (preset / noeud)

Valeurs par défaut du build.
Tous ces paramètres sont modifiables par la liaison série USB (voir « Configuration locale (USB série) »).

| Paramètre          | Valeur       | Remarques |
| ------------------ | ------------ | --------- |
| Région / bande     | EU868        |           |
| Preset             | EU/UK 868    |           |
| Fréquence (MHz)    | 869.618      |           |
| SF / BW (kHz) / CR | 8 / 62.5 / 8 |           |
| Puissance TX (dBm) | 22           |           |
| Nom du nœud        | TST_RLY      |           |
| Hash Prefix	       | 2            |           |
| Latitude  	       | 48.0         |           |
| Longitude	         | 2.0          |           |

## Paramètres de compilation

### `platformio.local.ini`

non versionné

| Paramètre              | Valeur par défaut | Modifiable par radio ? | Modifiable par série ? | Remarques                               |
| ---------------------- | ----------------- | ---------------------- | ---------------------- | --------------------------------------- |
| `rly_ctrl_passwd_adm`  | xxxxx             | oui                    | oui                    | Mot de passe initial. Pourra être modifié par une commande ; ASCII, sans espace ; casse : sensible ; min = 5 ; max = 16 |
| `rly_ctrl_passwd_user` | yyyyy             | oui                    | oui                    | Mot de passe initial. Pourra être modifié par une commande ; ASCII, sans espace ; casse : sensible ; min = 5 ; max = 16 |
| `ctbn_pubkey`          | aaaa...aaaa       | oui                    | oui                    | clé publique 64 hex ; Il s'agit d'un autre noeud MeshCore à qui il faut tenir au courant; C'est un poste de supervision qui reçoit les notifications |

Les 2 mots de passe : `rly_ctrl_passwd_adm` et `rly_ctrl_passwd_user` ne peuvent pas être identiques.
Ces paramètres peuvent être réinitilisés par radio via la commande `reset_params`

### `platformio.ini`

Les paramètres marqués « série : oui » ne sont que des valeurs par défaut : une valeur enregistrée en flash par la liaison série l'emporte (voir « Prise en compte et priorité »).

| Paramètre                            | Valeur            | Série | Remarques                                                                               |
| ------------------------------------ | ----------------- | ----- | --------------------------------------------------------------------------------------- |
| `MC_NAME`                            | FR78 BDRC TESTRLY | oui   | 1 à 31 caractères                                                                       |
| `MC_FREQ`                            | 869.618           | oui   | MHz                                                                                     |
| `MC_SF`                              | 8                 | oui   | Spreading                                                                               |
| `MC_BW`                              | 62.5              | oui   | Bandwidth                                                                               |
| `MC_CR`                              | 8                 | oui   | Coding Rate                                                                             |
| `MC_HASH_PREFIX`                     | 2                 | non   | octets                                                                                  |
| `MC_FLOOD_ADVERT_INTERVAL_H`         | 6                 | oui   | heure                                                                                   |
| `MC_ADVERT_WITH_LOCATION`            | false             | oui   | Envoyer la position dans l'advert                                                       |
| `MC_PWR`                             | 22                | oui   | dBm                                                                                     |
| `MC_FREQ_MIN`                        | 863.0             | non   | MHz ; limite basse de la bande, appliquée aux saisies série                             |
| `MC_FREQ_MAX`                        | 870.0             | non   | MHz ; limite haute de la bande, appliquée aux saisies série                             |
| `MC_PWR_MAX`                         | 22                | non   | dBm ; limite haute de la puissance, appliquée aux saisies                               |
| `MC_MAX_FAVORITES`                   | 50                | non   | Nombre maximum de favoris, CTBN compris                                                 |
| `MC_MAX_CONTACTS`                    | 100               | non   | Nombre maximum de contacts temporaires                                                  |
| Broches GPIO de sortie (ordre 1 à 4) | 7, 6, 5, 4        | non   |                                                                                         |
| `RLY_ACTIVE_LOW`                     | true              | non   |                                                                                         |
| `RLY_GPIO_HOLD`                      | true              | non   |                                                                                         |
| `RLY_SEQ_INIT`                       | `7:0,6:0,5:0,4:0` | non   | Etat initial ; format `broche:niveau`, dans l'ordre ; niveau logique, 1 = relais excité |
| `RLY_SEQ_AD78`                       | `7:0,6:1,5:1,4:0` | non   | format `broche:niveau`, dans l'ordre ; niveau logique, 1 = relais excité                |
| `RLY_SEQ_MRPS`                       | `5:0,6:0,7:1,4:0` | non   | format `broche:niveau`, dans l'ordre ; niveau logique, 1 = relais excité                |
| `RLY_SEQ_DELAY_MS`                   | 2000              | non   | milliseconde                                                                            |
| `RLY_PRG_FACTORY_RESET`              | true              | non   |                                                                                         |
| `WDT_TIMEOUT_S`                      | 30                | non   | secondes ; le timeout du watchdog                                                       |
| `SCREEN_TIMEOUT_S`                   | 120               | non   | secondes ; le délai avant extinction de l'écran                                         |
| `CLOCK_MAX_ADVANCE_S`                | 900               | non   | secondes ; pas maximal de correction de l'horloge par message authentifié               |
| `CLOCK_BACK_TOLERANCE_S`             | 60                | non   | secondes ; retard de l'émetteur ignoré                                                  |

La carte relais dispose de 4 relais. Seuls 3 sont utilisés. Le 4ème est toujours à OFF.

### Priorité entre build et flash

Les paramètres modifiables par radio ou par la liaison série sont stockés en flash.
- [x] La valeur en flash l'emporte sur celle du build **(proposé)**

## Commandes radio

Tous les messages s'effectuent par l'intermédiaire de messages privés MC

### Grammaire

`<mot_de_passe> <commande> [arguments]`

- Séparateur : 1 ou plusieurs espace(s)
- Casse : insensible

### Droits

adm ⊇ user

| Commande            | user | adm |
| ------------------- | ---- | --- |
| help                | oui  | oui |
| ping                | oui  | oui |
| ad78                | oui  | oui |
| mrps                | oui  | oui |
| advert              | oui  | oui |
| status              | oui  | oui |
| get raw_status      | non  | oui |
| get ctbn            | non  | oui |
| set ctbn ...        | non  | oui |
| set passwd user ... | non  | oui |
| set passwd adm ...  | non  | oui |
| reset_params        | non  | oui |
| reboot              | non  | oui |

### Description des actions / Format de réponse

#### help

En fonction du mot de passe, renvoyer le message d'aide associé :

si `rly_ctrl_passwd_adm` :
`Help : ping, ad78, mrps, advert, status, get raw_status, get ctbn, set ctbn, set passwd user|adm, factory_reset, reboot | Details : help <command>`

si `rly_ctrl_passwd_user` :
`Help : ping, ad78, mrps, advert, status | Details : help <command>`

#### help command

Renvoie le message suivant :

| help commande       | Message à renvoyer                       | Remarques |
| ------------------- | ---------------------------------------- | --------- |
| help                | ``                                       | Rien      |
| ping                | `Renvoie un message`                     |           |
| ad78                | `Bascule sur AD78 (coupe MRPS)`          |           |
| mrps                | `Bascule sur MRPS (coupe AD78)`          |           |
| advert              | `Envoie un advert`                       |           |
| status              | `Renvoie l'état actuel`                  |           |
| get raw_status      | `Récupère les états des ports GPIO`      |           |
| get ctbn            | `Renvoie l'identité du CTBN`             |           |
| set ctbn ...        | `Modifie l'identité du CTBN`             |           |
| set passwd user ... | `Modifie le mot de passe utilisateur`    |           |
| set passwd adm ...  | `Modifie le mot de passe administrateur` |           |
| reset_params        | `Réinitialise les paramètres usine`      |           |
| reboot              | `Redémarre le système`                   |           |

#### ping

Envoyer le message suivant `Pong !`

#### ad78

- Envoie le message `Séquence en cours ...`
- Exécute la séquence adéquate
- A la fin de la séquence, envoyer le message `AD78 actif`

#### mrps

- Envoie le message `Séquence en cours ...`
- Exécute la séquence adéquate
- A la fin de la séquence, envoyer le message `MRPS actif`

#### advert

Envoie un flood advert

#### status

Si la dernière séquence effectuée était `ad78`, envoyer le message `AD78 actif`
Si la dernière séquence effectuée était `mrps`, envoyer le message `MRPS actif`

#### get raw_status

Récupère l'état des ports GPIO et renvoie le message `1:G7 etat ; 2:G6 etat ; 3:G5 etat ; 4:G4 etat`
avec `etat`, correspondant à l'état actuel du port

#### get ctbn

Récupère l'identité du CTBN (le nom et la clé (12 caractères hex)), envoie le message `CTBN : nom (clé)`

#### set ctbn args

Modifie l'identité du CTBN avec celui spécifié par `args`.
`args` est le nom ou la clé publique sur 12 caractères

#### set passwd user args

Modifie le mot de passe utilisateur avec celui spécifié en argument `args`
Suite à l'execution de la modification, envoyer le message `OK`

- Stockage en flash en clair
- Les 2 mot de passe : `rly_ctrl_passwd_adm`, `rly_ctrl_passwd_user` ne peuvent pas être identiques

#### set passwd adm args

Modifie le mot de passe administrateur avec celui spécifié en argument `args`
Suite à l'execution de la modification, envoyer le message `OK`

- Stockage en flash en clair
- Les 2 mot de passe : `rly_ctrl_passwd_adm`, `rly_ctrl_passwd_user` ne peuvent pas être identiques

#### reset_params

Réinitialise les paramètres `rly_ctrl_passwd_adm`, `rly_ctrl_passwd_user` et `ctbn_pubkey` avec les valeurs spécifiées dans le fichier platformio.local.ini
`reset_params` est aussi accepté **sans mot de passe** quand il vient du CTBN (message réduit à `reset_params`). C'est le moyen de récupération à distance.
`reset_params` ne modifie ni le nom, ni la position, ni les paramètres radio, ni les paramètres d'advert : ceux-ci ne se changent que par la liaison série.

#### reboot

Redémarre le système

## Configuration locale (USB série)

### Principe

Permet la mise en service et la configuration sur place, sans recompiler et sans application dédiée.

- Liaison : port USB de la carte, 115200 bauds, 8N1. Tout terminal série convient (moniteur série de VS Code / PlatformIO, PuTTY, « Serial USB Terminal » sur Android avec un câble OTG).
- Une commande par ligne, terminée par LF ou CR+LF. Ligne de 160 caractères au plus.
- Accès physique : aucun mot de passe. Il n'y a pas de configuration par la liaison série à distance.
- Séparateur : 1 ou plusieurs espaces. Mots-clés insensibles à la casse ; les valeurs (nom du nœud) conservent leur casse.
- Lors de la configuration locale les commandes par radio sont refusées.
- Réponse : `OK` (ou la valeur demandée) si la commande est acceptée, sinon `Erreur : <raison>` (voir « Contrôle des valeurs »). Une commande inconnue répond `Erreur : commande inconnue (help)`.
- Aucun mot de passe, aucune commande de relais (`ad78`, `mrps`), aucune commande `get status`, `get raw_status` ni `reset_params` n'est disponible par la liaison série.

### Commandes

| Commande                                    | Effet                                                                                                                                              |
| ------------------------------------------- | -------------------------------------------------------------------------------------------------------------------------------------------------- |
| `help`                                      | Liste les commandes                                                                                                                                |
| `ver`                                       | Renvoie le nom du firmware et sa version                                                                                                           |
| `get name`                                  | Renvoie le nom du nœud                                                                                                                             |
| `get lat` / `get lon`                       | Renvoie la latitude / la longitude                                                                                                                 |
| `get radio`                                 | Renvoie `freq,bw,sf,cr`                                                                                                                            |
| `get tx`                                    | Renvoie la puissance (dBm)                                                                                                                         |
| `get flood.advert.interval`                 | Renvoie l'intervalle du flood advert (heures)                                                                                                      |
| `get advert.loc`                            | Renvoie `on` ou `off`                                                                                                                              |
| `get ctbn`                                  | Renvoie `CTBN : nom (clé 64 hex)`                                                                                                                  |
| `set name <texte>`                          | Modifie le nom du nœud                                                                                                                             |
| `set lat <degrés>` / `set lon <degrés>`     | Modifie la position                                                                                                                                |
| `set radio <freq>,<bw>,<sf>,<cr>`           | Modifie les paramètres radio (valeurs séparées par des virgules, sans espace)                                                                      |
| `set tx <dBm>`                              | Modifie la puissance d'émission                                                                                                                    |
| `set flood.advert.interval <heures>`        | Modifie l'intervalle du flood advert périodique                                                                                                    |
| `set advert.loc on\|off`                    | Active ou non l'envoi de la position dans l'advert (`MC_ADVERT_WITH_LOCATION`)                                                                     |
| `set ctbn <clé 64 hex>`                     | Modifie le CTBN (clé complète, aucun contact connu n'est requis)                                                                                   |
| `set passwd adm <passwd>`                   | Modifie le mot de passe administrateur (`rly_ctrl_passwd_user`)                                                                                    |
| `set passwd user <passwd>`                  | Modifie le mot de passe utilisateur (`rly_ctrl_passwd_user`)                                                                                       |
| `tempradio <freq>,<bw>,<sf>,<cr>,<minutes>` | Applique des paramètres radio temporaires ; retour automatique aux valeurs enregistrées à la fin du délai ou au redémarrage. Rien n'est enregistré |
| `reset_radio`                               | Remet nom, position, paramètres radio, puissance et paramètres d'advert aux valeurs du build                                                       |
| `reboot`                                    | Redémarre le système                                                                                                                               |

### Contrôle des valeurs

Toute valeur hors limites est refusée avec `Erreur : <paramètre> hors limites (min à max)` ; rien n'est modifié ni enregistré. Chaque paramètre est contrôlé seul, avant d'être appliqué.

| Paramètre                  | Valeurs acceptées                                                                       |
| -------------------------- | --------------------------------------------------------------------------------------- |
| `name`                     | 1 à 31 caractères ; ni caractère de contrôle ni retour à la ligne                       |
| `lat`                      | -90 à 90 (degrés décimaux)                                                              |
| `lon`                      | -180 à 180 (degrés décimaux)                                                            |
| `freq`                     | `MC_FREQ_MIN` à `MC_FREQ_MAX` (863.0 à 870.0 MHz par défaut : bande EU868)              |
| `bw`                       | 7.8, 10.4, 15.6, 20.8, 31.25, 41.7, 62.5, 125, 250 ou 500 kHz                           |
| `sf`                       | 5 à 12                                                                                  |
| `cr`                       | 5 à 8                                                                                   |
| `tx`                       | -9 à `MC_PWR_MAX` dBm (22 par défaut)                                                   |
| `flood.advert.interval`    | 3 à 168 heures                                                                          |
| `advert.loc`               | `on` ou `off`                                                                           |
| `ctbn`                     | exactement 64 caractères hexadécimaux                                                   |
| `tempradio` (délai)        | 1 à 60 minutes ; les 4 valeurs radio suivent les règles ci-dessus                       |

- Une commande à argument manquant ou en trop répond `Erreur : arguments invalides`.
- Une valeur non numérique répond `Erreur : valeur numérique attendue`.
- Les limites de fréquence et de puissance sont des limites de configuration, pas une garantie de conformité : l'utilisateur reste responsable du respect de la réglementation (bande, puissance, rapport cyclique).

### Prise en compte et priorité

- La valeur enregistrée en flash l'emporte sur celle du build, au démarrage et ensuite.
- `set radio` et `set tx` : appliqués immédiatement à la radio et enregistrés. Si la radio refuse les valeurs, l'ancienne configuration est conservée et la commande répond `Erreur : radio refusée`.
- `set name`, `set lat`, `set lon`, `set advert.loc` : enregistrés, pris en compte à l'advert suivant (le redémarrage en envoie un).
- `set flood.advert.interval` : enregistré, pris en compte immédiatement pour l'échéance suivante.
- `set ctbn` : même effet que par radio (CTBN enregistré, l'ancien CTBN perd sa protection de favori), sans notification.
- `reset radio` : supprime de la flash les valeurs ci-dessus ; les valeurs du build redeviennent actives et s'appliquent tout de suite.

## Points techniques MeshCore

### Contacts

Une seule notion : les **favoris MeshCore** (`flags & 0x01`) sont le CTBN et les contacts ayant fourni un mot de passe valide.

- Contact temporaire
  ajouté automatiquement à réception d'un advert (type chat). Non conservé : vide à chaque démarrage.
  Au plus `MC_MAX_CONTACTS`. Au delà, le contact le plus ancien est effacé
- Favori
  Au plus `MC_MAX_FAVORITES`. Au-delà, le favori le plus ancien (hors CTBN) redevient un contact ordinaire.
  L'ancienneté est `lastmod`, mis à jour à chaque authentification valide (un advert le met aussi à jour).
- Les favoris sont conservés en flash (`/favorites`, sauvegarde au plus toutes les 30 s).
- Les anciens fichiers `/contacts` et `/whitelist` sont supprimés au premier démarrage : chaque utilisateur doit renvoyer un advert une fois, et le CTBN s'appelle `CTBN` jusqu'à son prochain advert.

### Horloge

Pas de RTC : l'heure est sauvegardée en flash toutes les 10 minutes. MeshCore fait rejeter un advert dont l'horodatage n'est pas plus récent que le précédent : l'heure ne doit donc pas redescendre sous celle du dernier advert émis, et ne doit pas avancer à chaque redémarrage.

- **Démarrage :** heure = le plus grand de l'heure sauvegardée et de l'heure du dernier advert émis + 1 s. Aucune marge n'est ajoutée.
- **Synchronisation (fonctionnement normal) :** chaque message authentifié recale l'horloge sur son horodatage, de `CLOCK_MAX_ADVANCE_S` (15 minutes) au plus par message, en avance comme en retard. Un retard de l'émetteur inférieur à `CLOCK_BACK_TOLERANCE_S` (60 s) est ignoré.
- **Recul :** quand l'horloge recule (synchronisation), l'heure du dernier advert est effacée. Les autres nœuds ignorent alors les adverts du module jusqu'à ce que l'heure rattrape l'ancienne valeur ; les messages privés ne sont pas concernés.

### Anti-rejeu

Le dernier horodatage de chaque correspondant doit être persisté en flash. Sinon, un rejeu redevient possible après un redémarrage

## Séquences GPIO

- Le délai `RLY_SEQ_DELAY_MS` ne s'applique qu'après un changement effectif d'un relais : une étape sans effet (relais déjà dans l'état voulu, relais 4) est immédiate.
- La cible (`ad78` ou `mrps`) est mémorisée en flash **avant** la séquence, et l'état des 4 relais après chaque étape.

### Etat initial

- Premier démarrage (flash vide) : `RLY_SEQ_INIT`, aucune séquence jouée.

### Redémarrage

Mémoriser le dernier état. Au redémarrage suivant, rejouer la séquence complète.
- Mise sous tension ou brownout : les relais partent de `RLY_SEQ_INIT` (tous OFF) puis la séquence est rejouée.
- Reset logiciel, `reboot` ou watchdog : les broches sont maintenues par `gpio_hold_en` (`RLY_GPIO_HOLD=1`). Le firmware reprend l'état mémorisé sans impulsion, et le rejeu ne change rien.

### ad78

A la réception de la commande "ad78", jouer la séquence `RLY_SEQ_AD78`

### mrps

A la réception de la commande "mrps", jouer la séquence `RLY_SEQ_MRPS`

### divers

- Pendant une séquence, `ad78`, `mrps`, `advert` et `reboot` sont refusées (`Occupé : séquence en cours, commande refusée`).
- Les séquences "ad78" et "mrps" sont-elles interruptibles ? non
- Si la commande "ad78" est reçue alors que l'état est déjà AD78, ignorer + répondre `Etat déjà AD78`
- Si la commande "mrps" est reçue alors que l'état est déjà MRPS, ignorer + répondre `Etat déjà MRPS`

## Notifications au CTBN

| commande                      | Notifier le CTBN ? | Message envoyé                               | Remarques                                           |
| ----------------------------- | ------------------ | -------------------------------------------- | --------------------------------------------------- |
| Démarrage du système          | oui                | `mc_rly_ctrl démarré ({cause})`              | cause : normal, watchdog, reboot, panic ou brownout |
| Compteur mauvais mot de passe | oui                | `Tentatives répétées mauvais mdp de user_id` |                                                     |
| help                          | non                |                                              |                                                     |
| ping                          | non                |                                              |                                                     |
| ad78                          | oui                | `Bascule AD78 par user_id`                   |                                                     |
| mrps                          | oui                | `Bascule MRPS par user_id`                   |                                                     |
| advert                        | oui                | `Advert envoyé par user_id`                  |                                                     |
| get status                    | non                |                                              |                                                     |
| get raw_status                | non                |                                              |                                                     |
| get ctbn                      | non                |                                              |                                                     |
| set passwd user ...           | oui                | `Mot de passe user modifié par user_id`      |                                                     |
| set passwd adm ...            | oui                | `Mot de passe adm modifié par user_id`       |                                                     |
| set ctbn ...                  | oui                | `CTBN modifié par user_id ; nouveau CTBN`    |                                                     |
| factory_reset                 | oui                | `Les paramètres usine ont été réinitialisés` |                                                     |
| reboot                        | oui                | `mc_rly_ctrl redémarré par user_id`          |                                                     |

- Si l'expéditeur de la commande est le CTBN : pas de doublon oui
- Que faire si le CTBN est injoignable : réessayer le 1er envoi direct, puis en flood
- `user_id` est l'identité du noeud qui a envoyé une commande; Afficher le nom + la clé publique (12 caractères hex)

## Adverts

- `flood_advert` au démarrage : oui
- `flood_advert` périodique délais = `MC_FLOOD_ADVERT_INTERVAL_H`
- Commande `advert` : flood
- Contenu de l'advert :
  Si `MC_ADVERT_WITH_LOCATION` == true envoyer nom (`MC_NAME`) + position GPS (`rly_ctrl_latitude`/`rly_ctrl_longitude`)
  Sinon uniquement envoyer nom (`MC_NAME`)

## Affichage OLED (128×64)

| Zone          | Contenu                                              | Remarques                                                        |
| ------------- | ---------------------------------------------------- | ---------------------------------------------------------------- |
| Ligne 1       | `MC_NAME` à gauche, statut à droite (ex : OK / BUSY) |                                                                  |
| Zone centrale | 4 cases (n°, GPIO, ON/OFF) ; case pleine = ON        |                                                                  |
| Ligne basse   | dernière action : `user_id action`                   | Affiche uniquement le nom. Si il dépasse, le tronquer avec `...` |

Mise en veille après 120 s, réveil à chaque événement

Maquette souhaitée :
Les états indiqués (ON et OFF) sont à titre illustratif. Afficher les états correspondant des relais.
```
┌───────────────────────────────────┐
| MC_NAME                           |
├────────┬────────┬────────┬────────┤
│  RLY1  │  RLY2  │  RLY3  │  RLY4  │
├────────┼────────┼────────┼────────┤
│   7    │   6    │   5    │   4    │
├────────┼────────┼────────┼────────┤
│  ON    │   OFF  │  ON    │  OFF   │
├────────┴────────┴────────┴────────┤
│ user_id                    action │
└───────────────────────────────────┘
```

## Sécurité

- **Watchdog matériel** Ajouter un watchdog
- **Rejeu.** Rejeter tout message dont l'horodatage n'est pas strictement supérieur au précédent du correspondant
- **Récupération en cas d'oubli ou de typo.** Un appui long (3 secondes) sur le bouton PRG réinitialise les mots de passe et le CTBN aux valeurs du build (comme `reset_params`). Les paramètres radio, le nom et la position se rétablissent par la liaison série (`reset_radio`).
- **Configuration locale.** La liaison série USB n'est pas protégée par un mot de passe (accès physique) et n'est pas accessible à distance.

## Livrable

Fichier *.patch pour être intégré au fork du dépôt.
