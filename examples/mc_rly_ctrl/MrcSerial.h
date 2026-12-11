#pragma once
// Configuration locale par USB serie (cahier des charges : "Configuration locale (USB serie)").
// Logique pure (lecture de ligne, analyse, controle des valeurs) : testable sur PC (tests/test_logic.cpp).
#include <stdlib.h>
#include "MrcLogic.h"

namespace mrc {

static const size_t SERIAL_LINE_MAX = 160;
static const size_t NODE_NAME_MAX = 31;                    // octets (un accent UTF-8 en compte 2)

struct Limits { float freqMin, freqMax; int pwrMax; };

// parametres du noeud modifiables par la liaison serie
struct Settings {
  char name[NODE_NAME_MAX + 1];
  double lat, lon;
  float freq, bw;
  uint8_t sf, cr;
  int8_t tx;
  uint16_t advIntH;
  bool advLoc;
};

// Assemble les caracteres recus en lignes. Fin de ligne : LF, CR+LF (ou CR seul, ex. PuTTY).
class LineReader {
 public:
  enum Result { NONE, LINE, TOO_LONG };
  Result feed(char c) {
    if (c == '\r' || c == '\n') {
      bool over = _over;
      size_t n = _n;
      _buf[n] = 0; _n = 0; _over = false;
      if (over) return TOO_LONG;
      return n ? LINE : NONE;
    }
    if (c == 0) return NONE;
    if (c == '\b' || c == 127) {                            // effacement : un caractere UTF-8 entier
      while (_n > 0 && ((unsigned char)_buf[_n - 1] & 0xC0) == 0x80) _n--;
      if (_n > 0) _n--;
      return NONE;
    }
    if (_n < SERIAL_LINE_MAX) _buf[_n++] = c; else _over = true;
    return NONE;
  }
  const char* line() const { return _buf; }                // valide apres LINE, jusqu'au prochain feed()
 private:
  char _buf[SERIAL_LINE_MAX + 1] = {0};
  size_t _n = 0;
  bool _over = false;
};

enum SerialOp : uint8_t {
  SOP_NONE, SOP_ERROR, SOP_HELP, SOP_VER,
  SOP_GET_NAME, SOP_GET_LAT, SOP_GET_LON, SOP_GET_RADIO, SOP_GET_TX, SOP_GET_ADVINT, SOP_GET_ADVLOC, SOP_GET_CTBN,
  SOP_SET_NAME, SOP_SET_LAT, SOP_SET_LON, SOP_SET_RADIO, SOP_SET_TX, SOP_SET_ADVINT, SOP_SET_ADVLOC, SOP_SET_CTBN,
  SOP_SET_PASSWD_ADM, SOP_SET_PASSWD_USER, SOP_TEMPRADIO, SOP_RESET_RADIO, SOP_REBOOT
};

struct SerialCmd {
  SerialOp op;
  bool known;              // mot-cle reconnu (meme si l'argument est refuse) : ouvre la configuration locale
  char text[65];           // nom, mot de passe ou cle CTBN
  double num;              // lat, lon, tx, intervalle ; 1/0 pour advert.loc
  float freq, bw;
  int sf, cr, minutes;
  char err[112];           // si op == SOP_ERROR
};

#define SERR_UNKNOWN   "Erreur : commande inconnue (help)"
#define SERR_ARGS      "Erreur : arguments invalides"
#define SERR_NUMBER    "Erreur : valeur numérique attendue"
#define SERR_TOO_LONG  "Erreur : ligne trop longue"
#define SERR_RANGE(p, r) "Erreur : " p " hors limites (" r ")"
#define SERR_NAME      SERR_RANGE("name", "1 à 31 caractères, sans caractère de contrôle")
#define SERR_BW        SERR_RANGE("bw", "7.8, 10.4, 15.6, 20.8, 31.25, 41.7, 62.5, 125, 250 ou 500")

// nombre decimal : [+-]chiffres[.chiffres] ; ni exposant, ni hexadecimal, ni nan / inf
static inline bool parseNumber(const char* s, double& v) {
  const char* p = s;
  if (*p == '+' || *p == '-') p++;
  int digits = 0, dots = 0;
  for (; *p; p++) {
    if (isdigit((unsigned char)*p)) digits++;
    else if (*p == '.') dots++;
    else return false;
  }
  if (!digits || dots > 1) return false;
  v = strtod(s, NULL);
  return true;
}
static inline bool parseInteger(const char* s, long& v) {
  double d;
  if (strchr(s, '.') || !parseNumber(s, d) || d < -1e9 || d > 1e9) return false;
  v = (long)d;
  return true;
}

// nombre sans zeros inutiles : 62.50 -> "62.5", 125.00 -> "125"
static inline void formatNum(double v, int decimals, char* out, size_t sz) {
  snprintf(out, sz, "%.*f", decimals, v);
  if (!strchr(out, '.')) return;
  size_t n = strlen(out);
  while (n && out[n - 1] == '0') out[--n] = 0;
  if (n && out[n - 1] == '.') out[--n] = 0;
}

static inline bool validName(const char* s) {
  size_t n = strlen(s);
  if (n < 1 || n > NODE_NAME_MAX) return false;
  for (size_t i = 0; i < n; i++) if ((unsigned char)s[i] < 32 || s[i] == 127) return false;
  return true;
}
static inline bool validLat(double v) { return v >= -90.0 && v <= 90.0; }
static inline bool validLon(double v) { return v >= -180.0 && v <= 180.0; }
static inline bool validFreq(double v, const Limits& l) { return (float)v >= l.freqMin && (float)v <= l.freqMax; }
static inline bool validBw(double v) {
  static const double BW[] = {7.8, 10.4, 15.6, 20.8, 31.25, 41.7, 62.5, 125, 250, 500};
  for (double b : BW) if (v > b - 0.005 && v < b + 0.005) return true;
  return false;
}
static inline bool validSf(long v) { return v >= 5 && v <= 12; }
static inline bool validCr(long v) { return v >= 5 && v <= 8; }
static inline bool validTx(long v, const Limits& l) { return v >= -9 && v <= l.pwrMax; }
static inline bool validAdvInt(long v) { return v >= 3 && v <= 168; }

namespace detail {

static inline SerialCmd& fail(SerialCmd& c, const char* msg) {
  c.op = SOP_ERROR;
  snprintf(c.err, sizeof(c.err), "%s", msg);
  return c;
}

// exactement un argument, sinon faux
static inline bool oneArg(const char* p, char* out, size_t sz) {
  const char* start = skipSp(p);
  const char* end = start;
  while (*end && *end != ' ') end++;
  size_t n = (size_t)(end - start);
  if (!n || *skipSp(end)) return false;
  if (n >= sz) n = sz - 1;                                  // tronque : sera refuse par le controle de valeur
  memcpy(out, start, n); out[n] = 0;
  return true;
}

// "<freq>,<bw>,<sf>,<cr>[,<minutes>]" ; chaque valeur est controlee seule
static inline bool parseRadio(SerialCmd& c, const char* arg, bool temp, const Limits& l) {
  char buf[64];
  if (strlen(arg) >= sizeof(buf)) { fail(c, SERR_ARGS); return false; }
  strcpy(buf, arg);
  char* f[5];
  int n = 0, want = temp ? 5 : 4;
  char* p = buf;
  while (true) {
    if (n >= want) { fail(c, SERR_ARGS); return false; }
    f[n++] = p;
    char* comma = strchr(p, ',');
    if (!comma) break;
    *comma = 0;
    p = comma + 1;
  }
  if (n != want) { fail(c, SERR_ARGS); return false; }
  for (int i = 0; i < n; i++) if (!*f[i]) { fail(c, SERR_ARGS); return false; }

  double freq, bw;
  long sf, cr, minutes = 0;
  if (!parseNumber(f[0], freq) || !parseNumber(f[1], bw) || !parseInteger(f[2], sf) || !parseInteger(f[3], cr) ||
      (temp && !parseInteger(f[4], minutes))) { fail(c, SERR_NUMBER); return false; }
  if (!validFreq(freq, l)) {
    char lo[16], hi[16];
    formatNum(l.freqMin, 3, lo, sizeof(lo)); formatNum(l.freqMax, 3, hi, sizeof(hi));
    c.op = SOP_ERROR;
    snprintf(c.err, sizeof(c.err), "Erreur : freq hors limites (%s à %s)", lo, hi);
    return false;
  }
  if (!validBw(bw)) { fail(c, SERR_BW); return false; }
  if (!validSf(sf)) { fail(c, SERR_RANGE("sf", "5 à 12")); return false; }
  if (!validCr(cr)) { fail(c, SERR_RANGE("cr", "5 à 8")); return false; }
  if (temp && (minutes < 1 || minutes > 60)) { fail(c, SERR_RANGE("minutes", "1 à 60")); return false; }
  c.freq = (float)freq; c.bw = (float)bw; c.sf = (int)sf; c.cr = (int)cr; c.minutes = (int)minutes;
  return true;
}

}  // namespace detail

// Mots-cles insensibles a la casse, separes par un ou plusieurs espaces ; les valeurs gardent leur casse.
static inline SerialCmd parseSerial(const char* line, const Limits& l) {
  using detail::fail;
  using detail::oneArg;
  SerialCmd c;
  memset(&c, 0, sizeof(c));
  const char* p = line;
  char w1[16], w2[28], w3[8], arg[80];
  if (!takeWord(p, w1, sizeof(w1))) return c;               // ligne vide

  SerialOp simple = SOP_NONE;                               // commandes sans argument
  if (ieq(w1, "help")) simple = SOP_HELP;
  else if (ieq(w1, "ver")) simple = SOP_VER;
  else if (ieq(w1, "reset_radio")) simple = SOP_RESET_RADIO;
  else if (ieq(w1, "reboot")) simple = SOP_REBOOT;
  if (simple != SOP_NONE) {
    c.known = true;
    if (*skipSp(p)) return fail(c, SERR_ARGS);
    c.op = simple;
    return c;
  }

  if (ieq(w1, "tempradio")) {
    c.known = true;
    if (!oneArg(p, arg, sizeof(arg))) return fail(c, SERR_ARGS);
    if (detail::parseRadio(c, arg, true, l)) c.op = SOP_TEMPRADIO;
    return c;
  }

  bool isGet = ieq(w1, "get");
  if (!isGet && !ieq(w1, "set") && !ieq(w1, "reset")) return fail(c, SERR_UNKNOWN);
  if (!takeWord(p, w2, sizeof(w2))) return fail(c, SERR_UNKNOWN);

  if (ieq(w1, "reset")) {                                   // "reset radio" : autre ecriture de reset_radio dans le CDC
    if (!ieq(w2, "radio")) return fail(c, SERR_UNKNOWN);
    c.known = true;
    if (*skipSp(p)) return fail(c, SERR_ARGS);
    c.op = SOP_RESET_RADIO;
    return c;
  }

  if (isGet) {
    SerialOp op = ieq(w2, "name") ? SOP_GET_NAME : ieq(w2, "lat") ? SOP_GET_LAT : ieq(w2, "lon") ? SOP_GET_LON :
                  ieq(w2, "radio") ? SOP_GET_RADIO : ieq(w2, "tx") ? SOP_GET_TX :
                  ieq(w2, "flood.advert.interval") ? SOP_GET_ADVINT : ieq(w2, "advert.loc") ? SOP_GET_ADVLOC :
                  ieq(w2, "ctbn") ? SOP_GET_CTBN : SOP_NONE;
    if (op == SOP_NONE) return fail(c, SERR_UNKNOWN);
    c.known = true;
    if (*skipSp(p)) return fail(c, SERR_ARGS);
    c.op = op;
    return c;
  }

  if (ieq(w2, "name")) {                                    // tout le reste de la ligne (espaces et casse conserves)
    c.known = true;
    const char* v = skipSp(p);
    size_t n = strlen(v);
    while (n && v[n - 1] == ' ') n--;
    if (!n) return fail(c, SERR_ARGS);
    if (n > NODE_NAME_MAX) return fail(c, SERR_NAME);
    memcpy(c.text, v, n); c.text[n] = 0;
    if (!validName(c.text)) return fail(c, SERR_NAME);
    c.op = SOP_SET_NAME;
    return c;
  }

  if (ieq(w2, "passwd")) {
    if (!takeWord(p, w3, sizeof(w3)) || (!ieq(w3, "adm") && !ieq(w3, "user"))) return fail(c, SERR_UNKNOWN);
    c.known = true;
    if (!oneArg(p, arg, sizeof(arg))) return fail(c, SERR_ARGS);
    if (!isValidPasswd(arg)) return fail(c, "Erreur : passwd hors limites (5 à 16 caractères ASCII, sans espace)");
    memcpy(c.text, arg, strlen(arg) + 1);   // longueur controlee ci-dessus
    c.op = ieq(w3, "adm") ? SOP_SET_PASSWD_ADM : SOP_SET_PASSWD_USER;
    return c;
  }

  SerialOp op = ieq(w2, "lat") ? SOP_SET_LAT : ieq(w2, "lon") ? SOP_SET_LON : ieq(w2, "radio") ? SOP_SET_RADIO :
                ieq(w2, "tx") ? SOP_SET_TX : ieq(w2, "flood.advert.interval") ? SOP_SET_ADVINT :
                ieq(w2, "advert.loc") ? SOP_SET_ADVLOC : ieq(w2, "ctbn") ? SOP_SET_CTBN : SOP_NONE;
  if (op == SOP_NONE) return fail(c, SERR_UNKNOWN);
  c.known = true;
  if (!oneArg(p, arg, sizeof(arg))) return fail(c, SERR_ARGS);

  double d;
  long n;
  switch (op) {
    case SOP_SET_LAT:
    case SOP_SET_LON:
      if (!parseNumber(arg, d)) return fail(c, SERR_NUMBER);
      if (op == SOP_SET_LAT && !validLat(d)) return fail(c, SERR_RANGE("lat", "-90 à 90"));
      if (op == SOP_SET_LON && !validLon(d)) return fail(c, SERR_RANGE("lon", "-180 à 180"));
      c.num = d;
      break;
    case SOP_SET_RADIO:
      if (!detail::parseRadio(c, arg, false, l)) return c;
      break;
    case SOP_SET_TX:
      if (!parseInteger(arg, n)) return fail(c, SERR_NUMBER);
      if (!validTx(n, l)) {
        c.op = SOP_ERROR;
        snprintf(c.err, sizeof(c.err), "Erreur : tx hors limites (-9 à %d)", l.pwrMax);
        return c;
      }
      c.num = n;
      break;
    case SOP_SET_ADVINT:
      if (!parseInteger(arg, n)) return fail(c, SERR_NUMBER);
      if (!validAdvInt(n)) return fail(c, SERR_RANGE("flood.advert.interval", "3 à 168"));
      c.num = n;
      break;
    case SOP_SET_ADVLOC:
      if (!ieq(arg, "on") && !ieq(arg, "off")) return fail(c, SERR_RANGE("advert.loc", "on ou off"));
      c.num = ieq(arg, "on") ? 1 : 0;
      break;
    default: {                                              // SOP_SET_CTBN
      uint8_t key[32];
      if (strlen(arg) != 64 || !hexToBytes(arg, key, 32)) return fail(c, SERR_RANGE("ctbn", "64 caractères hexadécimaux"));
      memcpy(c.text, arg, strlen(arg) + 1);   // longueur controlee ci-dessus
      break;
    }
  }
  c.op = op;
  return c;
}

}  // namespace mrc
