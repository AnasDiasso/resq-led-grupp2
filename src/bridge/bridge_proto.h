#pragma once
// Textprotokoll mellan bryggnoden (K-ID 32) och sim/server.py över USB (115200), en rad per meddelande.
//
//   dator -> brygga   TX <28 hex>          ett färdigsignerat larmpaket (14 byte). Bryggan skickar det som
//                                          broadcast med comm_send(COMM_NODE_BROADCAST, RESQ_MSG_ALARM, ...).
//   brygga -> dator   RX <src_id> <28 hex> ett larmpaket från K:s nät. src_id = avsändarens K-ID.
//                     TXOK / ERR <orsak>   svar på en TX-rad
//                     LINK <K-ID> up|down  K:s keep-alive: en nod kom tillbaka eller tappades
//                     HELLO <K-ID>         en nod skickade "jag lever" (RESQ_MSG_HELLO, varannan sekund)
//                     STATUS <K-ID> <typ> <hex>  ett statusmeddelande (RESQ_MSG_*_STATUS, typ 2-4), t.ex.
//                                          "STATUS 11 3 01" = nod 7 är aktiv. Simulatorn visar dem bara
//                                          med --echo.
//                     BRIDGE READY <K-ID>  efter uppstart (och som svar på raden "h")
//
// Bryggan kontrollerar inte HMAC. Det gör simulatorn. Den här filen är ren C++ utan Arduino, så att
// tolkningen kan testas på datorn (host_test/comm_test.cpp).
#include <stddef.h>
#include <stdint.h>

static const size_t BRIDGE_PKT_LEN = 14;        // == ALARM_PACKET_LEN
static const size_t BRIDGE_LINE_MAX = 80;

// Tolkar "TX <28 hex>". Godtar små/stora bokstäver och avslutande \r eller mellanslag.
// Returnerar nullptr om raden är OK, annars en kort felorsak.
const char *bridge_parse_tx(const char *line, uint8_t out[BRIDGE_PKT_LEN]);

// Skriver "RX <src> <28 HEX>" (utan radslut). Returnerar false om len != 14 eller bufferten är för liten.
bool bridge_format_rx(uint8_t srcId, const uint8_t *data, size_t len, char *out, size_t cap);

// Skriver "HELLO <src>" (utan radslut). Returnerar false om bufferten är för liten.
bool bridge_format_hello(uint8_t srcId, char *out, size_t cap);

// Skriver "STATUS <src> <typ> <HEX>" (utan radslut). Returnerar false om len är 0 eller större än
// BRIDGE_STATUS_MAX, eller om bufferten är för liten.
static const size_t BRIDGE_STATUS_MAX = 16;
bool bridge_format_status(uint8_t srcId, uint8_t msgType, const uint8_t *data, size_t len, char *out, size_t cap);

// Samlar tecken till rader. push() returnerar true när en hel rad finns i line().
class BridgeLineBuffer {
public:
    bool push(char c);
    const char *line() const { return buf; }
    bool overflowed() const { return overflow; }
private:
    char buf[BRIDGE_LINE_MAX + 1] = {0};
    size_t n = 0;
    bool overflow = false;
    bool ready = false;
};
