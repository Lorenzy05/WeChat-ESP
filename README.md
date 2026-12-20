# FamilyDeck · 暖家

**English** · [中文](README.zh-CN.md)

A living-room chat terminal for the whole family: ESP32-S3 + a 2.8" SPI screen + an IR remote for T9 text input, with messages exchanged over MQTT. A companion Android app lets family members join the same group chat from their phones. The hardware is a 2-layer KiCad carrier board where the screen, dev board, IR receiver, buzzer and power connectors all plug into 2.54 mm female headers — no SMD soldering.

<p align="center">
  <img src="docs/images/pcb-iso-top.png" width="760" alt="FamilyDeck v1.1 isometric render">
</p>

| | |
|---|---|
| MCU | ESP32-S3 dev board (4D Systems Gen4 R8N16) |
| Main display | 2.8" ILI9341, 240 × 320, SPI |
| Status display | 0.96" SSD1306, 128 × 64, I2C |
| Input | IR remote (T9) + 4 physical buttons (firmware kept, not populated on v1.1) |
| Connectivity | WiFi + MQTT (family group + two private channels) |
| Power | 4S 18650 → 5 V buck → 5Vin, monitored by INA3221 |
| Carrier board | FamilyDeck v1.1, 60 × 126 mm, 2 layers, all headers |

## Screenshots

| Android · family group | Android · private chat with the terminal |
|---|---|
| <img src="docs/images/app-group.png" width="340" alt="Family group chat"> | <img src="docs/images/app-private.png" width="340" alt="Private chat with the terminal"> |

| Carrier board · top | Carrier board · bottom |
|---|---|
| <img src="docs/images/pcb-top.png" width="360" alt="FamilyDeck top"> | <img src="docs/images/pcb-bottom.png" width="360" alt="FamilyDeck bottom"> |

## Features

- **Three channels**: a family group and two one-to-one chats. The MENU key cycles through them; the channel title and unread count are shown on the two displays.
- **Phone app in sync**: the Android client uses the same topics and payload format as the firmware, so messages from a phone show up on the terminal and vice versa.
- **Offline queue**: failed messages are stored in LittleFS (up to 64) and replayed in order once MQTT is back; the UI marks them as queued.
- **T9 input**: on the IR remote, 2–9 start a letter group, 1–4 commit a letter, 0 inserts a space, 1 with no active group cycles symbols, C clears, BACKSPACE deletes, PLAY sends.
- **Status display**: WiFi signal bars, MQTT online state, battery percentage and an unread envelope.
- **Lock screen**: POWER locks the terminal, PIN `4-5-1-2` unlocks it; after 15 minutes idle the SPI backlight turns off and only the OLED keeps showing status.
- **Battery monitoring**: INA3221 channel 2 measures the 4S pack and converts 3.3–4.2 V per cell into a percentage.
- **Low-battery boot**: a stepped power-up sequence keeps the startup current spike within what the 5 V rail can deliver, with a full boot under 10 seconds.
- **Buzzer feedback**: on incoming messages, unlock and sleep.

## Hardware and wiring

| Signal | GPIO |
|---|---|
| TFT MOSI / MISO / SCK / CS / DC / RST | 11 / 12 / 13 / 10 / 9 / 8 |
| Buttons B1–B4 (firmware kept) | 1 / 2 / 4 / 5 |
| IR receiver | 14 |
| I2C SDA / SCL (OLED + INA3221) | 15 / 16 |
| Buzzer | 17 |
| 3.3 V rail (TFT / OLED / INA3221) | dev-board 3V3 pins ×2 in parallel |

- The TFT backlight is tied to 3.3 V inside the module, so there is no PWM dimming.
- The TFT touch pins are only routed to the J6 expansion header, not to the MCU; the current firmware does not use touch.
- The 4S pack feeds the dev board through a 5 V buck into 5Vin. J9/J10 are alternative 5 V inputs on the same rail — never power both at once.
- The 3.3 V rail takes **two 3V3 pins** from the dev board in parallel. The carrier board ties J3-1 and J3-2 to the same +3V3 net; make sure both pins are properly seated/soldered.

For the full header pinout, module orientation, fabrication parameters and power notes, see **[FamilyDeck/README_装配说明.md](FamilyDeck/README_装配说明.md)** (Chinese).

## Repository layout

```
WeChat-ESP/
├─ MCU_S3/                  ESP32-S3 firmware (PlatformIO + Arduino)
│  ├─ src/                  application sources
│  ├─ test/                 per-module hardware self-tests
│  ├─ tools/                Chinese font generation scripts
│  └─ Test Results/         sanitized serial logs from real runs
├─ Android/                 Android app (Kotlin + Gradle)
│  └─ app/src/main/java/com/example/pockettermchat/
├─ FamilyDeck/              KiCad 10 carrier board project (v1.1)
│  ├─ 3D Model/             STEP models for the modules
│  ├─ gerbers/              Gerber + Excellon drill files
│  ├─ scripts/              board build, routing, copper pour, render scripts
│  ├─ 零件图/               module drawings and pinouts
│  └─ temporary/            scratch renders (not tracked)
├─ docs/images/             final renders and app screenshots used in this README
└─ Development_Documents/    design notes and early drafts
```

Firmware modules:

| File | Responsibility |
|---|---|
| `main.cpp` | system scheduling, channels, T9 input, lock screen, boot sequence |
| `config.h` | pin map, battery parameters, startup current budget |
| `wifi_manager.*` | non-blocking connect, 10/20/40/60 s backoff, TX power management |
| `mqtt_client.*` | PubSubClient wrapper, three channel subscriptions, 5 s reconnect |
| `spi_display.*` | ILI9341 chat UI, bubble layout, Chinese font rendering |
| `I2C_display.*` | SSD1306 status page and lock screen |
| `message_store.*` | LittleFS message log, sent flags, trimming |
| `battery_meter.*` | INA3221 init, voltage/current/percentage |
| `IRremote_Control.*` | NEC IR decoding and key mapping |
| `button.*` | 4-button scan and debounce |

## Build and flash (firmware)

You need [PlatformIO Core](https://platformio.org/install/cli) and a computer that can reach the board's serial port.

```bash
cd MCU_S3
cp src/secrets.example.h src/secrets.h   # fill in your WiFi / MQTT settings
pio run                                   # build
pio run -t upload                         # flash firmware
pio run -t uploadfs                       # write LittleFS on first flash
pio device monitor -b 115200              # serial log
```

`secrets.h` is listed in `.gitignore` and never committed. The TFT_eSPI driver, pins and SPI frequency are pinned in `platformio.ini` `build_flags`, so no library files need editing.

## Build the app (Android)

Requires JDK 17+ and Android SDK 37. Each of the four member flavors produces its own APK:

```bash
cd Android
cp local.properties.example local.properties   # SDK path, optional MQTT settings
./gradlew assembleDebug                        # or a single flavor: assembleZhengyiDebug
adb install -r app/build/outputs/apk/zhengyi/debug/app-zhengyi-debug.apk
```

Flavors: `zhengyi` (ZhengYi), `zhengrong` (ZhengRong), `xiangchen` (XiangChen), `weichen` (WeiChen). ZhengYi and ZhengRong also get a private channel with the living-room terminal.

MQTT settings are injected from `local.properties` into `BuildConfig`; nothing is hard-coded. Without configuration the app uses the public demo topics below. See **[Android/README.md](Android/README.md)** for details (Chinese).

## MQTT payload

```json
{"msg": "ZhengYi: I'm home"}
```

The sender prefix is separated by `: `. Any client on the same topics (phone app, script, terminal) can publish in this format and see each other's messages. Default demo topics:

| Purpose | Topic |
|---|---|
| Family group | `homebuddy/demo/all` |
| Private (ZhengYi) | `homebuddy/demo/private-a` |
| Private (ZhengRong) | `homebuddy/demo/private-b` |

The demo broker is the public `broker.emqx.io:1883` — anyone can subscribe, so never send private data through it. For real use, change the broker and topics in the firmware `secrets.h` and the app `local.properties`.

## Power and low-battery boot

With a nearly empty 4S pack, the startup current spike from the TFT backlight, flash access and WiFi calibration used to brown out the board: the progress bar stopped around 15–18% and the terminal rebooted in a loop. Plugging in USB made it boot, which pointed at the 5 V / 3.3 V rails.

The root cause turned out to be the 3.3 V feed: the whole rail was supplied through a **single 3V3 pin** of the dev board. At low battery, the contact resistance of that pin plus the jumper-wire drop pulled the rail below the brownout threshold. **Wiring two 3V3 pins of the dev board in parallel fixed it completely** — contact and wire resistance are halved, and the reboot loop is gone even with a low pack.

The firmware stepped startup remains as a second line of defence:

1. run at 80 MHz during boot to lower CPU current;
2. wait 1.5 s after the TFT and filesystem are ready so the 5 V / 3.3 V rails can recover;
3. give WiFi a 5 s blocking connect window, then continue lighting up the UI even if it fails;
4. delay NTP until the link is stable;
5. restore TX power from 8.5 dBm to 11 dBm after 20 s of stable link (or after 30 s regardless, to keep range).

The serial log prints the reset reason, per-stage boot timings and the minimum pack voltage seen during WiFi startup, so it is easy to tell whether the remaining margin is power or firmware. See section 8 of the assembly guide for hardware notes.

Build size: RAM 24.0% (78,480 / 327,680 B), flash 23.7% (1,554,369 / 6,553,600 B).

## Known limitations

- Touch is not wired to the MCU; the touch pins only reach J6.
- No 3D-printed enclosure yet.
- The app has no offline replay; the public broker keeps no offline messages.
- No end-to-end encryption — use your own broker for sensitive content.

## License

Personal project, no open-source license attached. Please contact the author before reusing the code or hardware design.
