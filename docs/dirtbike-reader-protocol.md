<!-- Investigation record for firmware/dirtbike-reader, copied unchanged from the protocol scout report of 2026-12-03. The firmware README says where the build follows it and where the bench has to answer it. -->

# Dirt bike reader: read-only t:slim X2 link on the ESP32-S3 (scout report)

Task: `endo-reader-protocol-scout`. Written 2026-12-03. Scope: investigation and analysis only; no repository changes. The firmware and the 3D files are separate ships that build from this report.

## 0. Summary for the firmware engineer

- The read-only link needs four things: BLE central with bonding, the Tandem framing (opcode, txId, length, cargo, CRC-16), the EC-JPAKE login (rounds 1a, 1b, 2, then 3 and 4), and a few unsigned CURRENT_STATUS requests (core: `CurrentEGVGuiData`, `HomeScreenMirror`, `TimeSinceReset`). Nothing on the read path is HMAC-signed. Signing is only used on the CONTROL characteristic, which the reader never touches.
- EC-JPAKE is the Thread/mbedTLS variant: P-256, SHA-256, ids `"client"` and `"server"`, uncompressed points, TLS-style length prefixes. mbedTLS `ecjpake.c` (the library ESP-IDF ships) produces and accepts the same bytes, with one difference that the firmware must handle: mbedTLS writes the ZKP scalar at its minimal length, so about 1 round in 128 comes out 1 byte short. Retry the write until the round has its nominal length (section 2.6).
- After the first pairing, store the 32-byte JPAKE `derivedSecret` (and the BLE bond). Every later connection runs only rounds 3 and 4 (two short messages), with no 6-digit code.
- Glucose comes from `CurrentEGVGuiDataRequest` (opcode 34): reading time (seconds since 2008-01-01), mg/dL value, status, signed trend rate. The pump pushes a `CGM_CHANGE` qualifying event when a new reading arrives, so the reader can be event-driven and still poll as a fallback.
- Reliability decides the design more than protocol does. The largest hazard is that e-paper keeps the last image when the board hangs or the battery dies. Section 7.1 makes every displayed value carry its own reading time, and every fault path draws "NO DATA" before stopping.
- The parts that cannot be proved from source are listed in section 11 and are planned as the first bench checks: the exact BLE bonding mode the pump demands, whether the pump keeps two mobile pairings, and the connection parameters it accepts.

## 1. What I did

- Read PumpX2 at commit `6c3f824c355ec54bb397fe3c9089845f961fd182` (2026-11-28) and ControlX2 at `ad2b637d79953d6bc2e3eddc6e20eeca7fd76cca` (2026-09-19), shallow clones of `https://github.com/jwoglom/pumpX2` and `https://github.com/jwoglom/controlX2`. All file:line references below are against those commits; PumpX2 paths are shortened as `messages/…` = `messages/src/main/java/com/jwoglom/pumpx2/pump/messages/…` and `android/…` = `androidLib/src/main/java/com/jwoglom/pumpx2/pump/…`.
- Read mbedTLS `library/ecjpake.c` at tag `v3.6.2` (the 3.6 LTS line that current ESP-IDF releases use) to compare it byte for byte with PumpX2's `EcJpake`.
- Extracted every `@MessageProps` annotation in PumpX2 (271 message classes) with a script, to build the opcode tables in sections 3 and 6.
- Wrote an independent Python reimplementation of the framing (CRC, chunking, txId header) and checked it against real pump captures stored in PumpX2's JUnit tests. All checks pass (section 1.1).
- Ran two read-only research passes: the PumpX2 and ControlX2 issue and PR history (section 10), and ESP-IDF, NimBLE and E290 platform facts (sections 5 and 8).
- Not done: I did not build or run PumpX2's `cliparser` or a host mbedTLS client. The session's permission policy refused to build the downloaded mbedTLS and Gradle projects, and I did not work around it. Section 2.8 gives the exact host harness for the firmware ship to run instead; it is the first milestone of the build plan.

### 1.1 Framing checks against real captures

Script (my own code, not from either repo):

```python
import hmac, hashlib
def crc16(data):            # CRC-16/CCITT-FALSE: poly 0x1021, init 0xFFFF, no reflection, no xorout
    c = 0xFFFF
    for b in data:
        c ^= b << 8
        for _ in range(8):
            c = ((c << 1) ^ 0x1021) & 0xFFFF if c & 0x8000 else (c << 1) & 0xFFFF
    return c
def frame(opcode, txid, cargo=b'', chunk=18):
    body = bytes([opcode & 0xFF, txid, len(cargo)]) + cargo
    full = body + crc16(body).to_bytes(2, 'little')      # CRC low byte first on the wire
    parts = [full[i:i+chunk] for i in range(0, len(full), chunk)]
    return [bytes([len(parts)-1-i, txid]) + p for i, p in enumerate(parts)]
def hkdf(salt, ikm):        # PumpX2 Hkdf.build(nonce, keyMaterial), L = 32
    prk = hmac.new(salt, ikm, hashlib.sha256).digest()
    return hmac.new(prk, b'\x01', hashlib.sha256).digest()
```

Checks, all passing (`python3 -I tandem.py`):

| Vector (source) | Check | Result |
| --- | --- | --- |
| `00032203006971` (`CurrentEGVGuiDataRequestTest`) | `frame(34, 3)` reproduces it byte for byte | ok |
| `0032233208c87c131c7b0001ff5eb5`, `004c234c08f27d131c7a0001ff5e4a`, `000323030800000000000004007b52` (`CurrentEGVGuiDataResponseTest`) | CRC over bytes 2..n-2 equals the trailing 2 bytes read little-endian | ok |
| same first response | cargo `c87c131c 7b00 01 ff` parses to timestamp 471039176 (2022-12-04 20:12:56 pump local), 123 mg/dL, status 1 VALID, trend −1 | ok |
| 10-packet `Jpake1aRequest` capture from the official Tandem Android app (`Jpake1aRequestTest`, file `android-2024-02-29-6char2.csv`) | reassembling the cargo and calling `frame(0x20, 0, cargo)` reproduces all 10 packets; the cargo is `appInstanceId(2) + [41 04 X(64)] [41 04 V(64)] [20 r(32)]` | ok |

So the CRC, the byte order, the 18-byte chunking of writes and the round 1 layout are confirmed against what the official app sends to a real pump.

## 2. BLE transport and framing

### 2.1 Discovery

| Item | Value | Source |
| --- | --- | --- |
| Advertised name | starts with `tslim X2` (Mobi: `Tandem Mobi`) | `messages/bluetooth/BluetoothConstants.java:4-12` |
| Scan filter | service UUID `0000fdfb-0000-1000-8000-00805f9b34fb` | `android/bluetooth/TandemBluetoothHandler.java:1276`, `messages/bluetooth/ServiceUUID.java:7` |
| Ready state | last byte of manufacturer-specific advertising data: 0x10 normal, 0x11 charging or picked up, 0x12 picked up with tap (from TandemKit; Mobi-oriented, may be absent on the X2) | `android/bluetooth/PumpReadyState.java:3-39`, `TandemBluetoothHandler.java:1307-1333` |

After the first pairing, connect by stored address (PumpX2 uses the bonded device plus an address-filtered scan, `TandemBluetoothHandler.java:1253-1270`).

### 2.2 GATT

Service `0000fdfb-…` (Tandem "TIP" service). Characteristics (`messages/bluetooth/CharacteristicUUID.java:15-25`):

| Name | UUID | Reader use |
| --- | --- | --- |
| CURRENT_STATUS | `7B83FFF6-9F77-4E5C-8064-AAE2C24838B9` | write requests, receive responses (notify) |
| QUALIFYING_EVENTS | `7B83FFF7-…` | notify only: 4-byte LE event bitmask; write `00 00 00 00` back to clear (`TandemBluetoothHandler.java:97, 935-947`) |
| HISTORY_LOG | `7B83FFF8-…` | subscribe only (PumpX2 enables it); never request |
| AUTHORIZATION | `7B83FFF9-…` | JPAKE requests and responses |
| CONTROL | `7B83FFFC-…` | subscribe only; never write |
| CONTROL_STREAM | `7B83FFFD-…` | subscribe only; never write |
| Service Changed | `00002A05-…` on `0x1801` | subscribe |
| DIS model / serial / sw rev | `0x2A24` / `0x2A25` / `0x2A28` on `0x180A` | read once for the setup page |

PumpX2 enables notifications on all seven (`CharacteristicUUID.java:51-63`, loop at `TandemBluetoothHandler.java:361-378`) and skips any the firmware does not expose. The reader should do the same: subscribing to CONTROL does not send anything to it, and matching what the pump expects of a phone reduces the risk of an unexpected rejection. Whether the pump needs all seven subscriptions is unverified.

All writes are **write with response** (`android/bluetooth/TandemPump.java:171-174`). All pump-to-reader traffic is **notifications**.

### 2.3 Connection set-up sequence (PumpX2)

From `TandemBluetoothHandler.java:323-489` and `TandemPump.java:97-126, 259-269`:

1. Connect. Discover services.
2. Request ATT MTU 185 (`:331-338`; comment: "If setting the MTU returns an error, the pump is likely not accepting connections and needs to be open to the pairing menu").
3. Request connection priority HIGH (Android: 15 ms interval, latency 0, 5 s supervision timeout, comment at `:996-998`).
4. Read DIS manufacturer and model (`:351-352`).
5. Enable notifications on the seven characteristics.
6. Wait until the link is **bonded** (BLE SMP). PumpX2 refuses to start authentication until `bondState == BONDED` (`TandemPump.java:102-116`); on Android this is the system "pair" prompt. So the pump requires an encrypted, bonded link for the Tandem service. See section 11 for the open part (pairing method).
7. On API version > 3.0 (all 6-digit pumps) skip the legacy `CentralChallengeRequest` and go straight to JPAKE (`messages/builders/CentralChallengeRequestBuilder.java:11-17`).
8. JPAKE (section 2.5 onward), then `ApiVersionRequest`, `PumpVersionRequest`, `TimeSinceResetRequest` (`TandemPump.java:266-268`).

If no reply arrives within 5 s of sending the first auth request, PumpX2 disconnects and retries (`TandemBluetoothHandler.java:443-485`), with at most 3 failures in 120 s before it asks the user (`:1038-1039, 1135-1144`).

### 2.4 Packet and message layout

A **message** (`messages/Packetize.java:43-99`):

```
offset 0      opCode        (1 byte; per characteristic, request even, response = request + 1)
offset 1      txId          (1 byte, 0..255)
offset 2      cargoLen      (1 byte; for signed messages includes the 24-byte trailer)
offset 3..    cargo         (cargoLen bytes, little-endian fields)
[signed only: 4-byte pumpTimeSinceReset LE + 20-byte HMAC-SHA1, inside cargoLen]
last 2        CRC-16/CCITT-FALSE over offsets 0..end of cargo, low byte first
```

The message is cut into chunks of 18 bytes (CONTROL requests: 40), and each chunk becomes one **BLE packet**:

```
byte 0   packets remaining after this one (low nibble; the receiver masks & 0x0F)
byte 1   txId (repeated)
byte 2.. chunk (up to 18 bytes)
```

Sources: `Packetize.java:26-27, 87-96`, `bluetooth/models/Packet.java:22-28`, `BTResponseParser.java:104-122`. So every write is at most 20 bytes, which fits even the default 23-byte ATT MTU; the 185 MTU matters for the **pump's** responses, which come as one notification of up to 182 bytes (for example the 174-byte `Jpake2Response` in `Jpake2ResponseTest`).

Reassembly (`messages/PacketArrayList.java:256-292` and `161-253`): the first packet carries the header; each later packet with the same txId appends `packet[2..]`; the message is complete when the remaining count reaches 0. Then check the CRC over `opCode, txId, cargoLen, cargo` (`:110-151`), and for signed responses only, the HMAC (not needed on the read path). Reject a different txId, and reject an opcode other than the expected response opcode, except opcode 77 `ErrorResponse` (cargo 2 or 26 bytes, `:168-178`; layout `requestOpcode, errorCode`, codes in `messages/response/ErrorResponse.java`: 1 CRC mismatch, 3 txId mismatch, 4 bad cargo length, 6 bad opcode, 7 invalid parameter, 8 buffer full, 9 invalid authentication).

**txId:** one counter per connection, starting at 0, incremented after every request, wrapping 255 to 0 (`messages/TransactionId.java`, reset on disconnect at `TandemBluetoothHandler.java:1119`). The response echoes the request's txId. In the official-app captures the JPAKE messages use txIds 0..4 in order. Keep one request in flight per characteristic and match responses by `(characteristic, txId)` like `PumpState.readRequestMessage` (`TandemBluetoothHandler.java:614`). A response whose txId the reader did not send means another client is on the link (PumpX2 treats it as the t:connect app sharing the connection, `:619-668`); the reader should log it and resync its counter to `txId + 1`, as PumpX2 does at `:667`.

### 2.5 EC-JPAKE pairing (6-digit code)

PumpX2 implementation: `messages/builders/JpakeAuthBuilder.java` (state machine), `io/particle/crypto/EcJpake.java` (a Java port of mbedTLS's EC-JPAKE, header comment line 1), `messages/builders/crypto/Hkdf.java`, `HmacSha256.java`.

| Parameter | Value | Source |
| --- | --- | --- |
| Curve | NIST P-256 (secp256r1), TLS NamedCurve id 23 | `EcJpake.java:85-86` |
| Hash | SHA-256 (ZKP hash and secret derivation) | `EcJpake.java:87` |
| Identities | client `"client"`, server `"server"` (ASCII, no NUL) | `EcJpake.java:88-89, 129-135` |
| Point encoding | uncompressed (`04 X Y`, 65 bytes) | `EcJpake.java:90, 317-324` |
| Secret `s` | the 6 ASCII digits as a big-endian integer: code `"123456"` → bytes `31 32 33 34 35 36` → `s = 0x313233343536` | `JpakeAuthBuilder.java:87-108`, `EcJpake.java:136` |
| ZKP hash | `SHA256( len32(G)‖G ‖ len32(V)‖V ‖ len32(X)‖X ‖ len32(id)‖id ) mod n`, lengths 4-byte big-endian | `EcJpake.java:283-299` |
| Key derivation | `derivedSecret = SHA256( K.x as 32 bytes )` | `EcJpake.java:243-261` |

Message sequence (client = reader), all on AUTHORIZATION, each request answered by the response opcode + 1:

| Step | Request (opcode, cargo) | Cargo layout | Response (opcode, cargo) | Source |
| --- | --- | --- | --- | --- |
| 1a | `Jpake1aRequest` 32, 167 | `appInstanceId u16 LE (0)` + first 165 bytes of client round 1 | `Jpake1aResponse` 33, 167: `appInstanceId u16` + first 165 bytes of server round 1 | `request/authentication/Jpake1aRequest.java:19-58`, `JpakeAuthBuilder.java:136-143` |
| 1b | `Jpake1bRequest` 34, 167 | `appInstanceId` + bytes 165..330 of client round 1 | `Jpake1bResponse` 35, 167 | `JpakeAuthBuilder.java:144-150` |
| 2 | `Jpake2Request` 36, 167 | `appInstanceId` + client round 2 (165) | `Jpake2Response` 37, 170: `appInstanceId` + server round 2 (168 = 3-byte ECParameters `03 00 17` + 165) | `JpakeAuthBuilder.java:151-157`, `response/authentication/Jpake2Response.java:14-56` |
| 3 | `Jpake3SessionKeyRequest` 38, 2 | `u16 LE 0` | `Jpake3SessionKeyResponse` 39, 18: `appInstanceId u16`, `serverNonce3[8]`, `reserved[8]` | `Jpake3SessionKeyRequest.java:20-51`, `Jpake3SessionKeyResponse.java:15-49` |
| 4 | `Jpake4KeyConfirmationRequest` 40, 50 | `appInstanceId u16 (0)`, `clientNonce4[8]` random, `reserved[8]` zero, `hashDigest[32]` | `Jpake4KeyConfirmationResponse` 41, 50: `appInstanceId`, `serverNonce4[8]`, `reserved[8]`, `serverHashDigest[32]` | `Jpake4KeyConfirmationRequest.java:20-80`, `Jpake4KeyConfirmationResponse.java:14-82` |

Round byte layouts (mbedTLS `ECJPAKEKeyKP`, verified against the capture in 1.1):

```
client round 1 (330) = KKP(x1) ‖ KKP(x2)
KKP = [0x41][04 ‖ X (64)]  [0x41][04 ‖ V (64)]  [rLen][r (rLen, nominally 32)]      = 165 bytes
client round 2 (165) = KKP(xc) over generator GA = X1 + X3 + X4
server round 2 (168) = [03][00 17]  ‖ KKP(xs)                                       (ECParameters: named_curve, id 23)
```

**Session key and confirmation** (`JpakeAuthBuilder.java:158-199`, `crypto/Hkdf.java:14-32`, `crypto/HmacSha256.java:29-39`):

```
sessionKey  = HKDF-SHA256(salt = serverNonce3, IKM = derivedSecret, info = "", L = 32)
            = HMAC-SHA256(key = PRK, data = 0x01),  PRK = HMAC-SHA256(key = serverNonce3, data = derivedSecret)
hashDigest  = HMAC-SHA256(key = sessionKey, data = clientNonce4)          -> sent in step 4
expected    = HMAC-SHA256(key = sessionKey, data = serverNonce4)
success iff expected == serverHashDigest  (constant-time compare)
```

`HmacSha256.mod255` is a no-op on the bits (it maps a negative Java byte to the same unsigned value), so plain HMAC-SHA256 is correct. mbedTLS `mbedtls_hkdf(md, salt, 8, ikm, 32, NULL, 0, out, 32)` gives the same result as `Hkdf.build`.

**What to store to reconnect without the code:** the 32-byte `derivedSecret` (PumpX2 stores it hex in SharedPreferences, `android/PumpState.java:112-142`, written at `TandemBluetoothHandler.java:849-852`) and the BLE bond keys. On the next connection PumpX2 starts at `CONFIRM_INITIAL` and sends only steps 3 and 4 with the stored secret (`JpakeAuthBuilder.java:71-85, 165-168`; `TandemPump.java:304-317`). `serverNonce3` changes every session and is only needed for HMAC-signed CONTROL messages (`messages/bluetooth/PumpStateSupplier.java:32-55`), so the reader need not persist it. A failed step 4 (`JpakeStep.INVALID`) means the stored secret is no longer accepted: clear it and require the 6-digit code again.

### 2.6 Can ESP-IDF mbedTLS produce byte-compatible output?

Yes, with one wrapper. Comparison of `io/particle/crypto/EcJpake.java` with mbedTLS 3.6.2 `library/ecjpake.c`:

| Aspect | PumpX2 | mbedTLS 3.6.2 | Same? |
| --- | --- | --- | --- |
| Ids | `"client"`/`"server"` | `ecjpake_id[]` lines 28-30 | yes |
| Secret | `BigInteger(1, ascii)` | `mbedtls_mpi_read_binary(&ctx->s, secret, len)` line 116 in `mbedtls_ecjpake_setup` (93-125) | yes |
| ZKP hash input | 4-byte BE length + uncompressed point, ×3, then 4-byte length + id | `ecjpake_write_len_point` 156-180, `ecjpake_hash` 192-235 | yes |
| h reduction | `mod n` | `mbedtls_mpi_mod_mpi(h, h, &grp->N)` line 234 | yes |
| Round 1 / 2 layout | point, V, len-prefixed r | `ecjpake_zkp_write` 313-365, `ecjpake_kkpp_write` | yes |
| Server round 2 prefix | `03 00 17` | `mbedtls_ecp_tls_write_group` line 695, `mbedtls_ecp_tls_read_group` line 595 | yes |
| Blinded secret multiply | `x · (b·n + s)`, b 16 random bytes | `ecjpake_mul_secret` 621-650 | yes (value mod n identical) |
| derived secret | `SHA256(K.x, 32 bytes)` | `mbedtls_ecjpake_derive_secret` 759-791, writes `x_bytes = (pbits+7)/8` | yes |
| **ZKP scalar r length** | always 32 bytes, zero-padded (`EcJpake.java:339-361`) | `len = mbedtls_mpi_size(&h)` line 352: **minimal length** | **no** |
| Trailing bytes on read | ignored (stream) | `if (p != end) → BAD_INPUT_DATA` lines 471, 606 | stricter |

Consequences and the required wrapper:

1. **Writing.** About 1 time in 256 per ZKP, mbedTLS writes a 31-byte r, so a round 1 is 329 bytes (about 1 in 128 handshakes) or a round 2 is 164 bytes (1 in 256). The cargo sizes are fixed at 167, and PumpX2's author found that the short round "gets zero-padded up to the fixed cargo size by the framing, which leaves a trailing junk byte that a strict peer … rejects -- so about 1 pairing in 256 failed" (`EcJpake.java:340-347`). Fix on the ESP32: after `mbedtls_ecjpake_write_round_one` check `olen == 330`, after `mbedtls_ecjpake_write_round_two` check `olen == 165`; if short, call the write again. Each call draws a fresh ZKP nonce (and round 1 fresh key pairs, because `ecjpake_kkp_write` generates the key pair at line 431; the reader accepts any r length 1..255, lines 279-287), so a retry succeeds with probability 255/256 per scalar. Cap at 8 tries and fail the pairing loudly if exceeded. The alternative, re-encoding r with a leading zero and fixing its length byte, also works and is wire-compatible (PumpX2 does exactly that), but the retry needs no parsing.
2. **Reading.** The pump may itself send minimal-length scalars. PumpX2 accepts a cargo up to 4 bytes shorter than nominal (`PacketArrayList.java:37-50, 233-243`) and zero-pads `Jpake2Response` back to 170 (`Jpake2Response.java:41-52`); its Java parser ignores trailing bytes, mbedTLS does not. So the reader must hand mbedTLS the **exact** round length: concatenate the 1a and 1b round bytes using each response's actual cargo length minus 2, then walk the length bytes (`[len][X] [len][V] [len][r]` twice for round 1, `3 + one KKP` for round 2) and truncate to the walked length before `mbedtls_ecjpake_read_round_one/two`. Whether the real pump frames short rounds short or zero-padded is unverified (PumpX2 handles both; `JpakeShortScalarTest.java:151-230` covers both forms); the walk handles both.
3. Everything else maps 1:1: `mbedtls_ecjpake_setup(ctx, MBEDTLS_ECJPAKE_CLIENT, MBEDTLS_MD_SHA256, MBEDTLS_ECP_DP_SECP256R1, code_ascii, 6)`, default point format uncompressed (`ecjpake.c:54`), `mbedtls_ecjpake_derive_secret` for the 32-byte secret (not `mbedtls_ecjpake_write_shared_key`, which returns raw K), `mbedtls_hkdf` and `mbedtls_md_hmac` for steps 3 and 4.

Nothing needs to be ported from Java beyond the state machine (about 150 lines of C). The ESP-IDF configuration option and its default are in section 5.

### 2.7 Pairing state machine for the firmware

```
NO_SECRET:   connect → MTU 185 → subscribe → bond → 1a → 1b → 2 → 3 → 4 → verify → store secret → READY
HAVE_SECRET: connect → MTU 185 → subscribe → (bond already stored, encrypt) → 3 → 4 → verify → READY
step 4 verify fails  → erase secret → NO_SECRET (needs the 6-digit code; show "PAIR AGAIN")
no reply 5 s on any auth step → disconnect, back off, retry; 3 failures in 120 s → show "PAIRING FAILED"
```

Run the 1a..4 exchange within one connection. If the link drops mid-handshake, start again from 1a (NO_SECRET) or 3 (HAVE_SECRET); the EC-JPAKE context is not reusable across connections.

### 2.8 Host test-vector strategy (run before touching the pump)

PumpX2's `cliparser` already contains a simulated pump: `jpake-server <code>` and `jpake-server-resume <code> <derivedSecretHex>` (`cliparser/src/main/java/com/jwoglom/pumpx2/cliparser/Main.java:224-229, 378-560`). It prints each server message as JSON with the exact BLE `packets` hex, and reads each client message as one line of concatenated packet hex from stdin (the `parse` path, `Main.java:881-911`). It verifies the client's key confirmation with the same HKDF/HMAC as the pump and prints `derivedSecret` and `serverNonce` on success.

Harness for the firmware ship:

1. Build `cliparser` (`./gradlew :cliparser:installDist` or `scripts/cliparser.sh`, JDK 11+; AGENTS.md of PumpX2 lists the commands).
2. Compile the firmware's protocol core (framing, reassembly, JPAKE state machine, response parsers) for the host against the same mbedTLS version as ESP-IDF (it is plain C; build it with the host compiler and a `mbedtls_config.h` that enables `MBEDTLS_ECJPAKE_C`, `MBEDTLS_ECP_DP_SECP256R1_ENABLED`, `MBEDTLS_HKDF_C`).
3. A small Python driver connects the two over pipes: it feeds the server's `packets` to the C client as notifications and the C client's writes to `jpake-server` as a line. Pass = `jpake-server` prints `derivedSecret` equal to the C client's derived secret, and the C client verifies `serverHashDigest`.
4. Run 2,000 handshakes with random codes. Expected: 0 failures. Without the section 2.6 retry, about 1 in 128 would fail on the mbedTLS write side; with a deliberately short server round (PumpX2's `JpakeShortScalarTest` mock inputs) the C reader must still pass.
5. Run `jpake-server-resume` with the stored secret to test the reconnect path (rounds 3 and 4 only).
6. Negative tests: wrong code must fail at step 2 or 4 (mbedTLS ZKP verify or HMAC mismatch), never crash.
7. Framing and parser vectors: the captures in section 1.1 plus `cliparser parse <hex>` and `cliparser encode <txId> CurrentEGVGuiDataRequest` for any further request, compared byte for byte with the C encoder. The JUnit files under `messages/src/test/java/…/response/currentStatus/` hold real captures for every status response used in section 3.

Also unit-test the C side alone with the Python `frame()`/`crc16()`/`hkdf()` above.

## 3. Read-only status messages

All on CURRENT_STATUS, unsigned, empty request cargo unless noted. Opcodes are given as PumpX2 writes them (signed Java byte) and as the unsigned wire byte. "Need" is for the riding display.

| Request (op) | Response (op, size) | Response cargo (little-endian) | Need | Source |
| --- | --- | --- | --- | --- |
| `CurrentEGVGuiDataRequest` (34 = 0x22) | `CurrentEGVGuiDataResponse` (35 = 0x23, 8) | `u32 readingTime` (s since 2008-01-01 00:00, pump local clock) · `u16 mg/dL` · `u8 status` (0 INVALID, 1 VALID, 2 LOW, 3 HIGH, 4 UNAVAILABLE) · `i8 trendRate` | **core** | `response/currentStatus/CurrentEGVGuiDataResponse.java:13-101` |
| `TimeSinceResetRequest` (54 = 0x36) | `TimeSinceResetResponse` (55 = 0x37, 8) | `u32 currentTime` (pump's user clock, s since 2008) · `u32 timeSinceReset` (s since pump reset) | **core**, for data age | `TimeSinceResetResponse.java:18-72` |
| `HomeScreenMirrorRequest` (56 = 0x38) | `HomeScreenMirrorResponse` (57 = 0x39, 9) | `u8 cgmTrendIcon` (0 none, 1 ⇈, 2 ↑, 3 ↗, 4 →, 5 ↘, 6 ↓, 7 ⇊) · `u8 cgmAlertIcon` (… 13 OUT_OF_RANGE, 14 FAILED_SENSOR, 15 TRIPLE_DASHES, 16 LOW, 17 HIGH, 255 NO_ERROR) · 5 status icons · `u8 remainingInsulinPlus` · `u8 cgmDisplayData` | **core**: the pump's own arrow | `HomeScreenMirrorResponse.java:10-117, 143-160` |
| `CGMStatusRequest` (80 = 0x50) | `CGMStatusResponse` (81 = 0x51, 10) | `u8 sessionState` (0 stopped, 1 start pending, 2 active, 3 stop pending) · `u32 lastCalibration` · `u32 sensorStarted` · `u8 transmitterBattery` (0 unavailable, 1 error, 2 expired, 3 ok, 4 out of range) | useful: "SENSOR OFF / WARMUP" | `CGMStatusResponse.java:14-43, 69-119` |
| `ApiVersionRequest` (32 = 0x20) | `ApiVersionResponse` (33, 4) | `u16 major` · `u16 minor` | log + setup page | `ApiVersionResponse.java:11-55` |
| `PumpVersionRequest` (84 = 0x54) | `PumpVersionResponse` (85, 48) | `u32 armSwVer`, …, `u32 serialNum` at 16, … | setup page only | `PumpVersionResponse.java:11-58` |
| `CurrentBatteryV2Request` (−112 = 0x90) | `CurrentBatteryV2Response` (−111 = 0x91, 11) | `u8 batteryAbc` · `u8 batteryIbc` (percent) · `u8 charging` · … | optional | `CurrentBatteryV2Response.java:21-61` |

Request bytes, for example `CurrentEGVGuiDataRequest` at txId 3: one BLE write of `00 03 22 03 00 69 71` (verified, section 1.1). A typical response notification: `00 32 23 32 08 c8 7c 13 1c 7b 00 01 ff 5e b5`.

**Do not use `CurrentEgvGuiDataV2Request` (0xC0).** PumpX2 marks it `minApi = API_FUTURE` (`request/currentStatus/CurrentEgvGuiDataV2Request.java:10-17`): it is a message seen from Tandem's app that PumpX2 cannot tie to a known firmware. The response layout is identical to the v1 message. Treat it as a later experiment, only if v1 ever returns `ErrorResponse` code 6 (bad opcode).

**Glucose value and units.** `mg/dL` is an integer; for mmol/L divide by 18.0 (Ridgeline does the same conversion). Show the reading only when `status == VALID`; `LOW`/`HIGH` mean below or above the sensor range (show "LO"/"HI"), `INVALID`/`UNAVAILABLE` show "---". The units shown should be a setup-page choice, defaulting to mmol/L (what the Ridgeline report uses); the pump's own unit setting is not readable from the messages above.

**Trend.** Prefer `HomeScreenMirrorResponse.cgmTrendIcon`: it is the arrow the pump itself draws. Fall back to `trendRate` with ControlX2's mapping (`controlX2/db/src/main/java/com/jwoglom/controlx2/sync/xdrip/models/XdripSgvPayload.kt:29-39`: ≤ −3 ⇊, ≤ −2 ↓, ≤ −1 ↘, < 1 →, < 2 ↗, < 3 ↑, else ⇈). The unit of `trendRate` is not documented in either repo (it behaves like mg/dL per minute); mark as unverified.

**Data age.** `ageSeconds = (TimeSinceReset.currentTime + secondsSinceThatResponse_onESP32) − EGV.readingTime`. Both times are on the pump's clock, so the reader needs no RTC and is unaffected by the pump's time zone. Refresh `TimeSinceReset` on every connection and every 30 minutes, and on the `TIME_CHANGE` qualifying event. Also track `secondsSinceLastPumpContact` from the ESP32's own monotonic clock (`esp_timer_get_time`), which keeps counting even when the link is down.

**Signing after auth.** None of these messages are signed (`signed` defaults to false in `annotations/MessageProps.java:22`; only CONTROL requests set it). `BTResponseParser.parse` checks an HMAC only when `message.signed()` (`bluetooth/BTResponseParser.java:33-43`, `PacketArrayList.java:132-149`). So the reader needs the JPAKE login, but not the HMAC-SHA1 signing code, `pumpTimeSinceReset` tracking for signatures, or `serverNonce3` storage.

### 3.1 How ControlX2 sequences them

- After auth, PumpX2 sends `ApiVersionRequest`, `PumpVersionRequest`, `TimeSinceResetRequest` (`android/bluetooth/TandemPump.java:259-269`); ControlX2 adds them only if not cached (`controlX2/pumpcomm/src/main/java/com/jwoglom/controlx2/pump/PumpCommHandler.kt:479-494`).
- New data is **pushed** as qualifying events: the pump notifies QUALIFYING_EVENTS with a 4-byte LE bitmask (`response/qualifyingEvent/QualifyingEvent.java:59-184`). PumpX2 clears the characteristic by writing `00 00 00 00` (`TandemBluetoothHandler.java:568-586, 935-947`) and ControlX2 sends every "suggested handler" request for each event (`PumpCommHandler.kt:335-354`). The relevant ones: `CGM_CHANGE` (0x8000) → `CGMStatus`, `CurrentEGVGuiData`, `HomeScreenMirror`; `HOME_SCREEN_CHANGE` (0x20) → also `CurrentEGVGuiData` and `HomeScreenMirror`; `TIME_CHANGE` (0x100) → `TimeSinceReset`; `PUMP_COMMUNICATIONS_SUSPENDED` (0x80000): ControlX2 pauses sends for 5 s (`PumpCommHandler.kt:343-346`, `RateLimitConfig.kt:11-15`).
- ControlX2's only timer poll is every 5 minutes, for battery, IOB, insulin and history status (`controlX2/mobile/src/main/java/com/jwoglom/controlx2/CommService.kt:153-174`); its dashboard fetches `HomeScreenMirror`, `CGMStatus`, `CurrentEGVGuiData` when shown (`mobile/…/presentation/screens/sections/Dashboard.kt:268-272`). It rate-limits to 10 requests/s, burst 15 (`RateLimitConfig.kt:11-15`).

Reader schedule (recommendation): on `CGM_CHANGE` or `HOME_SCREEN_CHANGE`, send `CurrentEGVGuiData` then `HomeScreenMirror` (one in flight at a time, 300 ms response timeout, one retry). Independently poll `CurrentEGVGuiData` every 60 s as a safety net, because a missed notification must never freeze the display; a reading is 8 bytes, so the cost is negligible. `CGMStatus` on connect and on `CGM_CHANGE`. `TimeSinceReset` on connect, on `TIME_CHANGE` and every 30 min. Never more than 2 requests per second.

## 4. Connection behaviour

Provable from source:

- **One link, shared on one phone.** PumpX2's "connection sharing" exists because the official app and PumpX2 on the **same phone** share one BLE connection to the pump; PumpX2 detects responses to txIds it never sent and stops its own auth, because "If we send a CentralChallenge then the pump closes the BT connection since it knows we've already authenticated" (`TandemBluetoothHandler.java:635-668`, `TandemPump.java:91-95`). Nothing in either repo connects two separate centrals to the pump at the same time.
- **Bond required.** Auth starts only when the BLE bond exists (`TandemPump.java:102-130`); a link that drops before bonding is classed as "pairing incomplete or missed prompt" and reconnect stops until the user acts (`TandemBluetoothHandler.java:1111-1133`).
- **Pairing mode.** First pairing needs the pump on its Pair Device screen (MTU comment at `:328-329`; `PumpReadyState` "pick up and tap" / "enter pin code" states).
- **Reconnect.** PumpX2 reconnects with 250 ms initial delay ×1.5 per attempt (`:1080, 1098, 1146-1151`), plus a 5 s retry after a failed connect (`:1084-1096`). Android's background autoConnect took "122s-928s" to latch in their logs, so PumpX2 also runs an address-filtered scan (`:1260-1269`). The ESP32 has no such OS layer: scan for the stored address with a continuous low-duty scan and connect directly.
- **Supervision timeouts.** The Mobi renegotiates to 30 ms interval, latency 29, 2 s timeout about 15 s after connect, and "That 2s supervision timeout causes frequent CONNECTION_TIMEOUT drops"; PumpX2 re-asserts its HIGH profile (5 s timeout) every 10 s (`:989-1013, 108, 195-221`). Whether the X2 does the same is unverified; the reader should log every connection parameter update.
- **Busy pump.** The pump rejects connection parameter updates with INSUFFICIENT_AUTHORIZATION during a bolus or cartridge workflow (`:989-995, 870-905`). The reader must treat a refused update as harmless and keep reading.
- **Timing limits.** 5 s for the first auth reply (`:443-485`); 3 initial failures per 120 s (`:1038-1039`); qualifying events every few seconds while the pump is active.

Unverified (to test on the bench, section 9 M3): whether the pump accepts a second simultaneous mobile connection; whether pairing the reader removes the Tandem app's pairing (and vice versa); whether a stored `derivedSecret` stays valid across pump reboots, firmware updates or after another device pairs. Section 10 adds what the issue trackers say. Plan for the worst case: the reader and the Tandem app cannot both be paired, and re-pairing with the 6-digit code is a normal, supported path in the firmware (Wi-Fi setup page, section 7.6).

## 5. Platform, power and resources (E290)

### 5.1 Framework choice (decides whether EC-JPAKE is available)

| Build | mbedTLS | `MBEDTLS_ECJPAKE_C` / `HKDF_C` | Power management | Verdict |
| --- | --- | --- | --- | --- |
| **ESP-IDF v5.4 / v5.5** | 3.6.2 / 3.6.3 | Kconfig `CONFIG_MBEDTLS_ECJPAKE_C` (`components/mbedtls/Kconfig` v5.4 line 1011, `default n`, verified) and `CONFIG_MBEDTLS_HKDF_C` (line 1142, `default n`): set both to `y` | `CONFIG_PM_ENABLE` + tickless idle available | **recommended** |
| ESP-IDF v6.0 / master | 4.0 / 4.1 | ecjpake header moved to `mbedtls/private/`; only the PSA PAKE API is public; HKDF Kconfig gone | yes | avoid for now |
| Arduino-ESP32 3.1–3.3.x (IDF 5.3–5.5) | 3.6.x | enabled in the prebuilt libs (`esp32-arduino-lib-builder` `configs/defconfig.common` release/v5.5 lines 93-95: `CONFIG_MBEDTLS_KEY_EXCHANGE_ECJPAKE=y`, `CONFIG_MBEDTLS_ECJPAKE_C=y`, `CONFIG_MBEDTLS_HKDF_C=y`, verified) | **off** in prebuilt libs (`PM_ENABLE` default n) | works for M1-M3; no light sleep without a custom build |
| Arduino-ESP32 3.0.x | 3.4 | not enabled | off | no |
| Arduino-ESP32 4.0.0 (2026-11-19, IDF 6.1) | 4.1.1 | ecjpake private | — | no |

So: **ESP-IDF v5.5 with the IDF NimBLE host**, pinned in the firmware repo. mbedTLS's ecjpake code depends only on ECP, bignum and MD; if a future build drops it, vendoring `ecjpake.c` from mbedTLS 3.6 is a contained fallback.

ESP32-S3 has MPI (bignum) acceleration (`SOC_MPI_SUPPORTED`, `MBEDTLS_HARDWARE_MPI` default y) but no ECC hardware, so P-256 point maths runs in software. A full pairing is roughly 15-20 scalar multiplications; expect on the order of 1-2 s at 240 MHz (estimate, measure in M1). Hold a `ESP_PM_CPU_FREQ_MAX` lock during the handshake. A reconnect (rounds 3/4) is only HMAC/HKDF and is instant.

Key sdkconfig for the firmware (names from the agent research, Kconfig paths in IDF v5.4/v5.5):

```
CONFIG_MBEDTLS_ECJPAKE_C=y
CONFIG_MBEDTLS_HKDF_C=y
CONFIG_MBEDTLS_ECP_DP_SECP256R1_ENABLED=y
CONFIG_BT_ENABLED=y
CONFIG_BT_NIMBLE_ENABLED=y
CONFIG_BT_NIMBLE_ROLE_CENTRAL=y
CONFIG_BT_NIMBLE_ROLE_PERIPHERAL=y      # needed: NimBLE receives notifications in its GATT server
CONFIG_BT_NIMBLE_ROLE_BROADCASTER=n
CONFIG_BT_NIMBLE_NVS_PERSIST=y          # bond keys in NVS (default n!)
CONFIG_BT_NIMBLE_SM_SC=y
CONFIG_BT_NIMBLE_ATT_PREFERRED_MTU=185   # what PumpX2 and iOS request
CONFIG_BT_NIMBLE_MAX_CONNECTIONS=1
CONFIG_BT_NIMBLE_MAX_CCCDS=8             # 7 subscriptions
CONFIG_ESP_TASK_WDT_EN=y
CONFIG_ESP_BROWNOUT_DET=y
CONFIG_ESP_SYSTEM_PANIC_PRINT_REBOOT=y
# phase M6 only:
CONFIG_PM_ENABLE=y
CONFIG_FREERTOS_USE_TICKLESS_IDLE=y
CONFIG_RTC_CLK_SRC_EXT_CRYS=y            # if the 32.768 kHz crystal is fitted
CONFIG_BT_CTRL_MODEM_SLEEP=y
CONFIG_BT_CTRL_MODEM_SLEEP_MODE_1=y
CONFIG_BT_CTRL_LPCLK_SEL_EXT_32K_XTAL=y
```

NimBLE host calls the reader needs: `ble_gap_connect`, `ble_gattc_exchange_mtu`, `ble_gap_security_initiate` (bond: `sm_bonding=1`, `sm_sc=1`, IO capability NoInputNoOutput first; see section 11 item 1), `ble_gattc_disc_all_svcs` / `_chrs`, CCCD writes for notifications, `ble_gattc_write_flat` (write **with** response), `ble_gap_update_params`, `ble_gap_terminate`. (NimBLE-Arduino's `writeValue` defaults to write *without* response; pass `true` if that library is used.)

### 5.2 Connection interval

The ESP32 is the central, so it chooses the connection parameters and must wake for every connection event; peripheral latency only lets the pump skip events. Recommended:

- During pairing and status bursts: 15-30 ms interval (fast handshake).
- Steady riding: 50-100 ms interval, latency 0, supervision timeout 6 s (`ble_gap_update_params`, timeout 600 × 10 ms). 6 s rides through body blocking and short range dips; the Mobi's 2 s timeout is what caused PumpX2's drop problem (PR #153).
- Accept any pump-initiated update; log it; if the pump drops the timeout below 4 s and drops follow, re-request after 10 s (never during a status exchange).

Whether the X2 accepts a central-requested change is unverified (section 11 item 4).

### 5.3 Power budget

Datasheet worst case 108 mA (no power management) gives about 28 h from the 3000 mAh cell, already enough for any ride. Estimates with management (to be measured in M6; light-sleep floors from ESP-IDF `examples/bluetooth/nimble/power_save/README.md` release/v5.5, verified: ESP32-S3 modem sleep 17.9 mA, light sleep 3.3 mA with main XTAL, 230 µA with 32 kHz XTAL; those are advertising-example floors, not central averages):

| Mode | Estimated average | Runtime on 3000 mAh (≈ 2,700 mAh usable when cold) |
| --- | --- | --- |
| No PM, 240 MHz | 50-108 mA | 1-2 days |
| CPU 80 MHz, BLE modem sleep, no light sleep | 20-30 mA | 4-5 days |
| Auto light sleep, 32 kHz crystal, 100 ms interval | 1.5-4 mA | 4-10 weeks |
| E-paper: one partial refresh per minute plus a full every 5 | about +0.3-0.5 mA | — |

Recommendation, reliability first: ship M1-M5 at 80 MHz with modem sleep and no automatic light sleep. That is already several riding days per charge and removes a class of timing bugs (light sleep plus BLE plus SPI e-paper). Turn on auto light sleep in M6 only if a 24 h soak shows no extra link drops. Light sleep with a held connection needs the 32.768 kHz crystal: the E290 schematic (V0.3) shows X1 32.768 kHz on XTAL_32K_P/N, but whether it is fitted on shipped boards is unverified; the IDF boot log reports which clock it found (and falls back to the main XTAL, which works but keeps more current). The internal RC oscillator cannot hold a BLE connection.

Display power: `VEXT` (GPIO18, active high) powers the e-paper only; switch it off between refreshes (the panel keeps its image) and keep the SSD1680 in deep sleep. Battery: `GPIO7` ADC behind a 390 k/100 k divider (×4.9) gated by `ADC_CTRL` GPIO46 (high = enable); enable, wait 1 ms, sample ×16, disable. Calibrate against a meter (Heltec's factory test uses 4.01, Meshtastic 4.9 × 1.03; both cited in the agent research).

### 5.4 Wi-Fi and BLE apart

Setup mode and riding mode are separate boots (section 7.6). In riding mode the Wi-Fi driver is never initialised, which saves about 50-100 KB RAM and removes coexistence arbitration from the BLE timing. Pairing runs in riding mode's BLE stack after the setup page has handed over the code (stored in RTC memory across the restart, erased once used).

### 5.5 RAM and flash budget (estimates)

| Item | RAM | Flash |
| --- | --- | --- |
| NimBLE host + controller, 1 connection | 50-70 KB | 250-350 KB |
| mbedTLS ECP P-256 + ECJPAKE + SHA/HMAC/HKDF | 5-15 KB heap during pairing | 60-90 KB |
| Protocol core, supervisor | < 10 KB | < 60 KB |
| Frame buffer 296 × 128 × 1 bit | 4.7 KB (×2 for partial diff) | — |
| Fonts (pre-rendered 1-bit glyphs, 3 sizes) | — | 30-80 KB |
| Ride ring buffer, 12 h | 1.2 KB | — |
| Setup boot only: Wi-Fi + HTTP server | 60-100 KB | 400-600 KB |

The S3 has 512 KB SRAM; riding mode uses a fraction, and the 8 MB PSRAM is not needed (leave it unused on the riding path). Partition table for 16 MB flash: NVS 64 KB, PHY init, `factory` 3 MB, `ota_0` 3 MB (for later OTA), `coredump` 64 KB (post-mortem of vibration crashes, read from the setup page).

## 6. Safety: messages the firmware must never build

The reader must be incapable of changing therapy. Use an **allowlist**, not a denylist: the encoder table in the firmware contains only these requests, and `send()` asserts the `(characteristic, opcode)` pair is in it before writing.

| Characteristic | Allowed opcodes (wire byte) |
| --- | --- |
| AUTHORIZATION `…FFF9` | 0x20 Jpake1a, 0x22 Jpake1b, 0x24 Jpake2, 0x26 Jpake3SessionKey, 0x28 Jpake4KeyConfirmation |
| CURRENT_STATUS `…FFF6` | 0x20 ApiVersion, 0x22 CurrentEGVGuiData, 0x36 TimeSinceReset, 0x38 HomeScreenMirror, 0x50 CGMStatus, 0x54 PumpVersion, 0x90 CurrentBatteryV2 (optional) |
| QUALIFYING_EVENTS `…FFF7` | write `00 00 00 00` only (clears the event flags, as PumpX2 does) |
| CCCD descriptors | enable notifications |
| CONTROL `…FFFC`, CONTROL_STREAM `…FFFD`, HISTORY_LOG `…FFF8` | **no writes at all** |

Additional guards:

- The firmware contains no HMAC-SHA1 signing function. Every therapy-changing message is signed (`Packetize.java:51-79`), so without a signer the pump would reject even a mistaken write. This is defence in depth, not the primary guard.
- The CONTROL and CONTROL_STREAM UUIDs exist in the firmware only as subscription targets; a compile-time check (`static_assert` on the table) proves no table row has those characteristics.
- A host unit test iterates every PumpX2 request class (`cliparser listallcommands`) and checks that none of the denylisted opcodes below encodes to bytes the firmware would send.

Denylist for the test, from the `@MessageProps` extraction (138 request classes; 65 on CONTROL or signed). In **bold** the 14 that PumpX2 itself flags `modifiesInsulinDelivery = true` (gated by `PumpStateSupplier.actionsAffectingInsulinDeliveryEnabled`, `Packetize.java:63-65`): **AdditionalBolus (−6)**, **CreateIDP (−26)**, **DeleteIDP (−82)**, **EnterChangeCartridgeMode (−112)**, **EnterFillTubingMode (−108)**, **FillCannula (−104)**, **InitiateBolus (−98)**, **RenameIDP (−88)**, **ResumePumping (−102)**, **SetActiveIDP (−20)**, **SetModes (−52)**, **SetTempRate (−92)**, **StopTempRate (−90)**, **SuspendPumping (−100)**. Also therapy- or alert-relevant though not flagged: BolusPermission (−94), BolusPermissionRelease (−16), CancelBolus (−96), RemoteCarbEntry (−14), RemoteBgEntry (−74), ChangeControlIQSettings (−54), SetMaxBasalLimit (−120), SetMaxBolusLimit (−122), SetIDPSegment (−86), SetIDPSettings (−84), SetQuickBolusSettings (−46), SetSleepSchedule (−50), CgmHighLowAlert (−62), CgmOutOfRangeAlert (−58), CgmRiseFallAlert (−60), SetLowInsulinAlert (−34), SetAutoOffAlert (−32), SetPumpAlertSnooze (−44), DismissNotification (−72), ChangeTimeDate (−42), SetSensorType (−64), SetG6TransmitterId (−80), SetDexcomG7PairingCode (−4), StartDexcomG6SensorSession (−78), StopDexcomCGMSensorSession (−76), PrimeTubingSuspend (−18), ExitChangeCartridgeMode (−110), ExitFillTubingMode (−106), DisconnectPump (−66), ActivateShelfMode (−70), FactoryReset (−24), FactoryResetB (124), SetPumpSounds (−28), PlaySound (−12), SetBgReminder (−40), SetSiteChangeReminder (−36), SetMissedMealBolusReminder (−38), UserInteraction (−124), SetConfigurableFeature (116), SetRuntimeConfig (122), SendTipsControlGenericTest (118), JoinFSL3 (120), StreamDataPreflight (−126), and on CURRENT_STATUS the non-read requests `CreateHistoryLogRequest` (126) and `HistoryLogRequest` (60, starts a history stream). Source: every class under `messages/request/control/` plus those two; extraction script in section 1.

## 7. Reliability design (weighted above everything else)

The owner's words: "I want this setup to be as reliable as possible." Reliability here has one overriding meaning: **the screen never shows a glucose number that a rider could take for current when it is not.** Second: recover by itself from every fault, without the rider touching it.

### 7.1 The e-paper hazard

E-paper keeps its last image with no power. If the ESP32 hangs, browns out, or the battery dies, the last reading stays on the screen indefinitely and looks exactly like a live one. This is the most dangerous failure mode of the whole device, and no watchdog can fix a dead battery. Defences, all required:

1. **The reading's own clock time is always drawn next to the value** (for example `14:32`, from the pump's clock, `EGV.readingTime`). A frozen screen then carries its own evidence. A relative age ("3 min") alone is not enough, because a frozen "3 min" stays "3 min".
2. **Relative age is drawn too**, and updated at least every minute while running (partial refresh), so a live screen visibly changes.
3. **Every controlled stop draws "NO DATA" first**: low battery, entering setup mode, user power-off, firmware panic handler where possible, and before any deliberate `esp_restart()`. On low battery (section 7.4) the screen is replaced by a full-screen "OFF – BATTERY" image before deep sleep.
4. **Boot screen is "NO DATA – CONNECTING"**, drawn before BLE starts. After any reset (watchdog, brown-out, vibration glitch) the old value is erased within about 2 s of power returning.
5. **A live-ness marker**: a small block whose position steps every partial refresh (once a minute). On a frozen screen it does not move. Cheap, and visible at a glance.

### 7.2 Staleness rules (shown, never hidden)

| Condition | Screen |
| --- | --- |
| age ≤ 6 min, link up, status VALID | value large, black on white, arrow, `14:32`, `2m` |
| 6 min < age ≤ 15 min | value drawn **outlined / hatched** with a full-width inverted bar `OLD 9 MIN`; arrow removed (a trend arrow on old data is misleading) |
| age > 15 min | value removed; `---` with `LAST 14:32 (23 MIN)` in small text; inverted `NO CURRENT DATA` bar |
| BLE link down | inverted `NO PUMP LINK 2m` bar, plus the rules above by age (the value still ages out) |
| status LOW / HIGH | `LO` / `HI` in the large digits |
| status INVALID / UNAVAILABLE, or CGM session not active | `---` and the reason (`SENSOR OFF`, `WARMUP`, `NO CGM`) |
| pump clock unknown (no `TimeSinceReset` yet this boot) | no value; `SYNCING` |

The 6 and 15 minute thresholds should be compile-time constants (CGM readings arrive every 5 min; one missed reading gives 10 min). Age is computed from the pump clock (section 3), so it is right even if the ESP32 rebooted.

### 7.3 Recovery from link loss

- Supervisor state machine in one FreeRTOS task: `BOOT → SCAN → CONNECT → BOND/ENCRYPT → AUTH(3,4 or full) → READY → (drop) → BACKOFF → SCAN`.
- Backoff: 0.5 s, 1, 2, 4, 8 s, then every 10 s forever while riding. Never give up: "pump out of range" (rider walks away from the bike, pump under jacket) is normal and the reader must reattach unaided when the pump returns.
- Per-step timeouts: connect 10 s, MTU/subscribe 5 s, each auth step 5 s (PumpX2 uses 5 s), each status request 2 s with one retry. A timeout always tears the connection down and goes to BACKOFF; there is no state the machine can sit in forever. A second watchdog in the supervisor: if `READY` has not been reached for 10 minutes while the pump is being seen in scans, do a full BLE stack deinit/reinit; after 30 minutes, `esp_restart()` (drawing NO DATA first).
- Auth failure classes: `step 4 HMAC mismatch` → the stored secret is dead: erase it, show `PAIR AGAIN` (needs the Wi-Fi setup page and the pump's 6-digit code). `ErrorResponse 9` (invalid authentication) → same. Anything else → retry with backoff; after 5 consecutive auth failures with the secret, show `PAIRING PROBLEM` but keep retrying (a pump reboot can make the first attempts fail, unverified).
- Bond loss: if encryption fails with a missing-key / PIN-or-key-missing error, delete the BLE bond for that address and re-bond once; if that fails, show `PAIR AGAIN`.
- Never send anything on an unencrypted link before the bond is restored.

### 7.4 Watchdogs, brown-out and resets

- **Task watchdog** on the supervisor, BLE host and display tasks (`CONFIG_ESP_TASK_WDT_EN`, 10 s; the display task feeds it around each refresh). **Interrupt watchdog** on (default). **RTC watchdog** in the bootloader on (protects against bootloader hangs).
- **Brown-out detector** on at the highest threshold that does not trip during e-paper refresh and BLE TX on a sagging cell (start at 2.7 V level, `CONFIG_ESP_BROWNOUT_DET_LVL_SEL`, and measure). Brown-out resets are better than running with corrupted RAM.
- **Low battery**: read the battery ADC every minute (averaged). At a threshold to be measured on the bench (starting point 3.45 V under load), draw `OFF – BATTERY` and enter deep sleep with BLE off. Do not resume until the voltage recovers above a higher threshold (hysteresis 0.15 V), so a cold cell does not cause a boot loop.
- **Reset reason** (`esp_reset_reason()`) logged to a small NVS ring (last 16 entries with uptime) and shown on the setup page. This is how vibration-induced resets will be found.
- **Vibration**: every boot path must be fast and idempotent: from reset to "NO DATA" on screen in ≤ 2 s, to first reading in ≤ 15 s with a stored secret (to be measured). Store nothing at runtime except: the BLE bond (NimBLE NVS store, written only during bonding), the 32-byte JPAKE secret plus pump address (one NVS blob with a version byte and CRC32, written once after successful pairing), the display units, the reset-reason ring. NVS writes are atomic per key, so a reset mid-write leaves the old value. No writes during normal riding means no flash wear and no corruption window.
- **Firmware panics**: `CONFIG_ESP_SYSTEM_PANIC_PRINT_REBOOT`; a panic handler hook cannot safely drive SPI e-paper, so rely on the boot screen (7.1 item 4).
- **Mechanical**: the battery connector and the display FPC are the likely intermittent contacts. A momentary battery disconnect is a brown-out reset; the boot path above covers it. Hot glue / strain relief is the 3D-files task's concern.

### 7.5 Ring buffer for the ride graph

RAM only, as the plan says: up to 12 h of 5-minute readings (144 × 8 bytes). Key each sample by the pump's `readingTime`, de-duplicate (events and polling both fetch the same reading), and plot by time, so gaps (link loss) appear as gaps, never as a straight line joining two real points. Optionally mirror it into RTC slow memory (8 KB) so a watchdog or brown-out reset that keeps RTC power does not lose the graph; validate it with a magic number and CRC after reset and discard it if the pump clock disagrees.

### 7.6 Setup mode (Wi-Fi) kept apart from riding

Enter setup only by holding the user button at boot. Setup: draw `SETUP – WIFI` and the AP name and password on the e-paper, start a soft AP and a single-page HTTP server: enter the 6-digit code, choose units, show pump serial/API version, reset reasons, battery voltage, and a "forget pump" button. Pairing itself runs with Wi-Fi off: the page stores the code in RTC memory and the firmware restarts (`esp_restart()`) into riding mode, which finds the code, runs the full JPAKE, erases the code, and draws the result. Wi-Fi and BLE are never active together, which avoids coexistence time-slicing during the time-critical handshake and keeps the riding image free of the Wi-Fi stack's RAM.

The pairing code exists only while the pump shows its Pair Device screen, so the order for the rider is: hold the button at boot, join the reader's Wi-Fi on the phone and open the page, open Pair Device on the pump, type the 6 digits it shows, press Pair. The page confirms the code was received; from then on the e-paper shows the pairing steps (`BONDING`, `JPAKE 1/4` … `PAIRED`), because Wi-Fi is off during pairing. Whether the pump's code times out, and how long its pairing window stays open, is unverified.

## 8. Display (legibility over beauty)

Hardware facts (from the platform research; panel datasheet `resource.heltec.cn/download/HT-VME290/DEPG0290BNS800F6_V2.1.pdf`): panel DKE **DEPG0290BNS800F6**, controller **SSD1680Z8**, 296 × 128 1-bit, hard-coat antiglare, reflective; **operating 0 to +50 °C**, full update about 4 s at 25 °C; built-in temperature sensor. Pins: MOSI 1, CLK 2, CS 3, DC 4, RST 5, BUSY 6, VEXT 18. User button GPIO21.

### 8.1 Layout (landscape, 296 × 128)

```
+--------------------------------------------------------------+
| 14:32   2m                           PUMP OK         [|||  ] |  y 0-19: status bar (inverted when anything is wrong)
+---------------------------------------------+----------------+
|                                             |      /\        |
|   1 2 . 4                                   |     /  \       |  arrow 80 x 56, filled, 8 px strokes
|   (digits ~90 px tall, 12 px strokes)       |    /____\      |
|                                             +----------------+
|                                             | ~~~___/^^      |  2 h sparkline 92 x 44, 3.9 and 10.0 lines dotted
+---------------------------------------------+----------------+
```

- Glucose digits: about 90 px tall (about 20 mm on the 67 mm wide active area, readable at arm's length plus), bold, no anti-aliasing, stroke at least 10 px. Pre-render a 1-bit font for `0-9 . - L O H I` only. mmol/L shows one decimal (`12.4`); mg/dL shows three digits.
- Arrow: a solid filled shape from the pump's own trend icon (7 shapes plus none), never a thin line arrow. ⇈ and ⇊ are two stacked solid arrows.
- Status bar: the reading's pump-clock time (`14:32`) and age (`2m`) always present, then the single most important problem in words (`NO PUMP LINK`, `OLD 9 MIN`, `SENSOR OFF`, `LOW BATT`), inverted (white on black) whenever it is not `PUMP OK`.
- Ride graph: the plan's "short on-screen graph of the current ride" as a sparkline of the last 2 h in the lower right, with dotted target lines; gaps drawn as gaps. It is secondary and small by design; the number and arrow carry the information.
- No decoration, no icons that need learning, no grey (1-bit panel: dithering reads as noise in sunlight).
- Black on white. Reflective e-paper is at its best in direct sun; a white background maximises contrast there.

### 8.2 Stale and fault states

Exactly the table in section 7.2. Every state that is not "current" changes the screen shape (inverted bar, outlined or removed digits), not only a word, so it is recognisable in a glance at speed. A gloved, vibrating rider reads shapes, not text.

Added after the moonshot review (G1, G2, G6), still display only: a value at or below the low threshold (default 3.9 mmol/L, set on the setup page), `LO`, or the pump's LOW alert icon for the current reading turns the **whole screen** black with white digits and the bar `LOW GLUCOSE`. `FALLING FAST` and `HIGH GLUCOSE` take the bar only. `PUMP OK` never shows beside any of them. The live-ness marker is now a 6 px strip over the full height, jumping between the left and right edges on every refresh, and the pump's current time shows as `NOW 14:34` under the arrow. The firmware README has the full screen table.

### 8.3 Refresh strategy

- Partial refresh for the age text and live-ness marker once a minute, and for a new reading.
- Full refresh (0x22 = 0xF7, which loads the temperature-matched OTP waveform) after every 5 partial refreshes (Good Display recommends 5 for SSD1680 panels; Meshtastic uses 7-10 on this exact board), on every state change between "current" and any stale or fault state, and on a short press of the user button (manual ghost clear with a gloved thumb).
- Partial and "fast" refreshes on this panel use custom LUTs written by the MCU (heltec-eink-modules `0xCF` fast mode, Meshtastic's driver) that are **not temperature-compensated**; only the full refresh uses the panel's own temperature table.
- Put the SSD1680 into deep sleep and drop `VEXT` between refreshes.
- Library: Heltec's `DEPG0290BxS800FxX_BW` class supports full refresh only; `heltec-eink-modules` (`EInkDisplay_VisionMasterE290`) supports full and fast modes; upstream GxEPD2 has no class for this panel (Meshtastic's fork uses `GxEPD2_290_BN8`). A small SSD1680 driver of our own (about 300 lines: init, RAM write, 0x22/0x20 update, BUSY wait with a 10 s timeout that reports a display fault instead of hanging) is less risk than adapting a library, and makes the refresh policy explicit.

### 8.4 Cold and heat

- The panel is rated 0-50 °C. Below about 10 °C refresh slows and ghosting grows; below 0 °C behaviour is unspecified (the SSD1680 skips the update when no temperature range matches).
- Policy: read the controller's internal temperature (command 0x18, internal sensor) before each refresh. Below 10 °C use **full refreshes only** (temperature-compensated), at most one per new reading plus one per 5 minutes for the age text, and draw the age in the status bar with minute resolution only. Below 0 °C add `COLD` to the status bar: the image may lag and the rider must not trust it more than the pump.
- A BUSY wait longer than 10 s is a display fault: log it, try once more after a full re-init, then show nothing new (the boot and NO DATA rules still apply on recovery).
- Heat: in direct sun a dark case drives the panel past 50 °C. Light-coloured case (the plan already says so); the 3D task should leave an air gap behind the board.

### 8.5 Constraints for the 3D-files task

- Window: 3 mm UV-stabilised clear polycarbonate close to the panel (0.8 mm foam tape), flat, matte or anti-glare film optional; keep the full 29 × 67 mm active area visible with no bezel shadow at the riding viewing angle set by the AMPS plate.
- No metal over the onboard spring antenna.
- Access to the user button (GPIO21) through the sealed case, operable with gloves (a flexible membrane or a printed TPU dome over the button).
- Strain relief for the battery lead and the display FPC (vibration).

## 9. Phased build plan

Each milestone ends with a check that runs without the pump unless stated. Order puts the riskiest unknowns (JPAKE interop, bonding, single-connection behaviour) first.

| M | Work | Check (pass criterion) |
| --- | --- | --- |
| M0 | Host protocol core in C: CRC, framing, reassembly, allowlisted encoder, response parsers, JPAKE state machine on mbedTLS 3.6 | Python vectors of section 1.1 pass; 2,000 handshakes against PumpX2 `cliparser jpake-server` with 0 failures; `jpake-server-resume` passes; wrong code fails cleanly; allowlist test rejects all 65 control/signed opcodes (section 2.8, 6) |
| M1 | Same core on the ESP32-S3 (ESP-IDF, NimBLE), protocol loopback over UART to the host harness | the M0 handshake suite passes with the ESP32 as client (proves the ESP-IDF mbedTLS build options and RAM) and timing per handshake is logged |
| M2 | BLE central against `faketandem` on a Raspberry Pi or Linux laptop | scan, connect, MTU 185, subscribe, full JPAKE, EGV/HomeScreenMirror/TimeSinceReset loop for 8 h; injected `drop_response` and peripheral power-cycles every 10 min recover unaided; reconnect uses rounds 3/4 only |
| M3 | **First contact with the real pump, at the desk, owner present, Tandem app unpaired** | bond succeeds (log the SMP method and keys); full pairing; log `ApiVersionResponse`, every connection parameter update and every qualifying event for 2 h; reconnect after ESP32 reset uses rounds 3/4; pump out of range (walk away 30 m) and back recovers within 60 s |
| M4 | Answer the open questions on the real pump (section 11) | written results for: re-pairing the Tandem app afterwards (does the reader's secret still work?), pump reboot, pump firmware unchanged; `derivedSecret` survives 7 days |
| M5 | Display and staleness logic (section 8), ride graph, battery monitor, low-battery shutdown | unit tests of the staleness table (7.2) on the host with a fake clock; on device: pull the battery mid-refresh and check the boot screen erases the old value; frozen-screen test: freeze the firmware with a debug command and confirm the drawn reading time exposes it |
| M6 | Power management (section 5) | measured average current with BLE connected falls inside the section 5.3 estimates; 24 h soak on battery shows no extra link drops versus M5 |
| M7 | Setup page and pairing UX | from a factory-fresh reader, the owner pairs using only the phone page and the pump in under 3 minutes; "forget pump" works |
| M8 | Ride validation | 3 real rides including one below 5 °C: no false "current" reading, every link loss shown, logs of reset reasons reviewed; then the enclosure ship's vibration test |

## 10. Upstream issues, PRs and commits that bear on the reader

Read-only survey of `jwoglom/pumpX2` (84 issues, about 120 PRs, 337 `dev` commits since 2025-12-01, all branches) and `jwoglom/controlX2` (51 issues, about 120 PRs, 346 commits since 2025-12-01), plus a look at `jwoglom/TandemKit` and `jwoglom/faketandem`. Nothing was posted, forked or opened upstream. I re-checked the quotes marked ✓ against the live threads myself.

**Headline gap: no data on t:slim X2 firmware 7.10.x anywhere.** No issue, PR, commit or code mentions 7.10, and `KnownApiVersion` ends at API 3.4 for the X2 ("software v7.8", `messages/models/KnownApiVersion.java:13-14`). Every Control-IQ+ capture in PumpX2 is from a Mobi. The reader must log `ApiVersionResponse` on first connect and must not gate any message on a known version number. The owner's pump will be the first X2 7.10 data point.

| # | Item | What it says | Upstream fix | Reader firmware |
| --- | --- | --- | --- | --- |
| 1 | https://github.com/jwoglom/pumpX2/pull/154 (merged 2026-09-14) ✓ | JPAKE short-scalar: sampled "29 of 4000 round 1 blobs came out 329 bytes instead of 330"; plus commit ae6e804fc6: secret derivation hashed a minimal-length K.x, causing a round-4 HMAC mismatch about 1 in 256. No issue reports a real pump failure; the pump being mbedTLS-strict is inferred | yes (3af6d36adc, ae6e804fc6, 6ef10609f1, tests b5fb3069a9) | retry short writes; walk lengths on read (section 2.6); mbedTLS `derive_secret` already hashes full-length K.x |
| 2 | https://github.com/jwoglom/pumpX2/pull/100 (merged 2026-07-12) | "Real Tandem apps can skip the password-authenticated rounds 1a/1b/2 on a BLE reconnect, sending Jpake3SessionKeyRequest first and reusing a long-term secret" | yes | reconnect = rounds 3 and 4 only (section 2.5) |
| 3 | controlX2 commit 9d9510678c (2026-05-04) | after an unclean exit with the link open, "the next reconnect renegotiated to a high-latency link, and the CONFIRM-mode JPAKE3 message went unanswered, surfacing as a spurious 'pairing code was invalid'" | yes, in ControlX2 | always terminate the link cleanly before `esp_restart()`; an unanswered Jpake3 is a **retry**, never a reason to erase the secret; erase only on a Jpake4 HMAC mismatch or ErrorResponse 9 |
| 4 | https://github.com/jwoglom/pumpX2/pull/30, /28, /31 (merged 2026-03-15) | auth deferred until the OS bond exists; no unbonding after one 5 s silence (unbond now opt-in, default never, 4e3bab8cb9); reconnects pause after repeated initial auth failures | yes | bond and encrypt before the first AUTHORIZATION write; never delete the bond on a timeout; back off |
| 5 | https://github.com/jwoglom/controlX2/issues/91 (open) ✓ | "If I miss that [Android pair prompt] and not click 'Pair' it seems that the persistent pairing is lost. By then I have to go into the pump, remove the paired device and re-do it." | no root cause | the reader has no prompt to miss (bond is automatic), but the "remove the paired device" step on the pump is the recovery path the owner must know |
| 6 | https://github.com/jwoglom/controlX2/issues/34 (closed 2026-03-11) ✓ | maintainer: "the new way in which auth works (using the 6-digit PIN) versus the long 16-character code makes simultaneous connections impossible to implement anymore, so I have had to remove the feature"; ControlX2 89e71755b2: "Only one app can connect to the pump at the same time"; https://github.com/jwoglom/pumpX2/issues/9 closed for the same reason | feature removed | the reader is the only central; unexpected txIds mean another client: stop and show `OTHER APP CONNECTED`, do not fight it |
| 7 | https://github.com/jwoglom/pumpX2/pull/153 (merged 2026-09-25) | Mobi drops to "interval 30 ms, latency 29, timeout 2 s" ~15 s after connect, causing drops; fix re-asserts 15 ms / 0 / 5 s, but never during bolus, fill or a history stream (a re-assert during history "made the pump drop the link"); opt-in | yes (Mobi evidence only) | log updates; if the X2 does the same and drops follow, request a ≥ 5 s supervision timeout; the reader never streams history so the hazard window is small |
| 8 | https://github.com/jwoglom/controlX2/issues/89 (open), https://github.com/jwoglom/pumpX2/pull/35 (merged) | X2 v7.4 lacks CONTROL/CONTROL_STREAM; init waited forever; reporter's own X2 still fails with "REMOTE USER TERMINATED" at stage 5, unresolved | partial | subscribe only to characteristics that exist; require only FFF6, FFF7, FFF9 |
| 9 | https://github.com/jwoglom/controlX2/pull/118 (merged 2026-03-24); https://github.com/jwoglom/pumpX2/pull/200 (open) | a Mobi-only request sent to an X2 got `ErrorResponse[UNDEFINED_ERROR]` and a disconnect; #200 claims an X2 answers `LoadStatusRequest` with ErrorResponse then terminates the link (unverified) | #118 yes; #200 no | the fixed allowlist (section 6) contains no Mobi-only or unproven requests; treat any ErrorResponse as "drop that request type for this session", not as a link error |
| 10 | https://github.com/jwoglom/controlX2/issues/36 (open) | crash on `Unexpected cargo size: 10, expecting 11 for opCode=121`; size variants exist per firmware | parser no longer crashes (a9d4e0806d, 5d57d77abd) | CRC-check, then accept a response whose cargo is shorter than expected only if every field the reader uses is inside it; otherwise drop it and log; never reset the link for it |
| 11 | pumpX2 commit 599b7f8854 (2026-03-06) | qualifying events now cleared with a `00000000` write; no reason given | n/a | mirror it; poll EGV on a timer so a silent event channel cannot starve the display |
| 12 | https://github.com/jwoglom/pumpX2/pull/128, /129 (merged 2026-08-17) | reassembly buffers keyed by txId were never freed; after the 8-bit txId wrapped, a new response resumed a stale buffer | yes | key reassembly by (characteristic, txId); free on completion, on error and on disconnect |
| 13 | https://github.com/jwoglom/controlX2/issues/159 (open) ✓ | X2 Bluetooth module "crashing" (Bluetooth error, settings greyed out) after repeated pair/unpair cycles and large history syncs; fixed by restarting the pump; "Some users who use the newer firmware also reported similar issues" | none; suspected pump bug | rate-limit pairing attempts (max 3 per 10 min) and reconnect attempts (backoff, section 7.3); never pull history; document "restart the pump" as the recovery |
| 14 | https://github.com/jwoglom/controlX2/issues/17 (closed 2024-12-10) | X2 7.7 reports `ApiVersionResponse[majorVersion=3,minorVersion=2]`; "Tandem rewrote the entire pairing protocol using JPAKE" | n/a | confirms the 6-digit X2 path is JPAKE |
| 15 | https://github.com/jwoglom/controlX2/pull/167 (open) | pump-local timestamps need the time-zone offset at event time (DST) | no | the reader never converts to UTC: it shows pump-local clock times and computes ages as pump-clock differences, so it is immune |
| 16 | CGMStatusC (c2f94ddc8d), CgmStatusV2, CurrentEgvGuiDataV2 | Mobi / API_FUTURE messages, no X2 captures | n/a | not used |

**Useful bench tool found: `jwoglom/faketandem`** (https://github.com/jwoglom/faketandem, "Tandem insulin pump Bluetooth simulator"). It acts as a real BLE peripheral on Linux (pure-Go GATT; prebuilt binaries for Raspberry Pi), starts not discoverable like a real pump, pairs with a Go port of PumpX2's EC-JPAKE (or PumpX2's own `jpake-server` with `-jpake-mode pumpx2`), keeps a simulated pump clock and CGM, and has a fault registry (for example `drop_response`). It lets the ESP32 firmware run its whole BLE path, pairing and reconnect logic against a simulated pump on the bench, with injected faults, before it ever touches the owner's pump. Its README does not mention SMP bonding, so bonding must still be proven on the real pump. TandemKit (the iOS LoopKit driver) is an independent second implementation of the same protocol in Swift, useful for cross-checking.

**Proposed upstream patch** (for the owner to send or not; written here only, as instructed). Once the reader has logged the owner's pump, PumpX2 lacks the X2 7.10 entry:

```diff
--- a/messages/src/main/java/com/jwoglom/pumpx2/pump/messages/models/KnownApiVersion.java
+++ b/messages/src/main/java/com/jwoglom/pumpx2/pump/messages/models/KnownApiVersion.java
@@
     // v3.4 is the API version used by software v7.8 for the t:slim X2
     API_V3_4(3, 4),
+    // t:slim X2 software v7.10.2 (Control-IQ+): value observed by <reader log, date>
+    API_V3_<minor>(3, <minor>),
```

Fill in the observed `ApiVersionResponse` values; nothing in PumpX2 gates the read-only messages on this entry, so it is documentation, not a fix. No upstream bug was found that blocks a read-only reader; every relevant defect above already has a merged fix or a firmware-side workaround.

## 11. Open questions (unverified; each mapped to a milestone)

1. SMP pairing method and whether the Tandem characteristics require encryption (M3). Evidence that a bond is required: `TandemPump.java:102-130`, PR #30; method unknown.
2. Whether the X2 keeps more than one mobile pairing; what pairing the Tandem app does to the reader's `derivedSecret` and bond, and vice versa (M4).
3. `ApiVersionResponse` of 7.10.2, and whether every allowlisted request is accepted (M3).
4. Whether the X2 renegotiates connection parameters like the Mobi, and which central-requested parameters it accepts (M3, M6).
5. Whether the pump frames a short JPAKE round with a short cargo or zero-padded (M3, harmless either way with the length walk).
6. Unit of `trendRate` (M3: compare with the pump's arrow).
7. Pairing window length on the pump's Pair Device screen (M7).
8. Whether a stored `derivedSecret` survives a pump reboot or firmware update (M4; risk only).

## 12. Risks, ranked

| Rank | Risk | Likelihood / impact | Mitigation |
| --- | --- | --- | --- |
| 1 | Frozen e-paper shows an old value as current (hang, dead battery, brown-out) | medium / severe | reading clock time always drawn, live-ness marker, NO DATA on every controlled stop and at boot, low-battery shutdown screen (7.1) |
| 2 | Pump allows one paired mobile device; pairing the reader invalidates the Tandem app (or the reverse); re-pairing friction | high / medium | accept it as the design: reader re-pairs from the setup page in minutes; document "remove paired device" on the pump; verify in M4 |
| 3 | BLE bonding method the pump demands is incompatible with NimBLE defaults (for example MITM passkey) | low-medium / blocks | M3 logs the SMP exchange; NimBLE supports Just Works, passkey and LE Secure Connections; if the pump wants a passkey, it is shown on the pump and can be typed on the setup page |
| 4 | X2 7.10 differs from all captured firmware (API version, cargo sizes, rejected requests) | medium / medium | tolerant parser, tiny allowlist, ErrorResponse handling per request type, logs from M3 |
| 5 | Connection drops on the handlebar (body blocking, distance, vibration resets) | high / low if handled | endless reconnect with backoff, 60 s EGV poll, boot-to-screen in 2 s, reset-reason log |
| 6 | JPAKE interop (short scalars, framing) | low after M0 / blocks pairing | section 2.6 wrapper, M0 suite with 2,000 runs |
| 7 | Pump Bluetooth module fault after repeated pairing (controlX2#159) | low / high (pump loses Control-IQ until restart) | rate-limit pairing and reconnects, never pull history, keep the reader's traffic minimal |
| 8 | Cold: e-paper slow/ghosting, LiPo capacity drop, no charging below 0 °C | medium / medium | section 8.4 refresh policy; battery margin; charge indoors |
| 9 | ESP-IDF / Arduino build lacks `MBEDTLS_ECJPAKE_C` | certain on some builds / low | use ESP-IDF (menuconfig option) or vendor `ecjpake.c` (section 5) |
| 10 | Phone-free setup page abused (open AP in a car park) | low / low | WPA2 AP password shown only on the e-paper; AP only after a button-held boot; auto-off after 10 min |

## 13. Recommendation

Build it, in the order of section 9, with ESP-IDF (not prebuilt Arduino libraries) so `MBEDTLS_ECJPAKE_C` and power management are configurable. The protocol work is small and well understood: about 1,500 lines of C for framing, JPAKE glue, parsers and the supervisor. The engineering effort belongs in reliability and the display rules of sections 7 and 8, and the first real-pump session (M3) should come early, because the three unknowns that could change the design (bonding method, single pairing, 7.10 behaviour) can only be answered there.

Work that should ship from this report: the firmware ship (this plan) and the 3D-files ship (separate task; section 8.5 lists the display constraints it needs). No change to this repository is needed.

## Proposed AGENTS.md addition

None. The repository has no AGENTS.md, and the reader firmware has no code here yet.
