#pragma once
#include <stdint.h>
#include "radio.h"

// Statusmeddelanden mellan noderna och till servern (allt utom larmet, som CommRadio sköter).
//
//   RESQ_MSG_EMPTY_STATUS    1 byte  0 = okänt (sensorn inte redo), 1 = tomt, 2 = någon är där (mmWave)
//   RESQ_MSG_NODE_STATUS     1 byte  0 = fel (ERROR), 1 = aktiv
//   RESQ_MSG_PASSAGE_STATUS  2 byte  antal personer, uint16 little-endian (personräknaren)
//
// Varje status skickas som broadcast till de andra noderna och separat till servern: direkt när den
// ändras och annars var 30:e sekund. Misslyckas en sändning görs ett nytt försök efter 1 sekund.
// Högst en sändning per SEND_GAP_MS, som larmens kopior (15 ms): K:s bibliotek skickar broadcast direkt med
// esp_now_send, utan egen kö. Försiktighet: på kort kom statusarna fram även utan mellanrum (2026-12-07).
// Sändningen går genom IRadio, så NodeController kan köras utan K:s bibliotek (datortesterna).
class NodeMessaging {
public:
    static const uint32_t SEND_GAP_MS = 20;

    void setRadio(IRadio *r) { radio = r; }

    // Skicka status från den egna noden. Anropas i varje varv, skickar bara när det behövs.
    void updateEmptyStatus(bool sensorReady, bool present, uint32_t now);
    void updatePassageStatus(int32_t currentOccupancy, uint32_t now);
    void updateNodeStatus(bool isError, uint32_t now);

    // Ta emot status från andra noder (CommRadio::setStatusRxCallback i main.cpp). srcId är K-ID.
    static void onMessageReceived(uint8_t srcId, uint8_t msgType, const uint8_t *data, uint8_t len);

    // Senast mottagna status från andra noder, index = nodnummer i topology.json.
    struct RemoteNodeStatus {
        uint8_t  emptyStatus = 0;       // som RESQ_MSG_EMPTY_STATUS
        uint16_t passageCount = 0;
        uint8_t  nodeStatus = 1;        // som RESQ_MSG_NODE_STATUS
        bool hasEmptyStatus = false;
        bool hasPassageStatus = false;
        bool hasNodeStatus = false;
    };
    static const RemoteNodeStatus *remote(uint8_t node);   // nullptr = nodnummer utanför 1-RESQ_MAX_NODE

private:
    // En status till en mottagare (de andra noderna eller servern).
    struct Outbox {
        bool     sent = false;          // har skickats minst en gång
        uint8_t  data[2] = {0, 0};      // det som senast gick iväg
        uint8_t  len = 0;
        uint32_t sentAt = 0;
        bool     failed = false;        // senaste försöket misslyckades
        uint32_t triedAt = 0;
    };
    Outbox emptyPeers, emptyServer, passagePeers, passageServer, nodePeers, nodeServer;

    IRadio *radio = nullptr;
    bool     anySent = false;
    uint32_t lastTxAt = 0;              // senaste försöket, oavsett status och mottagare

    void publish(Outbox &box, uint8_t msgType, const uint8_t *data, uint8_t len, bool toServer, uint32_t now);
};
