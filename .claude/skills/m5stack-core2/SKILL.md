---
name: m5stack-core2
description: Hardware reference and firmware development helper for the M5Stack Core2 family (classic dual-core ESP32, 16MB flash, 8MB PSRAM, 2.0-inch 320x240 touchscreen). Covers Core2, v1.1, v1.3, and Core2 For AWS and For AWS v1.3, including revision differences - AXP192 vs AXP2101+INA3221 power management (v1.1), MPU6886 vs BMI270 IMU (v1.3), ILI9342C vs ILI9342E display - and the AWS base (ATECC608 secure element, 10 SK6812 LEDs). Use when writing, debugging, or planning firmware for any Core2 board, or when asked about its pinout, power, battery, vibration motor, display, FT6336U touch, BM8563 RTC, NS4168/SPM1423 audio, IMU, AWS IoT provisioning, or setup in Arduino IDE, PlatformIO, ESP-IDF, or UiFlow1/2. Also use for "M5Core2", "Core2 For AWS", "AWS IoT EduKit", "AWS IoT Kit v1.3", "K010", "K010-AWS", or "Core2-for-AWS-IoT-EduKit" in an M5Stack context.
---

# M5Stack Core2

## Working rules

1. Identify the revision before writing any code that touches the PMIC or IMU directly. v1.1 has a different PMIC from every other revision.
2. Default to M5Unified. It detects the PMIC, IMU, and display at runtime, so the same sketch runs on every revision. Write raw PMIC registers only when M5Unified has no API for the job.
3. Never reuse AXP192 register code on an AXP2101 board, or the reverse. Both answer at I2C 0x34, but the registers mean different things and a wrong write can change a supply rail.
4. Flashing replaces the firmware on the device. Before the first flash of a device whose contents matter, ask whether to back it up (see "Backup").
5. Specify the serial port explicitly when flashing.

## Revisions

All revisions: ESP32-D0WDQ6-V3 (dual LX6, 240 MHz), 16MB flash, 8MB PSRAM, 2.0" 320x240 IPS, FT6336U touch, BM8563 RTC, NS4168 amplifier, SPM1423 PDM mic, vibration motor, microSD.

| Model | SKU | PMIC | IMU | Power LED | USB serial | Extras |
|---|---|---|---|---|---|---|
| Core2 | K010 | AXP192 | MPU6886 | Green | CP2104 or CH9102F | |
| Core2 v1.1 | K010-V11 | **AXP2101 + INA3221** | MPU6886 | **Blue** | CH9102F | RTC backup battery |
| Core2 v1.3 | K010-V13 | AXP192 | **BMI270** | Green | CH9102F | RTC backup battery |
| Core2 For AWS | K010-AWS | AXP192 | MPU6886 | Green | CP2104 | ATECC608, 10x SK6812, Port B/C |
| Core2 For AWS v1.3 | K010-AWS-V13 | AXP192 | **BMI270** | Green | CH9102F | ATECC608, 10x SK6812, Port B/C |

- The display changed from ILI9342C to ILI9342E on 2026-08-07 across the family. The E panel needs M5GFX >= 0.2.27.
- The IMU and mic are on the detachable bottom board, not the main board. Removing the bottom also removes them and the battery.
- The 10 SK6812 LEDs are along the two sides of the AWS base. They are not a ring.

### Identify the revision

- By eye: a blue power LED means v1.1. Otherwise check the SKU on the label.
- In software: read register 0x03 at I2C 0x34. `0x03` = AXP192, `0x4A` = AXP2101.
- With M5Unified:

```cpp
auto pmic = M5.Power.getType();  // Power_Class::pmic_axp192 or pmic_axp2101
auto imu  = M5.Imu.getType();    // m5::imu_mpu6886 or m5::imu_bmi270
```

CH9102F alone does not identify the revision.

## Pin map

### ESP32 GPIO (all revisions)

| Function | Pins |
|---|---|
| LCD (SPI) | MISO G38, MOSI G23, SCK G18, CS G5, DC G15 |
| microSD (same SPI bus) | MISO G38, MOSI G23, SCK G18, CS G4 |
| Internal I2C | SDA G21, SCL G22 |
| Touch interrupt | G39 |
| Speaker NS4168 (I2S) | BCLK G12, LRCK G0, DATA G2 |
| Mic SPM1423 (PDM) | CLK G0, DATA G34 |
| USB serial | TX G1, RX G3 |
| Port A (red, I2C) | yellow G32 (SDA), white G33 (SCL) |
| Port B (black, needs AWS base or M5GO Bottom2) | yellow G26 (DAC), white G36 (ADC) |
| Port C (blue, needs AWS base or M5GO Bottom2) | yellow G14 (TX), white G13 (RX) |
| SK6812 LEDs (AWS base) | G25 |

### Internal I2C addresses

| Address | Device |
|---|---|
| 0x34 | AXP192 or AXP2101 |
| 0x35 | ATECC608 (AWS only) |
| 0x38 | FT6336U touch |
| 0x40 | INA3221 (v1.1 only) |
| 0x51 | BM8563 RTC |
| 0x68 | MPU6886 or BMI270 |

### PMIC outputs

| Load | AXP192 boards | AXP2101 (v1.1) |
|---|---|---|
| LCD and touch reset | IO4 | ALDO2 |
| LCD backlight | DC3 | BLDO1 |
| LCD power | LDO2 | ALDO4 |
| Speaker enable | IO2 | ALDO3 |
| Vibration motor | LDO3 | DLDO1 |
| Power LED | IO1 | VRTC |
| RTC interrupt | PWR | IRQ |

LCD reset, backlight, speaker enable, and vibration are not ESP32 GPIOs. A blank screen or silent speaker in code that bypasses M5Unified usually means the PMIC was not set up.

### M5-Bus

| Func | Pin | # | # | Pin | Func |
|---|---|---|---|---|---|
| | GND | 1 | 2 | G35 | ADC |
| | GND | 3 | 4 | G36 | ADC |
| | GND | 5 | 6 | RST | EN |
| MOSI | G23 | 7 | 8 | G25 | DAC |
| MISO | G38 | 9 | 10 | G26 | DAC |
| SCK | G18 | 11 | 12 | 3V3 | |
| RXD0 | G3 | 13 | 14 | G1 | TXD0 |
| RXD2 | G13 | 15 | 16 | G14 | TXD2 |
| Int SDA | G21 | 17 | 18 | G22 | Int SCL |
| Port A SDA | G32 | 19 | 20 | G33 | Port A SCL |
| GPIO | G27 | 21 | 22 | G19 | GPIO |
| I2S DOUT | G2 | 23 | 24 | G0 | I2S LRCK |
| | NC | 25 | 26 | G34 | I2S DATA (mic) |
| | NC | 27 | 28 | 5V | |
| | NC | 29 | 30 | BAT | |

## Constraints and pitfalls

- **Speaker and mic share G0.** Use one at a time: `M5.Speaker.end()` before `M5.Mic.begin()`, and the reverse.
- **LCD and microSD share an SPI bus.** Do not drive both from different tasks without a lock.
- **G34-G39 are input only** and have no internal pull-ups.
- **ADC2 pins do not work for `analogRead` while Wi-Fi is on** (G0, G2, G4, G12-G15, G25-G27). Use G35 or G36.
- **PSRAM:** a classic ESP32 maps at most 4MB of the 8MB directly. Use `ps_malloc` or `heap_caps_malloc(size, MALLOC_CAP_SPIRAM)` for large buffers, and check for null.
- **Wi-Fi is 2.4 GHz only.**
- **BtnA/B/C are touch areas** below the display, not physical buttons. They only update when `M5.update()` runs, so call it every loop and avoid long `delay()`.
- **Touch can be non-linear near the screen edges** on some units. Keep important targets away from the edge.
- **Do not stack a Core2 on Base series bases.** The vibration motor collides with them.
- **Stacking M5 modules** requires removing the battery bottom. M5GO Bottom2 keeps the mic, IMU, and battery.

## Development setup

### PlatformIO

M5Stack's documented configuration for all revisions, with the library version pinned. 0.3.2 was the latest M5Unified on 2026-12-30, and it pulls in M5GFX >= 0.3.2.

```ini
[env:m5stack-core2]
platform = espressif32@6.12.0
board = m5stack-core2
framework = arduino
upload_speed = 921600
monitor_speed = 115200
board_build.partitions = default_16MB.csv
build_flags =
    -DBOARD_HAS_PSRAM
    -DCORE_DEBUG_LEVEL=3
lib_deps =
    m5stack/M5Unified@^0.3.2
; upload_port = COMx
```

`default_16MB.csv` gives two 6.25MB app slots and about 3.4MB of SPIFFS.

### Other environments

- **Arduino IDE:** install the M5Stack board package, select the M5Core2 board, and install M5Unified.
- **ESP-IDF:** M5Unified and M5GFX also support ESP-IDF. M5Stack publishes a BSP tutorial for Core2.
- **UiFlow1 / UiFlow2:** both support every revision. They install their own firmware, which replaces the current app.
- The older `M5Core2` Arduino library is still linked from the docs. Prefer M5Unified for new code, and do not include both in one project.

### Minimal sketch

```cpp
#include <M5Unified.h>

void setup() {
  auto cfg = M5.config();
  cfg.serial_baudrate = 115200;
  M5.begin(cfg);
  M5.Display.setTextSize(2);
  M5.Display.println("Hello Core2");
}

void loop() {
  M5.update();
  auto t = M5.Touch.getDetail();
  if (t.wasPressed()) {
    Serial.printf("touch %d,%d\n", t.x, t.y);
  }
  M5.delay(10);
}
```

### M5Unified quick reference

| Task | API |
|---|---|
| Backlight | `M5.Display.setBrightness(0-255)` |
| Flicker-free drawing | draw to an `M5Canvas`, then `pushSprite(x, y)` |
| Battery | `M5.Power.getBatteryLevel()` (%), `getBatteryVoltage()` (mV) |
| Vibration | `M5.Power.setVibration(0-255)`; set 0 to stop |
| 5V output on ports and bus | `M5.Power.setExtOutput(bool)` |
| Sound | `M5.Speaker.setVolume(0-255)`, `tone(freq, ms)`, `playRaw(...)` |
| Recording | `M5.Mic.record(buf, len, rate)` |
| IMU | `M5.Imu.update()`, then `M5.Imu.getImuData()` |
| RTC | `M5.Rtc.getDateTime()`, `M5.Rtc.setDateTime(...)` |
| Internal / Port A I2C | `M5.In_I2C` / `M5.Ex_I2C` |

`setExtOutput(false)` with no battery on a weak USB supply can brown out and reset the board, so do not call it unconditionally at startup.

## Flashing and recovery

- Drivers: CP210x for CP2104, CH34x for CH9102F.
- If the upload times out or reports "Failed to write to target RAM", reinstall the driver, then try a lower `upload_speed` and a different cable.
- Read-only check (esptool v5): `esptool --port COMx flash-id`

### Backup

Read the full 16MB, then confirm the file is exactly 16777216 bytes before flashing:

```
esptool --port COMx --baud 921600 read-flash 0 0x1000000 core2-backup.bin
```

Restore (overwrites the whole device, so confirm with the user first):

```
esptool --port COMx --baud 921600 write-flash 0 core2-backup.bin
```

The backup can contain Wi-Fi credentials and other secrets stored in NVS. Do not commit or share it.

## Core2 For AWS

- The base carries an ATECC608B-TNGTLSU-G (I2C 0x35) with a pre-provisioned device certificate for TLS client authentication with AWS IoT Core. The private key cannot be read out.
- Use esp-cryptoauthlib in ESP-IDF to reach it. Start from M5Stack's repository: https://github.com/m5stack/Core2-for-AWS-IoT-Kit (its README targets ESP-IDF v4.4, so check compatibility before using a newer version).
- Do not write to the secure element's configuration or lock zones. Locking is permanent.
- Plain Core2, v1.1, and v1.3 have no secure element. Store AWS credentials in NVS there, and never hard-code them in source.

## This project's device

The unit used in this project is a Core2 v1.1. Its measured values, connection notes, and open questions are in `notes.md` at the project root. Read that file before flashing or writing revision-specific code, and record new device findings there.

## Sources

Check these when something here looks out of date:

- https://docs.m5stack.com/en/core/core2
- https://docs.m5stack.com/en/core/Core2%20v1.1
- https://docs.m5stack.com/en/core/Core2_v1.3
- https://docs.m5stack.com/en/core/core2_for_aws
- https://docs.m5stack.com/en/core/Core2_For_AWS_v1.3
- https://github.com/m5stack/M5Unified
