# Serial protocol, version 1.1

This document is the **single source of truth** for the protocol. Every implementation, whether in C (`c/comm`), C# (`dotnet/src/DeviceLink`) or another language, follows these rules and must be able to produce all test vectors of section 7 byte for byte. The C library checks the vectors in its own tests (`protocol_document_vectors`).

Key words: **must** is mandatory, **recommended** is optional.

## 1. Layers

| Layer | Responsibility | Where in C |
|---|---|---|
| Physical | Moving bytes (UART 115200 8N1, USB CDC, …) | platform driver + adapter |
| Frame | Start, length, integrity (CRC) | `frame.c` |
| Link | Matching replies to requests (SEQ), duplicate suppression, link watchdog | `comm.c` |
| Application | What the commands mean | the application's handlers (`comm_route_t`) |

The protocol does not depend on the transport; all it needs is an ordered stream of bytes.

## 2. Frame

```
+------+------+-----+-----+-----+-----------------+---------+---------+
| 0xAA | 0x55 | LEN | SEQ | CMD | PAYLOAD (LEN B) | CRC (L) | CRC (H) |
+------+------+-----+-----+-----+-----------------+---------+---------+
```

| Field | Size | Description |
|---|---|---|
| SOF1, SOF2 | 2 | Always `AA 55` |
| LEN | 1 | Payload length, 0 … the device's largest payload (at most 250) |
| SEQ | 1 | Sequence number (section 4) |
| CMD | 1 | Command or response code (section 5) |
| PAYLOAD | LEN | Data specific to the command |
| CRC | 2 | **CRC-16/CCITT-FALSE** from LEN to the end of the payload (LEN, SEQ, CMD, PAYLOAD), **little-endian** |

- **CRC-16/CCITT-FALSE:** polynomial `0x1021`, initial value `0xFFFF`, no reflection, no final XOR.
  Check value: `"123456789"` → `0x29B1`.
- **Multi-byte numbers:** every number in a payload is **little-endian**. Signed numbers are two's complement.
- **Resynchronisation:** the receiver searches for `AA 55` and skips noise in between. It silently drops a frame with a wrong CRC or a LEN that is too large, and starts searching again.
- **Inter-byte timeout:** when more than 50 ms pass between two bytes of a frame, the receiver gives that frame up. The time in which the receiver is busy and lets received bytes wait does not count. The sender must send a frame without interruption.
- **Largest payload:** the PING reply states the largest LEN the device accepts. The host must not exceed it.

## 3. Roles

The **host** (a PC, a phone, another MCU) sends requests; the **device** answers each request with exactly one reply. The device may also send **events** (EVENT) on its own. The device never sends requests to the host. A message that cannot wait its turn, such as an emergency stop, goes as an **urgent message** (section 4.1), outside the order of the requests.

## 4. Sequence numbers (SEQ) and reliability

1. The host increments SEQ for every new request, in the range **1 … 255**; 1 follows 255. **0 is not used.**
2. The device's reply carries the SEQ of the request. The host matches replies by SEQ.
3. **SEQ 0** is only for events the device sends on its own and for urgent messages of the host. The device ignores a request with SEQ 0.
4. **Timeout and retry:** when no reply arrives, the host sends the same frame again **with the same SEQ, byte for byte**. Recommended: wait 200 ms, retry at most 3 times.
5. **Duplicate suppression:** when the device receives a frame with the same SEQ and the same CRC as the previous request, it **does not execute the command again**; it sends the previous reply once more. A lost ACK therefore never makes a motor move twice.
6. The host must not use the same SEQ for two **different** requests in a row.
7. After a restart the host should start at a random SEQ. After a restart the device sends EVENT BOOT (section 5.4); on this event the host should send its pending requests again.
8. **Link watchdog (optional, a device setting):** when the device receives no valid frame for a given time, it considers the link lost and tells the application (which may, for example, stop a motor). To prevent this the host must send a PING or a status query regularly, also when idle. The time is specific to the device and is stated in the application's documentation.

### 4.1 Urgent messages (since 1.1)

A request waits until the one before it is settled, which takes up to 800 ms when replies get lost. An urgent message does not wait.

1. The host sends CMD `0x83` with **SEQ 0** and the payload `[urgent code, id, data …]`. It may do so at any time between two frames, also while a request is open. It must not interrupt a frame.
2. The device handles it at once and confirms with EVENT `URGENT_DONE`: `[0x02, urgent code, id, result]`. The result is 0 or an error code of section 5.3.
3. Without a confirmation the host repeats the message **with the same id**. Recommended: every 50 ms, for at most 2 s.
4. The device **does not suppress repeats**: it handles and confirms each one. Only actions that may run twice without harm are allowed, such as "stop". "Move by 1 mm" is not.
5. The host uses a new id for each new message, so that a late confirmation of an older one is not taken for its own.
6. An urgent message does not touch the reply kept for the last request. A request that was open stays open and is settled as usual.
7. The host must not rely on it when the PING reply states a protocol version below 1.1. Such a device ignores the message.

It is as fast as the main loop of the device, and it needs a working cable. It does not replace a switch that cuts the power.

## 5. Codes

### 5.1 Command ranges

| CMD | Meaning |
|---|---|
| `0x00` | Invalid |
| `0x01` | PING |
| `0x02` | GET_NAME |
| `0x03 … 0x0F` | Reserved for future system commands |
| `0x10 … 0x7F` | **Application commands**: each project defines them in its own document |
| `0x80` | ACK: `[request CMD, reply data …]` |
| `0x81` | NACK: `[request CMD, error code]` |
| `0x82` | EVENT: `[event code, data …]`, SEQ 0 |
| `0x83` | URGENT (host to device): `[urgent code, id, data …]`, SEQ 0 |
| `0x84 … 0xFF` | Reserved |

### 5.2 System commands (every device has them)

**PING (`0x01`)**, no payload. Reply: ACK, 10 bytes.

| Byte | Field |
|---|---|
| 0 | `0x01` (request CMD) |
| 1 | Protocol major version |
| 2 | Protocol minor version |
| 3 | Largest LEN the device accepts |
| 4 | Application major version |
| 5 | Application minor version |
| 6 … 9 | Capability mask (u32, little-endian, defined by the application) |

**GET_NAME (`0x02`)**, no payload. Reply: ACK `[0x02, name bytes …]`. The name is UTF-8 without a terminating zero.

A system command that arrives with a payload is answered with NACK `BAD_LENGTH`.

### 5.3 Error codes (byte 2 of a NACK)

| Code | Name | Meaning |
|---|---|---|
| `0x01` | UNKNOWN_CMD | This command is not defined |
| `0x02` | BAD_LENGTH | The payload length is not what the command expects |
| `0x03` | BAD_VALUE | A field is out of range |
| `0x04` | BUSY | Not possible now, try again later |
| `0x05` | NOT_READY | Not allowed in the current state (e.g. homing not done) |
| `0x06` | NOT_SUPPORTED | Known, but not available on this device or version |
| `0x07` | INTERNAL | Unexpected internal error |
| `0x08 … 0x3F` | | Reserved for future general errors |
| `0x40 … 0xFF` | | Errors defined by the application |

### 5.4 Event codes (byte 1 of an EVENT)

| Code | Name | Data |
|---|---|---|
| `0x01` | BOOT | `[protocol major, protocol minor]`: the device has restarted |
| `0x02` | URGENT_DONE | `[urgent code, id, result]`: an urgent message was handled, see section 4.1 |
| `0x03 … 0x0F` | | Reserved |
| `0x10 … 0xFF` | | Events defined by the application |

### 5.5 Urgent codes (byte 1 of an URGENT)

| Code | Meaning |
|---|---|
| `0x00 … 0x0F` | Reserved; the device answers UNKNOWN_CMD |
| `0x10 … 0xFF` | Defined by the application |

## 6. Versioning

- The **major version** changes only with an incompatible change (frame format, CRC, SEQ rules). A host must not talk to a device whose major version it does not know.
- The **minor version** changes with compatible additions (a new system command, a new error code).
- The application's own commands and features are announced separately, by the **application version** and the **capability mask**. A host must check the capability bit before it uses an application command.

## 7. Test vectors

The tests of `c/comm` and of the C# client check these frames. Every implementation in another language must produce the same bytes from the same input, and must decode these bytes into the same fields.

| Description | SEQ | CMD | Payload | Frame (hex) |
|---|---|---|---|---|
| PING | 1 | `01` | | `AA 55 00 01 01 8C EF` |
| PING ACK (protocol 1.0, largest payload 64, application 0.3, capabilities 5) | 1 | `80` | `01 01 00 40 00 03 05 00 00 00` | `AA 55 0A 01 80 01 01 00 40 00 03 05 00 00 00 52 28` |
| GET_NAME | 2 | `02` | | `AA 55 00 02 02 BC 8A` |
| GET_NAME ACK, name "board-lab" | 2 | `80` | `02 62 6F 61 72 64 2D 6C 61 62` | `AA 55 0A 02 80 02 62 6F 61 72 64 2D 6C 61 62 22 53` |
| Application command `0x10`, i32 −1234 | 3 | `10` | `2E FB FF FF` | `AA 55 04 03 10 2E FB FF FF 0A 61` |
| Its ACK, accepted value −1234 | 3 | `80` | `10 2E FB FF FF` | `AA 55 05 03 80 10 2E FB FF FF C0 EA` |
| NACK, `0x55` is unknown | 4 | `81` | `55 01` | `AA 55 02 04 81 55 01 7F 72` |
| EVENT BOOT, protocol 1.0 | 0 | `82` | `01 01 00` | `AA 55 03 00 82 01 01 00 A1 F4` |
| URGENT, code `0x10`, id 1 | 0 | `83` | `10 01` | `AA 55 02 00 83 10 01 D7 24` |
| EVENT URGENT_DONE, code `0x10`, id 1, result 0 | 0 | `82` | `02 10 01 00` | `AA 55 04 00 82 02 10 01 00 61 CB` |

## 8. Example exchange

```
Host   → AA 55 00 01 01 8C EF                     PING, SEQ 1
Device → AA 55 0A 01 80 01 01 00 40 00 03 …      ACK, SEQ 1
Host   → AA 55 04 03 10 2E FB FF FF 0A 61         0x10 (−1234), SEQ 3
         (the reply is lost)
Host   → AA 55 04 03 10 2E FB FF FF 0A 61         200 ms later: the same frame, the same SEQ
Device → AA 55 05 03 80 10 2E FB FF FF C0 EA      the previous reply again; the command does not run twice
```
