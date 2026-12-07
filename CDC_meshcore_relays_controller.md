# Cahier des charges (CDC) : mc_rly_ctrl

- [Cahier des charges (CDC) : mc\_rly\_ctrl](#cahier-des-charges-cdc--mc_rly_ctrl)
  - [0. Contexte](#0-contexte)
  - [1. Matériel](#1-matériel)
  - [2. Paramètres MeshCore (preset)](#2-paramètres-meshcore-preset)
  - [3. Paramètres de compilation](#3-paramètres-de-compilation)
    - [3.1 `platformio.local.ini`](#31-platformiolocalini)
    - [3.2 `platformio.ini`](#32-platformioini)
    - [3.3 Priorité entre build et flash](#33-priorité-entre-build-et-flash)
  - [4. TODO](#4-todo)
  - [5. Commandes radio](#5-commandes-radio)
    - [5.1 Grammaire](#51-grammaire)
    - [5.2 Droits](#52-droits)
    - [5.3 Description des actions / Format de réponse](#53-description-des-actions--format-de-réponse)
      - [5.1 help](#51-help)
      - [5.2 help command](#52-help-command)
      - [5.3 ping](#53-ping)
      - [5.4 on/off](#54-onoff)
      - [5.5 advert](#55-advert)
      - [5.6 get raw\_status](#56-get-raw_status)
      - [5.7 set passwd user args](#57-set-passwd-user-args)
      - [5.8 set passwd adm args](#58-set-passwd-adm-args)
      - [5.9 get ctbn](#59-get-ctbn)
      - [5.10 set ctbn args](#510-set-ctbn-args)
  - [6. Séquences GPIO](#6-séquences-gpio)
  - [7. Notifications au CTBN](#7-notifications-au-ctbn)
  - [8. Adverts](#8-adverts)
  - [9. Affichage OLED (128×64)](#9-affichage-oled-12864)
  - [10. Sécurité](#10-sécurité)
  - [11. Livrable](#11-livrable)

## 0. Contexte

| Élément | Valeur |
|---|---|
| Nom du projet | mc_rly_ctrl (MeshCore Relays Controller) |
| Objectif en une phrase | Commander à distance, par voie radio LoRa, d'équipements radio |
| Équipement piloté (ce que font les 3 relais) | relais 1 = allume / éteint le 1er équipement radio, relais 2 = Modifie l'état d'un relais coax, relais 3 = allume / éteint le 2ème équipement radio, relais 4 = non utilisé |
| Environnement | Les équipements commandés sont à l'intérieur d'un batiment non accessible physiquement (ou très difficilement) |
| Dépôt de référence | https://github.com/meshcore-dev/meshcore |
| Fork personnel | https://github.com/F4HVQ/MeshCore |
| Branche | main |
| Exemple de base | [x] simple_secure_chat / BaseChatMesh |

## 1. Matériel

| Élément | Référence | Broches utilisées | Remarques |
|---|---|---|---|
| Carte MCU/LoRa | [[lien]](https://heltec.org/project/wifi-lora-32-v3) | par défaut | OLED intégré |
| Carte relais 4 voies | [[lien]](https://www.amazon.fr/-/en/Yizhet-Channels-Optocoupler-Compatible-Raspberry/dp/B0BRKBK4YR/) | GPIO [7, 6, 5, 4] | Logique : [ ] active HIGH  [x] active LOW |
| Convertisseur 3,3 V / 5 V | [[lien]](https://www.amazon.co.uk/EPLZON-Converter-Bi-Directional-Compatible-Raspberry/dp/B09R1QG957/) | | bi-directionnel |

## 2. Paramètres MeshCore (preset)

| Paramètre                  | Valeur |
|----------------------------|--------|
| Région / bande             | EU868 |
| Preset                     | EU/UK 868 |
| Fréquence (MHz)            | 869.618 |
| SF / BW / CR               | 8 / 62.5 / 8 |
| Puissance TX (dBm)         | 22 |
| Nom du nœud (`nom_module`) | FR78 BDRC TESTRLY |
| Hash Prefix	               | 2-byte |

## 3. Paramètres de compilation

### 3.1 `platformio.local.ini`

non versionné

| Paramètre | Valeur par défaut | Règles |
|---|---|---|
| `passwd_adm` | 78390 | Mot de passe initial. Pourra être modifié par une commande ASCII, sans espace |
| `passwd_user` | 78000 | Mot de passe initial. Pourra être modifié par une commande ASCII, sans espace |
| `latitude` | 48.808860 | Latitude de la postion du noeud |
| `longitude` | 2.012569 | Longitude de la postion du noeud |
| `ctbn` (clé publique 64 hex) | 0abee4478a44e6034addec8b7a27ff695f562217a1d05e2bdd4a542a4a2e457c | |

### 3.2 `platformio.ini`

| Paramètre | Valeur | Remarques |
|---|---|---|
| `FLOOD_ADVERT_INTERVAL` | [6 h] | |
| Broches GPIO de sortie (ordre 1 à 4) | 7, 6, 5, 4 | |
| `RELAY_ACTIVE_LOW` | oui | |
| `SEQ_ON` | `7:0,6:1,5:1,4:0` | format `broche:niveau`, dans l'ordre |
| `SEQ_OFF` | `5:0,6:0,7:1,4:0` | la carte relais dispose de 4 relais. Seuls 3 sont utilisés. Le 4ème est toujours à OFF |
| `SEQ_DELAY_MS` | [2000] | |

### 3.3 Priorité entre build et flash

Les mots de passe et le CTBN sont modifiables par radio, donc stockés en flash.
- [x] La valeur en flash l'emporte sur celle du build **(proposé)**
- [ ] La valeur du build l'emporte à chaque flashage
- Réinitialisation aux valeurs d'usine : [ ] commande série  [x] appui long sur PRG pendant 3 s  [ ] les deux

## 4. TODO

## 5. Commandes radio

Tout les messages s'effectuent par l'intermédiaires de messages privés MC

### 5.1 Grammaire

`<mot_de_passe> <commande> [arguments]`

- Séparateur : [1 ou plusieurs espace(s)]
- Casse : [insensible]

### 5.2 Droits

adm ⊇ user

| Commande            | user | adm |  Notif CTBN |
| ------------------- | ---- | --- | ----------- |
| help                | oui  | oui | non         |
| ping                | oui  | oui | non         |
| on                  | oui  | oui | oui         |
| off                 | oui  | oui | oui         |
| advert              | oui  | oui | oui         |
| get raw_status      | non  | oui | non         |
| set passwd user ... | non  | oui | non         |
| set passwd adm ...  | non  | oui | non         |
| get ctbn            | non  | oui | non         |
| set ctbn ...        | non  | oui | non         |

### 5.3 Description des actions / Format de réponse

#### 5.1 help

En fonction du mot de passe, renvoyer le message d'aide associé :

passwd_adm
`Help : ping, on, off, advert, get raw_status, set passwd user, set passwd adm, get ctbn, set ctbn | Details : help <command>`

passwd_user
`Help : ping, on, off, advert | Details : help <command>`

#### 5.2 help command

Renvoi le message suivant :

| help commande       | Message à renvoyer |
| ------------------- | ------------------ |
| help                | Rien |
| ping                | `Pong !` |
| on                  | `OK ; Relais AD78 actif` |
| off                 | `OK ; Relais MRPS actif` |
| advert              | `Advert envoyé` |
| get raw_status      | `1:G7 <etat> ; 2:G6 <etat> ; 3:G5 <etat> ; 4:G4 <etat>` |
| set passwd user ... | `OK ; mot de passe utilisateur modifié` |
| set passwd adm ...  | `OK ; mot de passe administrateur modifié` |
| get ctbn            | nom + clé (12 caractères hex) |
| set ctbn ...        | `OK` |

#### 5.3 ping

Envoi le message suivant :
`Pong !`

#### 5.4 on/off

Execute la séquence d'activation/désactivation des relais.
Et renvoie un message à la fin de la séquence

#### 5.5 advert

Envoi un advert 0 hops

#### 5.6 get raw_status

Récupère l'état des ports GPIO et renvoi le message :
`1:G7 etat ; 2:G6 etat ; 3:G5 etat ; 4:G4 etat`
avec etat, correspondant à l'état actuel du port

#### 5.7 set passwd user args

Modifie le mot de passe utilisateur avec celui spécifié en argument args
Suite à l'execution de la modification, envoyer le message `OK`

- **Mots de passe.** ASCII, sans espace, 5 à 16 caractères. Stockage en flash en clair.

#### 5.8 set passwd adm args

Modifie le mot de passe administrateur avec celui spécifié en argument args
Suite à l'execution de la modification, envoyer le message `OK`

- **Mots de passe.** ASCII, sans espace, 5 à 16 caractères. Stockage en flash en clair.

#### 5.9 get ctbn

Récupère le nom et la clé (12 caractères) du ctbn, envoi le message :
`CTBN : nom (clé)`

#### 5.10 set ctbn args

Modifie le CTBN avec celui spécifié par args

## 6. Séquences GPIO

| Élément | Valeur |
|---|---|
| Comportement si une commande arrive pendant une séquence | refus + affichage "BUSY" sur l'écran |
| La séquences "on" et "off" sont-elles interruptibles ? | [non] |
| Si "on" reçu alors que l'état est déjà ON | [ ] rejouer [x] ignorer + répondre "déjà ON" |
| Idem pour "off" | [ ] rejouer [x] ignorer + répondre "déjà OFF" |
| Relais 4 | toujours OFF dans les deux séquences |

## 7. Notifications au CTBN

| commande                      | Notifier le CTBN ? | Message envoyé                               |
| ----------------------------- | -------------------| -------------------------------------------- |
| Démarrage du système          | oui                | `mc_rly_ctrl démarré`                        |
| help                          | non                |                                              |
| ping                          | non                |                                              |
| on                            | oui                | `ON par user_id`                             |
| off                           | oui                | `OFF par user_id`                            |
| advert                        | oui                | `advert envoyé par user_id`                  |
| get raw_status                | non                |                                              |
| set passwd user ...           | non                |                                              |
| set passwd adm ...            | non                |                                              |
| get ctbn                      | non                |                                              |
| set ctbn ...                  | non                |                                              |
| Compteur mauvais mot de passe | oui                | `Tentatives répétées mauvais mdp de id_user` |

- Si l'expéditeur de la commande est le CTBN : pas de doublon [oui]
- Que faire si le CTBN est injoignable : [réessayer 5 fois puis abandon]

## 8. Adverts

- `flood_advert` au démarrage : [oui]
- `flood_advert` périodique délais = `FLOOD_ADVERT_INTERVAL`
- Commande `advert` : 0 saut (zero hop)
- Contenu de l'advert (nom, position GPS) : [avec position définie par les paramètres `LATITUDE`/`LONGITUDE`]

## 9. Affichage OLED (128×64)

| Zone | Contenu |
|---|---|
| Ligne 1 | `nom_module` à gauche, statut à droite (ex : OK / BUSY / SYNC) |
| Zone centrale | 4 cases (n°, GPIO, ON/OFF) ; case pleine = ON |
| Ligne basse | dernière action : `x id ACTION` |
| Mise en veille | après [120] s, réveil à chaque événement |

Maquette souhaitée :
```
┌───────────────────────────────────┐
| nom_module                 status |
├────────┬────────┬────────┬────────┤
│  RLY1  │  RLY2  │  RLY3  │  RLY4  │
├────────┼────────┼────────┼────────┤
│   7    │   6    │   5    │   4    │
├────────┼────────┼────────┼────────┤
│  ON    │   OFF  │  ON    │  OFF   │
├────────┴────────┴────────┴────────┤
│ x id ACTION                       │
└───────────────────────────────────┘
```

## 10. Sécurité

- **Rejeu.** Rejeter tout message dont l'horodatage n'est pas strictement supérieur au précédent du correspondant
- **Mot de passe.** Ne jamais répondre à un message sans mot de passe valide. Pas de réponse (pas d'oracle). Compter les échecs et de n'en notifier le CTBN qu'en cas de répétition (>=5).
- **Récupération en cas d'oubli ou de typo.** Un appui long (3 secondes) sur le bouton PRG pour revenir aux valeurs par défaut.

## 11. Livrable

Fichier *.patch pour être intégré au fork du dépôt.
