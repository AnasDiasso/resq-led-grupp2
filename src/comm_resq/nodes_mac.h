/*
 * nodes_mac.h  –  MAC-adresser för resQ:s kort i Grupp K:s radionät (comm 0.7.0)
 *
 * FYLL I: en rad per kort. Ersätt 0x00,... med kortets MAC. En rad med bara nollor betyder
 * "inte ifylld än": kortet finns då inte i tabellen, och K:s bibliotek slänger allt det skickar.
 *
 *   RESQ_NODE_MAC(K-ID, nod, mac0..mac5)
 *     K-ID  adressen i K:s nät (comm_init). För våra noder alltid nod + 4, bryggan har 32.
 *     nod   nodens nummer i topology.json (1-18). 0 = bryggnoden (ingen nod i topologin).
 *
 * K:s egna fyra kort (K-ID 1-4, ID 4 = gatewayn) ligger fast i comm_nodes_resq.c och ska inte stå här.
 *
 * Så läser du ett korts MAC:
 *   1. Bygg och ladda upp noden (pio run -e esp32dev -t upload) eller bryggan (-e bridge).
 *   2. Öppna Serial Monitor (pio device monitor, 115200). Vid uppstart skrivs
 *        "MAC: EC:C9:FF:12:34:56"
 *      Värdet kommer från WiFi.macAddress() och läses EFTER comm_init(), när Wi-Fi är i station-läge.
 *      (Före det kan kärnan 3.x svara 00:00:00:00:00:00.)
 *   3. Skriv in de sex byten här, t.ex. EC:C9:FF:12:34:56 -> 0xEC,0xC9,0xFF,0x12,0x34,0x56
 *   4. Bygg om och ladda upp ALLA kort: varje kort måste ha samma tabell.
 *
 * Filen har ingen include-guard med flit: comm_nodes_resq.c läser den flera gånger med olika
 * definitioner av RESQ_NODE_MAC (tabell och kontroller vid kompilering).
 */

/*            K-ID nod   MAC                                      */
RESQ_NODE_MAC(5, 1, 0x00, 0x00, 0x00, 0x00, 0x00, 0x00)
RESQ_NODE_MAC(6, 2, 0x00, 0x00, 0x00, 0x00, 0x00, 0x00)
RESQ_NODE_MAC(7, 3, 0x00, 0x00, 0x00, 0x00, 0x00, 0x00)
RESQ_NODE_MAC(8, 4, 0x00, 0x00, 0x00, 0x00, 0x00, 0x00)
RESQ_NODE_MAC(9, 5, 0x00, 0x00, 0x00, 0x00, 0x00, 0x00)
RESQ_NODE_MAC(10, 6, 0x00, 0x00, 0x00, 0x00, 0x00, 0x00)
RESQ_NODE_MAC(11, 7, 0x90, 0x15, 0x06, 0x77, 0x72, 0x74) /* avläst 2026-12-07 90:15:06:77:72:74 (var bryggan förut) */
RESQ_NODE_MAC(12, 8, 0x34, 0x5F, 0x45, 0x32, 0x8C, 0xC0) /* avläst 2026-12-02 34:5f:45:32:8c:c0*/
RESQ_NODE_MAC(13, 9, 0xEC, 0xC9, 0xFF, 0xFE, 0x05, 0x18) /* avläst 2026-12-07 ec:c9:ff:fe:05:18 (var nod 10 förut) */
RESQ_NODE_MAC(14, 10, 0x00, 0x00, 0x00, 0x00, 0x00, 0x00) /* ec:c9:ff:fe:75:30 (mmWave) är nu nod 14 */
RESQ_NODE_MAC(15, 11, 0x00, 0x00, 0x00, 0x00, 0x00, 0x00)
RESQ_NODE_MAC(16, 12, 0x00, 0x00, 0x00, 0x00, 0x00, 0x00)
RESQ_NODE_MAC(17, 13, 0x00, 0x00, 0x00, 0x00, 0x00, 0x00)
RESQ_NODE_MAC(18, 14, 0xEC, 0xC9, 0xFF, 0xFE, 0x75, 0x30) /* esp med mmWave: avläst 2026-12-07 ec:c9:ff:fe:75:30 (var nod 10) */
RESQ_NODE_MAC(19, 15, 0x00, 0x00, 0x00, 0x00, 0x00, 0x00)
RESQ_NODE_MAC(20, 16, 0x00, 0x00, 0x00, 0x00, 0x00, 0x00)
RESQ_NODE_MAC(21, 17, 0x00, 0x00, 0x00, 0x00, 0x00, 0x00)
RESQ_NODE_MAC(22, 18, 0x00, 0x00, 0x00, 0x00, 0x00, 0x00)
RESQ_NODE_MAC(32, 0, 0x08, 0xB6, 0x1F, 0x6D, 0xA6, 0xCC) /* bryggnoden: avläst 2026-12-07 08:b6:1f:6d:a6:cc */
