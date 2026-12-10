#pragma once
// Logique pure du mc_rly_ctrl (aucune dependance MeshCore/Arduino) : testable sur PC (tests/test_logic.cpp).
#include <stdint.h>
#include <stddef.h>
#include <string.h>
#include <stdio.h>
#include <ctype.h>
#include "MrcMessages.h"

namespace mrc {

enum Role : uint8_t { ROLE_NONE = 0, ROLE_USER = 1, ROLE_ADM = 2 };
enum Cmd : uint8_t {
  CMD_UNKNOWN = 0, CMD_HELP, CMD_PING, CMD_AD78, CMD_MRPS, CMD_ADVERT, CMD_GET_STATUS, CMD_GET_RAW_STATUS,
  CMD_GET_CTBN, CMD_SET_PASSWD_USER, CMD_SET_PASSWD_ADM, CMD_SET_CTBN, CMD_FACTORY_RESET, CMD_REBOOT
};

static inline bool ieq(const char* a, const char* b) {
  while (*a && *b) { if (tolower((unsigned char)*a) != tolower((unsigned char)*b)) return false; a++; b++; }
  return *a == 0 && *b == 0;
}
static inline const char* skipSp(const char* p) { while (*p == ' ') p++; return p; }

// Lit un mot (tronque a outsz-1). Faux s'il n'y a pas de mot.
static inline bool takeWord(const char*& p, char* out, size_t outsz) {
  p = skipSp(p);
  size_t n = 0;
  while (*p && *p != ' ') { if (n + 1 < outsz) out[n++] = *p; p++; }
  out[n] = 0;
  return n > 0;
}

// "<commande> [arguments]" -> cmd + args (args pointe dans la chaine d'origine, jamais NULL)
static inline bool parseCommand(const char* p, Cmd& cmd, const char*& args) {
  char w1[20], w2[16], w3[16];
  cmd = CMD_UNKNOWN; args = "";
  if (!takeWord(p, w1, sizeof(w1))) return false;
  if (ieq(w1, "help"))        { cmd = CMD_HELP; }
  else if (ieq(w1, "ping"))   { cmd = CMD_PING; }
  else if (ieq(w1, "ad78"))   { cmd = CMD_AD78; }
  else if (ieq(w1, "mrps"))   { cmd = CMD_MRPS; }
  else if (ieq(w1, "advert")) { cmd = CMD_ADVERT; }
  else if (ieq(w1, "factory_reset")) { cmd = CMD_FACTORY_RESET; }
  else if (ieq(w1, "reboot")) { cmd = CMD_REBOOT; }
  else if (ieq(w1, "get") || ieq(w1, "set")) {
    bool isGet = ieq(w1, "get");
    if (!takeWord(p, w2, sizeof(w2))) { args = skipSp(p); return true; }
    if (isGet && ieq(w2, "status"))     cmd = CMD_GET_STATUS;
    else if (isGet && ieq(w2, "raw_status")) cmd = CMD_GET_RAW_STATUS;
    else if (isGet && ieq(w2, "ctbn"))  cmd = CMD_GET_CTBN;
    else if (!isGet && ieq(w2, "ctbn")) cmd = CMD_SET_CTBN;
    else if (!isGet && ieq(w2, "passwd")) {
      if (!takeWord(p, w3, sizeof(w3))) { args = skipSp(p); return true; }
      if (ieq(w3, "user"))     cmd = CMD_SET_PASSWD_USER;
      else if (ieq(w3, "adm")) cmd = CMD_SET_PASSWD_ADM;
    }
  }
  if (cmd != CMD_UNKNOWN) args = skipSp(p);
  return true;
}

// Copie args sans les espaces de fin (un nom de contact peut contenir des espaces)
static inline void trimCopy(const char* in, char* out, size_t sz) {
  size_t n = strlen(in);
  while (n > 0 && in[n - 1] == ' ') n--;
  if (n >= sz) n = sz - 1;
  memcpy(out, in, n); out[n] = 0;
}

// Message reduit a "factory_reset" (sans mot de passe) : accepte uniquement de la part du CTBN
static inline bool isBareFactoryReset(const char* line) {
  char w[20], tail[2];
  const char* p = line;
  if (!takeWord(p, w, sizeof(w)) || !ieq(w, "factory_reset")) return false;
  return !takeWord(p, tail, sizeof(tail));
}

struct Parsed {
  char passwd[24];   // tronque : un mot de passe trop long ne peut jamais correspondre
  Cmd cmd;
  const char* args;
  bool ok;           // "<mdp> <commande>" present
};

// "<mot_de_passe> <commande> [arguments]" (separateur : un ou plusieurs espaces)
static inline Parsed parse(const char* line) {
  Parsed r; memset(&r, 0, sizeof(r)); r.args = ""; r.cmd = CMD_UNKNOWN;
  const char* p = line;
  if (!takeWord(p, r.passwd, sizeof(r.passwd))) return r;
  if (!*skipSp(p)) return r;
  r.ok = parseCommand(p, r.cmd, r.args);
  return r;
}

static inline bool cmdNeedsAdm(Cmd c) {
  return c == CMD_GET_RAW_STATUS || c == CMD_GET_CTBN || c == CMD_SET_PASSWD_USER || c == CMD_SET_PASSWD_ADM ||
         c == CMD_SET_CTBN || c == CMD_FACTORY_RESET || c == CMD_REBOOT;
}

// Commandes refusees pendant une sequence (CDC : ad78, mrps, advert ; + reboot)
static inline bool cmdRefusedWhenBusy(Cmd c) {
  return c == CMD_AD78 || c == CMD_MRPS || c == CMD_ADVERT || c == CMD_REBOOT;
}

// "help" seul : le message depend du mot de passe (adm : commandes admin ; user : commandes utilisateur)
static inline const char* helpMessage(Role r) { return r == ROLE_ADM ? MSG_HELP_ADM : MSG_HELP_USER; }

// Texte de "help <commande>" ; NULL = aucune reponse (help help)
static inline const char* helpText(Cmd c) {
  switch (c) {
    case CMD_PING: return MSG_HELP_PING;
    case CMD_AD78: return MSG_HELP_AD78;
    case CMD_MRPS: return MSG_HELP_MRPS;
    case CMD_ADVERT: return MSG_HELP_ADVERT;
    case CMD_GET_STATUS: return MSG_HELP_STATUS;
    case CMD_GET_RAW_STATUS: return MSG_HELP_RAW_STATUS;
    case CMD_GET_CTBN: return MSG_HELP_GET_CTBN;
    case CMD_SET_PASSWD_USER: return MSG_HELP_PASSWD_USER;
    case CMD_SET_PASSWD_ADM: return MSG_HELP_PASSWD_ADM;
    case CMD_SET_CTBN: return MSG_HELP_SET_CTBN;
    case CMD_FACTORY_RESET: return MSG_HELP_FACTORY_RESET;
    case CMD_REBOOT: return MSG_HELP_REBOOT;
    case CMD_HELP: return NULL;
    default: return MSG_UNKNOWN_CMD;
  }
}

// Mots de passe : comparaison sensible a la casse ; adm >= user
static inline Role roleFor(const char* given, const char* adm, const char* user) {
  if (adm[0] && strcmp(given, adm) == 0) return ROLE_ADM;
  if (user[0] && strcmp(given, user) == 0) return ROLE_USER;
  return ROLE_NONE;
}

static inline bool isValidPasswd(const char* s) {  // ASCII imprimable, sans espace, 5 a 16 caracteres
  size_t n = strlen(s);
  if (n < 5 || n > 16) return false;
  for (size_t i = 0; i < n; i++) if ((unsigned char)s[i] <= 32 || (unsigned char)s[i] > 126) return false;
  return true;
}

static inline bool hexToBytes(const char* hex, uint8_t* out, size_t nbytes) {
  for (size_t i = 0; i < nbytes; i++) {
    int v = 0;
    for (int k = 0; k < 2; k++) {
      char c = hex[2 * i + k]; int d;
      if (c >= '0' && c <= '9') d = c - '0';
      else if (c >= 'a' && c <= 'f') d = c - 'a' + 10;
      else if (c >= 'A' && c <= 'F') d = c - 'A' + 10;
      else return false;
      v = v * 16 + d;
    }
    out[i] = (uint8_t)v;
  }
  return hex[2 * nbytes] == 0;
}
static inline void bytesToHex(const uint8_t* in, size_t n, char* out) {
  static const char* H = "0123456789abcdef";
  for (size_t i = 0; i < n; i++) { out[2 * i] = H[in[i] >> 4]; out[2 * i + 1] = H[in[i] & 15]; }
  out[2 * n] = 0;
}

// user_id : "nom (cle 12 hex)"
static inline int formatUserId(const char* name, const uint8_t* key, char* out, size_t sz) {
  char hex[13]; bytesToHex(key, 6, hex);
  return snprintf(out, sz, "%s (%s)", name, hex);
}

// "CTBN : nom (cle)" avec la cle abregee a 12 caracteres hex
static inline int formatCtbn(const char* name, const uint8_t* key, char* out, size_t sz) {
  char hex[13]; bytesToHex(key, 6, hex);
  return snprintf(out, sz, "CTBN : %s (%s)", name, hex);
}

// ---------- Sequences GPIO ----------
struct SeqStep { uint8_t pin; uint8_t level; };   // level = etat LOGIQUE du relais (1 = relais actif)
struct Sequence { SeqStep steps[8]; uint8_t n; };

// "7:0,6:1,5:1,4:0" -> Sequence ; faux si syntaxe invalide
static inline bool parseSeq(const char* s, Sequence& seq) {
  seq.n = 0;
  const char* p = s;
  while (*p) {
    if (seq.n >= 8) return false;
    int pin = 0, nd = 0;
    while (isdigit((unsigned char)*p)) { pin = pin * 10 + (*p - '0'); p++; nd++; }
    if (nd == 0 || pin > 48 || *p != ':') return false;
    p++;
    if (*p != '0' && *p != '1') return false;
    seq.steps[seq.n].pin = (uint8_t)pin; seq.steps[seq.n].level = (uint8_t)(*p - '0'); seq.n++; p++;
    if (*p == ',') { p++; if (!*p) return false; } else if (*p) return false;
  }
  return seq.n > 0;
}

struct Relays {              // etat logique des 4 relais
  uint8_t pins[4];
  uint8_t state[4];          // 0 = OFF, 1 = ON
  int indexOfPin(uint8_t pin) const { for (int i = 0; i < 4; i++) if (pins[i] == pin) return i; return -1; }
};

enum SysState : uint8_t { SYS_UNKNOWN = 0, SYS_AD78 = 1, SYS_MRPS = 2, SYS_INIT = 3 };

// Etat final attendu des 4 relais apres une sequence (un relais absent de la sequence doit etre OFF)
static inline void finalState(const Relays& r, const Sequence& s, uint8_t exp[4]) {
  exp[0] = exp[1] = exp[2] = exp[3] = 0;
  for (uint8_t i = 0; i < s.n; i++) { int k = r.indexOfPin(s.steps[i].pin); if (k >= 0) exp[k] = s.steps[i].level; }
}
static inline bool matchesFinal(const Relays& r, const Sequence& s) {
  uint8_t exp[4]; finalState(r, s, exp);
  for (int k = 0; k < 4; k++) if (r.state[k] != exp[k]) return false;
  return true;
}
// AD78 / MRPS / INIT seulement si les 4 relais correspondent a l'etat final de la sequence correspondante
static inline SysState sysState(const Relays& r, const Sequence& ad78, const Sequence& mrps, const Sequence& init) {
  if (matchesFinal(r, ad78)) return SYS_AD78;
  if (matchesFinal(r, mrps)) return SYS_MRPS;
  if (matchesFinal(r, init)) return SYS_INIT;
  return SYS_UNKNOWN;
}

// Executeur non bloquant. Le delai ne s'applique qu'apres un changement effectif d'un relais :
// l'appelant signale une etape sans effet par skipWait(), l'etape suivante est alors immediate.
class Sequencer {
 public:
  void begin(const Sequence* s, uint32_t now, uint32_t delay_ms, uint32_t first_delay_ms = 0) {
    _s = s; _i = 0; _next = now + first_delay_ms; _delay = delay_ms; _busy = true;
  }
  bool busy() const { return _busy; }
  bool poll(uint32_t now, SeqStep& step, bool& done) {
    done = false;
    if (!_busy || (int32_t)(now - _next) < 0) return false;
    step = _s->steps[_i++];
    _next = now + _delay;
    if (_i >= _s->n) { _busy = false; done = true; }
    return true;
  }
  void skipWait(uint32_t now) { _next = now; }
 private:
  const Sequence* _s = nullptr; uint8_t _i = 0; uint32_t _next = 0, _delay = 0; bool _busy = false;
};

// "1:G7 OFF ; 2:G6 ON ; 3:G5 OFF ; 4:G4 OFF"
static inline int formatRawStatus(const Relays& r, char* out, size_t sz) {
  return snprintf(out, sz, "1:G%u %s ; 2:G%u %s ; 3:G%u %s ; 4:G%u %s",
    r.pins[0], r.state[0] ? "ON" : "OFF", r.pins[1], r.state[1] ? "ON" : "OFF",
    r.pins[2], r.state[2] ? "ON" : "OFF", r.pins[3], r.state[3] ? "ON" : "OFF");
}

// ---------- Anti-rejeu : horodatage strictement croissant par correspondant ----------
class ReplayGuard {
 public:
  static const int SLOTS = 32;
  struct Entry { uint8_t key[8]; uint32_t ts; uint32_t use; };
  // true et enregistre si ts > dernier ts du correspondant (ou correspondant nouveau)
  bool accept(const uint8_t* key, uint32_t ts) {
    int idx = -1, oldest = 0;
    for (int i = 0; i < SLOTS; i++) {
      if (_e[i].use != 0 && memcmp(_e[i].key, key, 8) == 0) idx = i;
      if (_e[i].use < _e[oldest].use) oldest = i;
    }
    if (idx >= 0 && ts <= _e[idx].ts) return false;
    if (idx < 0) { idx = oldest; memcpy(_e[idx].key, key, 8); }
    _e[idx].ts = ts; _e[idx].use = ++_tick;
    return true;
  }
  void clear() { memset(_e, 0, sizeof(_e)); _tick = 0; }
  const void* data() const { return _e; }
  static size_t size() { return sizeof(_e); }
  bool load(const void* src, size_t n) {
    if (n != sizeof(_e)) return false;
    memcpy(_e, src, n); _tick = 0;
    for (int i = 0; i < SLOTS; i++) if (_e[i].use > _tick) _tick = _e[i].use;
    return true;
  }
 private:
  Entry _e[SLOTS] = {}; uint32_t _tick = 0;
};

// ---------- Mauvais mots de passe : notification a partir de THRESHOLD echecs (par correspondant) ----------
class AuthFailTracker {
 public:
  static const int SLOTS = 8, THRESHOLD = 5;
  static const uint32_t WINDOW_MS = 3600UL * 1000UL;   // compteur remis a zero apres 1 h sans nouvel echec
  bool onFailure(const uint8_t* key6, uint32_t now) {   // true : seuil atteint (notifier, compteur remis a zero)
    int idx = -1, free_idx = -1;
    for (int i = 0; i < SLOTS; i++) {
      if (_s[i].used && (uint32_t)(now - _s[i].last) > WINDOW_MS) _s[i].used = false;
      if (_s[i].used && memcmp(_s[i].key, key6, 6) == 0) idx = i;
      if (!_s[i].used && free_idx < 0) free_idx = i;
    }
    if (idx < 0) {
      if (free_idx < 0) { free_idx = 0; for (int i = 1; i < SLOTS; i++) if ((int32_t)(_s[i].last - _s[free_idx].last) < 0) free_idx = i; }
      idx = free_idx; _s[idx].used = true; memcpy(_s[idx].key, key6, 6); _s[idx].count = 0;
    }
    _s[idx].last = now;
    if (++_s[idx].count >= THRESHOLD) { _s[idx].used = false; return true; }
    return false;
  }
  void onSuccess(const uint8_t* key6) { for (int i = 0; i < SLOTS; i++) if (_s[i].used && memcmp(_s[i].key, key6, 6) == 0) _s[i].used = false; }
 private:
  struct Slot { bool used = false; uint8_t key[6] = {}; uint8_t count = 0; uint32_t last = 0; } _s[SLOTS];
};

// ---------- Notifications au CTBN : file avec reessais (MAX_TRIES essais puis abandon) ----------
// Chaque element porte sa cle destinataire (set ctbn : ancien et nouveau CTBN).
class NotifyQueue {
 public:
  static const int CAP = 8, MAX_TRIES = 5;
  struct Item { bool used = false; uint8_t to[32] = {}; char text[160] = {}; uint8_t tries = 0; uint32_t seq = 0; };
  bool push(const uint8_t* to, const char* text) {
    for (int i = 0; i < CAP; i++) if (!_q[i].used) {
      Item& it = _q[i]; it.used = true; it.tries = 0; it.seq = ++_seq;
      memcpy(it.to, to, 32); snprintf(it.text, sizeof(it.text), "%s", text); return true;
    }
    return false;
  }
  Item* front() {                                       // le plus ancien (ordre d'arrivee)
    Item* best = nullptr;
    for (int i = 0; i < CAP; i++) if (_q[i].used && (!best || (int32_t)(_q[i].seq - best->seq) < 0)) best = &_q[i];
    return best;
  }
  bool empty() { return front() == nullptr; }
  void pop(Item* it) { it->used = false; }
  bool fail(Item* it) { if (++it->tries >= MAX_TRIES) { it->used = false; return true; } return false; }   // true = abandon
 private:
  Item _q[CAP]; uint32_t _seq = 0;
};

// ---------- Horloge (pas de RTC) ----------
// Nouvelle heure apres reception d'un message authentifie horodate sender_ts. Le pas est limite a maxStep
// (15 min) dans les deux sens ; un retard de l'emetteur inferieur a backTol est ignore (gigue entre telephones).
static inline uint32_t clockSync(uint32_t now, uint32_t sender_ts, uint32_t maxStep, uint32_t backTol) {
  if (sender_ts > now) { uint32_t d = sender_ts - now; return d > maxStep ? now + maxStep : sender_ts; }
  uint32_t d = now - sender_ts;
  if (d <= backTol) return now;
  return d > maxStep ? now - maxStep : sender_ts;
}
// Heure au demarrage : jamais en retard sur la derniere heure sauvegardee ni sur le dernier advert emis.
// Pas de marge ajoutee : une marge se cumulait a chaque redemarrage (+15 min a chaque fois).
static inline uint32_t clockAtBoot(uint32_t now, uint32_t saved, uint32_t lastAdvert) {
  uint32_t t = now;
  if (saved > t) t = saved;
  if (lastAdvert && lastAdvert + 1 > t) t = lastAdvert + 1;
  return t;
}

}  // namespace mrc