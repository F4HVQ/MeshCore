#pragma once
// mc_rly_ctrl : parametres de compilation.
// Secrets (platformio.local.ini) : PASSWD_ADM, PASSWD_USER, LATITUDE, LONGITUDE, CTBN
// Autres parametres : environnement [env:mc_rly_ctrl_heltec_v3] de variants/heltec_v3/platformio.ini.

#ifndef PASSWD_ADM
  #error "PASSWD_ADM non defini : renseigner platformio.local.ini (voir examples/mc_rly_ctrl/platformio.local.ini.example)"
#endif
#ifndef PASSWD_USER
  #error "PASSWD_USER non defini : renseigner platformio.local.ini"
#endif
#ifndef LATITUDE
  #error "LATITUDE non defini : renseigner platformio.local.ini"
#endif
#ifndef LONGITUDE
  #error "LONGITUDE non defini : renseigner platformio.local.ini"
#endif
#ifndef CTBN
  #error "CTBN (cle publique, 64 hex) non defini : renseigner platformio.local.ini"
#endif

// Radio (EU868 "EU/UK 868" : 869.618 MHz, BW 62.5, SF 8, CR 8, 22 dBm). Valeurs de repli si l'environnement ne les definit pas.
#ifndef LORA_FREQ
  #define LORA_FREQ 869.618
#endif
#ifndef LORA_BW
  #define LORA_BW 62.5
#endif
#ifndef LORA_SF
  #define LORA_SF 8
#endif
#ifndef LORA_CR
  #define LORA_CR 8
#endif
#ifndef LORA_TX_POWER
  #define LORA_TX_POWER 22
#endif

// Taille du hash de chemin ("Hash Prefix" : 2 octets). Valeurs admises : 1, 2 ou 3.
#ifndef PATH_HASH_BYTES
  #define PATH_HASH_BYTES 2
#endif
#if PATH_HASH_BYTES < 1 || PATH_HASH_BYTES > 3
  #error "PATH_HASH_BYTES doit valoir 1, 2 ou 3"
#endif

#ifndef NODE_NAME
  #define NODE_NAME "FR78 BDRC TESTRLY"
#endif
#ifndef FLOOD_ADVERT_INTERVAL
  #define FLOOD_ADVERT_INTERVAL 6          // heures
#endif
#ifndef RLY_PINS
  #define RLY_PINS 7,6,5,4                 // GPIO des relais 1 a 4
#endif
#ifndef RELAY_ACTIVE_LOW
  #define RELAY_ACTIVE_LOW 1
#endif
#ifndef SEQ_ON
  #define SEQ_ON "7:0,6:1,5:1,4:0"         // broche:etat logique (1 = relais actif), dans l'ordre
#endif
#ifndef SEQ_OFF
  #define SEQ_OFF "5:0,6:0,7:1,4:0"
#endif
#ifndef SEQ_DELAY_MS
  #define SEQ_DELAY_MS 2000
#endif
#ifndef SCREEN_TIMEOUT_S
  #define SCREEN_TIMEOUT_S 120
#endif
#ifndef OUT_SPACING_MS
  #define OUT_SPACING_MS 1000              // delai minimal entre deux messages emis
#endif
#ifndef AIRTIME_BUDGET_FACTOR
  #define AIRTIME_BUDGET_FACTOR 9.0f       // duty cycle 10 % (sous-bande EU868 869.4-869.65 MHz)
#endif
#ifndef ALLOW_FORWARD
  #define ALLOW_FORWARD 0                  // 1 : le module relaie aussi les paquets des autres
#endif