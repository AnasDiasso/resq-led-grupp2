#include <Arduino.h>
#include "comm_api.h"
#include "radio_comm.h"

#ifdef ARDUINO_ARCH_ESP32
#include <esp_random.h>
#else
extern "C" uint32_t esp_random(void);   // datortester: host_test/fake/comm_fake.cpp
#endif

static const uint8_t ZERO_KEY[16] = {0};
static CommRadio *instance = nullptr;   // K:s callbacks är vanliga C-funktioner utan kontext

static void onCommRx(uint8_t src, uint8_t type, const uint8_t *data, uint8_t len) {
    if (instance) instance->handleReceive(src, type, data, len);
}

static void onCommStatus(uint8_t id, bool alive) {
    if (instance) instance->handleStatus(id, alive);
}

static bool timeReached(uint32_t now, uint32_t target) { return (int32_t)(now - target) >= 0; }

CommRadio::CommRadio() : codec(ZERO_KEY) {}

void CommRadio::begin(const uint8_t *groupKey) {
    codec = AlarmCodec(groupKey);
    instance = this;
    comm_register_rx_callback(onCommRx);
    comm_register_status_callback(onCommStatus);
}

void CommRadio::update() {
    comm_update();                                   // callbacks (onCommRx/onCommStatus) körs härifrån
    uint32_t now = millis();
    for (Pending &p : pending) {
        if (p.left > 0 && timeReached(now, p.due)) {
            transmit(p.pkt);
            p.left--;
            p.due = now + REPEAT_GAP_MS;
        }
    }
    for (uint8_t n = 1; n <= RESQ_MAX_NODE; n++) {   // tystnad: tappad
        if (peerAlive[n] && timeReached(now, peerSeen[n] + PEER_TIMEOUT_MS)) peerGone(n);
    }
    if (helloNode != 0 && timeReached(now, helloDue)) {
        helloDue = now + RESQ_HELLO_MS;
        if (comm_send(COMM_NODE_BROADCAST, RESQ_MSG_HELLO, &helloNode, 1) == COMM_OK) st.helloSent++;
        else st.sendErrors++;
    }
}

void CommRadio::enableHello(uint8_t node) {
    helloNode = node;
    helloDue = millis();                             // första gången vid nästa update()
}

void CommRadio::transmit(const AlarmPacket &pkt) {
    int rc = comm_send(COMM_NODE_BROADCAST, RESQ_MSG_ALARM, (const uint8_t *)&pkt, (uint8_t)sizeof(pkt));
    if (rc == COMM_OK) st.sent++;
    else st.sendErrors++;
}

void CommRadio::sendCommand(uint8_t command, uint8_t sender) {
    uint32_t nonce = esp_random();
    if (nonce == 0) nonce = 1;                       // 0 betyder "tom plats" i AlarmCodecs historik
    AlarmPacket pkt;
    if (!codec.encode(command, sender, nonce, pkt)) {
        Serial.println("Kunde inte signera paketet, skickar inte.");
        return;
    }
    transmit(pkt);                                   // första kopian direkt
    for (Pending &p : pending) {                     // resten från update(), utan delay()
        if (p.left == 0) {
            p.pkt = pkt;
            p.left = REPEATS - 1;
            p.due = millis() + REPEAT_GAP_MS;
            return;
        }
    }
    // Alla platser upptagna: bara en kopia. NodeController upprepar ändå larmet var 10:e sekund.
}

bool CommRadio::sendStatus(uint8_t msgType, const uint8_t *data, uint8_t len, bool toServer) {
    int rc = comm_send(toServer ? COMM_NODE_SERVER : COMM_NODE_BROADCAST, msgType, data, len);
    if (rc == COMM_OK) st.statusSent++;
    else st.sendErrors++;
    return rc == COMM_OK;
}

void CommRadio::sendAlert(uint8_t sender)  { sendCommand(CMD_ALERT, sender); }
void CommRadio::sendCancel(uint8_t sender) { sendCommand(CMD_CANCEL, sender); }

void CommRadio::handleReceive(uint8_t srcId, uint8_t msgType, const uint8_t *data, uint8_t len) {
    if (msgType == RESQ_MSG_HELLO && len == 1) {     // "jag lever": avsändaren enligt K (MAC-tabellen)
        st.helloRx++;
        uint8_t node = resq_node_for_comm_id(srcId);
        if (node != 0 && node != helloNode) peerHeard(node, millis());
        return;
    }
    if (msgType == RESQ_MSG_EMPTY_STATUS || msgType == RESQ_MSG_NODE_STATUS || msgType == RESQ_MSG_PASSAGE_STATUS) {
        st.statusRx++;
        if (statusRx) statusRx(srcId, msgType, data, len);
        return;
    }
    // Larmpaket: avsändaren står i det signerade paketet, inte i K:s srcId
    if (msgType != RESQ_MSG_ALARM) { st.otherType++; return; }
    if (data == nullptr || len != ALARM_PACKET_LEN) { st.badLength++; return; }
    RadioMsg m;
    if (!codec.decode(data, len, m)) { st.rejected++; return; }   // kommando, HMAC, dubblett
    int next = (head + 1) % INBOX;
    if (next == tail) { st.inboxFull++; return; }
    inbox[head] = m;
    head = next;
    st.accepted++;
}

bool CommRadio::poll(RadioMsg &out) {
    if (tail == head) return false;
    out = inbox[tail];
    tail = (tail + 1) % INBOX;
    return true;
}

void CommRadio::pushPeer(uint8_t node, bool alive) {
    int next = (peerHead + 1) % PEER_EVENTS;
    if (next == peerTail) peerTail = (peerTail + 1) % PEER_EVENTS;   // full: släng den äldsta
    peerEv[peerHead] = PeerEvent{node, alive};
    peerHead = next;
}

void CommRadio::peerHeard(uint8_t node, uint32_t now) {
    peerSeen[node] = now;
    if (!peerAlive[node]) {
        peerAlive[node] = true;
        pushPeer(node, true);
    }
}

void CommRadio::peerGone(uint8_t node) {
    if (!peerAlive[node]) return;                    // bara noder som har hörts kan tappas
    peerAlive[node] = false;
    st.peerLost++;
    pushPeer(node, false);
}

bool CommRadio::pollPeer(PeerEvent &out) {
    if (peerTail == peerHead) return false;
    out = peerEv[peerTail];
    peerTail = (peerTail + 1) % PEER_EVENTS;
    return true;
}

void CommRadio::handleStatus(uint8_t commId, bool alive) {
    if (alive) st.linkUp++;
    else st.linkDown++;
    uint8_t node = resq_node_for_comm_id(commId);
    if (node != 0 && node != helloNode) {
        if (alive) peerHeard(node, millis());
        else peerGone(node);
    }
    // EVT LINK <K-ID> up|down. Det är K-ID (adressen i K:s nät), inte nodnumret: K:s kort 1-4 skulle
    // annars krocka med våra noder 1-4. Vår nod = K-ID - 4 (comm_ids.h).
    Serial.print("EVT LINK ");
    Serial.print((int)commId);
    Serial.println(alive ? " up" : " down");
}
