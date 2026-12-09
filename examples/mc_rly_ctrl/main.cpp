// mc_rly_ctrl (MeshCore Relays Controller)
// Base : examples/simple_secure_chat (BaseChatMesh). Cible : Heltec WiFi LoRa 32 V3 + carte relais 4 voies.
// Logique metier (grammaire, droits, sequences, anti-rejeu, compteurs, file de notifications) : MrcLogic.h,
// testee sur PC (tests/test_logic.cpp).
#include <Arduino.h>
#include <Mesh.h>
#include <SPIFFS.h>
#include <Preferences.h>
#include <esp_system.h>
#include <esp_task_wdt.h>
#include <driver/gpio.h>

#include "MrcConfig.h"

#include <helpers/ArduinoHelpers.h>
#include <helpers/StaticPoolPacketManager.h>
#include <helpers/SimpleMeshTables.h>
#include <helpers/IdentityStore.h>
#include <helpers/ui/SSD1306Display.h>
#include <target.h>

// La table des contacts de BaseChatMesh contient la liste temporaire, la liste blanche et le CTBN.
// MAX_CONTACTS doit etre defini globalement (build_flags) car BaseChatMesh.cpp est compile a part.
#include <helpers/BaseChatMesh.h>
static_assert(MAX_CONTACTS >= 2 * MC_MAX_CONTACTS + 1,
              "MAX_CONTACTS (build_flags) doit valoir au moins 2 x MC_MAX_CONTACTS + 1");

#include "MrcLogic.h"

#define FIRMWARE_VER_TEXT "mc_rly_ctrl v2.0"

#define SEND_TIMEOUT_BASE_MILLIS          500
#define FLOOD_SEND_TIMEOUT_FACTOR         16.0f
#define DIRECT_SEND_PERHOP_FACTOR         6.0f
#define DIRECT_SEND_PERHOP_EXTRA_MILLIS   250

// Pas de RTC : l'heure est persistee en flash (adverts rejetes par les pairs si leur horodatage recule)
#define CLOCK_SAVE_INTERVAL_MS   (10UL * 60UL * 1000UL)
#define CLOCK_BOOT_MARGIN_S      900UL          // > intervalle de sauvegarde : jamais en retard sur le dernier advert emis
#define CONTACTS_SAVE_MIN_MS     30000UL
#define REBOOT_MIN_WAIT_MS       2000UL         // laisse partir la reponse "Redemarrage ..."
#define REBOOT_MAX_WAIT_MS       20000UL        // au plus : attente de l'ACK de la notification CTBN

#define WL_FILE    "/whitelist"
#define WL_MAGIC   0x3157524DUL                 // "MRW1"

// ---------------------------------------------------------------- etat global
static mrc::Relays relays = {{RLY_PINS}, {0, 0, 0, 0}};
static mrc::Sequence seqInit, seqAd78, seqMrps;
static mrc::Sequencer sequencer;
static mrc::ReplayGuard replayGuard;
static mrc::AuthFailTracker authFails;
static mrc::NotifyQueue notifyQ;

static char passwdAdm[20] = RLY_CTRL_PASSWD_ADM;
static char passwdUser[20] = RLY_CTRL_PASSWD_USER;
static uint8_t ctbnKey[PUB_KEY_SIZE];

static Preferences nvs;                          // espace "crd" : mots de passe, CTBN, anti-rejeu, heure, relais
static SSD1306Display display(&board.periph_power);

struct Outgoing { bool used; uint8_t to[PUB_KEY_SIZE]; char text[161]; };
static Outgoing outbox[8];
static unsigned long nextOutAt = 0;

static char statusStr[8] = "OK";
static char lastWho[33] = "";
static char lastAct[16] = "";
static unsigned long lastScreenActivity = 0;

static const char* bootCause = CAUSE_NORMAL;
static bool softReset = false;

// ---------------------------------------------------------------- relais
static inline bool electrical(uint8_t logical) { return RLY_ACTIVE_LOW ? !logical : logical; }

static bool driveRelay(int idx, uint8_t logical) {     // vrai si l'etat du relais a change
  bool changed = relays.state[idx] != logical;
  relays.state[idx] = logical;
  gpio_num_t pin = (gpio_num_t)relays.pins[idx];
#if RLY_GPIO_HOLD
  gpio_hold_dis(pin);
#endif
  digitalWrite(relays.pins[idx], electrical(logical) ? HIGH : LOW);
#if RLY_GPIO_HOLD
  gpio_hold_en(pin);                             // niveau maintenu pendant un reset logiciel / watchdog
#endif
  return changed;
}

static void saveRelayState() { nvs.putBytes("rly_st", relays.state, 4); }
static void saveTarget(uint8_t t) { nvs.putUChar("rly_tgt", t); }

// Demarrage des sorties, avant toute autre initialisation.
// - reset logiciel / watchdog (broches maintenues par gpio_hold) : on reprend l'etat memorise, sans impulsion ;
// - mise sous tension / brownout : etat initial RLY_SEQ_INIT.
// Le niveau est ecrit AVANT pinMode et avant gpio_hold_dis : la broche ne change jamais de niveau a tort.
static void relaysBoot() {
  uint8_t init[4], saved[4];
  mrc::finalState(relays, seqInit, init);
  bool haveSaved = nvs.getBytesLength("rly_st") == 4 && nvs.getBytes("rly_st", saved, 4) == 4;
  bool keep = RLY_GPIO_HOLD && softReset && haveSaved;
  for (int i = 0; i < 4; i++) {
    uint8_t logical = keep ? (saved[i] ? 1 : 0) : init[i];
    digitalWrite(relays.pins[i], electrical(logical) ? HIGH : LOW);
    pinMode(relays.pins[i], OUTPUT);
    relays.state[i] = !logical;                  // force l'ecriture effective dans driveRelay
    driveRelay(i, logical);
  }
  saveRelayState();
}

// ---------------------------------------------------------------- ecran 128x64
static void drawScreen() {
  lastScreenActivity = millis();                 // l'ecran se rallume a chaque mise a jour
  if (!display.isOn()) display.turnOn();

  display.startFrame();
  display.setTextSize(1);
  display.setColor(1);
  int sw = display.getTextWidth(statusStr);
  display.drawTextEllipsized(0, 0, display.width() - sw - 4, MC_NAME);
  display.drawTextRightAlign(display.width(), 0, statusStr);

  for (int i = 0; i < 4; i++) {
    int x = i * 32;
    char b[8];
    display.setColor(1);
    if (relays.state[i]) display.fillRect(x, 11, 32, 38);      // case pleine = ON
    display.drawRect(x, 11, 33, 38);
    display.setColor(relays.state[i] ? 0 : 1);
    snprintf(b, sizeof(b), "RLY%d", i + 1);
    display.setCursor(x + 4, 15); display.print(b);
    snprintf(b, sizeof(b), "%u", (unsigned)relays.pins[i]);
    display.setCursor(x + 4, 27); display.print(b);
    display.setCursor(x + 4, 39); display.print(relays.state[i] ? "ON" : "OFF");
  }

  display.setColor(1);
  int aw = display.getTextWidth(lastAct);        // ligne basse : user_id a gauche, action a droite
  display.drawTextEllipsized(0, 55, display.width() - aw - 4, lastWho);
  display.drawTextRightAlign(display.width(), 55, lastAct);
  display.endFrame();
}

static void setStatus(const char* s) {
  snprintf(statusStr, sizeof(statusStr), "%s", s);
  drawScreen();
}

static void setLastAction(const char* who, const char* action) {
  snprintf(lastWho, sizeof(lastWho), "%s", who);
  snprintf(lastAct, sizeof(lastAct), "%s", action);
  drawScreen();
}

// ---------------------------------------------------------------- flash (NVS)
static void loadPrefs() {
  if (nvs.isKey("pw_adm"))  nvs.getString("pw_adm", passwdAdm, sizeof(passwdAdm));       // la flash l'emporte sur le build
  if (nvs.isKey("pw_user")) nvs.getString("pw_user", passwdUser, sizeof(passwdUser));
  if (strcmp(passwdAdm, passwdUser) == 0) {      // ne doit pas arriver : retour aux valeurs du build
    snprintf(passwdAdm, sizeof(passwdAdm), "%s", RLY_CTRL_PASSWD_ADM);
    snprintf(passwdUser, sizeof(passwdUser), "%s", RLY_CTRL_PASSWD_USER);
  }
  if (nvs.isKey("ctbn") && nvs.getBytesLength("ctbn") == PUB_KEY_SIZE) nvs.getBytes("ctbn", ctbnKey, PUB_KEY_SIZE);
  size_t n = nvs.getBytesLength("replay");
  if (n == mrc::ReplayGuard::size()) {
    static uint8_t tmp[sizeof(mrc::ReplayGuard::Entry) * mrc::ReplayGuard::SLOTS];
    nvs.getBytes("replay", tmp, n);
    replayGuard.load(tmp, n);
  }
}

static void saveReplay() { nvs.putBytes("replay", replayGuard.data(), mrc::ReplayGuard::size()); }

static const char* resetCause(esp_reset_reason_t r, bool& soft) {
  soft = false;
  switch (r) {
    case ESP_RST_POWERON:  return CAUSE_NORMAL;
    case ESP_RST_SW:       soft = true; return CAUSE_REBOOT;
    case ESP_RST_PANIC:    soft = true; return CAUSE_PANIC;
    case ESP_RST_INT_WDT:
    case ESP_RST_TASK_WDT:
    case ESP_RST_WDT:      soft = true; return CAUSE_WATCHDOG;
    case ESP_RST_BROWNOUT: return CAUSE_BROWNOUT;
    default:               return CAUSE_OTHER;
  }
}

// ---------------------------------------------------------------- application
class CrdMesh : public BaseChatMesh {
  FILESYSTEM* _fs;
  bool contactsDirty = false;
  unsigned long lastContactsSave = 0, lastClockSave = 0;

  // notification CTBN en attente d'ACK (minuterie propre : celle de BaseChatMesh est partagee avec les reponses)
  mrc::NotifyQueue::Item* curNotify = nullptr;
  bool notifyAckWait = false;
  uint32_t notifyExpectedAck = 0;
  unsigned long notifyDeadline = 0, notifyNextAt = 0;

  bool rebootRequested = false;
  unsigned long rebootAt = 0;

  struct Sender { uint8_t key[PUB_KEY_SIZE]; char name[32]; char uid[48]; bool isCtbn; };
  struct Pending { bool active; bool hasRequester; uint8_t target; Sender who; } pending = {};

  // ---- liste blanche : contacts ayant fourni un mot de passe valide (persistee, MC_MAX_CONTACTS au plus)
  struct WlEntry { bool used; uint8_t key[PUB_KEY_SIZE]; uint32_t lastAuth; };
  WlEntry wl[MC_MAX_CONTACTS] = {};

  int wlFind(const uint8_t* key) const {
    for (int i = 0; i < MC_MAX_CONTACTS; i++) if (wl[i].used && memcmp(wl[i].key, key, PUB_KEY_SIZE) == 0) return i;
    return -1;
  }
  bool isCtbnKey(const uint8_t* key) const { return memcmp(key, ctbnKey, PUB_KEY_SIZE) == 0; }
  bool mustKeep(const uint8_t* key) const { return isCtbnKey(key) || wlFind(key) >= 0; }

  // favori (flag 0x01) => jamais ecrase quand la table est pleine
  void unprotectIfUnused(const uint8_t* key) {
    if (mustKeep(key)) return;
    ContactInfo* c = lookupContactByPubKey(key, PUB_KEY_SIZE);
    if (c) c->flags &= ~0x01;
  }

  void whitelistTouch(const uint8_t* key) {
    uint32_t now = getRTCClock()->getCurrentTime();
    if (now == 0) now = 1;
    int idx = wlFind(key);
    if (idx < 0) {
      int oldest = 0;
      for (int i = 0; i < MC_MAX_CONTACTS; i++) {
        if (!wl[i].used) { oldest = i; break; }
        if (wl[i].lastAuth < wl[oldest].lastAuth) oldest = i;
      }
      bool evict = wl[oldest].used;
      uint8_t evicted[PUB_KEY_SIZE];
      if (evict) memcpy(evicted, wl[oldest].key, PUB_KEY_SIZE);
      idx = oldest;
      wl[idx].used = true;
      memcpy(wl[idx].key, key, PUB_KEY_SIZE);
      if (evict) unprotectIfUnused(evicted);     // le plus ancien redevient un contact temporaire
    }
    wl[idx].lastAuth = now;
    ContactInfo* c = lookupContactByPubKey(key, PUB_KEY_SIZE);
    if (c) c->flags |= 0x01;
    contactsDirty = true;
  }

  // ---- persistance : seuls le CTBN et la liste blanche sont conserves (liste temporaire videe au demarrage)
  void loadContacts() {
    if (_fs->exists("/contacts")) _fs->remove("/contacts");   // ancien format (v1) : liste temporaire, abandonnee
    if (!_fs->exists(WL_FILE)) return;
    File file = _fs->open(WL_FILE);
    if (!file) return;
    uint32_t magic = 0;
    if (file.read((uint8_t*)&magic, 4) != 4 || magic != WL_MAGIC) { file.close(); return; }
    while (true) {
      ContactInfo c;
      uint8_t pub_key[PUB_KEY_SIZE];
      uint32_t lastAuth = 0;
      memset(&c, 0, sizeof(c));
      bool ok = (file.read(pub_key, PUB_KEY_SIZE) == PUB_KEY_SIZE);
      ok = ok && (file.read((uint8_t*)c.name, 32) == 32);
      ok = ok && (file.read(&c.type, 1) == 1);
      ok = ok && (file.read(&c.out_path_len, 1) == 1);
      ok = ok && (file.read((uint8_t*)&c.last_advert_timestamp, 4) == 4);
      ok = ok && (file.read(c.out_path, sizeof(c.out_path)) == sizeof(c.out_path));
      ok = ok && (file.read((uint8_t*)&lastAuth, 4) == 4);
      if (!ok) break;
      c.id = mesh::Identity(pub_key);
      c.flags = 0x01;
      c.lastmod = getRTCClock()->getCurrentTime();
      if (lastAuth) {
        for (int i = 0; i < MC_MAX_CONTACTS; i++) if (!wl[i].used) {
          wl[i].used = true; memcpy(wl[i].key, pub_key, PUB_KEY_SIZE); wl[i].lastAuth = lastAuth; break;
        }
      }
      if (!addContact(c)) break;
    }
    file.close();
  }

  void saveContacts() {
    File file = _fs->open(WL_FILE, "w", true);
    if (!file) return;
    uint32_t magic = WL_MAGIC;
    file.write((uint8_t*)&magic, 4);
    ContactsIterator iter = startContactsIterator();
    ContactInfo c;
    while (iter.hasNext(this, c)) {
      if (!mustKeep(c.id.pub_key)) continue;
      int w = wlFind(c.id.pub_key);
      uint32_t lastAuth = w >= 0 ? wl[w].lastAuth : 0;
      bool ok = (file.write(c.id.pub_key, PUB_KEY_SIZE) == PUB_KEY_SIZE);
      ok = ok && (file.write((uint8_t*)c.name, 32) == 32);
      ok = ok && (file.write(&c.type, 1) == 1);
      ok = ok && (file.write(&c.out_path_len, 1) == 1);
      ok = ok && (file.write((uint8_t*)&c.last_advert_timestamp, 4) == 4);
      ok = ok && (file.write(c.out_path, sizeof(c.out_path)) == sizeof(c.out_path));
      ok = ok && (file.write((uint8_t*)&lastAuth, 4) == 4);
      if (!ok) break;
    }
    file.close();
  }

  // ---- CTBN : contact permanent (favori)
  void installCtbnContact() {
    ContactInfo* old = lookupContactByPubKey(ctbnKey, PUB_KEY_SIZE);
    if (old) { old->flags |= 0x01; return; }
    ContactInfo ci;
    memset(&ci, 0, sizeof(ci));
    ci.id = mesh::Identity(ctbnKey);
    StrHelper::strncpy(ci.name, "CTBN", sizeof(ci.name));
    ci.type = ADV_TYPE_CHAT;
    ci.flags = 0x01;
    ci.out_path_len = OUT_PATH_UNKNOWN;
    ci.lastmod = getRTCClock()->getCurrentTime();
    addContact(ci);
  }

  void changeCtbn(const uint8_t* newKey) {
    uint8_t oldKey[PUB_KEY_SIZE];
    memcpy(oldKey, ctbnKey, PUB_KEY_SIZE);
    memcpy(ctbnKey, newKey, PUB_KEY_SIZE);
    unprotectIfUnused(oldKey);                   // l'ancien CTBN redevient un contact ordinaire (sauf liste blanche)
    installCtbnContact();
    contactsDirty = true;
  }

  void ctbnIdentity(char* out, size_t sz) {
    ContactInfo* c = lookupContactByPubKey(ctbnKey, PUB_KEY_SIZE);
    mrc::formatUserId(c ? c->name : "CTBN", ctbnKey, out, sz);
  }

  // ---- emission (differee hors du callback de reception)
  void reply(const uint8_t* to, const char* text) {
    for (auto& o : outbox) {
      if (o.used) continue;
      o.used = true;
      memcpy(o.to, to, PUB_KEY_SIZE);
      snprintf(o.text, sizeof(o.text), "%s", text);
      return;
    }
  }

  void notifyTo(const uint8_t* to, const char* text) { notifyQ.push(to, text); }

  void notifyFromSender(const Sender& s, const char* fmt) {   // pas de doublon quand l'expediteur est le CTBN
    if (s.isCtbn) return;
    char m[160];
    snprintf(m, sizeof(m), fmt, s.uid);
    notifyTo(ctbnKey, m);
  }

  // ---- horloge (pas de RTC)
  void saveClock() {
    nvs.putUInt("clock", getRTCClock()->getCurrentTime());
    lastClockSave = millis();
  }
  void syncClockForward(uint32_t sender_ts) {
    if (sender_ts > getRTCClock()->getCurrentTime()) { getRTCClock()->setCurrentTime(sender_ts); saveClock(); }
  }

  // ---- set ctbn : nom, cle abregee (12 hex) ou cle complete (64 hex) d'un contact
  // retour : 1 trouve, 0 introuvable, -1 ambigu
  int resolveContact(const char* arg, uint8_t* key) {
    size_t n = strlen(arg);
    uint8_t tmp[PUB_KEY_SIZE];
    if (n == 2 * PUB_KEY_SIZE && mrc::hexToBytes(arg, tmp, PUB_KEY_SIZE)) { memcpy(key, tmp, PUB_KEY_SIZE); return 1; }
    if (n == 12 && mrc::hexToBytes(arg, tmp, 6)) {
      int found = 0;
      ContactsIterator iter = startContactsIterator();
      ContactInfo c;
      while (iter.hasNext(this, c)) if (memcmp(c.id.pub_key, tmp, 6) == 0) { if (found++ == 0) memcpy(key, c.id.pub_key, PUB_KEY_SIZE); }
      if (found) return found == 1 ? 1 : -1;
    }
    int found = 0;                               // nom (casse insensible)
    ContactsIterator iter = startContactsIterator();
    ContactInfo c;
    while (iter.hasNext(this, c)) if (mrc::ieq(c.name, arg)) { if (found++ == 0) memcpy(key, c.id.pub_key, PUB_KEY_SIZE); }
    return found == 0 ? 0 : (found == 1 ? 1 : -1);
  }

  // ---- factory_reset : mots de passe et CTBN reviennent aux valeurs du build (platformio.local.ini)
  void doFactoryReset(const Sender* s) {
    snprintf(passwdAdm, sizeof(passwdAdm), "%s", RLY_CTRL_PASSWD_ADM);
    snprintf(passwdUser, sizeof(passwdUser), "%s", RLY_CTRL_PASSWD_USER);
    nvs.remove("pw_adm");
    nvs.remove("pw_user");
    nvs.remove("ctbn");
    uint8_t k[PUB_KEY_SIZE];
    mrc::hexToBytes(RLY_CTRL_CTBN_PUBKEY, k, PUB_KEY_SIZE);
    changeCtbn(k);
    setLastAction(s ? s->name : "PRG", "FACTORY");
    if (s) reply(s->key, MSG_FACTORY_DONE);
    if (!s || !isCtbnKey(s->key)) notifyTo(ctbnKey, NOTIF_FACTORY);
  }

  // ---- commandes
  void handleCommand(const ContactInfo& from, uint32_t sender_ts, const char* text) {
    Sender s;                                            // copie : la table des contacts peut etre compactee
    memcpy(s.key, from.id.pub_key, PUB_KEY_SIZE);
    StrHelper::strncpy(s.name, from.name, sizeof(s.name));
    mrc::formatUserId(s.name, s.key, s.uid, sizeof(s.uid));
    s.isCtbn = isCtbnKey(s.key);

    // "factory_reset" sans mot de passe : uniquement de la part du CTBN (authentifie par sa cle MeshCore)
    if (s.isCtbn && mrc::isBareFactoryReset(text)) {
      if (!replayGuard.accept(s.key, sender_ts)) return;
      saveReplay();
      syncClockForward(sender_ts);
      doFactoryReset(&s);
      return;
    }

    mrc::Parsed p = mrc::parse(text);
    if (!p.ok) return;                                   // pas de "<mdp> <commande>" : on ignore

    mrc::Role role = mrc::roleFor(p.passwd, passwdAdm, passwdUser);
    if (role == mrc::ROLE_NONE) {                        // mauvais mot de passe : jamais de reponse (pas d'oracle)
      if (authFails.onFailure(s.key, millis()) && !s.isCtbn) {
        char m[160];
        snprintf(m, sizeof(m), NOTIF_BADPW_FMT, s.uid);
        notifyTo(ctbnKey, m);
      }
      return;
    }
    authFails.onSuccess(s.key);

    if (!replayGuard.accept(s.key, sender_ts)) return;   // rejeu : horodatage non strictement croissant
    saveReplay();
    syncClockForward(sender_ts);
    whitelistTouch(s.key);                               // mot de passe valide : liste blanche

    if (mrc::cmdNeedsAdm(p.cmd) && role != mrc::ROLE_ADM) { reply(s.key, MSG_NO_RIGHTS); return; }
    if (sequencer.busy() && mrc::cmdRefusedWhenBusy(p.cmd)) { reply(s.key, MSG_BUSY); return; }

    char buf[160];
    switch (p.cmd) {
      case mrc::CMD_HELP:
        if (!p.args[0]) { reply(s.key, mrc::helpMessage(role)); break; }
        {
          mrc::Cmd sub; const char* subArgs;
          mrc::parseCommand(p.args, sub, subArgs);
          if (mrc::cmdNeedsAdm(sub) && role != mrc::ROLE_ADM) { reply(s.key, MSG_NO_RIGHTS); break; }
          const char* h = mrc::helpText(sub);
          if (h) reply(s.key, h);                        // "help help" : aucune reponse
        }
        break;

      case mrc::CMD_PING:
        reply(s.key, MSG_PONG);
        break;

      case mrc::CMD_AD78:
      case mrc::CMD_MRPS:
        startSwitch(s, p.cmd == mrc::CMD_AD78 ? mrc::SYS_AD78 : mrc::SYS_MRPS);
        break;

      case mrc::CMD_ADVERT:
        sendSelfAdvert(0);                               // flood
        reply(s.key, MSG_ADVERT_SENT);
        setLastAction(s.name, "ADVERT");
        notifyFromSender(s, NOTIF_ADVERT_FMT);
        break;

      case mrc::CMD_GET_STATUS:
        if (sequencer.busy()) { reply(s.key, MSG_SEQ_RUNNING); break; }
        switch (mrc::sysState(relays, seqAd78, seqMrps, seqInit)) {
          case mrc::SYS_AD78: reply(s.key, MSG_AD78_ACTIVE); break;
          case mrc::SYS_MRPS: reply(s.key, MSG_MRPS_ACTIVE); break;
          case mrc::SYS_INIT: reply(s.key, MSG_STATE_INIT); break;
          default:            reply(s.key, MSG_STATE_UNKNOWN); break;
        }
        break;

      case mrc::CMD_GET_RAW_STATUS:
        mrc::formatRawStatus(relays, buf, sizeof(buf));
        reply(s.key, buf);
        break;

      case mrc::CMD_GET_CTBN: {
        ContactInfo* c = lookupContactByPubKey(ctbnKey, PUB_KEY_SIZE);
        mrc::formatCtbn(c ? c->name : "CTBN", ctbnKey, buf, sizeof(buf));
        reply(s.key, buf);
        break;
      }

      case mrc::CMD_SET_PASSWD_USER:
      case mrc::CMD_SET_PASSWD_ADM: {
        char pw[24];
        mrc::trimCopy(p.args, pw, sizeof(pw));
        if (!mrc::isValidPasswd(pw)) { reply(s.key, MSG_BAD_PASSWD); break; }
        bool adm = (p.cmd == mrc::CMD_SET_PASSWD_ADM);
        if (strcmp(pw, adm ? passwdUser : passwdAdm) == 0) { reply(s.key, MSG_SAME_PASSWD); break; }
        char* dst = adm ? passwdAdm : passwdUser;
        snprintf(dst, 20, "%s", pw);
        nvs.putString(adm ? "pw_adm" : "pw_user", dst);   // stockage en clair (cahier des charges)
        setLastAction(s.name, adm ? "PWD ADM" : "PWD USER");
        reply(s.key, MSG_OK);
        notifyFromSender(s, adm ? NOTIF_PWD_ADM_FMT : NOTIF_PWD_USER_FMT);
        break;
      }

      case mrc::CMD_SET_CTBN: {
        char arg[72];
        mrc::trimCopy(p.args, arg, sizeof(arg));
        uint8_t k[PUB_KEY_SIZE];
        int r = arg[0] ? resolveContact(arg, k) : 0;
        if (r == 0)  { reply(s.key, MSG_CTBN_NOT_FOUND); break; }
        if (r < 0)   { reply(s.key, MSG_CTBN_AMBIGUOUS); break; }
        uint8_t oldKey[PUB_KEY_SIZE];
        memcpy(oldKey, ctbnKey, PUB_KEY_SIZE);
        changeCtbn(k);
        nvs.putBytes("ctbn", ctbnKey, PUB_KEY_SIZE);
        setLastAction(s.name, "SET CTBN");
        reply(s.key, MSG_OK);
        char ident[48], m[160];
        ctbnIdentity(ident, sizeof(ident));
        snprintf(m, sizeof(m), NOTIF_SET_CTBN_FMT, s.uid, ident);
        bool changed = memcmp(oldKey, ctbnKey, PUB_KEY_SIZE) != 0;
        if (changed && memcmp(oldKey, s.key, PUB_KEY_SIZE) != 0) notifyTo(oldKey, m);   // ancien CTBN
        if (!isCtbnKey(s.key)) notifyTo(ctbnKey, m);                                       // nouveau CTBN
        break;
      }

      case mrc::CMD_FACTORY_RESET:
        doFactoryReset(&s);
        break;

      case mrc::CMD_REBOOT:
        reply(s.key, MSG_REBOOTING);
        setLastAction(s.name, "REBOOT");
        notifyFromSender(s, NOTIF_REBOOT_FMT);
        rebootRequested = true;
        rebootAt = millis();
        break;

      default:
        reply(s.key, MSG_UNKNOWN_CMD);
        break;
    }
  }

  // ---- ad78 / mrps : sequence non bloquante, non interruptible
  const mrc::Sequence* seqFor(uint8_t target) const { return target == mrc::SYS_AD78 ? &seqAd78 : &seqMrps; }

  void startSwitch(const Sender& s, uint8_t target) {
    mrc::SysState st = mrc::sysState(relays, seqAd78, seqMrps, seqInit);
    if (target == mrc::SYS_AD78 && st == mrc::SYS_AD78) { reply(s.key, MSG_ALREADY_AD78); return; }
    if (target == mrc::SYS_MRPS && st == mrc::SYS_MRPS) { reply(s.key, MSG_ALREADY_MRPS); return; }
    pending.active = true;
    pending.hasRequester = true;
    pending.target = target;
    pending.who = s;
    reply(s.key, MSG_SEQ_RUNNING);
    saveTarget(target);                                  // memorise AVANT de commencer : rejouee si coupure
    sequencer.begin(seqFor(target), millis(), RLY_SEQ_DELAY_MS);
    setLastAction(s.name, target == mrc::SYS_AD78 ? "AD78..." : "MRPS...");
    setStatus("BUSY");
  }

  void finishSwitch() {
    pending.active = false;
    bool ad78 = pending.target == mrc::SYS_AD78;
    if (pending.hasRequester) {
      reply(pending.who.key, ad78 ? MSG_AD78_ACTIVE : MSG_MRPS_ACTIVE);
      notifyFromSender(pending.who, ad78 ? NOTIF_AD78_FMT : NOTIF_MRPS_FMT);
      snprintf(lastWho, sizeof(lastWho), "%s", pending.who.name);
    } else {
      snprintf(lastWho, sizeof(lastWho), "BOOT");
    }
    snprintf(lastAct, sizeof(lastAct), "%s", ad78 ? "AD78" : "MRPS");
    setStatus("OK");
  }

protected:
  // ---- Mesh : tous les envois en flood utilisent un hash de chemin de MC_HASH_PREFIX octets
  void sendFloodScoped(const ContactInfo& recipient, mesh::Packet* pkt, uint32_t delay_millis = 0) override {
    sendFlood(pkt, delay_millis, MC_HASH_PREFIX);
  }
  void sendFloodScoped(const mesh::GroupChannel& channel, mesh::Packet* pkt, uint32_t delay_millis = 0) override {
    sendFlood(pkt, delay_millis, MC_HASH_PREFIX);
  }
  float getAirtimeBudgetFactor() const override { return AIRTIME_BUDGET_FACTOR; }
  int calcRxDelay(float score, uint32_t air_time) const override { return 0; }
  bool allowPacketForward(const mesh::Packet* packet) override { return ALLOW_FORWARD; }

  // ---- contacts : ajout automatique a reception d'advert (liste temporaire) ;
  // table pleine => le plus ancien non favori est ecrase (CTBN et liste blanche, favoris, sont proteges)
  bool shouldOverwriteWhenFull() const override { return true; }
  bool shouldAutoAddContactType(uint8_t type) const override { return type == ADV_TYPE_CHAT; }
  void onContactOverwrite(const uint8_t* pub_key) override {}
  void onContactsFull() override {}
  void onDiscoveredContact(ContactInfo& contact, bool is_new, uint8_t path_len, const uint8_t* path) override {
    if (contact.isFav()) contactsDirty = true;
  }
  void onContactPathUpdated(const ContactInfo& contact) override { if (contact.isFav()) contactsDirty = true; }

  ContactInfo* processAck(const uint8_t *data) override {
    if (notifyAckWait && curNotify && memcmp(data, &notifyExpectedAck, 4) == 0) {   // notification acquittee
      ContactInfo* c = lookupContactByPubKey(curNotify->to, PUB_KEY_SIZE);
      notifyQ.pop(curNotify);
      curNotify = nullptr;
      notifyAckWait = false;
      return c;
    }
    return NULL;                                         // les reponses aux utilisateurs ne sont pas suivies
  }

  void onSendTimeout() override {}                       // minuterie propre aux notifications (pumpOutbox)

  void onMessageRecv(const ContactInfo& from, mesh::Packet* pkt, uint32_t sender_timestamp, const char *text) override {
    handleCommand(from, sender_timestamp, text);
  }
  void onCommandDataRecv(const ContactInfo& from, mesh::Packet* pkt, uint32_t sender_timestamp, const char *text) override {}
  void onCLICommandRecv(const ContactInfo& contact, mesh::Packet* pkt, uint32_t sender_timestamp, const char *text, char* reply) override {}
  void onSignedMessageRecv(const ContactInfo& from, mesh::Packet* pkt, uint32_t sender_timestamp, const uint8_t *sender_prefix, const char *text) override {}
  void onChannelMessageRecv(const mesh::GroupChannel& channel, mesh::Packet* pkt, uint32_t timestamp, const char *text) override {}
  uint8_t onContactRequest(const ContactInfo& contact, uint32_t sender_timestamp, const uint8_t* data, uint8_t len, uint8_t* reply) override { return 0; }
  void onContactResponse(const ContactInfo& contact, const uint8_t* data, uint8_t len) override {}

  uint32_t calcFloodTimeoutMillisFor(uint32_t pkt_airtime_millis) const override {
    return SEND_TIMEOUT_BASE_MILLIS + (FLOOD_SEND_TIMEOUT_FACTOR * pkt_airtime_millis);
  }
  uint32_t calcDirectTimeoutMillisFor(uint32_t pkt_airtime_millis, uint8_t path_len) const override {
    uint8_t path_hash_count = path_len & 63;
    return SEND_TIMEOUT_BASE_MILLIS +
           ((pkt_airtime_millis * DIRECT_SEND_PERHOP_FACTOR + DIRECT_SEND_PERHOP_EXTRA_MILLIS) * (path_hash_count + 1));
  }

public:
  CrdMesh(mesh::Radio& radio, StdRNG& rng, mesh::RTCClock& rtc, SimpleMeshTables& tables)
    : BaseChatMesh(radio, *new ArduinoMillis(), rng, rtc, *new StaticPoolPacketManager(16), tables) {}

  void begin(FILESYSTEM& fs) {
    _fs = &fs;
    BaseChatMesh::begin();

    // l'heure ne doit jamais reculer d'un demarrage a l'autre (sinon les pairs rejettent nos adverts)
    uint32_t saved = nvs.getUInt("clock", 0);
    if (saved && saved + CLOCK_BOOT_MARGIN_S > getRTCClock()->getCurrentTime()) {
      getRTCClock()->setCurrentTime(saved + CLOCK_BOOT_MARGIN_S);
    }
    lastClockSave = millis();

    IdentityStore store(fs, "/identity");
    if (!store.load("_main", self_id)) {
      self_id = radio_new_identity();
      int count = 0;
      while (count < 10 && (self_id.pub_key[0] == 0x00 || self_id.pub_key[0] == 0xFF)) {   // hash reserves
        self_id = radio_new_identity();
        count++;
      }
      store.save("_main", self_id);
    }

    loadContacts();
    installCtbnContact();
  }

  void sendSelfAdvert(int delay_millis) {                // toujours en flood (demarrage, periodique, commande)
    mesh::Packet* pkt = createSelfAdvert(MC_NAME, (double)RLY_CTRL_LATITUDE, (double)RLY_CTRL_LONGITUDE);
    if (pkt) sendFlood(pkt, delay_millis, MC_HASH_PREFIX);
  }

  void notifyStarted(const char* cause) {
    char m[160];
    snprintf(m, sizeof(m), NOTIF_STARTED_FMT, cause);
    notifyTo(ctbnKey, m);
  }

  void factoryResetLocal() { doFactoryReset(nullptr); }

  // Redemarrage : la derniere cible memorisee est rejouee en entier (les etapes deja faites sont sans effet)
  void startBootReplay(uint8_t target) {
    if (target != mrc::SYS_AD78 && target != mrc::SYS_MRPS) return;
    pending.active = true;
    pending.hasRequester = false;
    pending.target = target;
    sequencer.begin(seqFor(target), millis(), RLY_SEQ_DELAY_MS, RLY_SEQ_DELAY_MS);
    setStatus("BUSY");
  }

  void applySteps() {                                    // sequences GPIO non bloquantes
    mrc::SeqStep st;
    bool done;
    while (sequencer.poll(millis(), st, done)) {
      int idx = relays.indexOfPin(st.pin);
      bool changed = idx >= 0 && driveRelay(idx, st.level);
      if (changed) { saveRelayState(); drawScreen(); }
      else sequencer.skipWait(millis());                 // etape sans effet : pas d'attente
      if (done && pending.active) finishSwitch();
    }
  }

  bool idleOut() const {
    for (auto& o : outbox) if (o.used) return false;
    return true;
  }

  void pumpOutbox() {                                    // reponses d'abord, puis notifications CTBN
    if (notifyAckWait && (long)(millis() - notifyDeadline) >= 0) {   // pas d'ACK : reessai differe
      notifyAckWait = false;
      if (curNotify) {
        ContactInfo* c = lookupContactByPubKey(curNotify->to, PUB_KEY_SIZE);
        if (c) resetPathTo(*c);                          // 1er envoi direct, reessais en flood
        notifyQ.fail(curNotify);
        notifyNextAt = millis() + NOTIFY_RETRY_BASE_MS * (unsigned long)(curNotify->used ? curNotify->tries : 1);
        curNotify = nullptr;
      }
    }
    if ((long)(millis() - nextOutAt) < 0) return;
    for (auto& o : outbox) {
      if (!o.used) continue;
      o.used = false;
      nextOutAt = millis() + OUT_SPACING_MS;
      ContactInfo* c = lookupContactByPubKey(o.to, PUB_KEY_SIZE);
      if (c) {
        uint32_t ack, tmo;
        sendMessage(*c, getRTCClock()->getCurrentTimeUnique(), 0, o.text, ack, tmo);
      }
      return;
    }
    if (notifyAckWait || (long)(millis() - notifyNextAt) < 0) return;
    mrc::NotifyQueue::Item* it = notifyQ.front();
    if (!it) return;
    nextOutAt = millis() + OUT_SPACING_MS;
    ContactInfo* c = lookupContactByPubKey(it->to, PUB_KEY_SIZE);
    uint32_t tmo = 0;
    if (c && sendMessage(*c, getRTCClock()->getCurrentTimeUnique(), it->tries, it->text, notifyExpectedAck, tmo) != MSG_SEND_FAILED) {
      curNotify = it;
      notifyAckWait = true;
      notifyDeadline = millis() + tmo + 1000;
    } else {
      notifyQ.fail(it);                                  // destinataire injoignable : MAX_TRIES essais puis abandon
      notifyNextAt = millis() + NOTIFY_RETRY_BASE_MS * (unsigned long)(it->used ? it->tries : 1);
    }
  }

  void housekeeping() {
    if (contactsDirty && millis() - lastContactsSave > CONTACTS_SAVE_MIN_MS) {
      saveContacts();
      contactsDirty = false;
      lastContactsSave = millis();
    }
    if (millis() - lastClockSave > CLOCK_SAVE_INTERVAL_MS) saveClock();

    if (rebootRequested) {
      unsigned long dt = millis() - rebootAt;
      bool drained = idleOut() && !notifyAckWait && notifyQ.empty();
      if (dt > REBOOT_MAX_WAIT_MS || (dt > REBOOT_MIN_WAIT_MS && drained)) {
        if (contactsDirty) saveContacts();
        saveClock();
        delay(200);
        ESP.restart();                                   // relais maintenus par gpio_hold (RLY_GPIO_HOLD)
      }
    }
  }

  void loopApp() {
    BaseChatMesh::loop();
    applySteps();
    pumpOutbox();
    housekeeping();
  }
};

static StdRNG fast_rng;
static SimpleMeshTables tables;
static CrdMesh the_mesh(radio_driver, fast_rng, rtc_clock, tables);
static unsigned long nextFloodAdvert = 0;

static void halt() {                                     // erreur fatale : nouvel essai apres 60 s (site inaccessible)
  unsigned long t0 = millis();
  while (millis() - t0 < 60000UL) delay(100);
  ESP.restart();
}

void setup() {
  nvs.begin("crd", false);                               // reste ouvert
  bootCause = resetCause(esp_reset_reason(), softReset);

  bool seqOk = mrc::parseSeq(RLY_SEQ_INIT, seqInit) && mrc::parseSeq(RLY_SEQ_AD78, seqAd78) && mrc::parseSeq(RLY_SEQ_MRPS, seqMrps);
  if (!seqOk) mrc::parseSeq("7:0,6:0,5:0,4:0", seqInit);
  relaysBoot();                                          // 1. sorties relais, avant toute autre initialisation

  Serial.begin(115200);
  board.begin();
  display.begin();
  display.turnOn();
  pinMode(PIN_USER_BTN, INPUT_PULLUP);

  if (!seqOk) { setStatus("SEQ?"); while (1) delay(1000); }   // erreur de configuration : pas de redemarrage en boucle

  mrc::hexToBytes(RLY_CTRL_CTBN_PUBKEY, ctbnKey, PUB_KEY_SIZE);   // valeur du build ; la flash l'emporte si presente
  loadPrefs();

  if (!radio_init()) { setStatus("RADIO"); halt(); }
  fast_rng.begin(radio_driver.getRngSeed());

  SPIFFS.begin(true);
  the_mesh.begin(SPIFFS);

  radio_driver.setParams(MC_FREQ, MC_BW, MC_SF, MC_CR);
  radio_driver.setTxPower(MC_PWR);

  setStatus("OK");
  Serial.printf("%s  %s  (%s)\n", FIRMWARE_VER_TEXT, MC_NAME, bootCause);

  the_mesh.sendSelfAdvert(1200);                         // 2. flood_advert
  nextFloodAdvert = millis() + (unsigned long)MC_FLOOD_ADVERT_INTERVAL_H * 3600UL * 1000UL;
  the_mesh.notifyStarted(bootCause);

  the_mesh.startBootReplay(nvs.getUChar("rly_tgt", 0)); // 3. derniere sequence rejouee

  esp_task_wdt_init(WDT_TIMEOUT_S, true);                // 4. watchdog materiel : reset si loop() bloquee
  esp_task_wdt_add(NULL);
}

void loop() {
  esp_task_wdt_reset();
  the_mesh.loopApp();
  rtc_clock.tick();

  if ((long)(millis() - nextFloodAdvert) >= 0) {
    the_mesh.sendSelfAdvert(0);
    nextFloodAdvert = millis() + (unsigned long)MC_FLOOD_ADVERT_INTERVAL_H * 3600UL * 1000UL;
  }

  if (display.isOn() && millis() - lastScreenActivity > (unsigned long)SCREEN_TIMEOUT_S * 1000UL) {
    display.turnOff();
  }

#if RLY_PRG_FACTORY_RESET
  static unsigned long downAt = 0;                       // appui long (3 s) sur PRG : factory_reset local
  static bool fired = false;
  if (digitalRead(PIN_USER_BTN) == LOW) {
    if (!downAt) downAt = millis();
    else if (!fired && millis() - downAt > 3000) { fired = true; the_mesh.factoryResetLocal(); }
  } else {
    downAt = 0;
    fired = false;
  }
#endif
}
