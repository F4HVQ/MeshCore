#pragma once
// Textes envoyes par le mc_rly_ctrl (cahier des charges : "Commandes radio" et "Notifications au CTBN").
// Macros pures : modifiables ici. Limite MeshCore : 160 octets par message (un accent compte 2 octets).

// ---- help (selon le mot de passe fourni)
#define MSG_HELP_ADM   "Help : ping, ad78, mrps, advert, status, get raw_status, get ctbn, set ctbn, set passwd user|adm, reset_params, reboot | Details : help <command>"
#define MSG_HELP_USER  "Help : ping, ad78, mrps, advert, status | Details : help <command>"

// ---- help <commande> (help help : aucune reponse)
#define MSG_HELP_PING           "Renvoie un message"
#define MSG_HELP_AD78           "Bascule sur AD78 (coupe MRPS)"
#define MSG_HELP_MRPS           "Bascule sur MRPS (coupe AD78)"
#define MSG_HELP_ADVERT         "Envoie un advert"
#define MSG_HELP_STATUS         "Renvoie l'état actuel"
#define MSG_HELP_RAW_STATUS     "Récupère les états des ports GPIO"
#define MSG_HELP_GET_CTBN       "Renvoie l'identité du CTBN"
#define MSG_HELP_PASSWD_USER    "Modifie le mot de passe utilisateur"
#define MSG_HELP_PASSWD_ADM     "Modifie le mot de passe administrateur"
#define MSG_HELP_SET_CTBN       "Modifie l'identité du CTBN"
#define MSG_HELP_RESET_PARAMS   "Réinitialise les paramètres usine"
#define MSG_HELP_REBOOT         "Redémarre le système"

// ---- reponses
#define MSG_PONG              "Pong !"
#define MSG_SEQ_RUNNING       "Séquence en cours ..."
#define MSG_AD78_ACTIVE       "AD78 actif"
#define MSG_MRPS_ACTIVE       "MRPS actif"
#define MSG_STATE_INIT        "Etat initial (aucune séquence)"
#define MSG_STATE_UNKNOWN     "Etat inconnu"
#define MSG_ALREADY_AD78      "Etat déjà AD78"
#define MSG_ALREADY_MRPS      "Etat déjà MRPS"
#define MSG_BUSY              "Occupé : séquence en cours, commande refusée"
#define MSG_ADVERT_SENT       "Advert envoyé"
#define MSG_OK                "OK"
#define MSG_REBOOTING         "Redémarrage ..."
#define MSG_RESET_DONE        "Les paramètres usine ont été réinitialisés"
#define MSG_LOCAL_CFG         "Occupé : configuration locale en cours, commande refusée"
#define MSG_NO_RIGHTS         "Droits insuffisants"
#define MSG_UNKNOWN_CMD       "Commande inconnue (help)"
#define MSG_BAD_PASSWD        "Mot de passe invalide (5 à 16 caractères ASCII, sans espace)"
#define MSG_SAME_PASSWD       "Refusé : les mots de passe adm et user doivent être différents"
#define MSG_CTBN_NOT_FOUND    "CTBN introuvable (nom, clé 12 hex ou 64 hex d'un contact connu)"
#define MSG_CTBN_AMBIGUOUS    "Plusieurs contacts correspondent : préciser la clé"

// ---- notifications au CTBN ; %s = user_id "nom (clé 12 hex)"
#define NOTIF_STARTED_FMT     "mc_rly_ctrl démarré (%s)"             // %s = cause
#define NOTIF_BADPW_FMT       "Tentatives répétées mauvais mdp de %s"
#define NOTIF_AD78_FMT        "Bascule AD78 par %s"
#define NOTIF_MRPS_FMT        "Bascule MRPS par %s"
#define NOTIF_ADVERT_FMT      "Advert envoyé par %s"
#define NOTIF_PWD_USER_FMT    "Mot de passe user modifié par %s"
#define NOTIF_PWD_ADM_FMT     "Mot de passe adm modifié par %s"
#define NOTIF_SET_CTBN_FMT    "CTBN modifié par %s ; %s"              // 2e %s = nouveau CTBN "nom (clé)"
#define NOTIF_RESET           "Les paramètres usine ont été réinitialisés"
#define NOTIF_REBOOT_FMT      "mc_rly_ctrl redémarré par %s"

// ---- causes de demarrage
#define CAUSE_NORMAL          "normal"
#define CAUSE_WATCHDOG        "watchdog"
#define CAUSE_REBOOT          "reboot"
#define CAUSE_PANIC           "panic"
#define CAUSE_BROWNOUT        "brownout"
#define CAUSE_OTHER           "reset"
