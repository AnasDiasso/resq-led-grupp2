"""
Larmpaketet (AlarmPacket, 14 byte) i Python: samma format och signatur som src/protocol.cpp.

  command  1 byte   1 = ALERT, 2 = CANCEL
  sender   1 byte   nodens nummer i topology.json
  nonce    4 byte   little-endian, aldrig 0
  tag      8 byte   HMAC-SHA256(GROUP_KEY, command + sender + nonce) avkortad till 8 byte

Används av sim/server.py (bryggnoden) och av host_test/run_sim.sh, som jämför med C++-koden.
"""

import hashlib
import hmac
import os
import secrets
import struct
import sys
from collections import deque

CMD_ALERT = 1
CMD_CANCEL = 2
PACKET_LEN = 14
TAG_LEN = 8


def sign(key, command, sender, nonce):
    """Bygger ett signerat paket (14 byte)."""
    if not 1 <= nonce <= 0xFFFFFFFF:
        raise ValueError("nonce måste vara 1..2^32-1")
    msg = bytes([command, sender]) + struct.pack("<I", nonce)
    return msg + hmac.new(key, msg, hashlib.sha256).digest()[:TAG_LEN]


def new_nonce():
    n = 0
    while n == 0:
        n = secrets.randbits(32)
    return n


class AlarmCodec:
    """Signerar och kontrollerar paket. decode() gör samma kontroller som AlarmCodec::decode i C++:
    längd, kommando, avsändare/nonce inte 0, HMAC (konstant tid) och dubblett."""

    def __init__(self, key, history=256):
        if len(key) != 16:
            raise ValueError("nyckeln ska vara 16 byte")
        self.key = bytes(key)
        self.seen = deque(maxlen=history)
        self.seen_set = set()

    def encode(self, command, sender, nonce=None):
        nonce = nonce or new_nonce()
        return sign(self.key, command, sender, nonce), nonce

    def check(self, data):
        """(command, sender, nonce) om paketet är äkta, annars None. Ingen dubblettkontroll."""
        if len(data) != PACKET_LEN:
            return None
        command, sender = data[0], data[1]
        (nonce,) = struct.unpack("<I", data[2:6])
        if command not in (CMD_ALERT, CMD_CANCEL) or sender == 0 or nonce == 0:
            return None
        want = sign(self.key, command, sender, nonce)
        if not hmac.compare_digest(want, bytes(data)):
            return None
        return command, sender, nonce

    def remember(self, sender, nonce):
        ident = (sender, nonce)
        if ident in self.seen_set:
            return False
        if len(self.seen) == self.seen.maxlen:
            self.seen_set.discard(self.seen[0])
        self.seen.append(ident)
        self.seen_set.add(ident)
        return True

    def decode(self, data):
        """Som check(), men en dubblett (samma avsändare och nonce) ger None."""
        r = self.check(data)
        if r is None or not self.remember(r[1], r[2]):
            return None
        return r


def load_group_key(root):
    """Läser GROUP_KEY ur .env med samma regler som scripts/load_env.py. Returnerar (nyckel, fel)."""
    sys.path.insert(0, os.path.join(root, "scripts"))
    try:
        import load_env  # noqa: E402
    finally:
        sys.path.pop(0)
    path = os.path.join(root, ".env")
    if not os.path.isfile(path):
        return None, ".env saknas. Kopiera .env.example till .env och fyll i GROUP_KEY."
    try:
        values = load_env.parse_env(path)
    except ValueError as e:
        return None, str(e)
    key_hex = values.get("GROUP_KEY", "").replace(" ", "").replace(":", "")
    try:
        key = bytes.fromhex(key_hex)
    except ValueError:
        key = b""
    if len(key) != 16:
        return None, "GROUP_KEY i .env måste vara 32 hex-tecken (samma som på korten)."
    return key, None
