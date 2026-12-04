#!/usr/bin/env python3
"""Compare the C encoder and HKDF with the report's independent Python (section 1.1).

Usage: python3 -I crosscheck.py <test_core binary>
"""
import hashlib
import hmac
import random
import subprocess
import sys


def crc16(data):  # CRC-16/CCITT-FALSE
    c = 0xFFFF
    for b in data:
        c ^= b << 8
        for _ in range(8):
            c = ((c << 1) ^ 0x1021) & 0xFFFF if c & 0x8000 else (c << 1) & 0xFFFF
    return c


def frame(opcode, txid, cargo=b"", chunk=18):
    body = bytes([opcode & 0xFF, txid, len(cargo)]) + cargo
    full = body + crc16(body).to_bytes(2, "little")
    parts = [full[i:i + chunk] for i in range(0, len(full), chunk)]
    return [bytes([len(parts) - 1 - i, txid]) + p for i, p in enumerate(parts)]


def hkdf(salt, ikm):
    prk = hmac.new(salt, ikm, hashlib.sha256).digest()
    return hmac.new(prk, b"\x01", hashlib.sha256).digest()


def main():
    exe = sys.argv[1]
    rnd = random.Random(1)
    n = 0
    for op, size in [(0x22, 0), (0x36, 0), (0x38, 0), (0x26, 2), (0x28, 50), (0x20, 167)]:
        for _ in range(40):
            tx = rnd.randrange(256)
            cargo = bytes(rnd.randrange(256) for _ in range(size))
            out = subprocess.run([exe, "--frame", str(tx), "%02x" % op, cargo.hex()],
                                 capture_output=True, text=True, check=True).stdout.split()
            assert out == [p.hex() for p in frame(op, tx, cargo)], (op, tx)
            n += 1
    for _ in range(40):
        salt, ikm = rnd.randbytes(8), rnd.randbytes(32)
        out = subprocess.run([exe, "--hkdf", salt.hex(), ikm.hex()], capture_output=True, text=True,
                             check=True).stdout.strip()
        assert out == hkdf(salt, ikm).hex()
        n += 1
    print("crosscheck: %d frames/HKDF outputs match the report's Python" % n)


if __name__ == "__main__":
    main()
