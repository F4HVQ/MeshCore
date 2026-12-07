// mc_rly_ctrl (MeshCore Relay Controller)
// Base : examples/simple_secure_chat (BaseChatMesh). Cible : Heltec WiFi LoRa 32 V3 + carte relais 4 voies.
// Logique metier (grammaire, droits, sequences, anti-rejeu, compteurs) : mc_rly_ctrlLogic.h, testee sur PC (tests/).
#include <Arduino.h>
#include <Mesh.h>
#include <SPIFFS.h>
#include <Preferences.h>

#include "MrcConfig.h"

#include <helpers/ArduinoHelpers.h>
#include <helpers/StaticPoolPacketManager.h>
#include <helpers/SimpleMeshTables.h>
#include <helpers/IdentityStore.h>
#include <helpers/ui/SSD1306Display.h>
#include <target.h>

#ifndef MAX_CONTACTS
  #define MAX_CONTACTS 100
#endif
#include <helpers/BaseChatMesh.h>

#include "MrcLogic.h"

#define FIRMWARE_VER_TEXT "mc_rly_ctrl v1.0"

#define SEND_TIMEOUT_BASE_MILLIS          500
#define FLOOD_SEND_TIMEOUT_FACTOR         16.0f
#define DIRECT_SEND_PERHOP_FACTOR         6.0f
#define DIRECT_SEND_PERHOP_EXTRA_MILLIS   250

// Pas de RTC : l'heure est persistee en flash (adverts rejetes par les pairs si leur horodatage recule)
#define CLOCK_SAVE_INTERVAL_MS   (10UL * 60UL * 1000UL)
#define CLOCK_BOOT_MARGIN_S      900UL          // > intervalle de sauvegarde : jamais en retard sur le dernier advert emis
#define CONTACTS_SAVE_MIN_MS     30000UL

// ---------------------------------------------------------------- etat global
static mrc::Relays relays = {{RLY_PINS}, {0, 0, 0, 0}};
static mrc::Sequence seqOn, seqOff;
static mrc::Sequencer sequencer;
static mrc::ReplayGuard replayGuard;
static mrc::AuthFailTracker authFails;
static mrc::NotifyQueue notifyQ;

static char passwdAdm[20] = PASSWD_ADM;
static char passwdUser[20] = PASSWD_USER;
static uint8_t ctbnKey[PUB_KEY_SIZE];

static Preferences nvs;                          // espace "crd" : mots de passe, CTBN, anti-rejeu, heure
static SSD1306Display display(&board.periph_power);

struct Outgoing { bool used; uint8_t to[PUB_KEY_SIZE]; char text[161]; };
static Outgoing outbox[8];
static unsigned long nextOutAt = 0;

static char statusStr[8] = "OK";
static char lastAction[48] = "";
static unsigned long lastScreenActivity = 0;

// ---------------------------------------------------------------- relais
static void driveRelay(int idx, uint8_t logical) {
  relays.state[idx] = logical;
  bool level = RELAY_ACTIVE_LOW ? !logical : logical;
  digitalWrite(relays.pins[idx], level ? HIGH : LOW);
}

static void allRelaysOff() {                     // niveau inactif ecrit AVANT pinMode : pas d'impulsion au demarrage
  for (int i = 0; i < 4; i++) {
    digitalWrite(relays.pins[i], RELAY_ACTIVE_LOW ? HIGH : LOW);
    pinMode(relays.pins[i], OUTPUT);
    driveRelay(i, 0);
  }
}

// ---------------------------------------------------------------- ecran 128x64
static void drawScreen() {
  lastScreenActivity = millis();                 // l'ecran se rallume a chaque mise a jour
  if (!display.isOn()) display.turnOn();

  display.startFrame();
  display.setTextSize(1);
  display.setColor(1);
  display.setCursor(0, 0);
  display.print(NODE_NAME);
  display.drawTextRightAlign(display.width(), 0, statusStr);
  // display.fillRect(0, 9, 128, 1);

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
  // display.fillRect(0, 51, 128, 1);
  display.drawTextEllipsized(0, 55, 128, lastAction);
  display.endFrame();
}

static void setStatus(const char* s) {
  snprintf(statusStr, sizeof(statusStr), "%s", s);
  drawScreen();
}

static void setLastAction(const char* who, const char* action) {
  snprintf(lastAction, sizeof(lastAction), "%.14s %s", who, action);
  drawScreen();
}

// ---------------------------------------------------------------- flash (NVS)
static void loadPrefs() {
  nvs.begin("crd", false);                       // reste ouvert
  if (nvs.isKey("pw_adm"))  nvs.getString("pw_adm", passwdAdm, sizeof(passwdAdm));       // la flash l'emporte sur le build
  if (nvs.isKey("pw_user")) nvs.getString("pw_user", passwdUser, sizeof(passwdUser));
  if (nvs.isKey("ctbn") && nvs.getBytesLength("ctbn") == PUB_KEY_SIZE) nvs.getBytes("ctbn", ctbnKey, PUB_KEY_SIZE);
  size_t n = nvs.getBytesLength("replay");
  if (n == mrc::ReplayGuard::size()) {
    uint8_t tmp[sizeof(mrc::ReplayGuard::Entry) * mrc::ReplayGuard::SLOTS];
    nvs.getBytes("replay", tmp, n);
    replayGuard.load(tmp, n);
  }
}

static void saveReplay() { nvs.putBytes("replay", replayGuard.data(), mrc::ReplayGuard::size()); }

static void factoryReset() {                     // appui long PRG : valeurs du build (mots de passe, CTBN)
  uint32_t t = nvs.getUInt("clock", 0);          // l'heure est conservee : sinon les pairs rejetteraient nos adverts
  nvs.clear();
  if (t) nvs.putUInt("clock", t);
  ESP.restart();
}

// ---------------------------------------------------------------- application
class CrdMesh : public BaseChatMesh {
  FILESYSTEM* _fs;
  bool contactsDirty = false;
  unsigned long lastContactsSave = 0, lastClockSave = 0;

  mrc::NotifyQueue::Item* curNotify = nullptr;   // notification CTBN en attente d'ACK
  bool notifyAckWait = false;
  uint32_t notifyExpectedAck = 0;

  struct Pending { bool active; bool isOn; char name[32]; uint8_t who[PUB_KEY_SIZE]; bool whoIsCtbn; } pending = {};
  struct Sender { uint8_t key[PUB_KEY_SIZE]; char name[32]; bool isCtbn; };

  // ---- contacts : persistance (meme format que simple_secure_chat)
  void loadContacts() {
    if (!_fs->exists("/contacts")) return;
    File file = _fs->open("/contacts");
    if (!file) return;
    bool full = false;
    while (!full) {
      ContactInfo c;
      uint8_t pub_key[32];
      uint8_t unused;
      uint32_t reserved;
      memset(&c, 0, sizeof(c));

      bool success = (file.read(pub_key, 32) == 32);
      success = success && (file.read((uint8_t *) &c.name, 32) == 32);
      success = success && (file.read(&c.type, 1) == 1);
      success = success && (file.read(&c.flags, 1) == 1);
      success = success && (file.read(&unused, 1) == 1);
      success = success && (file.read((uint8_t *) &reserved, 4) == 4);
      success = success && (file.read((uint8_t *) &c.out_path_len, 1) == 1);
      success = success && (file.read((uint8_t *) &c.last_advert_timestamp, 4) == 4);
      success = success && (file.read(c.out_path, 64) == 64);
      if (!success) break;

      c.gps_lat = c.gps_lon = 0;
      c.id = mesh::Identity(pub_key);
      c.lastmod = 0;
      if (!addContact(c)) full = true;
    }
    file.close();
  }

  void saveContacts() {
    File file = _fs->open("/contacts", "w", true);
    if (!file) return;
    ContactsIterator iter = startContactsIterator();
    ContactInfo c;
    uint8_t unused = 0;
    uint32_t reserved = 0;
    while (iter.hasNext(this, c)) {
      bool success = (file.write(c.id.pub_key, 32) == 32);
      success = success && (file.write((uint8_t *) &c.name, 32) == 32);
      success = success && (file.write(&c.type, 1) == 1);
      success = success && (file.write(&c.flags, 1) == 1);
      success = success && (file.write(&unused, 1) == 1);
      success = success && (file.write((uint8_t *) &reserved, 4) == 4);
      success = success && (file.write((uint8_t *) &c.out_path_len, 1) == 1);
      success = success && (file.write((uint8_t *) &c.last_advert_timestamp, 4) == 4);
      success = success && (file.write(c.out_path, 64) == 64);
      if (!success) break;
    }
    file.close();
  }

  // ---- CTBN : contact permanent (favori => jamais ecrase quand la table est pleine)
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

  bool isCtbnKey(const uint8_t* key) const { return memcmp(key, ctbnKey, PUB_KEY_SIZE) == 0; }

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

  void notifyCtbn(const char* text) { notifyQ.push(text); }

  void notifyFmt(const Sender& s, const char* fmt) {   // pas de doublon quand l'expediteur est le CTBN
    if (s.isCtbn) return;
    char m[96];
    snprintf(m, sizeof(m), fmt, s.name);
    notifyCtbn(m);
  }

  // ---- horloge (pas de RTC)
  void saveClock() {
    nvs.putUInt("clock", getRTCClock()->getCurrentTime());
    lastClockSave = millis();
  }
  void syncClockForward(uint32_t sender_ts) {
    if (sender_ts > getRTCClock()->getCurrentTime()) { getRTCClock()->setCurrentTime(sender_ts); saveClock(); }
  }

  // ---- commandes
  void handleCommand(const ContactInfo& from, uint32_t sender_ts, const char* text) {
    mrc::Parsed p = mrc::parse(text);
    if (!p.ok) return;                                   // pas de "<mdp> <commande>" : on ignore

    Sender s;                                            // copie : la table des contacts peut etre compactee
    memcpy(s.key, from.id.pub_key, PUB_KEY_SIZE);
    StrHelper::strncpy(s.name, from.name, sizeof(s.name));
    s.isCtbn = isCtbnKey(s.key);

    mrc::Role role = mrc::roleFor(p.passwd, passwdAdm, passwdUser);
    if (role == mrc::ROLE_NONE) {                        // mauvais mot de passe : jamais de reponse (pas d'oracle)
      if (authFails.onFailure(s.key, millis()) && !s.isCtbn) {
        char m[96];
        snprintf(m, sizeof(m), NOTIF_BADPW_FMT, s.name);
        notifyCtbn(m);
      }
      return;
    }
    authFails.onSuccess(s.key);

    if (!replayGuard.accept(s.key, sender_ts)) return;   // rejeu : horodatage non strictement croissant
    saveReplay();
    syncClockForward(sender_ts);

    if (mrc::cmdNeedsAdm(p.cmd) && role != mrc::ROLE_ADM) { reply(s.key, MSG_NO_RIGHTS); return; }

    char buf[160];
    switch (p.cmd) {
      case mrc::CMD_HELP:
        if (!p.args[0]) { reply(s.key, mrc::helpMessage(role)); break; }
        {
          mrc::Cmd sub; const char* subArgs;
          mrc::parseCommand(p.args, sub, subArgs);
          const char* h = mrc::helpText(sub);
          if (h) reply(s.key, h);                        // "help help" : aucune reponse
        }
        break;

      case mrc::CMD_PING:
        reply(s.key, MSG_PONG);
        break;

      case mrc::CMD_ON:
      case mrc::CMD_OFF:
        startSwitch(s, p.cmd == mrc::CMD_ON);
        break;

      case mrc::CMD_ADVERT:
        sendSelfAdvert(true, 0);                        // 0 saut
        reply(s.key, MSG_ADVERT_SENT);
        setLastAction(s.name, "ADVERT");
        notifyFmt(s, NOTIF_ADVERT_FMT);
        break;

      case mrc::CMD_GET_RAW_STATUS:
        mrc::formatRawStatus(relays, buf, sizeof(buf));
        reply(s.key, buf);
        break;

      case mrc::CMD_SET_PASSWD_USER:
      case mrc::CMD_SET_PASSWD_ADM: {
        if (!mrc::isValidPasswd(p.args)) { reply(s.key, MSG_BAD_PASSWD); break; }
        bool adm = (p.cmd == mrc::CMD_SET_PASSWD_ADM);
        char* dst = adm ? passwdAdm : passwdUser;
        snprintf(dst, 20, "%s", p.args);
        nvs.putString(adm ? "pw_adm" : "pw_user", dst);   // stockage en clair (cahier des charges)
        setLastAction(s.name, adm ? "PWD ADM" : "PWD USER");
        reply(s.key, MSG_OK);
        break;
      }

      case mrc::CMD_GET_CTBN: {
        ContactInfo* c = lookupContactByPubKey(ctbnKey, PUB_KEY_SIZE);
        mrc::formatCtbn(c ? c->name : "CTBN", ctbnKey, buf, sizeof(buf));
        reply(s.key, buf);
        break;
      }

      case mrc::CMD_SET_CTBN: {
        uint8_t k[PUB_KEY_SIZE];
        if (!mrc::hexToBytes(p.args, k, PUB_KEY_SIZE)) { reply(s.key, MSG_BAD_CTBN); break; }
        ContactInfo* old = lookupContactByPubKey(ctbnKey, PUB_KEY_SIZE);
        if (old) old->flags &= ~0x01;                    // l'ancien CTBN redevient un contact ordinaire
        memcpy(ctbnKey, k, PUB_KEY_SIZE);
        nvs.putBytes("ctbn", ctbnKey, PUB_KEY_SIZE);
        installCtbnContact();
        contactsDirty = true;
        setLastAction(s.name, "SET CTBN");
        reply(s.key, MSG_OK);
        break;
      }

      default:
        reply(s.key, MSG_UNKNOWN_CMD);
        break;
    }
  }

  // ---- on / off : sequence non bloquante, non interruptible
  void startSwitch(const Sender& s, bool on) {
    if (sequencer.busy()) { reply(s.key, MSG_BUSY); setStatus("BUSY"); return; }
    mrc::SysState st = mrc::sysState(relays, seqOn, seqOff);
    if (on && st == mrc::SYS_ON)   { reply(s.key, MSG_ALREADY_ON);  return; }
    if (!on && st == mrc::SYS_OFF) { reply(s.key, MSG_ALREADY_OFF); return; }
    pending.active = true;
    pending.isOn = on;
    memcpy(pending.who, s.key, PUB_KEY_SIZE);
    snprintf(pending.name, sizeof(pending.name), "%s", s.name);
    pending.whoIsCtbn = s.isCtbn;
    sequencer.begin(on ? &seqOn : &seqOff, millis(), SEQ_DELAY_MS);
    setStatus("BUSY");
  }

  void finishSwitch() {
    pending.active = false;
    reply(pending.who, pending.isOn ? MSG_ON_DONE : MSG_OFF_DONE);     // accuse a la fin de la sequence
    if (!pending.whoIsCtbn) {
      char m[96];
      snprintf(m, sizeof(m), pending.isOn ? NOTIF_ON_FMT : NOTIF_OFF_FMT, pending.name);
      notifyCtbn(m);
    }
    snprintf(lastAction, sizeof(lastAction), "%.14s %s", pending.name, pending.isOn ? "ON" : "OFF");
    setStatus("OK");
  }

protected:
  // ---- Mesh : tous les envois en flood utilisent un hash de chemin de PATH_HASH_BYTES octets (2 par defaut)
  void sendFloodScoped(const ContactInfo& recipient, mesh::Packet* pkt, uint32_t delay_millis = 0) override {
    sendFlood(pkt, delay_millis, PATH_HASH_BYTES);
  }
  void sendFloodScoped(const mesh::GroupChannel& channel, mesh::Packet* pkt, uint32_t delay_millis = 0) override {
    sendFlood(pkt, delay_millis, PATH_HASH_BYTES);
  }
  float getAirtimeBudgetFactor() const override { return AIRTIME_BUDGET_FACTOR; }
  int calcRxDelay(float score, uint32_t air_time) const override { return 0; }
  bool allowPacketForward(const mesh::Packet* packet) override { return ALLOW_FORWARD; }

  // ---- contacts : table pleine => le plus ancien non favori est ecrase (le CTBN, favori, est protege)
  bool shouldOverwriteWhenFull() const override { return true; }
  bool shouldAutoAddContactType(uint8_t type) const override { return type == ADV_TYPE_CHAT; }
  void onContactOverwrite(const uint8_t* pub_key) override { contactsDirty = true; }
  void onContactsFull() override {}
  void onDiscoveredContact(ContactInfo& contact, bool is_new, uint8_t path_len, const uint8_t* path) override { contactsDirty = true; }
  void onContactPathUpdated(const ContactInfo& contact) override { contactsDirty = true; }

  ContactInfo* processAck(const uint8_t *data) override {
    if (notifyAckWait && curNotify && memcmp(data, &notifyExpectedAck, 4) == 0) {   // notification acquittee
      notifyQ.pop(curNotify);
      curNotify = nullptr;
      notifyAckWait = false;
      return lookupContactByPubKey(ctbnKey, PUB_KEY_SIZE);
    }
    return NULL;                                         // les reponses aux utilisateurs ne sont pas suivies
  }

  void onSendTimeout() override {                        // pas d'ACK : reessai, 5 essais puis abandon
    if (notifyAckWait && curNotify) {
      notifyAckWait = false;
      notifyQ.fail(curNotify);
      curNotify = nullptr;
    }
  }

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

  // flood (demarrage, periodique) ou 0 saut (commande advert)
  void sendSelfAdvert(bool flood, int delay_millis) {
    mesh::Packet* pkt = createSelfAdvert(NODE_NAME, (double)LATITUDE, (double)LONGITUDE);
    if (!pkt) return;
    if (flood) sendFlood(pkt, delay_millis, PATH_HASH_BYTES); else sendZeroHop(pkt, delay_millis);
  }

  void queueNotification(const char* text) { notifyCtbn(text); }

  void applySteps() {                                    // sequences GPIO non bloquantes
    mrc::SeqStep st;
    bool done;
    while (sequencer.poll(millis(), st, done)) {
      int idx = relays.indexOfPin(st.pin);
      if (idx >= 0) driveRelay(idx, st.level);
      drawScreen();
      if (done && pending.active) finishSwitch();
    }
  }

  void pumpOutbox() {                                    // reponses d'abord, puis notifications CTBN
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
    if (notifyAckWait) return;
    mrc::NotifyQueue::Item* it = notifyQ.front();
    if (!it) return;
    nextOutAt = millis() + OUT_SPACING_MS;
    ContactInfo* c = lookupContactByPubKey(ctbnKey, PUB_KEY_SIZE);
    uint32_t tmo;
    if (c && sendMessage(*c, getRTCClock()->getCurrentTimeUnique(), 0, it->text, notifyExpectedAck, tmo) != MSG_SEND_FAILED) {
      curNotify = it;
      notifyAckWait = true;
    } else {
      notifyQ.fail(it);                                  // CTBN injoignable : 5 essais puis abandon
    }
  }

  void housekeeping() {
    if (contactsDirty && millis() - lastContactsSave > CONTACTS_SAVE_MIN_MS) {
      saveContacts();
      contactsDirty = false;
      lastContactsSave = millis();
    }
    if (millis() - lastClockSave > CLOCK_SAVE_INTERVAL_MS) saveClock();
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

void halt() {
  while (1) delay(1000);
}

void setup() {
  allRelaysOff();                                        // 1. les 4 GPIO a OFF, avant toute autre initialisation
  Serial.begin(115200);

  board.begin();
  display.begin();
  display.turnOn();
  pinMode(PIN_USER_BTN, INPUT_PULLUP);

  mrc::hexToBytes(CTBN, ctbnKey, PUB_KEY_SIZE);          // valeur du build ; la flash l'emporte si presente
  loadPrefs();
  if (!mrc::parseSeq(SEQ_ON, seqOn) || !mrc::parseSeq(SEQ_OFF, seqOff)) { setStatus("SEQ?"); halt(); }

  if (!radio_init()) { setStatus("RADIO"); halt(); }
  fast_rng.begin(radio_driver.getRngSeed());

  SPIFFS.begin(true);
  the_mesh.begin(SPIFFS);

  radio_driver.setParams(LORA_FREQ, LORA_BW, LORA_SF, LORA_CR);
  radio_driver.setTxPower(LORA_TX_POWER);

  setStatus("OK");
  Serial.printf("%s  %s\n", FIRMWARE_VER_TEXT, NODE_NAME);

  the_mesh.sendSelfAdvert(true, 1200);                   // 2. flood_advert
  nextFloodAdvert = millis() + (unsigned long)FLOOD_ADVERT_INTERVAL * 3600UL * 1000UL;
  the_mesh.queueNotification(NOTIF_STARTED);
}

void loop() {
  the_mesh.loopApp();
  rtc_clock.tick();

  if ((long)(millis() - nextFloodAdvert) >= 0) {
    the_mesh.sendSelfAdvert(true, 0);
    nextFloodAdvert = millis() + (unsigned long)FLOOD_ADVERT_INTERVAL * 3600UL * 1000UL;
  }

  if (display.isOn() && millis() - lastScreenActivity > (unsigned long)SCREEN_TIMEOUT_S * 1000UL) {
    display.turnOff();
  }

  static unsigned long downAt = 0;                       // appui long (3 s) sur PRG : valeurs par defaut
  if (digitalRead(PIN_USER_BTN) == LOW) {
    if (!downAt) downAt = millis();
    else if (millis() - downAt > 3000) factoryReset();
  } else {
    downAt = 0;
  }
}