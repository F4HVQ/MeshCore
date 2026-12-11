#pragma once
// mc_rly_ctrl : parametres de compilation (cahier des charges, section "Parametres de compilation").
// Secrets (platformio.local.ini, non versionne) : RLY_CTRL_PASSWD_ADM, RLY_CTRL_PASSWD_USER, RLY_CTRL_CTBN_PUBKEY
// MC_NAME, position, radio et adverts : valeurs par defaut, modifiables par la liaison serie USB.
// Autres parametres : environnement [env:mc_rly_ctrl_heltec_v3] de variants/heltec_v3/platformio.ini.

// ---- compatibilite avec les anciens noms (platformio.local.ini de la version precedente)
#if !defined(RLY_CTRL_PASSWD_ADM) && defined(PASSWD_ADM)
  #define RLY_CTRL_PASSWD_ADM PASSWD_ADM
#endif
#if !defined(RLY_CTRL_PASSWD_USER) && defined(PASSWD_USER)
  #define RLY_CTRL_PASSWD_USER PASSWD_USER
#endif
#if !defined(RLY_CTRL_LATITUDE) && defined(LATITUDE)
  #define RLY_CTRL_LATITUDE LATITUDE
#endif
#if !defined(RLY_CTRL_LONGITUDE) && defined(LONGITUDE)
  #define RLY_CTRL_LONGITUDE LONGITUDE
#endif
#if !defined(RLY_CTRL_CTBN_PUBKEY) && defined(CTBN)
  #define RLY_CTRL_CTBN_PUBKEY CTBN
#endif

#ifndef RLY_CTRL_PASSWD_ADM
  #error "RLY_CTRL_PASSWD_ADM non defini : renseigner platformio.local.ini (voir examples/mc_rly_ctrl/platformio.local.ini.example)"
#endif
#ifndef RLY_CTRL_PASSWD_USER
  #error "RLY_CTRL_PASSWD_USER non defini : renseigner platformio.local.ini"
#endif
#ifndef MC_ADVERT_WITH_LOCATION
  #define MC_ADVERT_WITH_LOCATION false    // true : la position est envoyee dans l'advert
#endif
#ifndef RLY_CTRL_LATITUDE
  #define RLY_CTRL_LATITUDE 48.0
#endif
#ifndef RLY_CTRL_LONGITUDE
  #define RLY_CTRL_LONGITUDE 2.0
#endif
#ifndef RLY_CTRL_CTBN_PUBKEY
  #error "RLY_CTRL_CTBN_PUBKEY (cle publique, 64 hex) non defini : renseigner platformio.local.ini"
#endif

// ---- MeshCore (preset EU/UK 868). Valeurs de repli si l'environnement ne les definit pas.
#ifndef MC_NAME
  #define MC_NAME "FR78 BDRC TESTRLY"
#endif
#ifndef MC_FREQ
  #define MC_FREQ 869.618                  // MHz (valeur laissee vide dans le CDC : preset EU/UK 868)
#endif
#ifndef MC_BW
  #define MC_BW 62.5                       // kHz (valeur laissee vide dans le CDC : preset EU/UK 868)
#endif
#ifndef MC_SF
  #define MC_SF 8
#endif
#ifndef MC_CR
  #define MC_CR 8
#endif
#ifndef MC_PWR
  #define MC_PWR 22                        // dBm
#endif
#ifndef MC_HASH_PREFIX
  #define MC_HASH_PREFIX 2                 // octets (1, 2 ou 3)
#endif
#if MC_HASH_PREFIX < 1 || MC_HASH_PREFIX > 3
  #error "MC_HASH_PREFIX doit valoir 1, 2 ou 3"
#endif
#ifndef MC_FLOOD_ADVERT_INTERVAL_H
  #define MC_FLOOD_ADVERT_INTERVAL_H 6     // heures
#endif
// limites appliquees aux saisies par la liaison serie
#ifndef MC_FREQ_MIN
  #define MC_FREQ_MIN 863.0                // MHz
#endif
#ifndef MC_FREQ_MAX
  #define MC_FREQ_MAX 870.0                // MHz
#endif
#ifndef MC_PWR_MAX
  #define MC_PWR_MAX 22                    // dBm
#endif
#ifndef MC_MAX_CONTACTS
  #define MC_MAX_CONTACTS 100              // nombre maximum de contacts temporaires
#endif
#ifndef MC_MAX_FAVORITES
  #define MC_MAX_FAVORITES 50              // nombre maximum de favoris, CTBN compris
#endif
#if MC_MAX_FAVORITES < 1 || MC_MAX_CONTACTS < 1
  #error "MC_MAX_FAVORITES et MC_MAX_CONTACTS doivent valoir au moins 1"
#endif

// ---- Relais
#ifndef RLY_PINS
  #define RLY_PINS 7,6,5,4                 // GPIO des relais 1 a 4
#endif
#ifndef RLY_ACTIVE_LOW
  #define RLY_ACTIVE_LOW 1
#endif
// format "broche:niveau", dans l'ordre ; niveau LOGIQUE (1 = relais excite, RLY_ACTIVE_LOW inverse le niveau electrique)
#ifndef RLY_SEQ_INIT
  #define RLY_SEQ_INIT "7:0,6:0,5:0,4:0"
#endif
#ifndef RLY_SEQ_AD78
  #define RLY_SEQ_AD78 "7:0,6:1,5:1,4:0"
#endif
#ifndef RLY_SEQ_MRPS
  #define RLY_SEQ_MRPS "5:0,6:0,7:1,4:0"
#endif
#ifndef RLY_SEQ_DELAY_MS
  #define RLY_SEQ_DELAY_MS 2000            // ms, applique apres chaque changement effectif d'un relais
#endif
#ifndef RLY_GPIO_HOLD
  #define RLY_GPIO_HOLD 1                  // 1 : gpio_hold_en, les relais ne bougent pas lors d'un reset logiciel / watchdog
#endif
#ifndef RLY_PRG_FACTORY_RESET
  #define RLY_PRG_FACTORY_RESET 1          // 1 : appui long (3 s) sur PRG = reset_params local
#endif
#ifndef LOCAL_CFG_TIMEOUT_S
  #define LOCAL_CFG_TIMEOUT_S 120          // configuration locale : fin apres ce delai sans commande serie
#endif

// ---- Divers
#ifndef SCREEN_TIMEOUT_S
  #define SCREEN_TIMEOUT_S 120
#endif
#ifndef WDT_TIMEOUT_S
  #define WDT_TIMEOUT_S 30                 // watchdog materiel (task watchdog ESP32)
#endif
#ifndef CLOCK_MAX_ADVANCE_S
  #define CLOCK_MAX_ADVANCE_S 900          // pas maximal de correction de l'horloge par message authentifie (15 min, avance ou recul)
#endif
#ifndef CLOCK_BACK_TOLERANCE_S
  #define CLOCK_BACK_TOLERANCE_S 60        // recul de l'horloge seulement si l'emetteur a plus d'1 min de retard
#endif
#ifndef OUT_SPACING_MS
  #define OUT_SPACING_MS 1000              // delai minimal entre deux messages emis
#endif
#ifndef NOTIFY_RETRY_BASE_MS
  #define NOTIFY_RETRY_BASE_MS 5000        // reessai CTBN n : attente n x NOTIFY_RETRY_BASE_MS
#endif
#ifndef AIRTIME_BUDGET_FACTOR
  #define AIRTIME_BUDGET_FACTOR 9.0f       // duty cycle 10 % (sous-bande EU868 869.4-869.65 MHz)
#endif
#ifndef ALLOW_FORWARD
  #define ALLOW_FORWARD 0                  // 1 : le module relaie aussi les paquets des autres
#endif

// ---- Controles a la compilation
namespace mrc_cfg {
constexpr bool streq(const char* a, const char* b) { return *a == *b && (*a == 0 || streq(a + 1, b + 1)); }
constexpr int slen(const char* a) { return *a ? 1 + slen(a + 1) : 0; }
}
static_assert(!mrc_cfg::streq(RLY_CTRL_PASSWD_ADM, RLY_CTRL_PASSWD_USER),
              "RLY_CTRL_PASSWD_ADM et RLY_CTRL_PASSWD_USER ne peuvent pas etre identiques");
static_assert(mrc_cfg::slen(RLY_CTRL_PASSWD_ADM) >= 5 && mrc_cfg::slen(RLY_CTRL_PASSWD_ADM) <= 16, "RLY_CTRL_PASSWD_ADM : 5 a 16 caracteres");
static_assert(mrc_cfg::slen(RLY_CTRL_PASSWD_USER) >= 5 && mrc_cfg::slen(RLY_CTRL_PASSWD_USER) <= 16, "RLY_CTRL_PASSWD_USER : 5 a 16 caracteres");
static_assert(mrc_cfg::slen(RLY_CTRL_CTBN_PUBKEY) == 64, "RLY_CTRL_CTBN_PUBKEY : 64 caracteres hexadecimaux");
static_assert(mrc_cfg::slen(MC_NAME) >= 1 && mrc_cfg::slen(MC_NAME) <= 31, "MC_NAME : 1 a 31 caracteres");
static_assert(MC_FREQ >= MC_FREQ_MIN && MC_FREQ <= MC_FREQ_MAX, "MC_FREQ hors de MC_FREQ_MIN..MC_FREQ_MAX");
static_assert(MC_PWR >= -9 && MC_PWR <= MC_PWR_MAX, "MC_PWR hors limites (-9 a MC_PWR_MAX)");
