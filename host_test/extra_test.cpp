// Extra datortester för lampor och servo (HT-LED-xx). Skriver en RESULT-rad per testfall, som comm_test.
#include <cstdio>
#include <deque>
#include <vector>
#include "Arduino.h"
#include "led_guidance.h"
#include "node_controller.h"
#include "route.h"
#include "topology.h"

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

// ---- Liten värld med 18 noder och en låtsasradio (som i sim_test.cpp) ------------------------------
static const uint8_t KEY[16] = {1,2,3,4,5,6,7,8,9,10,11,12,13,14,15,16};
struct Net;
struct FakeRadio : IRadio {
    Net *net;
    AlarmCodec codec;
    std::deque<std::vector<uint8_t>> inbox;
    uint32_t nonce = 1;
    FakeRadio(Net *n) : net(n), codec(KEY) {}
    void sendAlert(uint8_t s) override;
    void sendCancel(uint8_t s) override;
    bool poll(RadioMsg &out) override {
        while (!inbox.empty()) {
            std::vector<uint8_t> p = inbox.front();
            inbox.pop_front();
            if (codec.decode(p.data(), (int)p.size(), out)) return true;
        }
        return false;
    }
};
struct Net {
    std::vector<FakeRadio *> radios;
    void broadcast(FakeRadio *from, const AlarmPacket &p) {
        std::vector<uint8_t> b((const uint8_t *)&p, (const uint8_t *)&p + sizeof p);
        for (FakeRadio *r : radios) if (r != from) r->inbox.push_back(b);
    }
};
static uint32_t g_nonce = 1000;
void FakeRadio::sendAlert(uint8_t s)  { AlarmPacket p; codec.encode(CMD_ALERT, s, g_nonce++, p);  net->broadcast(this, p); }
void FakeRadio::sendCancel(uint8_t s) { AlarmPacket p; codec.encode(CMD_CANCEL, s, g_nonce++, p); net->broadcast(this, p); }

struct World {
    Net net;
    std::vector<NodeController *> nodes;
    World() {
        for (int k = 0; k < TOPO_N; k++) {
            FakeRadio *r = new FakeRadio(&net);
            NodeController *n = new NodeController();
            n->setRadio(r);
            n->begin(TOPO_ID[k]);
            net.radios.push_back(r);
            nodes.push_back(n);
        }
    }
    void run(uint32_t ms) { for (uint32_t t = 0; t < ms; t += 10) { g_ms += 10; for (NodeController *n : nodes) n->update(); } }
    NodeController *node(int id) { return nodes[topoIndexOfId((uint8_t)id)]; }
};

// Förväntad servo för en signal (samma regel som led_guidance.cpp): vänster 500, höger 2500, annars mitten.
static uint16_t expectedUs(LedSignal s) {
    switch (s) {
        case LedSignal::LEFT: case LedSignal::YELLOW: return 500;
        case LedSignal::RIGHT: case LedSignal::GREEN: return 2500;
        default: return 1500;
    }
}

static const char *name(LedSignal s) {
    switch (s) {
        case LedSignal::CROSS: return "CROSS"; case LedSignal::LEFT: return "LEFT"; case LedSignal::RIGHT: return "RIGHT";
        case LedSignal::GREEN: return "GREEN"; case LedSignal::YELLOW: return "YELLOW"; default: return "OFF";
    }
}

// ---------------------------------------------------------------------------------------------------------
static void test_servo_pulses() {
    begin_case();
    LedGuidance g;
    g.begin();
    CHECK(g.servoUs() == 0, "före enableServo ska servoUs vara 0");
    g.enableServo(true);
    CHECK(g.servoUs() == 1500, "startläget ska vara 1500 µs, var %u", g.servoUs());
    struct { LedSignal s; uint16_t us; int pin; } cases[] = {
        {LedSignal::LEFT, 500, 23}, {LedSignal::RIGHT, 2500, 22}, {LedSignal::CROSS, 1500, 2}, {LedSignal::OFF, 1500, -1},
        {LedSignal::GREEN, 2500, 23}, {LedSignal::YELLOW, 500, 22},
    };
    for (auto c : cases) {
        g.setSignal(c.s);
        CHECK(g.servoUs() == c.us, "%s ska ge %u µs, gav %u", name(c.s), c.us, g.servoUs());
        for (int p : {2, 22, 23}) {   // lysdioderna styrs som förut även med servo
            CHECK(g_pin[p] == (p == c.pin ? HIGH : LOW), "%s: GPIO%d ska vara %s", name(c.s), p, p == c.pin ? "HIGH" : "LOW");
        }
    }
    g.setSignal(LedSignal::LEFT);
    g.enableServo(false);
    CHECK(g.servoUs() == 0, "avstängd servo ska ge 0");
    g.setSignal(LedSignal::RIGHT);
    CHECK(g.servoUs() == 0, "avstängd servo ska ge 0 även efter setSignal");
    g.enableServo(true);
    CHECK(g.servoUs() == 2500, "påslagen igen ska följa aktuell signal (RIGHT = 2500), var %u", g.servoUs());

    LedGuidance plain;   // nod utan servo
    plain.begin();
    plain.enableServo(false);
    for (auto c : cases) {
        plain.setSignal(c.s);
        CHECK(plain.servoUs() == 0, "utan servo ska %s ge 0, gav %u", name(c.s), plain.servoUs());
    }
    CHECK(1500UL * 65536UL / 20000UL == 4915, "duty för 1500 µs ska vara 4915");
    end_case("HT-LED-28", "servo: LEFT 500, RIGHT 2500, CROSS/OFF 1500, start 1500, utan servo 0, lysdioderna oförändrade");
}

static void test_servo_in_world() {
    begin_case();
    for (int id = 1; id <= 18; id++) {
        CHECK(NodeController::hasServo((uint8_t)id) == (id == 7 || id == 10 || id == 12), "hasServo(%d)", id);
    }
    {   // larm på nod 3 (som uppgiften beskriver)
        World w;
        w.run(100);
        w.node(3)->onButtonPressed();
        w.run(300);
        NodeController *n7 = w.node(7);
        LedSignal s7 = n7->signal();
        bool ok7 = (s7 == LedSignal::LEFT && n7->servoUs() == 500) || (s7 == LedSignal::RIGHT && n7->servoUs() == 2500) ||
                   (s7 == LedSignal::YELLOW && n7->servoUs() == 500) || (s7 == LedSignal::GREEN && n7->servoUs() == 2500);
        CHECK(ok7, "larm 3: nod 7 visar %s med servo %u µs", name(s7), n7->servoUs());
        printf("     larm 3: nod 7 visar %s, servo %u µs\n", name(s7), n7->servoUs());
        CHECK(w.node(5)->servoUs() == 0, "nod 5 ska inte ha servo, servoUs = %u", w.node(5)->servoUs());
    }
    int combos = 0;
    for (int k = 0; k < TOPO_N; k++) {   // varje enskilt larm: servo följer lampan på 7, 10, 12, och är 0 på övriga
        World w;
        w.run(100);
        w.nodes[k]->onButtonPressed();
        w.run(300);
        for (int j = 0; j < TOPO_N; j++) {
            NodeController *n = w.nodes[j];
            int id = TOPO_ID[j];
            if (NodeController::hasServo((uint8_t)id)) {
                CHECK(n->servoUs() == expectedUs(n->signal()), "larm %d: nod %d visar %s men servo %u", TOPO_ID[k], id, name(n->signal()), n->servoUs());
            } else {
                CHECK(n->servoUs() == 0, "larm %d: nod %d (utan servo) har servo %u", TOPO_ID[k], id, n->servoUs());
            }
        }
        combos++;
    }
    printf("     %d larm x 18 noder kontrollerade\n", combos);
    end_case("HT-LED-29", "18 noder: servon på 7, 10, 12 följer vägvalet, övriga noder har ingen servo");
}

int main() {
    test_servo_pulses();
    test_servo_in_world();
    printf("RESULT extra_test %s %d testfall (%d fel), %d kontroller, %d fel\n", fails ? "FAIL" : "PASS", casesRun, casesFailed, checks, fails);
    return fails ? 1 : 0;
}
