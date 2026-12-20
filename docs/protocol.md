# WireView II / Pro II USB protocol

Reverse-engineered from the official **WireView2-SW 1.0.8** (`WireView2.exe`, a .NET 9 single-file
Avalonia app; the device code lives in the bundled `WireViewDeviceLib.dll`) and verified against a
live **WireView Pro II** (firmware 5, build `TG-WV-PRO2-FW_20260430_1838`, config version 2).

## Transport

| Item | Value |
|---|---|
| USB class | CDC-ACM virtual COM port (STM32 VCP) |
| VID / PID | `0483` / `5740` (generic ST VCP, so the device must be confirmed by handshake) |
| Port discovery | SetupAPI: every present device whose hardware IDs contain `VID_0483` and `PID_5740`; the `COMx` name is parsed from the friendly name `... (COMx)` |
| Serial settings | 115200 baud, 8N1, no flow control (baud is irrelevant for CDC, but use it) |
| Byte order | little-endian; structs use natural alignment (C `#pragma pack(4)`, nothing is 8-byte) |

### Sharing the port: the global mutex

The official app **opens and closes the COM port around every single transaction**, holding the
named mutex `Global\Access_USB_Sensors` while the port is open (wait timeout 2 s, treat
`AbandonedMutexException` as acquired). This is the same convention HWiNFO and other sensor tools use,
which lets several programs poll the device in turn. **WireBar must do the same**, or it will lock out
the official app and HWiNFO (and they will lock out WireBar).

Transaction pattern:

1. Acquire `Global\Access_USB_Sensors`.
2. Open the port, discard the input buffer.
3. Write the command bytes.
4. Read exactly *N* response bytes (1000 ms overall timeout). A short read means the device is gone.
5. Close the port, release the mutex.

## Handshake

1. **Welcome**: open the port, set **RTS high**, write nothing, read `len(name)+1` bytes, set RTS low.
   The device answers with a NUL-terminated ASCII string:
   * `Thermal Grizzly WireView Pro II` (Pro II, and the Noctua edition)
   * `Thermal Grizzly WireView II` (non-Pro WireView II, and the Phanteks edition)

   A generic probe can read up to 64 bytes for 100 ms and compare the `Thermal Grizzly WireView` prefix.

   The device answers an RTS **edge**. Opening the port does not lower the lines, as setting their control in the DCB
   does not change them, so RTS may still be high from the last transaction. Lower DTR and RTS explicitly after setting
   the DCB (`EscapeCommFunction` `CLRDTR`/`CLRRTS`, as .NET's `SerialPort` does), then raise RTS. Without that the
   welcome read stays empty.
2. **Vendor data**: command `0x01`, 3-byte reply `{ u8 VendorId, u8 ProductId, u8 FwVersion }`.
   `VendorId` is always `239` (`0xEF`). `ProductId` selects the model:

   | ProductId | Model | Sensor struct | Config struct |
   |---|---|---|---|
   | 5 | WireView Pro II | Pro (100 B) | by config version |
   | 6 | WireView Pro II Noctua Edition | Pro (100 B) | by config version |
   | 7 | WireView II | Basic (104 B) | V0 basic (52 B) |
   | 8 | WireView II Phanteks Edition | Basic (104 B) | V0 basic (52 B) |

3. **Config version**: command `0x05`, read only 4 bytes; byte `[2]` is the config version.
4. **UID** (optional): command `0x02`, 12 raw bytes (STM32 unique ID), shown as hex.
5. Pro II only: the official app sends `0x0C 0xF1` (screen command `SCREEN_RESUME_UPDATES`) after
   connecting. WireBar does not need to send it.

## Commands

| Code | Name | Request | Response |
|---|---|---|---|
| `0x00` | WELCOME | (RTS high, no bytes) | ASCII name + NUL |
| `0x01` | READ_VENDOR_DATA | `01` | 3 B |
| `0x02` | READ_UID | `02` | 12 B |
| `0x03` | READ_DEVICE_DATA | `03` | not used by the app |
| `0x04` | **READ_SENSOR_VALUES** | `04` | sensor struct (100 B Pro / 104 B basic) |
| `0x05` | **READ_CONFIG** | `05` | config struct (size depends on version) |
| `0x06` | WRITE_CONFIG | `06 <offset> <≤62 bytes>` repeated | none (**WireBar never writes**) |
| `0x07`/`0x08` | READ/WRITE_CALIBRATION | | not used |
| `0x09`–`0x0B` | SPI flash write/read/erase (Pro II) | | used for logs and themes |
| `0x0C` | SCREEN_CMD (Pro II) | `0C <cmd>` | none |
| `0x0D` | READ_BUILD_INFO | `0D` | 68 B: vendor data (3) + product name[32] + build info[32] + u8 name length |
| `0x0E` | CLEAR_FAULTS | `0E <statusMask u16> <logMask u16>` | none |
| `0xF0` | RESET | | |
| `0xF1` | BOOTLOADER | | **never send** (drops into DFU) |
| `0xF2` | NVM_CONFIG | `F2 55 AA 55 AA <nvmCmd>` | none |

WireBar sends only `0x00` (the welcome), `0x01`, `0x04` and `0x05`, all of which only read. It does not clear the
fault log (`0x0E`) either.

## What WireBar sends, next to the official app

WireBar must never leave the WireView unable to protect the PC, so it only does what the official app (1.0.8,
`WireViewPro2Device`, `SharedSerialPort`) already does on every connect and poll, and less:

| | Official app | WireBar |
|---|---|---|
| Ports tried | hardware ID `VID_0483` + `PID_5740` | the same |
| Port settings | .NET `SerialPort`: 115200 8N1, no handshake, DTR and RTS low | the same, set as .NET sets them |
| Sharing | `Global\Access_USB_Sensors`, 2 s wait, abandoned counts as acquired; port opened per transaction | the same |
| Before a command | discard the input buffer | the same (and the empty output buffer) |
| Welcome | RTS raised, no bytes written, read the name, RTS lowered | the same; no command byte before the name matches |
| Connect | `0x01`, `0x05` (4 B), `0x02` UID, then `0C F1` (resume screen updates) | `0x01`, `0x05` (4 B), then `0x05` in full; no UID, no screen command |
| Poll | `0x04` every 100–5000 ms (1000 ms by default) | `0x04` every 100–5000 ms (1000 ms; 250 ms during an alert) |
| Timeouts | 1000 ms write, 1000 ms for the whole answer | the same |
| On request | writes the config, clears faults, screen and flash commands, bootloader | nothing |

Every byte WireBar writes is a single command byte, sent by `SerialPort::SendCommand`, which refuses anything but
`IsReadCommand` (`0x01`, `0x04`, `0x05`); compile-time checks make sure `0x06`, `0x0E`, `0xF0` and `0xF1` stay refused.
The device keeps its own limits, buzzer and power actions whatever WireBar does.

## Sensor values (`0x04`)

### Pro II (100 bytes)

| Offset | Type | Field | Scale |
|---|---|---|---|
| 0 | i16 | Ts[0] = onboard **In** temperature | ÷10 → °C |
| 2 | i16 | Ts[1] = onboard **Out** temperature | ÷10 → °C |
| 4 | i16 | Ts[2] = external probe 1 | ÷10 → °C |
| 6 | i16 | Ts[3] = external probe 2 | ÷10 → °C |
| 8 | u16 | Vdd | mV |
| 10 | u8 | Fan duty | % |
| 11 | — | padding | |
| 12 + 12·i | i16 | Pin *i* voltage (i = 0..5) | mV |
| 14 + 12·i | — | padding | |
| 16 + 12·i | u32 | Pin *i* current | mA |
| 20 + 12·i | u32 | Pin *i* power | mW |
| 84 | u32 | Total power | mW |
| 88 | u32 | Total current | mA |
| 92 | u16 | Average voltage | mV |
| 94 | u8 | HPWR capability (sense pins): 0=600 W, 1=450 W, 2=300 W, 3=150 W | |
| 95 | — | padding | |
| 96 | u16 | FaultStatus (live bits) | see Faults |
| 98 | u16 | FaultLog (latched bits) | see Faults |

### WireView II basic (104 bytes)

Same fields, but a `u16 FanTach` follows `FanDuty`, which shifts everything after it:
`FanTach` @12, pins start @16 (stride 12), TotalPower @88, TotalCurrent @92, AvgVoltage @96,
HPWR @98, FaultStatus @100, FaultLog @102. Ts[2]/Ts[3] are not populated on this model (the app forces
them to −100 °C).

### Derived values used by WireBar

* **Total power (W)** = `TotalPower / 1000`. Verified equal to Σ(V·I) of the six pins (the official app
  computes Σ(V·I) itself; both agree within rounding).
* **Highest wire current (A)** = `max(PinCurrent[0..5]) / 1000`.
* **Highest temperature (°C)** = `max(Ts[k] / 10)` over sensors reading **above −100 °C**; −100 °C
  (raw −1000) means "sensor not fitted" (that is the official app's rule).

Example live frame (idle GPU, two external probes fitted):

```
Ts: 26.9 27.6 29.2 30.6 °C   pins ≈ 12.08 V × 0.50–0.54 A
TotalPower = 37493 mW, TotalCurrent = 3102 mA, AvgV = 12087 mV, HPWR = 0 (600 W), faults 0000/0000
```

The device averages internally (config `Average`), so polling faster than ~1 Hz gains nothing at the
default setting.

## Faults

Bit *n* of every fault mask is `1 << n`:

| Bit | Name | Meaning |
|---|---|---|
| 0 | OTP_TCHIP | MCU/chip over-temperature |
| 1 | OTP_TS | a temperature sensor exceeded `TsFaultThreshold` |
| 2 | OCP | total current exceeded `OcpFaultThreshold` |
| 3 | WIRE_OCP | one wire/pin exceeded `WireOcpFaultThreshold` |
| 4 | OPP | total power exceeded `OppFaultThreshold` |
| 5 | CURRENT_IMBALANCE | pin current spread exceeded `CurrentImbalanceFaultThreshold` % (only above `CurrentImbalanceFaultMinLoad` A) |

`FaultStatus` is live; `FaultLog` is latched until cleared with `0x0E`.

## Configuration (`0x05`): the device's limits

Read the version first (4-byte read, byte 2), then read the full struct of the matching size.

### Pro II, config version 2 (`DeviceConfigStructV3`, 96 bytes) — the current firmware

| Offset | Type | Field | Scale |
|---|---|---|---|
| 0 | u16 | CRC | |
| 2 | u8 | Version | |
| 3 | char[32] | Friendly name | |
| 36 | u8,u8,u8,u8,i16,i16 | Fan config: mode, temp source, duty min/max (%), temp min/max (÷10 °C) | |
| 44 | u8 | Backlight duty | % |
| 46 | u16 | FaultDisplayEnable mask | |
| 48 | u16 | FaultBuzzerEnable mask | |
| 50 | u16 | FaultSoftPowerEnable mask (device taps the PC power button) | |
| 52 | u16 | FaultHardPowerEnable mask (device holds the PC power button) | |
| 54 | i16 | **TsFaultThreshold** | ÷10 → °C |
| 56 | u8 | **OcpFaultThreshold** (total current) | A |
| 57 | u8 | **WireOcpFaultThreshold** (per wire) | ÷10 → A |
| 58 | u16 | **OppFaultThreshold** (total power) | W |
| 60 | u8 | **CurrentImbalanceFaultThreshold** | % |
| 61 | u8 | CurrentImbalanceFaultMinLoad | A |
| 62 | u8 | ShutdownWaitTime (delay before the device's power action) | s |
| 63 | u8 | LoggingInterval | s |
| 64 | u8 | Average (0=22 ms … 8=5668 ms, doubling) | |
| 68 | 28 B | UI config V2 (screen, scales, rotation, timeout, colours, bitmaps) | |

Older Pro II firmware:

* **config version 1** (74 B): identical to the above through `Average` @64, then an 8-byte UI V1 @65.
* **config version 0** (72 B): no `Average`; UI V1 @64. Everything through `LoggingInterval` @63 is identical.

So **offsets 46–63 (masks and limits) are the same in every Pro II config version.**

### WireView II basic, config version 0 (52 bytes)

| Offset | Field |
|---|---|
| 0 | CRC (u16), 2 Version, 3 name[32] |
| 36 / 38 / 40 | Buzzer / SoftPower / HardPower masks (u16) |
| 42 | TsFaultThreshold (i16, ÷10 °C) |
| 44 / 45 | Ocp (A) / WireOcp (÷10 A) |
| 46 | Opp (u16, W) |
| 48 / 49 / 50 / 51 | Imbalance % / min load A / shutdown wait s / Average |

### Values read from the test device

```
TS limit 80.0 °C   OCP 55 A   wire OCP 10.5 A   OPP 660 W   imbalance 40 % above 6 A
shutdown wait 10 s   masks: display 003E  buzzer 001E  soft-power 0000  hard-power 001E
```

i.e. this unit is already set to sound its own buzzer and **hard power off the PC** 10 s after an
over-temperature, over-current, wire over-current or over-power fault. WireBar's own actions should be
seen as an earlier, softer layer on top of that (closing the game before the device cuts power).
