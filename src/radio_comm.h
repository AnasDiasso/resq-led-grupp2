#pragma once
#include "radio.h"
#include "comm_ids.h"

// IRadio ovanpå Grupp K:s kommunikationsbibliotek (comm_api.h, API 0.3 / bibliotek 0.7.0).
//
// Paketet är samma signerade AlarmPacket (14 byte) som förut. Det ligger i datafältet i K:s meddelande
// med typen RESQ_MSG_ALARM och skickas som broadcast. K:s bibliotek signerar inget, så HMAC och
// dubblettkontroll görs här med AlarmCodec, precis som i EspNowRadio.
//
// Nodens avsändare tas ur det signerade paketet, aldrig ur K:s src_id. Därför kan en enda bryggnod
// (K-ID 32) skicka larm för många virtuella noder.
//
// Broadcast har ingen ACK i K:s bibliotek. Därför skickas varje larm i tre kopior med 15 ms mellanrum
// (som EspNowRadio), utan delay(): kopiorna skickas från update(). NodeController upprepar dessutom
// ett aktivt larm var 10:e sekund (REANNOUNCE_MS).
class CommRadio : public IRadio {
public:
    CommRadio();

    // Registrerar K:s callbacks. comm_init() ska redan ha anropats (main.cpp).
    void begin(const uint8_t *groupKey);

    // Anropas i varje varv av loop(): comm_update(), schemalagda kopior och "jag lever" (om påslaget).
    void update();

    // Slår på "jag lever" (RESQ_MSG_HELLO) med nodnumret, en gång direkt och sedan var RESQ_HELLO_MS.
    // Avstängt från början, så att datortesterna som räknar sändningar inte påverkas.
    void enableHello(uint8_t node);

    void sendAlert(uint8_t sender) override;
    void sendCancel(uint8_t sender) override;
    bool poll(RadioMsg &out) override;
    bool pollPeer(PeerEvent &out) override;
    bool sendStatus(uint8_t msgType, const uint8_t *data, uint8_t len, bool toServer) override;

    // Mottagna statusmeddelanden (RESQ_MSG_*_STATUS) skickas vidare hit, med K:s srcId.
    // K:s bibliotek har bara en rx-callback, och den har CommRadio. Därför går de via den här.
    using StatusRxCallback = void (*)(uint8_t srcId, uint8_t msgType, const uint8_t *data, uint8_t len);
    void setStatusRxCallback(StatusRxCallback cb) { statusRx = cb; }

    // En nod som hörts ("jag lever" eller K:s LINK up) räknas som tappad efter så här lång tystnad
    // (tre missade "jag lever"), eller direkt när K:s keep-alive säger att den är borta.
    static const uint32_t PEER_TIMEOUT_MS = 7000;

    // Anropas från K:s callbacks (och direkt från datortesterna).
    void handleReceive(uint8_t srcId, uint8_t msgType, const uint8_t *data, uint8_t len);
    void handleStatus(uint8_t commId, bool alive);

    struct Stats {
        uint32_t sent = 0;          // kopior som K:s comm_send tog emot
        uint32_t sendErrors = 0;    // comm_send svarade fel
        uint32_t accepted = 0;      // godkända och nya larmpaket
        uint32_t otherType = 0;     // annan meddelandetyp (inte vår)
        uint32_t badLength = 0;     // rätt typ, fel längd
        uint32_t rejected = 0;      // fel kommando, fel signatur eller dubblett (AlarmCodec)
        uint32_t inboxFull = 0;     // godkänt men kön var full
        uint32_t helloSent = 0;     // "jag lever" som comm_send tog emot
        uint32_t helloRx = 0;       // "jag lever" från andra noder
        uint32_t statusSent = 0;    // statusmeddelanden som comm_send tog emot
        uint32_t statusRx = 0;      // statusmeddelanden från andra noder
        uint32_t peerLost = 0;      // noder som har tappats (tystnad eller K:s LINK down)
        uint32_t linkUp = 0;
        uint32_t linkDown = 0;
    };
    const Stats &stats() const { return st; }

    static const int REPEATS = 3;
    static const uint32_t REPEAT_GAP_MS = 15;

private:
    AlarmCodec codec;
    Stats st;

    // Inkorg. K:s callbacks körs från comm_update(), alltså i vår egen loop och aldrig samtidigt som
    // NodeController (se comm_api.h: "aldrig samtidigt som G:s övriga kod"). Därför behövs ingen
    // kritisk sektion här, till skillnad från EspNowRadio där callbacken kördes i Wi-Fi-tråden.
    static const int INBOX = 16;
    RadioMsg inbox[INBOX];
    int head = 0;
    int tail = 0;

    struct Pending {
        AlarmPacket pkt;
        uint8_t left = 0;           // kopior kvar att skicka
        uint32_t due = 0;           // millis() för nästa kopia
    };
    static const int PENDING = 6;
    Pending pending[PENDING];

    StatusRxCallback statusRx = nullptr;

    uint8_t helloNode = 0;          // 0 = avstängt
    uint32_t helloDue = 0;

    // Andra noders status, index = nodnummer (1-RESQ_MAX_NODE)
    bool     peerAlive[RESQ_MAX_NODE + 1] = {false};
    uint32_t peerSeen[RESQ_MAX_NODE + 1] = {0};
    static const int PEER_EVENTS = 16;
    PeerEvent peerEv[PEER_EVENTS];
    int peerHead = 0;
    int peerTail = 0;
    void peerHeard(uint8_t node, uint32_t now);
    void peerGone(uint8_t node);
    void pushPeer(uint8_t node, bool alive);

    void sendCommand(uint8_t command, uint8_t sender);
    void transmit(const AlarmPacket &pkt);
};
