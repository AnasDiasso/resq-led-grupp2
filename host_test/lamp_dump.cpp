// Värdtest: vilken lampa varje kort tänder (src/lamp_rule.cpp) för en larmmängd.
// Utdata: en rad per nod:  <id> <X|GREEN|YELLOW|OFF>     Anrop: lamp_dump 9 12
#include <cstdio>
#include <cstdlib>
#include "lamp_rule.h"
#include "route.h"
#include "topology.h"

int main(int argc, char **argv) {
    uint32_t mask = 0, lost = 0;              // b<id> = tappad nod (vägen går inte där), t.ex. 9 b10
    for (int i = 1; i < argc; i++) {
        bool isLost = argv[i][0] == 'b';
        int k = topoIndexOfId((uint8_t)atoi(argv[i] + (isLost ? 1 : 0)));
        if (k < 0) { fprintf(stderr, "okänt id %s\n", argv[i]); return 2; }
        (isLost ? lost : mask) |= 1UL << k;
    }
    for (int k = 0; k < TOPO_N; k++) {
        LedSignal s = mask ? lampFor((uint8_t)k, computeRoute((uint8_t)k, mask, lost)) : LedSignal::OFF;
        const char *name = s == LedSignal::CROSS ? "X" : s == LedSignal::GREEN ? "GREEN" : s == LedSignal::YELLOW ? "YELLOW" : "OFF";
        printf("%d %s\n", TOPO_ID[k], name);
    }
    return 0;
}
