#pragma once
// Textes envoyes par le mc_rly_ctrl (cahier des charges mc_rly_ctrl, sections 5 et 7). Macros pures : modifiables ici.

// help
// help : message selon le mot de passe fourni (section 5.3 / 5.1)
#define MSG_HELP_ADM   "Help : ping, on, off, advert, get raw_status, set passwd user, set passwd adm, get ctbn, set ctbn | Details : help <command>"
#define MSG_HELP_USER  "Help : ping, on, off, advert | Details : help <command>"

// help <commande> : texte du tableau 5.2 "help commande / Message a renvoyer" (help help : aucune reponse)
#define MSG_HELP_PING         "Pong !"
#define MSG_HELP_ON           "OK ; Relais AD78 actif"
#define MSG_HELP_OFF          "OK ; Relais MRPS actif"
#define MSG_HELP_ADVERT       "Advert envoyé"
#define MSG_HELP_RAW_STATUS   "1:G7 <etat> ; 2:G6 <etat> ; 3:G5 <etat> ; 4:G4 <etat>"
#define MSG_HELP_PASSWD_USER  "OK ; mot de passe utilisateur modifié"
#define MSG_HELP_PASSWD_ADM   "OK ; mot de passe administrateur modifié"
#define MSG_HELP_GET_CTBN     "nom + clé (12 caractères hex)"
#define MSG_HELP_SET_CTBN     "OK"

// reponses aux commandes (sections 5.3 a 5.10)
#define MSG_PONG              "Pong !"
#define MSG_ON_DONE           "OK ; Relais AD78 actif"      // fin de la sequence "on"
#define MSG_OFF_DONE          "OK ; Relais MRPS actif"      // fin de la sequence "off"
#define MSG_ALREADY_ON        "déjà ON"
#define MSG_ALREADY_OFF       "déjà OFF"
#define MSG_BUSY              "BUSY"
#define MSG_ADVERT_SENT       "Advert envoyé"
#define MSG_OK                "OK"
#define MSG_NO_RIGHTS         "Droits insuffisants"
#define MSG_UNKNOWN_CMD       "Commande inconnue (help)"
#define MSG_BAD_PASSWD        "Mot de passe invalide (5 à 16 caractères ASCII, sans espace)"
#define MSG_BAD_CTBN          "Clé invalide (64 caractères hexadécimaux)"

// notifications au CTBN (section 7)
#define NOTIF_STARTED         "mc_rly_ctrl démarré"
#define NOTIF_ON_FMT          "ON par %s"
#define NOTIF_OFF_FMT         "OFF par %s"
#define NOTIF_ADVERT_FMT      "advert envoyé par %s"
#define NOTIF_BADPW_FMT       "Tentatives répétées mauvais mdp de %s"