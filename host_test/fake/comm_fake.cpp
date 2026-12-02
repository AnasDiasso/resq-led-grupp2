// Låtsas-version av Grupp K:s bibliotek (se comm_fake.h). Ingen radio, bara köer.
#include "comm_fake.h"
#include <deque>

std::vector<FakeCommMsg> g_commSent;
bool g_commLoopback = true;
int  g_commSendResult = COMM_OK;
int  g_commUpdates = 0;
bool g_commInCallback = false;
std::vector<uint32_t> g_randomQueue;

static uint8_t myId = 0;
static bool started = false;
static comm_rx_cb_t rxCb = nullptr;
static comm_status_cb_t statusCb = nullptr;
static std::deque<FakeCommMsg> air;                       // väntar på comm_update()
static std::deque<std::pair<uint8_t, bool>> statusQueue;
static uint32_t randomCounter = 0x12345678u;

void fake_comm_reset() {
    g_commSent.clear();
    g_commLoopback = true;
    g_commSendResult = COMM_OK;
    g_commUpdates = 0;
    g_commInCallback = false;
    g_randomQueue.clear();
    air.clear();
    statusQueue.clear();
    myId = 0;
    started = false;
    rxCb = nullptr;
    statusCb = nullptr;
}

uint8_t fake_comm_my_id() { return myId; }

void fake_comm_inject(uint8_t src, uint8_t type, const uint8_t *data, uint8_t len) {
    FakeCommMsg m{src, COMM_NODE_BROADCAST, type, std::vector<uint8_t>(data, data + len)};
    air.push_back(m);
}

void fake_comm_status(uint8_t node, bool alive) { statusQueue.push_back({node, alive}); }

extern "C" {

uint32_t esp_random(void) {
    if (!g_randomQueue.empty()) {
        uint32_t v = g_randomQueue.front();
        g_randomQueue.erase(g_randomQueue.begin());
        return v;
    }
    randomCounter = randomCounter * 1664525u + 1013904223u;
    return randomCounter;
}

int comm_init(uint8_t id) {
    if (id < COMM_NODE_ID_MIN || id > COMM_NODE_ID_MAX) return COMM_ERR_INVALID_ARG;
    myId = id;
    started = true;
    return COMM_OK;
}

int comm_send(uint8_t dest, uint8_t type, const uint8_t *data, uint8_t len) {
    if (!started) return COMM_ERR_INIT;
    if (type < COMM_MSG_APP_FIRST || type > COMM_MSG_APP_LAST) return COMM_ERR_INVALID_ARG;
    if (len > COMM_MAX_DATA_LEN || (len > 0 && data == nullptr)) return COMM_ERR_INVALID_ARG;
    if (dest == myId) return COMM_ERR_INVALID_ARG;
    if (g_commSendResult != COMM_OK) return g_commSendResult;
    FakeCommMsg m{myId, dest, type, std::vector<uint8_t>(data, data + len)};
    g_commSent.push_back(m);
    if (g_commLoopback) air.push_back(m);
    return COMM_OK;
}

void comm_register_rx_callback(comm_rx_cb_t cb) { rxCb = cb; }
void comm_register_status_callback(comm_status_cb_t cb) { statusCb = cb; }

void comm_get_stats(uint32_t *sent, uint32_t *acked, uint32_t *failed) {
    if (sent) *sent = 0;            // broadcast räknas inte i K:s statistik
    if (acked) *acked = 0;
    if (failed) *failed = 0;
}

void comm_update(void) {
    g_commUpdates++;
    if (!started) return;
    g_commInCallback = true;
    while (!statusQueue.empty()) {
        auto s = statusQueue.front();
        statusQueue.pop_front();
        if (statusCb) statusCb(s.first, s.second);
    }
    while (!air.empty()) {
        FakeCommMsg m = air.front();
        air.pop_front();
        if (rxCb) rxCb(m.src, m.type, m.data.data(), (uint8_t)m.data.size());
    }
    g_commInCallback = false;
}

}  // extern "C"
