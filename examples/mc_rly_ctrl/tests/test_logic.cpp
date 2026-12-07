// Tests PC de mc_rly_ctrlLogic.h :  g++ -std=c++11 -Wall -Wextra -fsanitize=address,undefined tests/test_logic.cpp && ./a.out
#include "../MrcLogic.h"
using namespace mrc;
static int fails = 0;
#define CHECK(c) do { if (!(c)) { printf("FAIL %s:%d %s\n", __FILE__, __LINE__, #c); fails++; } } while (0)

int main() {
  // --- grammaire : un ou plusieurs espaces, commande insensible a la casse
  { Parsed p = parse("78000 ON"); CHECK(p.ok && p.cmd == CMD_ON && strcmp(p.passwd, "78000") == 0); }
  { Parsed p = parse("  78390    Get     RAW_STATUS  "); CHECK(p.ok && p.cmd == CMD_GET_RAW_STATUS); }
  { Parsed p = parse("78390 set   passwd  user   abc12"); CHECK(p.cmd == CMD_SET_PASSWD_USER && strcmp(p.args, "abc12") == 0); }
  { Parsed p = parse("78390 SET PASSWD ADM x1y2z3"); CHECK(p.cmd == CMD_SET_PASSWD_ADM && strcmp(p.args, "x1y2z3") == 0); }
  { Parsed p = parse("78390 set ctbn 00ff"); CHECK(p.cmd == CMD_SET_CTBN && strcmp(p.args, "00ff") == 0); }
  { Parsed p = parse("78390 get ctbn"); CHECK(p.cmd == CMD_GET_CTBN); }
  { Parsed p = parse("78000 advert"); CHECK(p.cmd == CMD_ADVERT); }
  { Parsed p = parse("78000 help get raw_status"); CHECK(p.cmd == CMD_HELP && strcmp(p.args, "get raw_status") == 0); }
  { Parsed p = parse("78000"); CHECK(!p.ok); }
  { Parsed p = parse("78000   "); CHECK(!p.ok); }
  { Parsed p = parse(""); CHECK(!p.ok); }
  { Parsed p = parse("78000 fly"); CHECK(p.ok && p.cmd == CMD_UNKNOWN); }
  { Parsed p = parse("78000 get"); CHECK(p.ok && p.cmd == CMD_UNKNOWN); }
  { Parsed p = parse("78000 set passwd"); CHECK(p.ok && p.cmd == CMD_UNKNOWN); }
  { Parsed p = parse("78000 get passwd user x"); CHECK(p.cmd == CMD_UNKNOWN); }          // get/set ne se melangent pas
  { Parsed p = parse("78000 remove contact bob"); CHECK(p.cmd == CMD_UNKNOWN); }          // supprime du CDC
  { Parsed p = parse("aaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaa on"); CHECK(p.ok && roleFor(p.passwd, "aaaaaaaaaaaaaaaa", "u") == ROLE_NONE); }
  // --- sous-commandes de help
  { Cmd c; const char* a; CHECK(parseCommand("get raw_status", c, a) && c == CMD_GET_RAW_STATUS); CHECK(helpText(c) == (const char*)MSG_HELP_RAW_STATUS); }
  { Cmd c; const char* a; parseCommand("help", c, a); CHECK(helpText(c) == NULL); }
  { Cmd c; const char* a; parseCommand("zzz", c, a); CHECK(strcmp(helpText(c), MSG_UNKNOWN_CMD) == 0); }
  { Cmd c; const char* a; parseCommand("set passwd adm", c, a); CHECK(strcmp(helpText(c), "OK ; mot de passe administrateur modifié") == 0); }
  CHECK(strcmp(helpMessage(ROLE_ADM), "Help : get raw_status, set passwd user, set passwd adm, get ctbn, set ctbn | Details : help <command>") == 0);
  CHECK(strcmp(helpMessage(ROLE_USER), "Help : help, ping, on, off, advert | Details : help <command>") == 0);
  CHECK(strlen(MSG_HELP_ADM) <= 150 && strlen(MSG_HELP_USER) <= 150);
  CHECK(strcmp(MSG_PONG, "Pong !") == 0);
  // --- droits et mots de passe
  CHECK(roleFor("78390", "78390", "78000") == ROLE_ADM);
  CHECK(roleFor("78000", "78390", "78000") == ROLE_USER);
  CHECK(roleFor("78000X", "78390", "78000") == ROLE_NONE);
  CHECK(roleFor("", "", "") == ROLE_NONE);
  CHECK(cmdNeedsAdm(CMD_GET_CTBN) && cmdNeedsAdm(CMD_SET_PASSWD_USER) && !cmdNeedsAdm(CMD_ON) && !cmdNeedsAdm(CMD_ADVERT));
  CHECK(isValidPasswd("abcde") && isValidPasswd("0123456789abcdef"));
  CHECK(!isValidPasswd("abcd") && !isValidPasswd("0123456789abcdefg") && !isValidPasswd("ab cde") && !isValidPasswd(""));
  // --- hex / ctbn
  const char* hx = "0abee4478a44e6034addec8b7a27ff695f562217a1d05e2bdd4a542a4a2e457c";
  uint8_t k[32]; char back[65];
  CHECK(hexToBytes(hx, k, 32)); bytesToHex(k, 32, back); CHECK(strcmp(back, hx) == 0);
  CHECK(!hexToBytes("zz", k, 1) && !hexToBytes("0a0", k, 1) && !hexToBytes("0a00", k, 1));
  { char b[64]; formatCtbn("Station", k, b, sizeof b); CHECK(strcmp(b, "CTBN : Station (0abee4478a44)") == 0); }
  // --- sequences
  Sequence on, off;
  CHECK(parseSeq("7:0,6:1,5:1,4:0", on) && on.n == 4); CHECK(parseSeq("5:0,6:0,7:1,4:0", off) && off.n == 4);
  CHECK(!parseSeq("7:2", on) && !parseSeq("7:0,", on) && !parseSeq("", on) && !parseSeq("x:1", on) && !parseSeq("7:0;6:1", on));
  parseSeq("7:0,6:1,5:1,4:0", on);
  Relays r = {{7, 6, 5, 4}, {0, 0, 0, 0}};
  CHECK(sysState(r, on, off) == SYS_UNKNOWN);                       // apres le demarrage : ni ON ni OFF
  r.state[1] = 1; r.state[2] = 1; CHECK(sysState(r, on, off) == SYS_ON);
  r.state[1] = r.state[2] = 0; r.state[0] = 1; CHECK(sysState(r, on, off) == SYS_OFF);
  r.state[3] = 1; CHECK(sysState(r, on, off) == SYS_UNKNOWN);       // relais 4 doit rester OFF
  { Sequencer s; s.begin(&on, 1000, 2000); SeqStep st; bool done;
    CHECK(s.poll(1000, st, done) && st.pin == 7 && st.level == 0 && !done);
    CHECK(!s.poll(2999, st, done)); CHECK(s.poll(3000, st, done) && st.pin == 6 && st.level == 1);
    CHECK(s.poll(5000, st, done) && st.pin == 5 && !done); CHECK(s.busy());
    CHECK(s.poll(7000, st, done) && st.pin == 4 && done); CHECK(!s.busy()); CHECK(!s.poll(99999, st, done)); }
  { Sequencer s; s.begin(&on, 0xFFFFFC00u, 2000); SeqStep st; bool d;   // debordement de millis()
    CHECK(s.poll(0xFFFFFC00u, st, d)); CHECK(!s.poll(0xFFFFFC00u + 1999, st, d)); CHECK(s.poll(0xFFFFFC00u + 2000, st, d) && st.pin == 6); }
  { Relays q = {{7, 6, 5, 4}, {0, 1, 0, 1}}; char b[80]; formatRawStatus(q, b, sizeof b);
    CHECK(strcmp(b, "1:G7 OFF ; 2:G6 ON ; 3:G5 OFF ; 4:G4 ON") == 0); }
  // --- anti-rejeu
  { ReplayGuard g; uint8_t a[8] = {1,2,3,4,5,6,7,8}, b[8] = {9,9,9,9,9,9,9,9};
    CHECK(g.accept(a, 100)); CHECK(!g.accept(a, 100)); CHECK(!g.accept(a, 99)); CHECK(g.accept(a, 101));
    CHECK(g.accept(b, 50));                                           // correspondant independant
    ReplayGuard h; CHECK(h.load(g.data(), ReplayGuard::size())); CHECK(!h.accept(a, 101)); CHECK(h.accept(a, 102)); CHECK(!h.load(g.data(), 3));
    ReplayGuard z; for (int i = 0; i < 40; i++) { uint8_t kk[8] = {(uint8_t)(i + 1), 0, 0, 0, 0, 0, 0, 0}; CHECK(z.accept(kk, 10)); }   // table saturee : pas de plantage
    z.clear(); CHECK(z.accept(a, 1)); }
  // --- mauvais mots de passe : seuil 5
  { AuthFailTracker t; uint8_t i1[6] = {1,2,3,4,5,6}, i2[6] = {9,9,9,9,9,9};
    for (int i = 0; i < 4; i++) CHECK(!t.onFailure(i1, 1000 + i)); CHECK(t.onFailure(i1, 1010)); CHECK(!t.onFailure(i1, 1020));
    for (int i = 0; i < 4; i++) CHECK(!t.onFailure(i2, 2000 + i)); t.onSuccess(i2); CHECK(!t.onFailure(i2, 2100));   // succes : compteur remis a zero
    AuthFailTracker w; for (int i = 0; i < 4; i++) w.onFailure(i1, 0); CHECK(!w.onFailure(i1, AuthFailTracker::WINDOW_MS + 5)); }  // fenetre expiree
  // --- file de notifications
  { NotifyQueue q; CHECK(q.push("a")); auto* it = q.front(); CHECK(it && strcmp(it->text, "a") == 0);
    for (int i = 0; i < 4; i++) CHECK(!q.fail(it)); CHECK(q.fail(it)); CHECK(q.front() == nullptr);
    CHECK(q.push("b")); q.pop(q.front()); CHECK(q.front() == nullptr);
    for (int i = 0; i < NotifyQueue::CAP; i++) CHECK(q.push("x")); CHECK(!q.push("overflow")); }
  printf(fails ? "%d echec(s)\n" : "TOUS LES TESTS OK\n", fails);
  return fails != 0;
}