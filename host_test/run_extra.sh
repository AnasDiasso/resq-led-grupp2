#!/bin/sh
# Datortester för kopplingen till Grupp K:s bibliotek (testfall HT-COM-xx i docs/testfall_comm.md):
#   1. comm_test       CommRadio mot låtsas-K, MAC-tabellen, bryggans radprotokoll (C++)
#   2. mac_table       nodes_mac.h: felaktiga rader stoppas vid kompilering (K-ID 1-4, fel K-ID, dubblett)
#   3. test_bridge     simulatorns BridgeBoard och hela vägen sim -> brygga -> nod (Python + C++)
# Varje del skriver RESULT-rader. Sist en summering. Avslutar med fel om något testfall fallerar.
cd "$(dirname "$0")/.."
. host_test/openssl_env.sh
python3 scripts/gen_topology.py >/dev/null || exit 1
OUT=${TMPDIR:-/tmp}/resq_sim
mkdir -p "$OUT"
status=0
INC="-Ihost_test/fake -Isrc -Iinclude -Icomm/src"

# ---- 1. comm_test -------------------------------------------------------------------------------
if cc -std=c11 -Wall -Wextra -Werror -Icomm/src -Isrc/comm_resq -c src/comm_resq/comm_nodes_resq.c -o "$OUT/comm_nodes_resq.o" \
   && g++ -std=c++14 -Wall -Wextra $INC host_test/comm_test.cpp host_test/fake/comm_fake.cpp host_test/fake/fake_arduino.cpp \
        host_test/fake/fake_mmwave.cpp host_test/crypto_host.cpp src/radio_comm.cpp src/bridge/bridge_proto.cpp \
        src/node_controller.cpp src/node_messaging.cpp src/people_counter.cpp src/led_guidance.cpp src/route.cpp src/lamp_rule.cpp src/protocol.cpp "$OUT/comm_nodes_resq.o" \
        -lcrypto -o "$OUT/comm_test"; then
    "$OUT/comm_test" || status=1
else
    echo "RESULT comm_test FAIL bygget misslyckades"
    status=1
fi

# ---- 2. mac_table: kontroller vid kompilering ---------------------------------------------------
# comm_nodes_resq.c kompileras med en egen nodes_mac.h i en tillfällig mapp. Felaktiga tabeller ska INTE gå att bygga.
mt_checks=0
mt_fails=0
mt_try() {   # $1 = förväntat (ok|fel), $2 = beskrivning, $3 = innehåll i nodes_mac.h
    d="$OUT/mac_case"
    rm -rf "$d"
    mkdir -p "$d"
    cp src/comm_resq/comm_nodes_resq.c src/comm_resq/comm_nodes_resq.h "$d/"
    printf '%s\n' "$3" > "$d/nodes_mac.h"
    if cc -std=c11 -Werror -Icomm/src -I"$d" -c "$d/comm_nodes_resq.c" -o "$d/x.o" 2>/dev/null; then got=ok; else got=fel; fi
    mt_checks=$((mt_checks + 1))
    if [ "$got" != "$1" ]; then
        mt_fails=$((mt_fails + 1))
        echo "FEL: nodes_mac.h med $2: väntade $1, blev $got"
    fi
}
mt_try ok  "en ifylld nod"        "RESQ_NODE_MAC(5, 1, 0x24,0x6F,0x28,0x00,0x00,0x01)"
mt_try ok  "bryggan på 32"        "RESQ_NODE_MAC(32, 0, 0x24,0x6F,0x28,0x00,0x00,0x20)"
mt_try fel "K-ID 4 (K:s gateway)" "RESQ_NODE_MAC(4, 0, 0x24,0x6F,0x28,0x00,0x00,0x01)"
mt_try fel "K-ID 1 för nod 1"     "RESQ_NODE_MAC(1, 1, 0x24,0x6F,0x28,0x00,0x00,0x01)"
mt_try fel "K-ID 33"              "RESQ_NODE_MAC(33, 29, 0x24,0x6F,0x28,0x00,0x00,0x01)"
mt_try fel "K-ID inte nod + 4"    "RESQ_NODE_MAC(9, 3, 0x24,0x6F,0x28,0x00,0x00,0x01)"
mt_try fel "samma K-ID två gånger" "RESQ_NODE_MAC(6, 2, 0x24,0x6F,0x28,0x00,0x00,0x01)
RESQ_NODE_MAC(6, 2, 0x24,0x6F,0x28,0x00,0x00,0x02)"
mt_try ok  "riktiga nodes_mac.h"  "$(cat src/comm_resq/nodes_mac.h)"
if [ $mt_fails -eq 0 ]; then r=PASS; else r=FAIL; status=1; fi
echo "RESULT HT-COM-16 $r $mt_checks kontroller, $mt_fails fel  nodes_mac.h: K-ID 1-4, fel K-ID och dubbletter stoppas vid kompilering"

# ---- 2b. extra_test: lampor och servo (HT-LED) -----------------------------------------------------
if g++ -std=c++14 -Wall -Wextra $INC host_test/extra_test.cpp host_test/fake/fake_arduino.cpp host_test/fake/fake_mmwave.cpp \
        host_test/crypto_host.cpp src/node_controller.cpp src/node_messaging.cpp src/people_counter.cpp src/led_guidance.cpp src/route.cpp src/lamp_rule.cpp src/protocol.cpp \
        -lcrypto -o "$OUT/extra_test"; then
    "$OUT/extra_test" || status=1
else
    echo "RESULT extra_test FAIL bygget misslyckades"
    status=1
fi

# ---- 3. test_bridge ------------------------------------------------------------------------------
python3 -u sim/test_bridge.py || status=1

echo
if [ $status -eq 0 ]; then echo "RESULT run_extra PASS"; else echo "RESULT run_extra FAIL"; fi
exit $status
