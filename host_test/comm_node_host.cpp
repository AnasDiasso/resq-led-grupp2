// En nod som datorprogram med CommRadio ovanpå låtsas-K (comm_fake.cpp), för test av hela vägen
// simulator -> brygga -> radio -> nod utan hårdvara (sim/test_bridge.py).
//   comm_node_host <nod-id>
// stdin:  "AIR <K-ID> <28 hex>"  ett paket i luften från en annan K-nod (levereras via comm_update)
//         allt annat             Serial-kommandon till NodeController (h, b, s ...), som node_host
// stdout: "AIR <28 hex>"         ett paket som noden skickade med comm_send (broadcast)
//         allt annat             nodens Serial-utskrift (EVT ...)
#include <cstdio>
#include <cstdlib>
#include <ctime>
#include <string>
#include <poll.h>
#include <unistd.h>
#include "Arduino.h"
#include "comm_fake.h"
#include "comm_ids.h"
#include "node_controller.h"
#include "radio_comm.h"

static bool hexToBytes(const std::string &hex, std::vector<uint8_t> &out) {
    if (hex.size() % 2) return false;
    out.clear();
    for (size_t i = 0; i < hex.size(); i += 2) {
        char *end = nullptr;
        std::string b = hex.substr(i, 2);
        long v = strtol(b.c_str(), &end, 16);
        if (*end) return false;
        out.push_back((uint8_t)v);
    }
    return true;
}

// Läser stdin själv (fake_arduino.cpp läser inte stdin), så att en halv rad aldrig når NodeController.
// Hela "AIR ..."-rader går till luften, övriga rader till Serial.
static std::string stdinBuf;
static void readStdin() {
    pollfd p = {0, POLLIN, 0};
    while (poll(&p, 1, 0) > 0 && (p.revents & POLLIN)) {
        char buf[256];
        ssize_t n = ::read(0, buf, sizeof buf);
        if (n <= 0) exit(0);                                  // stdin stängd: testet är klart
        stdinBuf.append(buf, (size_t)n);
        p.revents = 0;
    }
    size_t nl;
    while ((nl = stdinBuf.find('\n')) != std::string::npos) {
        std::string line = stdinBuf.substr(0, nl);
        stdinBuf.erase(0, nl + 1);
        char hex[64] = {0};
        unsigned kid = 0;
        std::vector<uint8_t> data;
        if (line.compare(0, 4, "AIR ") == 0) {
            if (sscanf(line.c_str(), "AIR %u %63s", &kid, hex) == 2 && hexToBytes(hex, data))
                fake_comm_inject((uint8_t)kid, RESQ_MSG_ALARM, data.data(), (uint8_t)data.size());
        } else {
            g_serialIn += line + "\n";
        }
    }
}

static uint32_t realMs() {
    timespec ts;
    clock_gettime(CLOCK_MONOTONIC, &ts);
    return (uint32_t)(ts.tv_sec * 1000UL + ts.tv_nsec / 1000000UL);
}

int main(int argc, char **argv) {
    int id = argc > 1 ? atoi(argv[1]) : 1;
    static const uint8_t KEY[16] = {0x10, 0x32, 0x54, 0x76, 0x98, 0xBA, 0xDC, 0xFE, 0x01, 0x23, 0x45, 0x67, 0x89, 0xAB, 0xCD, 0xEF};
    g_verbose = true;                                         // Serial-utskrift till stdout
    g_ms = realMs();
    fake_comm_reset();
    g_commLoopback = false;                                   // en riktig radio hör inte sig själv
    comm_init(resq_comm_id_for_node((uint8_t)id));
    CommRadio radio;
    radio.begin(KEY);
    NodeController node;
    node.setRadio(&radio);
    node.begin((uint8_t)id);
    size_t printed = 0;
    for (;;) {
        g_ms = realMs();
        readStdin();
        radio.update();
        node.update();
        for (; printed < g_commSent.size(); printed++) {
            if (g_commSent[printed].type != RESQ_MSG_ALARM) continue;   // som bryggan: bara larmpaket
            std::string hex;
            char b[3];
            for (uint8_t x : g_commSent[printed].data) { snprintf(b, sizeof b, "%02X", x); hex += b; }
            printf("AIR %s\n", hex.c_str());
        }
        fflush(stdout);
        usleep(2000);
    }
}
