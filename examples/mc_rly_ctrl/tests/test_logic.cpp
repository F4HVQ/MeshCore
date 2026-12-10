// Tests PC de MrcLogic.h :  g++ -std=c++11 -Wall -Wextra -fsanitize=address,undefined tests/test_logic.cpp && ./a.out
#include "../MrcLogic.h"
using namespace mrc;
static int fails = 0;
#define CHECK(c) do { if (!(c)) { printf("FAIL %s:%d %s\n", __FILE__, __LINE__, #c); fails++; } } while (0)

int main() {
  // --- grammaire : un ou plusieurs espaces, commande insensible a la casse
  { Parsed p = parse("pw000 AD78"); CHECK(p.ok && p.cmd == CMD_AD78 && strcmp(p.passwd, "pw000") == 0); }
  { Parsed p = parse("pw000 mrps"); CHECK(p.ok && p.cmd == CMD_MRPS); }
  { Parsed p = parse("pw000 on"); CHECK(p.ok && p.cmd == CMD_UNKNOWN); }                 // on/off remplaces par ad78/mrps
  { Parsed p = parse("  adm00    Get     RAW_STATUS  "); CHECK(p.ok && p.cmd == CMD_GET_RAW_STATUS); }
  { Parsed p = parse("pw000 get status"); CHECK(p.cmd == CMD_GET_STATUS); }
  { Parsed p = parse("adm00 set   passwd  user   Abc12"); CHECK(p.cmd == CMD_SET_PASSWD_USER && strcmp(p.args, "Abc12") == 0); }
  { Parsed p = parse("adm00 SET PASSWD ADM x1y2z3"); CHECK(p.cmd == CMD_SET_PASSWD_ADM && strcmp(p.args, "x1y2z3") == 0); }
  { Parsed p = parse("adm00 set ctbn Station Nord "); CHECK(p.cmd == CMD_SET_CTBN && strcmp(p.args, "Station Nord ") == 0);
    char t[32]; trimCopy(p.args, t, sizeof t); CHECK(strcmp(t, "Station Nord") == 0); }
  { Parsed p = parse("adm00 get ctbn"); CHECK(p.cmd == CMD_GET_CTBN); }
  { Parsed p = parse("adm00 Factory_Reset"); CHECK(p.cmd == CMD_FACTORY_RESET); }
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
  // --- factory_reset sans mot de passe (CTBN)
  CHECK(isBareFactoryReset("factory_reset") && isBareFactoryReset("  FACTORY_RESET  "));
  CHECK(!isBareFactoryReset("factory_reset now") && !isBareFactoryReset("pw000 factory_reset") && !isBareFactoryReset(""));
  // --- help
  { Cmd c; const char* a; CHECK(parseCommand("get raw_status", c, a) && c == CMD_GET_RAW_STATUS); CHECK(helpText(c) == (const char*)MSG_HELP_RAW_STATUS); }
  { Cmd c; const char* a; parseCommand("help", c, a); CHECK(helpText(c) == NULL); }
  { Cmd c; const char* a; parseCommand("zzz", c, a); CHECK(strcmp(helpText(c), MSG_UNKNOWN_CMD) == 0); }
  { Cmd c; const char* a; parseCommand("reboot", c, a); CHECK(strcmp(helpText(c), "Redémarre le système") == 0); }
  { Cmd c; const char* a; parseCommand("get status", c, a); CHECK(strcmp(helpText(c), "Renvoie l'état actuel") == 0); }
  CHECK(helpMessage(ROLE_ADM) == (const char*)MSG_HELP_ADM && helpMessage(ROLE_USER) == (const char*)MSG_HELP_USER);
  // limite MeshCore : 160 octets (UTF-8)
  { const char* all[] = { MSG_HELP_ADM, MSG_HELP_USER, MSG_BAD_PASSWD, MSG_SAME_PASSWD, MSG_CTBN_NOT_FOUND, MSG_BUSY, MSG_FACTORY_DONE };
    for (const char* m : all) CHECK(strlen(m) <= 160); }
  CHECK(strcmp(MSG_PONG, "Pong !") == 0);
  // --- droits et mots de passe
  CHECK(roleFor("adm00", "adm00", "pw000") == ROLE_ADM);
  CHECK(roleFor("pw000", "adm00", "pw000") == ROLE_USER);
  CHECK(roleFor("PW000", "adm00", "pw000") == ROLE_NONE);                       // mot de passe sensible a la casse
  CHECK(roleFor("", "", "") == ROLE_NONE);
  CHECK(cmdNeedsAdm(CMD_GET_CTBN) && cmdNeedsAdm(CMD_SET_PASSWD_USER) && cmdNeedsAdm(CMD_FACTORY_RESET) && cmdNeedsAdm(CMD_REBOOT));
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
  printf(fails ? "%d echec(s)\n" : "TOUS LES TESTS OK\n", fails);
  return fails != 0;
}
