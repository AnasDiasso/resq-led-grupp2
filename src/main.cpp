#include <Arduino.h>
#include <WiFi.h>
#include "secrets.h"            // NODE_ID, ESPNOW_CHANNEL, GROUP_KEY (skapas av scripts/load_env.py från .env)
#include "comm_api.h"           // Grupp K:s kommunikationsbibliotek (comm/, libcomm.a 0.7.0)
#include "comm_ids.h"
#include "comm_resq/comm_nodes_resq.h"
#include "node_controller.h"
#include "radio_comm.h"
#include "node_messaging.h"

static const uint32_t CPU_FREQ_MHZ = 80;   // lägsta frekvens där Wi-Fi/ESP-NOW fungerar, sparar ström

static_assert(NODE_ID >= 1 && NODE_ID <= RESQ_MAX_NODE,
              "NODE_ID måste vara 1-27 med K:s bibliotek (K-ID = NODE_ID + 4, 32 är bryggan)");

NodeController node;
CommRadio radio;

void setup() {
    setCpuFrequencyMhz(CPU_FREQ_MHZ);
    Serial.begin(115200);
    delay(500);                     // bara vid start, innan K:s bibliotek körs

    const uint8_t commId = resq_comm_id_for_node(NODE_ID);
    int rc = comm_init(commId);     // startar Wi-Fi (station, kanal 1) och ESP-NOW
    if (rc == COMM_OK) {
        radio.begin(GROUP_KEY);
        radio.setStatusRxCallback(NodeMessaging::onMessageReceived);   // statusmeddelanden från andra noder
        radio.enableHello(NODE_ID);  // "jag lever" varannan sekund: grön ring i simuleringen via bryggan
        node.setRadio(&radio);
        Serial.print("K:s comm 0.7.0 klar. Nod ");
        Serial.print((int)NODE_ID);
        Serial.print(" = K-ID ");
        Serial.println((int)commId);
        Serial.print("MAC: ");
        Serial.println(WiFi.macAddress());
        uint8_t own = comm_nodes_id_for_own_mac();
        if (own != commId) {
            Serial.print("VARNING: kortets MAC star ");
            Serial.print(own == 0 ? "inte i tabellen" : "pa ett annat K-ID");
            Serial.println(". Fyll i src/comm_resq/nodes_mac.h, annars slanger de andra korten allt det skickar.");
        }
        if (ESPNOW_CHANNEL != 1) {
            Serial.println("OBS: K:s bibliotek anvander alltid kanal 1. ESPNOW_CHANNEL i .env anvands inte.");
        }
    } else {
        Serial.print("K:s comm startade inte (fel ");
        Serial.print(rc);
        Serial.println("). Noden kors bara lokalt.");
    }
    node.begin(NODE_ID);            // startar också mmWave-sensorn
}

void loop() {
    radio.update();                 // comm_update() i varje varv: K:s callbacks, ACK, keep-alive
    node.update();                  // läser också mmWave-sensorn
}
