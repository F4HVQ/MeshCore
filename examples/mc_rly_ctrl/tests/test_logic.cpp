// Tests PC de MrcLogic.h :  g++ -std=c++11 -Wall -Wextra -fsanitize=address,undefined tests/test_logic.cpp && ./a.out
#include "../MrcLogic.h"
#include "../MrcSerial.h"
using namespace mrc;
static int fails = 0;
#define CHECK(c) do { if (!(c)) { printf("FAIL %s:%d %s\n", __FILE__, __LINE__, #c); fails++; } } while (0)

int main() {
  // --- grammaire : un ou plusieurs espaces, commande insensible a la casse
  { Parsed p = parse("pw000 AD78"); CHECK(p.ok && p.cmd == CMD_AD78 && strcmp(p.passwd, "pw000") == 0); }
  { Parsed p = parse("pw000 mrps"); CHECK(p.ok && p.cmd == CMD_MRPS); }
  { Parsed p = parse("pw000 on"); CHECK(p.ok && p.cmd == CMD_UNKNOWN); }                 // on/off remplaces par ad78/mrps
  { Parsed p = parse("  adm00    Get     RAW_STATUS  "); CHECK(p.ok && p.cmd == CMD_GET_RAW_STATUS); }
  { Parsed p = parse("pw000 STATUS"); CHECK(p.cmd == CMD_GET_STATUS); }
  { Parsed p = parse("pw000 get status"); CHECK(p.cmd == CMD_UNKNOWN); }
  { Parsed p = parse("adm00 factory_reset"); CHECK(p.cmd == CMD_UNKNOWN); }
  { Parsed p = parse("adm00 set   passwd  user   Abc12"); CHECK(p.cmd == CMD_SET_PASSWD_USER && strcmp(p.args, "Abc12") == 0); }
  { Parsed p = parse("adm00 SET PASSWD ADM x1y2z3"); CHECK(p.cmd == CMD_SET_PASSWD_ADM && strcmp(p.args, "x1y2z3") == 0); }
  { Parsed p = parse("adm00 set ctbn Station Nord "); CHECK(p.cmd == CMD_SET_CTBN && strcmp(p.args, "Station Nord ") == 0);
    char t[32]; trimCopy(p.args, t, sizeof t); CHECK(strcmp(t, "Station Nord") == 0); }
  { Parsed p = parse("adm00 get ctbn"); CHECK(p.cmd == CMD_GET_CTBN); }
  { Parsed p = parse("adm00 Reset_Params"); CHECK(p.cmd == CMD_RESET_PARAMS); }
  { Parsed p = parse("adm00 reboot"); CHECK(p.cmd == CMD_REBOOT); }
  { Parsed p = parse("pw000 advert"); CHECK(p.cmd == CMD_ADVERT); }
  { Parsed p = parse("pw000 help get raw_status"); CHECK(p.cmd == CMD_HELP && strcmp(p.args, "get raw_status") == 0); }
  { Parsed p = parse("pw000"); CHECK(!p.ok); }
  { Parsed p = parse("pw000   "); CHECK(!p.ok); }
  { Parsed p = parse(""); CHECK(!p.ok); }
  { Parsed p = parse("pw000 fly"); CHECK(p.ok && p.cmd == CMD_UNKNOWN); }
  { Parsed p = parse("pw000 get"); CHECK(p.ok && p.cmd == CMD_UNKNOWN); }
  { Parsed p = parse("pw000 set passwd"); CHECK(p.ok && p.cmd == CMD_UNKNOWN); }
  { Parsed p = parse("pw000 get passwd user x"); CHECK(p.cmd == CMD_UNKNOWN); }
  { Parsed p = parse("pw000 set status"); CHECK(p.cmd == CMD_UNKNOWN); }
  { Parsed p = parse("aaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaa ad78"); CHECK(p.ok && roleFor(p.passwd, "aaaaaaaaaaaaaaaa", "u") == ROLE_NONE); }
  // --- reset_params sans mot de passe (CTBN)
  CHECK(isBareResetParams("reset_params") && isBareResetParams("  RESET_PARAMS  "));
  CHECK(!isBareResetParams("reset_params now") && !isBareResetParams("pw000 reset_params") && !isBareResetParams(""));
  // --- help
  { Cmd c; const char* a; CHECK(parseCommand("get raw_status", c, a) && c == CMD_GET_RAW_STATUS); CHECK(helpText(c) == (const char*)MSG_HELP_RAW_STATUS); }
  { Cmd c; const char* a; parseCommand("help", c, a); CHECK(helpText(c) == NULL); }
  { Cmd c; const char* a; parseCommand("zzz", c, a); CHECK(strcmp(helpText(c), MSG_UNKNOWN_CMD) == 0); }
  { Cmd c; const char* a; parseCommand("reboot", c, a); CHECK(strcmp(helpText(c), "Redémarre le système") == 0); }
  { Cmd c; const char* a; parseCommand("status", c, a); CHECK(strcmp(helpText(c), "Renvoie l'état actuel") == 0); }
  CHECK(helpMessage(ROLE_ADM) == (const char*)MSG_HELP_ADM && helpMessage(ROLE_USER) == (const char*)MSG_HELP_USER);
  // limite MeshCore : 160 octets (UTF-8)
  { const char* all[] = { MSG_HELP_ADM, MSG_HELP_USER, MSG_BAD_PASSWD, MSG_SAME_PASSWD, MSG_CTBN_NOT_FOUND, MSG_BUSY, MSG_RESET_DONE, MSG_LOCAL_CFG };
    for (const char* m : all) CHECK(strlen(m) <= 160); }
  CHECK(strcmp(MSG_PONG, "Pong !") == 0);
  // --- droits et mots de passe
  CHECK(roleFor("adm00", "adm00", "pw000") == ROLE_ADM);
  CHECK(roleFor("pw000", "adm00", "pw000") == ROLE_USER);
  CHECK(roleFor("PW000", "adm00", "pw000") == ROLE_NONE);                       // mot de passe sensible a la casse
  CHECK(roleFor("", "", "") == ROLE_NONE);
  CHECK(cmdNeedsAdm(CMD_GET_CTBN) && cmdNeedsAdm(CMD_SET_PASSWD_USER) && cmdNeedsAdm(CMD_RESET_PARAMS) && cmdNeedsAdm(CMD_REBOOT));
  CHECK(!cmdNeedsAdm(CMD_AD78) && !cmdNeedsAdm(CMD_ADVERT) && !cmdNeedsAdm(CMD_GET_STATUS));
  CHECK(cmdRefusedWhenBusy(CMD_AD78) && cmdRefusedWhenBusy(CMD_MRPS) && cmdRefusedWhenBusy(CMD_ADVERT));
  CHECK(!cmdRefusedWhenBusy(CMD_GET_STATUS) && !cmdRefusedWhenBusy(CMD_PING) && !cmdRefusedWhenBusy(CMD_HELP));
  CHECK(isValidPasswd("abcde") && isValidPasswd("0123456789abcdef"));
  CHECK(!isValidPasswd("abcd") && !isValidPasswd("0123456789abcdefg") && !isValidPasswd("ab cde") && !isValidPasswd(""));
  // --- hex / ctbn / user_id
  const char* hx = "0abee4478a44e6034addec8b7a27ff695f562217a1d05e2bdd4a542a4a2e457c";
  uint8_t k[32]; char back[65];
  CHECK(hexToBytes(hx, k, 32)); bytesToHex(k, 32, back); CHECK(strcmp(back, hx) == 0);
  CHECK(!hexToBytes("zz", k, 1) && !hexToBytes("0a0", k, 1) && !hexToBytes("0a00", k, 1));
  { char b[64]; formatCtbn("Station", k, b, sizeof b); CHECK(strcmp(b, "CTBN : Station (0abee4478a44)") == 0); }
  { char b[64]; formatUserId("Bob", k, b, sizeof b); CHECK(strcmp(b, "Bob (0abee4478a44)") == 0); }
  // --- sequences
  Sequence init, ad78, mrps;
  CHECK(parseSeq("7:0,6:0,5:0,4:0", init));
  CHECK(parseSeq("7:0,6:1,5:1,4:0", ad78) && ad78.n == 4); CHECK(parseSeq("5:0,6:0,7:1,4:0", mrps) && mrps.n == 4);
  { Sequence x; CHECK(!parseSeq("7:2", x) && !parseSeq("7:0,", x) && !parseSeq("", x) && !parseSeq("x:1", x) && !parseSeq("7:0;6:1", x)); }
  Relays r = {{7, 6, 5, 4}, {0, 0, 0, 0}};
  CHECK(sysState(r, ad78, mrps, init) == SYS_INIT);                  // premier demarrage
  r.state[1] = 1; r.state[2] = 1; CHECK(sysState(r, ad78, mrps, init) == SYS_AD78);
  r.state[1] = r.state[2] = 0; r.state[0] = 1; CHECK(sysState(r, ad78, mrps, init) == SYS_MRPS);
  r.state[3] = 1; CHECK(sysState(r, ad78, mrps, init) == SYS_UNKNOWN);     // relais 4 doit rester OFF
  { Sequencer s; s.begin(&ad78, 1000, 2000); SeqStep st; bool done;
    CHECK(s.poll(1000, st, done) && st.pin == 7 && st.level == 0 && !done);
    CHECK(!s.poll(2999, st, done)); CHECK(s.poll(3000, st, done) && st.pin == 6 && st.level == 1);
    CHECK(s.poll(5000, st, done) && st.pin == 5 && !done); CHECK(s.busy());
    CHECK(s.poll(7000, st, done) && st.pin == 4 && done); CHECK(!s.busy()); CHECK(!s.poll(99999, st, done)); }
  { Sequencer s; s.begin(&ad78, 1000, 2000); SeqStep st; bool d;       // etape sans effet : suivante immediate
    CHECK(s.poll(1000, st, d)); s.skipWait(1000); CHECK(s.poll(1000, st, d) && st.pin == 6); CHECK(!s.poll(1001, st, d)); }
  { Sequencer s; s.begin(&ad78, 1000, 2000, 2000); SeqStep st; bool d;  // rejeu au demarrage : attente initiale
    CHECK(!s.poll(1000, st, d)); CHECK(s.poll(3000, st, d) && st.pin == 7); }
  { Sequencer s; s.begin(&ad78, 0xFFFFFC00u, 2000); SeqStep st; bool d;   // debordement de millis()
    CHECK(s.poll(0xFFFFFC00u, st, d)); CHECK(!s.poll(0xFFFFFC00u + 1999, st, d)); CHECK(s.poll(0xFFFFFC00u + 2000, st, d) && st.pin == 6); }
  { Relays q = {{7, 6, 5, 4}, {0, 1, 0, 1}}; char b[80]; formatRawStatus(q, b, sizeof b);
    CHECK(strcmp(b, "1:G7 OFF ; 2:G6 ON ; 3:G5 OFF ; 4:G4 ON") == 0); }
  // --- anti-rejeu
  { ReplayGuard g; uint8_t a[8] = {1,2,3,4,5,6,7,8}, b[8] = {9,9,9,9,9,9,9,9};
    CHECK(g.accept(a, 100)); CHECK(!g.accept(a, 100)); CHECK(!g.accept(a, 99)); CHECK(g.accept(a, 101));
    CHECK(g.accept(b, 50));
    ReplayGuard h; CHECK(h.load(g.data(), ReplayGuard::size())); CHECK(!h.accept(a, 101)); CHECK(h.accept(a, 102)); CHECK(!h.load(g.data(), 3));
    ReplayGuard z; for (int i = 0; i < 80; i++) { uint8_t kk[8] = {(uint8_t)(i + 1), 0, 0, 0, 0, 0, 0, 0}; CHECK(z.accept(kk, 10)); }
    z.clear(); CHECK(z.accept(a, 1)); }
  // --- mauvais mots de passe : seuil 5
  { AuthFailTracker t; uint8_t i1[6] = {1,2,3,4,5,6}, i2[6] = {9,9,9,9,9,9};
    for (int i = 0; i < 4; i++) { CHECK(!t.onFailure(i1, 1000 + i)); } CHECK(t.onFailure(i1, 1010)); CHECK(!t.onFailure(i1, 1020));
    for (int i = 0; i < 4; i++) { CHECK(!t.onFailure(i2, 2000 + i)); } t.onSuccess(i2); CHECK(!t.onFailure(i2, 2100));
    AuthFailTracker w; for (int i = 0; i < 4; i++) w.onFailure(i1, 0); CHECK(!w.onFailure(i1, AuthFailTracker::WINDOW_MS + 5)); }
  // --- file de notifications (destinataire par element, ordre d'arrivee)
  { NotifyQueue q; uint8_t k1[32] = {1}, k2[32] = {2};
    CHECK(q.push(k1, "a")); CHECK(q.push(k2, "b"));
    auto* it = q.front(); CHECK(it && strcmp(it->text, "a") == 0 && it->to[0] == 1);
    for (int i = 0; i < NotifyQueue::MAX_TRIES - 1; i++) { CHECK(!q.fail(it)); } CHECK(q.fail(it));
    it = q.front(); CHECK(it && strcmp(it->text, "b") == 0 && it->to[0] == 2);
    CHECK(q.push(k1, "c")); q.pop(it); it = q.front(); CHECK(it && strcmp(it->text, "c") == 0);
    q.pop(it); CHECK(q.empty());
    for (int i = 0; i < NotifyQueue::CAP; i++) { CHECK(q.push(k1, "x")); } CHECK(!q.push(k1, "overflow")); }
  // --- horloge
  CHECK(clockSync(1000, 1005, 900, 60) == 1005);                 // avance normale
  CHECK(clockSync(1000, 5000, 900, 60) == 1900);                 // avance plafonnee a 15 min
  CHECK(clockSync(1000, 990, 900, 60) == 1000);                  // petit retard ignore
  CHECK(clockSync(10000, 9900, 900, 60) == 9900);                // recul modere
  CHECK(clockSync(10000, 1000, 900, 60) == 9100);                // recul plafonne a 15 min
  CHECK(clockAtBoot(100, 0, 0) == 100);
  CHECK(clockAtBoot(100, 500, 0) == 500);                        // pas de marge : plus de derive de +15 min par redemarrage
  CHECK(clockAtBoot(100, 500, 800) == 801);
  { uint32_t t = 500; for (int i = 0; i < 6; i++) t = clockAtBoot(100, t, 0); CHECK(t == 500); }
  // --- configuration serie : lecture de ligne
  { LineReader r; const char* in = "get tx\r\n"; int lines = 0;
    for (const char* p = in; *p; p++) if (r.feed(*p) == LineReader::LINE) { lines++; CHECK(strcmp(r.line(), "get tx") == 0); }
    CHECK(lines == 1);
    for (const char* p = "veX\x7f" "r"; *p; p++) r.feed(*p);
    CHECK(r.feed('\n') == LineReader::LINE && strcmp(r.line(), "ver") == 0);
    for (const char* p = "a\xc3\xa9\b"; *p; p++) r.feed(*p);
    CHECK(r.feed('\r') == LineReader::LINE && strcmp(r.line(), "a") == 0);
    for (int i = 0; i < 160; i++) r.feed('x');
    CHECK(r.feed('\n') == LineReader::LINE && strlen(r.line()) == 160);
    for (int i = 0; i < 161; i++) r.feed('x');
    CHECK(r.feed('\n') == LineReader::TOO_LONG);
    CHECK(r.feed('\n') == LineReader::NONE); }
  // --- configuration serie : analyse et controle des valeurs
  { const Limits L = {863.0f, 870.0f, 22};
    auto P = [&](const char* s) { return parseSerial(s, L); };
    auto ERR = [&](const char* s, const char* e) { SerialCmd c = P(s); bool ok = c.op == SOP_ERROR && strcmp(c.err, e) == 0;
      if (!ok) { printf("  [%s] -> op %d [%s]\n", s, c.op, c.err); } return ok; };
    CHECK(P("").op == SOP_NONE && P("   ").op == SOP_NONE && !P("").known);
    CHECK(P("help").op == SOP_HELP && P("  VER ").op == SOP_VER && P("Reboot").op == SOP_REBOOT);
    CHECK(P("reset_radio").op == SOP_RESET_RADIO && P("reset  radio").op == SOP_RESET_RADIO);
    CHECK(P("get name").op == SOP_GET_NAME && P("GET LAT").op == SOP_GET_LAT && P("get lon").op == SOP_GET_LON);
    CHECK(P("get radio").op == SOP_GET_RADIO && P("get tx").op == SOP_GET_TX && P("get ctbn").op == SOP_GET_CTBN);
    CHECK(P("get flood.advert.interval").op == SOP_GET_ADVINT && P("get advert.loc").op == SOP_GET_ADVLOC);
    // interdits par la liaison serie
    const char* no[] = {"ad78", "mrps", "ping", "status", "get status", "get raw_status", "reset_params", "reset", "get", "set", "zzz",
                        "motdepasse ad78", "get passwd", "set passwd root abcdef"};
    for (const char* s : no) { CHECK(ERR(s, SERR_UNKNOWN)); CHECK(!P(s).known); }
    CHECK(ERR("get tx 1", SERR_ARGS) && P("get tx 1").known && ERR("reboot now", SERR_ARGS) && ERR("ver x", SERR_ARGS));
    // nom : casse et espaces internes conserves
    { SerialCmd c = P("SET Name  FR78 Relais  Nord "); CHECK(c.op == SOP_SET_NAME && strcmp(c.text, "FR78 Relais  Nord") == 0); }
    CHECK(P("set name abcdefghijabcdefghijabcdefghij1").op == SOP_SET_NAME);
    CHECK(ERR("set name abcdefghijabcdefghijabcdefghij12", SERR_NAME) && ERR("set name a\tb", SERR_NAME) && ERR("set name   ", SERR_ARGS));
    // position
    CHECK(P("set lat 48.8566").op == SOP_SET_LAT && P("set lat 48.8566").num == 48.8566 && P("set lon -180").op == SOP_SET_LON);
    CHECK(ERR("set lat 90.1", "Erreur : lat hors limites (-90 à 90)") && ERR("set lon 181", "Erreur : lon hors limites (-180 à 180)"));
    CHECK(ERR("set lat nan", SERR_NUMBER) && ERR("set lat 48,5", SERR_NUMBER) && ERR("set lat 1e1", SERR_NUMBER));
    CHECK(ERR("set lat", SERR_ARGS) && ERR("set lat 1 2", SERR_ARGS));
    // radio
    { SerialCmd c = P("set radio 869.618,62.5,8,8"); CHECK(c.op == SOP_SET_RADIO && c.freq == 869.618f && c.bw == 62.5f && c.sf == 8 && c.cr == 8); }
    CHECK(P("set radio 863,7.8,5,5").op == SOP_SET_RADIO && P("set radio 870.0,500,12,8").op == SOP_SET_RADIO);
    CHECK(ERR("set radio 862.9,62.5,8,8", "Erreur : freq hors limites (863 à 870)"));
    CHECK(ERR("set radio 870.1,62.5,8,8", "Erreur : freq hors limites (863 à 870)"));
    CHECK(ERR("set radio 869,63,8,8", SERR_BW) && ERR("set radio 869,125,13,8", "Erreur : sf hors limites (5 à 12)"));
    CHECK(ERR("set radio 869,125,8,9", "Erreur : cr hors limites (5 à 8)"));
    CHECK(ERR("set radio 869,125,8", SERR_ARGS) && ERR("set radio 869,125,8,8,1", SERR_ARGS) && ERR("set radio 869, 125,8,8", SERR_ARGS));
    CHECK(ERR("set radio 869,,8,8", SERR_ARGS) && ERR("set radio 869,x,8,8", SERR_NUMBER) && ERR("set radio 869,125,8.5,8", SERR_NUMBER));
    { SerialCmd c = P("tempradio 869.525,250,11,5,60"); CHECK(c.op == SOP_TEMPRADIO && c.minutes == 60 && c.sf == 11); }
    CHECK(ERR("tempradio 869,125,8,8,0", "Erreur : minutes hors limites (1 à 60)") && ERR("tempradio 869,125,8,8,61", "Erreur : minutes hors limites (1 à 60)"));
    CHECK(ERR("tempradio 869,125,8,8", SERR_ARGS));
    // puissance, adverts
    CHECK(P("set tx -9").op == SOP_SET_TX && P("set tx 22").num == 22);
    CHECK(ERR("set tx 23", "Erreur : tx hors limites (-9 à 22)") && ERR("set tx -10", "Erreur : tx hors limites (-9 à 22)") && ERR("set tx 2.5", SERR_NUMBER));
    CHECK(P("set flood.advert.interval 3").num == 3 && P("set flood.advert.interval 168").op == SOP_SET_ADVINT);
    CHECK(ERR("set flood.advert.interval 2", "Erreur : flood.advert.interval hors limites (3 à 168)"));
    CHECK(P("set advert.loc ON").num == 1 && P("set advert.loc off").num == 0);
    CHECK(ERR("set advert.loc 1", "Erreur : advert.loc hors limites (on ou off)"));
    // ctbn et mots de passe
    CHECK(P("set ctbn 0abee4478a44e6034addec8b7a27ff695f562217a1d05e2bdd4a542a4a2e457c").op == SOP_SET_CTBN);
    CHECK(P("set ctbn 0abee4478a44").op == SOP_ERROR);
    CHECK(P("set ctbn 0abee4478a44e6034addec8b7a27ff695f562217a1d05e2bdd4a542a4a2e457c00").op == SOP_ERROR);
    { SerialCmd c = P("set passwd adm AbCde1"); CHECK(c.op == SOP_SET_PASSWD_ADM && strcmp(c.text, "AbCde1") == 0); }
    CHECK(P("Set PASSWD User abcde").op == SOP_SET_PASSWD_USER && P("set passwd user abcd").op == SOP_ERROR);
    CHECK(P("set passwd adm 0123456789abcdefg").op == SOP_ERROR && ERR("set passwd adm ab cde", SERR_ARGS));
    // aucune ligne, meme tres longue, ne deborde ; les messages tiennent dans le tampon
    { char big[161]; memset(big, 'a', 160); big[160] = 0; CHECK(P(big).op == SOP_ERROR);
      memcpy(big, "set ctbn ", 9); CHECK(P(big).op == SOP_ERROR); memcpy(big, "set radio ", 10); CHECK(P(big).op == SOP_ERROR); }
    CHECK(strlen(SERR_BW) < sizeof(SerialCmd().err) && strlen(SERR_NAME) < sizeof(SerialCmd().err));
    char t[24]; formatNum(62.5, 2, t, sizeof t); CHECK(strcmp(t, "62.5") == 0); formatNum(125, 2, t, sizeof t); CHECK(strcmp(t, "125") == 0);
    formatNum(869.618f, 3, t, sizeof t); CHECK(strcmp(t, "869.618") == 0); }
  printf(fails ? "%d echec(s)\n" : "TOUS LES TESTS OK\n", fails);
  return fails != 0;
}
