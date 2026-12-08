#include "bridge_proto.h"
#include <stdio.h>
#include <string.h>

static int hexval(char c) {
    if (c >= '0' && c <= '9') return c - '0';
    if (c >= 'a' && c <= 'f') return c - 'a' + 10;
    if (c >= 'A' && c <= 'F') return c - 'A' + 10;
    return -1;
}

const char *bridge_parse_tx(const char *line, uint8_t out[BRIDGE_PKT_LEN]) {
    if (line == nullptr) return "tom rad";
    if (strncmp(line, "TX ", 3) != 0) return "okant kommando";
    const char *p = line + 3;
    while (*p == ' ') p++;
    size_t n = 0;
    while (hexval(p[n]) >= 0) n++;
    const char *rest = p + n;
    while (*rest == ' ' || *rest == '\r' || *rest == '\n' || *rest == '\t') rest++;
    if (*rest != '\0') return "ogiltigt tecken";
    if (n != BRIDGE_PKT_LEN * 2) return "fel langd (ska vara 28 hex)";
    for (size_t i = 0; i < BRIDGE_PKT_LEN; i++) {
        out[i] = (uint8_t)(hexval(p[2 * i]) << 4 | hexval(p[2 * i + 1]));
    }
    return nullptr;
}

bool bridge_format_rx(uint8_t srcId, const uint8_t *data, size_t len, char *out, size_t cap) {
    if (data == nullptr || len != BRIDGE_PKT_LEN || cap < 3 + 4 + BRIDGE_PKT_LEN * 2 + 1) return false;
    int w = snprintf(out, cap, "RX %u ", (unsigned)srcId);
    if (w < 0 || (size_t)w + BRIDGE_PKT_LEN * 2 + 1 > cap) return false;
    static const char HEX[] = "0123456789ABCDEF";
    char *q = out + w;
    for (size_t i = 0; i < len; i++) {
        *q++ = HEX[data[i] >> 4];
        *q++ = HEX[data[i] & 0x0F];
    }
    *q = '\0';
    return true;
}

bool bridge_format_hello(uint8_t srcId, char *out, size_t cap) {
    if (out == nullptr) return false;
    int w = snprintf(out, cap, "HELLO %u", (unsigned)srcId);
    return w > 0 && (size_t)w < cap;
}

bool bridge_format_status(uint8_t srcId, uint8_t msgType, const uint8_t *data, size_t len, char *out, size_t cap) {
    if (out == nullptr || data == nullptr || len == 0 || len > BRIDGE_STATUS_MAX) return false;
    int w = snprintf(out, cap, "STATUS %u %u ", (unsigned)srcId, (unsigned)msgType);
    if (w <= 0 || (size_t)w + 2 * len >= cap) return false;
    static const char HEX[] = "0123456789ABCDEF";
    char *p = out + w;
    for (size_t i = 0; i < len; i++) {
        *p++ = HEX[data[i] >> 4];
        *p++ = HEX[data[i] & 0x0F];
    }
    *p = '\0';
    return true;
}

bool BridgeLineBuffer::push(char c) {
    if (ready) {                         // föregående rad är läst: börja om
        n = 0;
        buf[0] = '\0';
        overflow = false;
        ready = false;
    }
    if (c == '\n') {
        while (n > 0 && buf[n - 1] == '\r') n--;
        buf[n] = '\0';
        ready = true;
        return true;
    }
    if (n < BRIDGE_LINE_MAX) {
        buf[n++] = c;
        buf[n] = '\0';
    } else {
        overflow = true;                 // för lång rad: tolkas som fel när radslutet kommer
    }
    return false;
}
