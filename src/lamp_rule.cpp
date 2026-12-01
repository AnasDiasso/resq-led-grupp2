#include "lamp_rule.h"
#include "topology.h"

LedSignal lampFor(uint8_t selfIdx, const RouteResult &r) {
    if (selfIdx >= TOPO_N) return LedSignal::OFF;
    if (r.isBlocked) return LedSignal::CROSS;                      // larm här: röd lysdiod

    int8_t partner = TOPO_PARTNER[selfIdx];
    if (partner >= 0) {                                            // paren vid dörrarna: aldrig grönt åt båda hållen
        return (r.hasRoute && r.nextIdx == partner) ? LedSignal::GREEN : LedSignal::YELLOW;
    }
    uint8_t kind = TOPO_KIND[selfIdx];
    if (kind == (uint8_t)NodeKind::DOOR) {                         // dörr: grön om det finns en väg, annars gul
        return r.hasRoute ? LedSignal::GREEN : LedSignal::YELLOW;
    }
    if (!r.hasRoute) return LedSignal::OFF;                        // ingen säker väg: släckt

    if (kind == (uint8_t)NodeKind::STAIR) {                        // pil uppåt = grön, pil nedåt = gul
        if (r.nextIdx < 0) return LedSignal::GREEN;                // ut genom utgången (uppåtpil)
        uint8_t f0 = TOPO_FLOOR[selfIdx], f1 = TOPO_FLOOR[r.nextIdx];
        if (f1 < f0) return LedSignal::GREEN;                      // ner för trappan
        if (f1 > f0) return LedSignal::YELLOW;                     // upp en våning
        return (TOPO_Y[r.nextIdx] > TOPO_Y[selfIdx]) ? LedSignal::YELLOW : LedSignal::GREEN;   // samma plan: nedåt/uppåt på kartan
    }
    if (kind == (uint8_t)NodeKind::HALL) {                         // höger = grön, vänster = gul
        return (TOPO_X[r.nextIdx] > TOPO_X[selfIdx]) ? LedSignal::GREEN : LedSignal::YELLOW;
    }
    return LedSignal::GREEN;                                       // rum (14)
}
