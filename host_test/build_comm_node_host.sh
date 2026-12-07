#!/bin/sh
# Bygger comm_node_host: noden med CommRadio ovanpå låtsas-K, som datorprogram. Skriver sökvägen.
set -e
cd "$(dirname "$0")/.."
. host_test/openssl_env.sh
python3 scripts/gen_topology.py >/dev/null
OUT=${TMPDIR:-/tmp}/resq_sim
mkdir -p "$OUT"
g++ -std=c++14 -Wall -Wextra -Ihost_test/fake -Isrc -Iinclude -Icomm/src \
    host_test/comm_node_host.cpp host_test/fake/comm_fake.cpp host_test/fake/fake_arduino.cpp host_test/fake/fake_mmwave.cpp \
    src/radio_comm.cpp src/node_controller.cpp src/node_messaging.cpp src/people_counter.cpp src/led_guidance.cpp src/route.cpp src/lamp_rule.cpp src/protocol.cpp \
    host_test/crypto_host.cpp -lcrypto -o "$OUT/comm_node_host"
echo "$OUT/comm_node_host"
