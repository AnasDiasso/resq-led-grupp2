// Datortest av kopplingen till Grupp K:s bibliotek: CommRadio (src/radio_comm.*) mot en låtsas-K
// (host_test/fake/comm_fake.cpp), MAC-tabellen (src/comm_resq/) och bryggans radprotokoll (src/bridge/).
// Testfallen beskrivs i docs/testfall_comm.md (HT-COM-xx). Skriver en RESULT-rad per testfall.
#include <cctype>
#include <cstdio>
#include <cstring>
#include <string>
#include <vector>
#include "Arduino.h"
#include "comm_fake.h"
#include "comm_ids.h"
#include "comm_resq/comm_nodes_resq.h"
#include "radio_comm.h"
#include "node_controller.h"
#include "node_messaging.h"
#include "topology.h"
#include "bridge/bridge_proto.h"

static int checks = 0, fails = 0;
static int caseChecks = 0, caseFails = 0;
static int casesRun = 0, casesFailed = 0;
#define CHECK(cond, ...) do { checks++; caseChecks++; if (!(cond)) { fails++; caseFails++; printf("FEL: "); printf(__VA_ARGS__); printf("\n"); } } while (0)

static void begin_case() { caseChecks = 0; caseFails = 0; }
static void end_case(const char *id, const char *title) {
    casesRun++;
    if (caseFails) casesFailed++;
    printf("RESULT %s %s %d kontroller, %d fel  %s\n", id, caseFails ? "FAIL" : "PASS", caseChecks, caseFails, title);
}

static const uint8_t KEY[16] = {1,2,3,4,5,6,7,8,9,10,11,12,13,14,15,16};
static const uint8_t BAD_KEY[16] = {9,9,9,9,9,9,9,9,9,9,9,9,9,9,9,9};

static std::vector<uint8_t> packet(uint8_t cmd, uint8_t sender, uint32_t nonce, const uint8_t *key = KEY) {
    AlarmCodec c(key);
    AlarmPacket p;
    c.encode(cmd, sender, nonce, p);
    return std::vector<uint8_t>((const uint8_t *)&p, (const uint8_t *)&p + sizeof p);
}

static int drain(CommRadio &r, std::vector<RadioMsg> *out = nullptr) {
    int n = 0;
    RadioMsg m;
    while (r.poll(m)) { n++; if (out) out->push_back(m); }
    return n;
}

static void fresh(CommRadio &r, uint8_t myId = 7) {
    fake_comm_reset();
    comm_init(myId);
    r = CommRadio();
    r.begin(KEY);
}

// ---------------------------------------------------------------------------------------------
static void test_ids() {
    begin_case();
    bool seen[COMM_NODE_ID_MAX + 1] = {false};
    for (int k = 0; k < TOPO_N; k++) {
        uint8_t node = TOPO_ID[k];
        uint8_t kid = resq_comm_id_for_node(node);
        CHECK(kid >= COMM_NODE_ID_MIN && kid <= COMM_NODE_ID_MAX, "nod %d: K-ID %d utanför 1-32", node, kid);
        CHECK(kid > 4, "nod %d: K-ID %d krockar med K:s kort 1-4", node, kid);
        CHECK(kid != RESQ_COMM_BRIDGE_ID, "nod %d: K-ID %d är bryggans", node, kid);
        CHECK(!seen[kid], "nod %d: K-ID %d används två gånger", node, kid);
        seen[kid] = true;
        CHECK(resq_node_for_comm_id(kid) == node, "nod %d: K-ID %d går inte tillbaka till noden", node, kid);
    }
    for (int kid = 1; kid <= 4; kid++) CHECK(resq_node_for_comm_id(kid) == 0, "K-ID %d (K:s kort) ska inte vara en resQ-nod", kid);
    CHECK(resq_node_for_comm_id(RESQ_COMM_BRIDGE_ID) == 0, "bryggan ska inte vara en resQ-nod");
    CHECK(RESQ_COMM_BRIDGE_ID == COMM_NODE_ID_MAX, "bryggan ska ha K-ID 32");
    CHECK(resq_comm_id_for_node(0) == 0 && resq_comm_id_for_node(RESQ_MAX_NODE + 1) == 0, "nod utanför intervallet ska ge K-ID 0");
    CHECK(RESQ_MSG_ALARM >= COMM_MSG_APP_FIRST && RESQ_MSG_ALARM <= COMM_MSG_APP_LAST, "RESQ_MSG_ALARM ska vara 1-127");
    CHECK(ALARM_PACKET_LEN <= COMM_MAX_DATA_LEN, "larmpaketet ska rymmas i K:s datafält");
    end_case("HT-COM-01", "K-ID för nod 1-18 och bryggan: inom 1-32, ingen krock med K:s 1-4");
}

static void test_mac_table() {
    begin_case();
    static const uint8_t K_MAC[4][6] = {           // K:s NOD_MAC ur libcomm.a 0.7.0
        {0xEC, 0xC9, 0xFF, 0xFD, 0x4C, 0x30},
        {0xEC, 0xC9, 0xFF, 0xFD, 0x51, 0x9C},
        {0xEC, 0xC9, 0xFF, 0xFE, 0x51, 0x90},
        {0xEC, 0xC9, 0xFF, 0xFE, 0xC9, 0x5C},
    };
    CHECK(comm_nodes_count() == COMM_NODE_ID_MAX, "count ska vara 32, var %d", comm_nodes_count());
    for (int i = 0; i < 4; i++) {
        uint8_t mac[6] = {0};
        CHECK(comm_nodes_mac_for_id((uint8_t)(i + 1), mac) && memcmp(mac, K_MAC[i], 6) == 0, "K:s MAC för K-ID %d ändrad eller borta", i + 1);
        CHECK(comm_nodes_id_for_mac(K_MAC[i]) == i + 1, "K:s MAC hittar inte K-ID %d", i + 1);
    }
    const uint8_t zero[6] = {0};
    CHECK(comm_nodes_id_for_mac(zero) == 0, "nollor (ej ifylld) får inte matcha något K-ID");
    CHECK(comm_nodes_id_for_mac(nullptr) == 0, "NULL ska ge 0");
    uint8_t dummy[6];
    CHECK(!comm_nodes_mac_for_id(0, dummy) && !comm_nodes_mac_for_id(33, dummy) && !comm_nodes_mac_for_id(255, dummy), "K-ID 0, 33 och 255 har ingen MAC");
    const uint8_t bc[6] = {0xFF, 0xFF, 0xFF, 0xFF, 0xFF, 0xFF};
    CHECK(memcmp(COMM_BROADCAST_MAC, bc, 6) == 0, "COMM_BROADCAST_MAC ska vara FF:FF:FF:FF:FF:FF");
    CHECK(comm_nodes_id_for_mac(bc) == 0, "broadcast-MAC får inte vara ett K-ID");
    int filled = 0;
    for (int a = 1; a <= COMM_NODE_ID_MAX; a++) {
        uint8_t ma[6];
        if (!comm_nodes_mac_for_id((uint8_t)a, ma)) continue;
        filled++;
        CHECK(comm_nodes_id_for_mac(ma) == a, "MAC för K-ID %d leder till ett annat K-ID (dubblett i nodes_mac.h?)", a);
        CHECK(a <= 4 || a == RESQ_COMM_BRIDGE_ID || resq_node_for_comm_id((uint8_t)a) != 0, "K-ID %d har MAC men är varken K:s, en nod eller bryggan", a);
    }
    printf("     MAC-tabellen: %d av 32 K-ID har MAC (K:s 4 + %d ifyllda av resQ:s 19)\n", filled, filled - 4);
    end_case("HT-COM-02", "MAC-tabellen: K:s fyra oförändrade, 32 platser, tomma rader matchar inget");
}

static void test_send(uint8_t cmd, const char *id, const char *title) {
    begin_case();
    CommRadio r;
    fresh(r, resq_comm_id_for_node(7));
    g_ms = 1000;
    if (cmd == CMD_ALERT) r.sendAlert(7); else r.sendCancel(7);
    CHECK(g_commSent.size() == 1, "första kopian ska skickas direkt, skickade %zu", g_commSent.size());
    for (int t = 0; t < 10; t++) { g_ms += 5; r.update(); }
    CHECK(g_commSent.size() == (size_t)CommRadio::REPEATS, "ska bli %d kopior, blev %zu", CommRadio::REPEATS, g_commSent.size());
    for (const FakeCommMsg &m : g_commSent) {
        CHECK(m.dest == COMM_NODE_BROADCAST, "ska skickas som broadcast, dest=%d", m.dest);
        CHECK(m.type == RESQ_MSG_ALARM, "fel meddelandetyp %d", m.type);
        CHECK(m.data.size() == ALARM_PACKET_LEN, "fel längd %zu", m.data.size());
        CHECK(m.data == g_commSent[0].data, "kopiorna ska vara samma paket");
    }
    AlarmCodec check(KEY);
    RadioMsg got;
    CHECK(check.decode(g_commSent[0].data.data(), (int)g_commSent[0].data.size(), got) && got.command == cmd && got.sender == 7,
          "paketet ska vara signerat med gruppnyckeln, kommando %d från nod 7", cmd);
    std::vector<RadioMsg> msgs;
    int n = drain(r, &msgs);
    CHECK(n == 1, "loopback: tre kopior ska ge ett meddelande (dubbletter kastas), gav %d", n);
    CHECK(n == 1 && msgs[0].command == cmd && msgs[0].sender == 7, "fel innehåll efter mottagning");
    CHECK(r.stats().sent == 3 && r.stats().accepted == 1 && r.stats().rejected == 2, "statistik: sent=%u accepted=%u rejected=%u",
          r.stats().sent, r.stats().accepted, r.stats().rejected);
    end_case(id, title);
}

static void test_nonce_never_zero() {
    begin_case();
    CommRadio r;
    fresh(r);
    g_randomQueue = {0};
    r.sendAlert(3);
    CHECK(!g_commSent.empty(), "inget skickades");
    if (!g_commSent.empty()) {
        AlarmPacket p;
        memcpy(&p, g_commSent[0].data.data(), sizeof p);
        CHECK(p.nonce != 0, "nonce får aldrig vara 0");
    }
    end_case("HT-COM-05", "nonce från esp_random blir aldrig 0");
}

static void test_bit_flips() {
    begin_case();
    std::vector<uint8_t> good = packet(CMD_ALERT, 9, 4242);
    int accepted = 0;
    for (size_t byte = 0; byte < good.size(); byte++) {
        for (int bit = 0; bit < 8; bit++) {
            CommRadio r;
            fresh(r);
            std::vector<uint8_t> bad = good;
            bad[byte] ^= (uint8_t)(1u << bit);
            fake_comm_inject(RESQ_COMM_BRIDGE_ID, RESQ_MSG_ALARM, bad.data(), (uint8_t)bad.size());
            r.update();
            RadioMsg m;
            bool got = r.poll(m);
            if (got) accepted++;
            CHECK(!got, "ändrad bit %d i byte %zu godkändes", bit, byte);
        }
    }
    CHECK(accepted == 0, "%d av 112 ändrade paket godkändes", accepted);
    CommRadio r;
    fresh(r);
    fake_comm_inject(RESQ_COMM_BRIDGE_ID, RESQ_MSG_ALARM, good.data(), (uint8_t)good.size());
    r.update();
    CHECK(drain(r) == 1, "det oförändrade paketet ska godkännas");
    end_case("HT-COM-06", "varje ändrad bit (14 byte x 8) avvisas, oförändrat paket godkänns");
}

static void test_duplicate() {
    begin_case();
    CommRadio r;
    fresh(r);
    std::vector<uint8_t> p = packet(CMD_ALERT, 12, 777);
    for (int i = 0; i < 3; i++) fake_comm_inject(5, RESQ_MSG_ALARM, p.data(), (uint8_t)p.size());
    r.update();
    CHECK(drain(r) == 1, "samma paket tre gånger ska ge ett meddelande");
    fake_comm_inject(RESQ_COMM_BRIDGE_ID, RESQ_MSG_ALARM, p.data(), (uint8_t)p.size());   // annan K-avsändare, samma paket
    r.update();
    CHECK(drain(r) == 0, "uppspelning via en annan K-nod ska avvisas");
    std::vector<uint8_t> p2 = packet(CMD_ALERT, 12, 778);
    fake_comm_inject(5, RESQ_MSG_ALARM, p2.data(), (uint8_t)p2.size());
    r.update();
    CHECK(drain(r) == 1, "nytt nonce från samma nod ska godkännas");
    end_case("HT-COM-07", "dubblett och uppspelning avvisas, nytt nonce godkänns");
}

static void test_type_and_length() {
    begin_case();
    CommRadio r;
    fresh(r);
    std::vector<uint8_t> p = packet(CMD_ALERT, 4, 99);
    const uint8_t wrongTypes[] = {1, RESQ_MSG_ALARM - 1, RESQ_MSG_ALARM + 1, 127};
    for (uint8_t t : wrongTypes) fake_comm_inject(5, t, p.data(), (uint8_t)p.size());
    r.update();
    CHECK(drain(r) == 0, "annan meddelandetyp ska avvisas");
    CHECK(r.stats().otherType == 4, "otherType=%u", r.stats().otherType);
    std::vector<uint8_t> longer = p;
    longer.push_back(0);
    fake_comm_inject(5, RESQ_MSG_ALARM, p.data(), 13);
    fake_comm_inject(5, RESQ_MSG_ALARM, longer.data(), (uint8_t)longer.size());
    fake_comm_inject(5, RESQ_MSG_ALARM, p.data(), 0);
    r.update();
    CHECK(drain(r) == 0, "fel längd (13, 15, 0) ska avvisas");
    CHECK(r.stats().badLength == 3, "badLength=%u", r.stats().badLength);
    std::vector<uint8_t> wrongKey = packet(CMD_ALERT, 4, 100, BAD_KEY);
    fake_comm_inject(5, RESQ_MSG_ALARM, wrongKey.data(), (uint8_t)wrongKey.size());
    std::vector<uint8_t> badCmd = p;
    badCmd[0] = 3;
    fake_comm_inject(5, RESQ_MSG_ALARM, badCmd.data(), (uint8_t)badCmd.size());
    r.update();
    CHECK(drain(r) == 0, "fel nyckel och okänt kommando ska avvisas");
    CHECK(r.stats().rejected == 2, "rejected=%u", r.stats().rejected);
    fake_comm_inject(5, RESQ_MSG_ALARM, p.data(), (uint8_t)p.size());
    r.update();
    CHECK(drain(r) == 1, "efter alla fel ska ett riktigt paket fortfarande gå fram");
    end_case("HT-COM-08", "fel typ, fel längd, fel nyckel och okänt kommando avvisas");
}

static void test_sender_from_packet() {
    begin_case();
    CommRadio r;
    fresh(r);
    struct { uint8_t src, sender; } cases[] = {{RESQ_COMM_BRIDGE_ID, 9}, {RESQ_COMM_BRIDGE_ID, 15}, {5, 12}, {4, 1}};
    uint32_t nonce = 5000;
    for (auto c : cases) {
        std::vector<uint8_t> p = packet(CMD_ALERT, c.sender, nonce++);
        fake_comm_inject(c.src, RESQ_MSG_ALARM, p.data(), (uint8_t)p.size());
        r.update();
        RadioMsg m;
        CHECK(r.poll(m) && m.sender == c.sender, "K-avsändare %d, nod %d i paketet: fel avsändare", c.src, c.sender);
    }
    end_case("HT-COM-09", "avsändaren tas ur det signerade paketet, inte ur K:s src_id (bryggan kan vara många noder)");
}

static void test_callbacks_from_update() {
    begin_case();
    CommRadio r;
    fresh(r);
    std::vector<uint8_t> p = packet(CMD_CANCEL, 2, 31337);
    fake_comm_inject(5, RESQ_MSG_ALARM, p.data(), (uint8_t)p.size());
    RadioMsg m;
    CHECK(!r.poll(m), "inget får levereras innan comm_update() har körts");
    int before = g_commUpdates;
    r.update();
    CHECK(g_commUpdates == before + 1, "CommRadio::update() ska anropa comm_update() en gång");
    CHECK(r.poll(m) && m.command == CMD_CANCEL && m.sender == 2, "efter comm_update() ska meddelandet finnas");
    CHECK(!g_commInCallback, "callbacken ska vara klar när comm_update() returnerar");
    end_case("HT-COM-10", "K:s callbacks körs bara inifrån comm_update() (ingen kritisk sektion behövs)");
}

static void test_status() {
    begin_case();
    CommRadio r;
    fresh(r);
    fake_comm_status(6, true);
    fake_comm_status(6, false);
    fake_comm_status(RESQ_COMM_BRIDGE_ID, true);
    r.update();
    CHECK(r.stats().linkUp == 2 && r.stats().linkDown == 1, "linkUp=%u linkDown=%u", r.stats().linkUp, r.stats().linkDown);
    end_case("HT-COM-11", "statuscallbacken (nod tappad/tillbaka) tas emot och loggas som EVT LINK");
}

static void test_send_error() {
    begin_case();
    CommRadio r;
    fresh(r);
    g_commSendResult = COMM_ERR_QUEUE_FULL;
    r.sendAlert(5);
    for (int t = 0; t < 10; t++) { g_ms += 5; r.update(); }
    CHECK(r.stats().sendErrors == 3 && r.stats().sent == 0, "sendErrors=%u sent=%u", r.stats().sendErrors, r.stats().sent);
    g_commSendResult = COMM_OK;
    r.sendAlert(5);
    CHECK(r.stats().sent == 1, "efter felet ska sändning fungera igen");
    // Många larm på en gång: platserna för kopior tar slut, men första kopian går alltid.
    fresh(r);
    for (int i = 0; i < 20; i++) r.sendAlert((uint8_t)(1 + i % 18));
    CHECK(g_commSent.size() == 20, "20 larm ska ge 20 första kopior, gav %zu", g_commSent.size());
    end_case("HT-COM-12", "fel från comm_send räknas och stoppar inte noden; full kö för kopior");
}

// NodeController med CommRadio jämförs med samma nod som får larmet via Serial (som simulatorn gör
// med sladdkopplade kort). Samma larm ska ge samma lampa och samma larmmängd.
static void feed_serial(NodeController &n, const std::string &text) {
    g_serialIn += text;
    for (int i = 0; i < 200 && !g_serialIn.empty(); i++) { g_ms += 10; n.update(); }
    for (int i = 0; i < 100; i++) { g_ms += 10; n.update(); }
}

static void test_same_as_wired() {
    begin_case();
    int pairs = 0;
    for (int rk = 0; rk < TOPO_N; rk++) {
        for (int sk = 0; sk < TOPO_N; sk++) {
            if (rk == sk) continue;
            uint8_t me = TOPO_ID[rk], src = TOPO_ID[sk];
            // via radio (K:s bibliotek, paketet signerat som av bryggan)
            CommRadio r;
            fresh(r, resq_comm_id_for_node(me));
            NodeController viaRadio;
            viaRadio.setRadio(&r);
            g_serialIn.clear();
            viaRadio.begin(me);
            for (int i = 0; i < 50; i++) { g_ms += 10; r.update(); viaRadio.update(); }
            std::vector<uint8_t> p = packet(CMD_ALERT, src, 10000u + (uint32_t)(rk * 100 + sk));
            fake_comm_inject(RESQ_COMM_BRIDGE_ID, RESQ_MSG_ALARM, p.data(), (uint8_t)p.size());
            for (int i = 0; i < 50; i++) { g_ms += 10; r.update(); viaRadio.update(); }
            // via Serial ("a<nod>", som sim/server.py skickar till sladdkopplade kort)
            NodeController viaWire;
            g_serialIn.clear();
            viaWire.begin(me);
            for (int i = 0; i < 50; i++) { g_ms += 10; viaWire.update(); }
            feed_serial(viaWire, "a" + std::to_string(src) + "\n");
            CHECK(viaRadio.alarms() == viaWire.alarms(), "nod %d, larm från %d: larmmängd radio %x != sladd %x", me, src, viaRadio.alarms(), viaWire.alarms());
            CHECK(viaRadio.signal() == viaWire.signal(), "nod %d, larm från %d: lampa radio %d != sladd %d", me, src, (int)viaRadio.signal(), (int)viaWire.signal());
            CHECK(viaRadio.getMode() == NodeMode::EVACUATION, "nod %d, larm från %d: ska vara EVACUATION", me, src);
            // avstängning via radio
            std::vector<uint8_t> c = packet(CMD_CANCEL, src, 20000u + (uint32_t)(rk * 100 + sk));
            fake_comm_inject(RESQ_COMM_BRIDGE_ID, RESQ_MSG_ALARM, c.data(), (uint8_t)c.size());
            for (int i = 0; i < 50; i++) { g_ms += 10; r.update(); viaRadio.update(); }
            CHECK(viaRadio.alarms() == 0, "nod %d: avstängning från %d via radio ska släcka larmet", me, src);
            pairs++;
        }
    }
    printf("     %d par (mottagare, larmande nod) jämförda\n", pairs);
    end_case("HT-COM-13", "larm via CommRadio ger samma larmmängd och lampa som larm via Serial (sladd)");
}

static std::vector<FakeCommMsg> alarmsSent() {   // bara larmpaketen: noden skickar också statusmeddelanden
    std::vector<FakeCommMsg> out;
    for (const FakeCommMsg &m : g_commSent) if (m.type == RESQ_MSG_ALARM) out.push_back(m);
    return out;
}

static void test_button_sends() {
    begin_case();
    CommRadio r;
    fresh(r, resq_comm_id_for_node(5));
    NodeController n;
    n.setRadio(&r);
    g_serialIn.clear();
    n.begin(5);
    for (int i = 0; i < 50; i++) { g_ms += 10; r.update(); n.update(); }
    g_commLoopback = false;
    n.onButtonPressed();
    for (int i = 0; i < 10; i++) { g_ms += 10; r.update(); n.update(); }
    std::vector<FakeCommMsg> sent = alarmsSent();
    CHECK(sent.size() == 3, "knapptryck ska ge tre kopior, gav %zu", sent.size());
    AlarmCodec dec(KEY);
    RadioMsg m;
    CHECK(!sent.empty() && dec.decode(sent[0].data.data(), (int)sent[0].data.size(), m) && m.command == CMD_ALERT && m.sender == 5,
          "knapptryck ska skicka ALERT från nod 5");
    size_t before = sent.size();
    for (int i = 0; i < 1100; i++) { g_ms += 10; r.update(); n.update(); }   // 11 s
    CHECK(alarmsSent().size() == before + 3, "REANNOUNCE efter 10 s ska ge tre nya kopior, gav %zu", alarmsSent().size() - before);
    end_case("HT-COM-14", "knappen skickar ALERT via comm_send (broadcast, typ RESQ_MSG_ALARM) och upprepar var 10:e sekund");
}

static void test_bridge_proto() {
    begin_case();
    std::vector<uint8_t> p = packet(CMD_ALERT, 9, 0xA1B2C3D4u);
    std::string hex;
    char tmp[3];
    for (uint8_t b : p) { snprintf(tmp, sizeof tmp, "%02X", b); hex += tmp; }
    uint8_t out[BRIDGE_PKT_LEN];
    CHECK(bridge_parse_tx(("TX " + hex).c_str(), out) == nullptr && memcmp(out, p.data(), 14) == 0, "giltig TX-rad");
    std::string lower = hex;
    for (char &c : lower) c = (char)tolower(c);
    CHECK(bridge_parse_tx(("TX " + lower + "\r").c_str(), out) == nullptr && memcmp(out, p.data(), 14) == 0, "små bokstäver och \\r");
    CHECK(bridge_parse_tx(("TX " + hex.substr(2)).c_str(), out) != nullptr, "26 hex ska avvisas");
    CHECK(bridge_parse_tx(("TX " + hex + "00").c_str(), out) != nullptr, "30 hex ska avvisas");
    CHECK(bridge_parse_tx(("TX " + hex.substr(0, 27) + "G").c_str(), out) != nullptr, "ogiltigt tecken ska avvisas");
    CHECK(bridge_parse_tx(("RX 5 " + hex).c_str(), out) != nullptr, "RX till bryggan ska avvisas");
    CHECK(bridge_parse_tx("", out) != nullptr && bridge_parse_tx(nullptr, out) != nullptr, "tom rad ska avvisas");
    char line[BRIDGE_LINE_MAX];
    CHECK(bridge_format_rx(13, p.data(), p.size(), line, sizeof line) && std::string(line) == "RX 13 " + hex, "RX-rad: %s", line);
    CHECK(!bridge_format_rx(13, p.data(), 13, line, sizeof line), "13 byte ska inte bli en RX-rad");
    CHECK(!bridge_format_rx(13, p.data(), 14, line, 10), "för liten buffert ska ge false");
    BridgeLineBuffer lb;
    std::string in = "TX " + hex + "\r\nh\n";
    std::vector<std::string> lines;
    for (char c : in) if (lb.push(c)) lines.push_back(lb.line());
    CHECK(lines.size() == 2 && lines[0] == "TX " + hex && lines[1] == "h", "radbuffert");
    BridgeLineBuffer lb2;
    bool overflow = false;
    for (int i = 0; i < 200; i++) lb2.push('A');
    if (lb2.push('\n')) overflow = lb2.overflowed();
    CHECK(overflow, "för lång rad ska markeras");
    end_case("HT-COM-15", "bryggans radprotokoll: TX tolkas, RX formateras, felaktiga rader avvisas");
}

static void test_hello() {
    begin_case();
    CommRadio r;
    fresh(r, resq_comm_id_for_node(10));
    g_commLoopback = false;
    for (int i = 0; i < 100; i++) { g_ms += 10; r.update(); }   // 1 s
    CHECK(g_commSent.empty(), "utan enableHello ska inget skickas, gav %zu", g_commSent.size());
    r.enableHello(10);
    r.update();
    CHECK(g_commSent.size() == 1, "enableHello ska ge en HELLO direkt, gav %zu", g_commSent.size());
    CHECK(!g_commSent.empty() && g_commSent[0].dest == COMM_NODE_BROADCAST && g_commSent[0].type == RESQ_MSG_HELLO
          && g_commSent[0].data.size() == 1 && g_commSent[0].data[0] == 10, "HELLO: broadcast, typ RESQ_MSG_HELLO, 1 byte = nod 10");
    for (int i = 0; i < 1000; i++) { g_ms += 10; r.update(); }  // 10 s
    CHECK(g_commSent.size() == 6, "en HELLO var 2:a sekund: 1 + 5 på 10 s, gav %zu", g_commSent.size());
    CHECK(r.stats().helloSent == 6, "helloSent=%u", r.stats().helloSent);
    fake_comm_inject(5, RESQ_MSG_HELLO, g_commSent[0].data.data(), 1);
    r.update();
    CHECK(drain(r) == 0 && r.stats().helloRx == 1 && r.stats().otherType == 0, "HELLO från en annan nod ska inte bli ett larm");
    char line[BRIDGE_LINE_MAX];
    CHECK(bridge_format_hello(14, line, sizeof line) && std::string(line) == "HELLO 14", "bryggans rad: %s", line);
    CHECK(!bridge_format_hello(14, line, 6), "för liten buffert ska ge false");
    uint8_t active = 1, cnt[2] = {0x2C, 0x01};
    CHECK(bridge_format_status(11, RESQ_MSG_NODE_STATUS, &active, 1, line, sizeof line) && std::string(line) == "STATUS 11 3 01",
          "STATUS-rad för NODE_STATUS: %s", line);
    CHECK(bridge_format_status(12, RESQ_MSG_PASSAGE_STATUS, cnt, 2, line, sizeof line) && std::string(line) == "STATUS 12 4 2C01",
          "STATUS-rad för PASSAGE_STATUS: %s", line);
    CHECK(!bridge_format_status(11, 3, &active, 0, line, sizeof line), "tom data ska ge false");
    CHECK(!bridge_format_status(11, 3, &active, 1, line, 12), "för liten buffert ska ge false");
    end_case("HT-COM-29", "enableHello: HELLO (1 byte, nodnumret) som broadcast varannan sekund, bryggan skriver HELLO <K-ID> och STATUS <K-ID> <typ> <hex>");
}

static void test_peers() {
    begin_case();
    CommRadio r;
    fresh(r, resq_comm_id_for_node(7));
    r.enableHello(7);
    g_commLoopback = true;                                      // egen HELLO kommer tillbaka: ska ignoreras
    std::vector<IRadio::PeerEvent> ev;
    auto pump = [&](uint32_t ms) {
        for (uint32_t t = 0; t < ms; t += 10) {
            g_ms += 10;
            r.update();
            IRadio::PeerEvent e;
            while (r.pollPeer(e)) ev.push_back(e);
        }
    };
    const uint8_t n10 = 10, n8 = 8;
    pump(3000);
    CHECK(ev.empty(), "egen HELLO ska inte ge någon händelse, gav %zu", ev.size());
    g_commLoopback = false;
    for (int i = 0; i < 3; i++) {                               // nod 10 hörs i 6 s
        fake_comm_inject(resq_comm_id_for_node(10), RESQ_MSG_HELLO, &n10, 1);
        pump(2000);
    }
    CHECK(ev.size() == 1 && ev[0].node == 10 && ev[0].alive, "första HELLO från nod 10 ska ge en händelse (hörs)");
    pump(4000);                                                 // 6 s sedan sista HELLO
    CHECK(ev.size() == 1, "under 7 s tystnad ska inget hända");
    pump(1500);
    CHECK(ev.size() == 2 && ev[1].node == 10 && !ev[1].alive, "efter 7 s tystnad ska nod 10 vara tappad");
    pump(20000);
    CHECK(ev.size() == 2, "en tappad nod ska bara rapporteras en gång");
    fake_comm_inject(resq_comm_id_for_node(10), RESQ_MSG_HELLO, &n10, 1);
    pump(100);
    CHECK(ev.size() == 3 && ev[2].alive, "nod 10 hörs igen");
    fake_comm_status(resq_comm_id_for_node(10), false);         // K:s keep-alive: borta
    pump(100);
    CHECK(ev.size() == 4 && !ev[3].alive, "K:s LINK down ska ge tappad direkt");
    fake_comm_status(resq_comm_id_for_node(8), false);          // nod 8 har aldrig hörts
    fake_comm_status(3, false);                                 // K:s kort
    pump(100);
    CHECK(ev.size() == 4, "en nod som aldrig hörts, och K:s kort, ska inte bli tappade");
    fake_comm_status(resq_comm_id_for_node(8), true);           // K:s LINK up räknas också som hörd
    pump(100);
    CHECK(ev.size() == 5 && ev[4].node == 8 && ev[4].alive, "K:s LINK up ska ge hörs");
    fake_comm_inject(resq_comm_id_for_node(8), RESQ_MSG_HELLO, &n8, 2);   // fel längd
    pump(100);
    CHECK(r.stats().otherType == 1, "HELLO med fel längd ska räknas som annan typ");
    CHECK(r.stats().peerLost == 2, "peerLost=%u", r.stats().peerLost);
    end_case("HT-COM-30", "tappade noder: hörs (HELLO/LINK up), tappad efter 7 s tystnad eller LINK down, bara en gång, egen nod och K:s kort ignoreras");
}

// Statusmeddelanden (node_messaging.*): broadcast + server, vid ändring och var 30:e sekund, nytt försök
// efter 1 s om comm_send svarar fel. Mottagna lagras per nod, K:s kort och bryggan ignoreras.
static bool lastTwo(uint8_t type, std::vector<uint8_t> data) {
    size_t n = g_commSent.size();
    if (n < 2) return false;
    const FakeCommMsg &a = g_commSent[n - 2], &b = g_commSent[n - 1];
    return a.type == type && b.type == type && a.data == data && b.data == data
        && a.dest == COMM_NODE_BROADCAST && b.dest == COMM_NODE_SERVER;
}

static void test_status_messages() {
    begin_case();
    CommRadio r;
    fresh(r, resq_comm_id_for_node(5));
    g_commLoopback = false;
    r.setStatusRxCallback(NodeMessaging::onMessageReceived);
    NodeMessaging msg;
    msg.setRadio(&r);

    // Som loop(): anropa igen efter 25 ms, så att broadcast och server hinner gå med SEND_GAP_MS emellan.
    auto node  = [&](bool e)          { msg.updateNodeStatus(e, g_ms);  g_ms += 25; msg.updateNodeStatus(e, g_ms); };
    auto empty = [&](bool rdy, bool p) { msg.updateEmptyStatus(rdy, p, g_ms); g_ms += 25; msg.updateEmptyStatus(rdy, p, g_ms); };
    auto pass  = [&](int32_t n)        { msg.updatePassageStatus(n, g_ms); g_ms += 25; msg.updatePassageStatus(n, g_ms); };

    msg.updateNodeStatus(false, g_ms);
    CHECK(g_commSent.size() == 1, "bara en sändning i samma millisekund, gav %zu", g_commSent.size());
    g_ms += NodeMessaging::SEND_GAP_MS - 1; msg.updateNodeStatus(false, g_ms);
    CHECK(g_commSent.size() == 1, "nästa sändning först efter %u ms", (unsigned)NodeMessaging::SEND_GAP_MS);
    g_ms += 1; msg.updateNodeStatus(false, g_ms);
    CHECK(g_commSent.size() == 2 && lastTwo(RESQ_MSG_NODE_STATUS, {1}), "NODE_STATUS aktiv: broadcast + server, gav %zu", g_commSent.size());
    g_ms += 100; node(false);
    CHECK(g_commSent.size() == 2, "utan ändring ska inget skickas, gav %zu", g_commSent.size());
    g_ms += 100; node(true);
    CHECK(g_commSent.size() == 4 && lastTwo(RESQ_MSG_NODE_STATUS, {0}), "ändring till fel ska skickas direkt");
    g_ms += 29000; node(true);
    CHECK(g_commSent.size() == 4, "före 30 s ska inget skickas");
    g_ms += 1000; node(true);
    CHECK(g_commSent.size() == 6 && lastTwo(RESQ_MSG_NODE_STATUS, {0}), "efter 30 s ska samma status skickas igen");

    g_ms += 25; empty(false, true);
    CHECK(g_commSent.size() == 8 && lastTwo(RESQ_MSG_EMPTY_STATUS, {0}), "EMPTY_STATUS: sensorn inte redo = 0");
    g_commSendResult = COMM_ERR_QUEUE_FULL;
    g_ms += 100; empty(true, true);
    CHECK(g_commSent.size() == 8 && r.stats().sendErrors == 2, "misslyckad sändning räknas som fel, fel %u", (unsigned)r.stats().sendErrors);
    g_commSendResult = COMM_OK;
    g_ms += 500; empty(true, true);
    CHECK(g_commSent.size() == 8, "nytt försök först efter 1 s");
    g_ms += 500; empty(true, true);
    CHECK(g_commSent.size() == 10 && lastTwo(RESQ_MSG_EMPTY_STATUS, {2}), "ändringen ska inte tappas när sändningen misslyckas");

    g_ms += 25; pass(300);
    CHECK(g_commSent.size() == 12 && lastTwo(RESQ_MSG_PASSAGE_STATUS, {0x2C, 0x01}), "PASSAGE_STATUS 300 = 2C 01");
    g_ms += 100; pass(-4);
    CHECK(lastTwo(RESQ_MSG_PASSAGE_STATUS, {0, 0}), "negativt antal skickas som 0");

    uint8_t err = 0, occ = 2, bad = 7, cnt[2] = {0x10, 0x00};
    fake_comm_inject(resq_comm_id_for_node(9), RESQ_MSG_NODE_STATUS, &err, 1);
    fake_comm_inject(resq_comm_id_for_node(9), RESQ_MSG_EMPTY_STATUS, &occ, 1);
    fake_comm_inject(resq_comm_id_for_node(9), RESQ_MSG_PASSAGE_STATUS, cnt, 2);
    fake_comm_inject(resq_comm_id_for_node(11), RESQ_MSG_EMPTY_STATUS, &bad, 1);   // ogiltigt värde
    fake_comm_inject(resq_comm_id_for_node(12), RESQ_MSG_PASSAGE_STATUS, cnt, 1);  // fel längd
    fake_comm_inject(3, RESQ_MSG_NODE_STATUS, &err, 1);                            // K:s kort
    fake_comm_inject(RESQ_COMM_BRIDGE_ID, RESQ_MSG_NODE_STATUS, &err, 1);          // bryggan
    r.update();
    const NodeMessaging::RemoteNodeStatus *n9 = NodeMessaging::remote(9);
    CHECK(n9 && n9->hasNodeStatus && n9->nodeStatus == 0, "nod 9: NODE_STATUS fel");
    CHECK(n9 && n9->hasEmptyStatus && n9->emptyStatus == 2, "nod 9: EMPTY_STATUS upptaget");
    CHECK(n9 && n9->hasPassageStatus && n9->passageCount == 16, "nod 9: PASSAGE_STATUS 16");
    CHECK(!NodeMessaging::remote(11)->hasEmptyStatus, "ogiltigt värde ska ignoreras");
    CHECK(!NodeMessaging::remote(12)->hasPassageStatus, "fel längd ska ignoreras");
    CHECK(NodeMessaging::remote(0) == nullptr && NodeMessaging::remote(RESQ_MAX_NODE + 1) == nullptr, "nodnummer utanför tabellen");
    CHECK(r.stats().statusRx == 7, "7 statusmeddelanden ska skickas vidare, gav %u", (unsigned)r.stats().statusRx);
    RadioMsg m;
    CHECK(!r.poll(m) && r.stats().otherType == 0, "statusmeddelanden ska inte bli larm eller räknas som annan typ");
    end_case("HT-COM-32", "statusmeddelanden: broadcast + server vid ändring och var 30:e sekund, 20 ms mellan sändningar, nytt försök efter fel, mottagning per nod");
}

int main() {
    test_ids();
    test_mac_table();
    test_send(CMD_ALERT, "HT-COM-03", "sendAlert: broadcast via comm_send, typ RESQ_MSG_ALARM, 14 byte, 3 kopior, tas emot en gång");
    test_send(CMD_CANCEL, "HT-COM-04", "sendCancel: samma väg som sendAlert");
    test_nonce_never_zero();
    test_bit_flips();
    test_duplicate();
    test_type_and_length();
    test_sender_from_packet();
    test_callbacks_from_update();
    test_status();
    test_send_error();
    test_same_as_wired();
    test_button_sends();
    test_bridge_proto();
    test_hello();
    test_peers();
    test_status_messages();
    printf("RESULT comm_test %s %d testfall (%d fel), %d kontroller, %d fel\n", fails ? "FAIL" : "PASS", casesRun, casesFailed, checks, fails);
    return fails ? 1 : 0;
}
