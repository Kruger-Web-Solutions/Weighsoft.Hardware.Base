# W-Soft weigh screen on Hardware.Base (`wsoft_waveshare43`)

Waveshare ESP32-S3-Touch-LCD-4.3 + DJB-M1X junction box over RS485.
The W-Soft firmware logic comes unchanged from Weighsoft.WSoft `esp/src` @ `cfcd012`.
This branch wraps it in framework services so it has a web page, WebSocket and MQTT like the
other devices here.

> Nothing on this device is legal for trade. That needs NRCS approval and on-site verification.
> Approval stays OFF until Rhyno switches it on, with a USB cable.

## 0. Rules for every W-Soft board (read first)

This guide is the shared W-Soft guide. The board guides ([WSOFT-CYD28.md](WSOFT-CYD28.md) for the
yellow board, this file for the Waveshare) add only what is different on that board.

W-Soft runs on three PlatformIO envs. Every other env in `platformio.ini` is a different product
(`FT_WSOFT=0`) and does not run W-Soft.

| Env | Board | Scale input |
|---|---|---|
| `wsoft_waveshare43` | Waveshare ESP32-S3 4.3 inch touch | RS485 junction box on the RS485 plug (GPIO15/16), or an RS232 scale on the Sensor plug (GPIO6, receive only, through a MAX3232), or an HX711 load cell (DT Sensor plug GPIO6, SCK I2C plug SCL GPIO9; touch off while the load cell is picked) (23 Nov 2026). One source at a time, picked in Settings. No relays (no free pin) |
| `wsoft_cyd28` | Yellow board (CYD 2.8 inch) | RS485 junction box, RS232 scale or load cell (HX711 on CN1) |
| `wsoft_s3_headless` | ESP32-S3 dev board, no screen | RS485 junction box, RS232 scale or load cell (HX711 DT GPIO1, SCK GPIO2) |

Any of them can also be a **Writer** (it shows a weigh board's weight and never saves).

Rules (Rhyno, 14 Nov 2026, after three Waveshare features were lost in a rebuild):

1. **One code for all boards.** A W-Soft feature goes in the shared code (`lib/wsoft_core`,
   `lib/wsoft_esp`, `src/examples/wsoft`, `interface/src/project/wsoft`), so every board gets it.
   Only hardware stays board-only (screen drawing, relay pins, the RS485 pins).
2. **Every W-Soft PR builds all three envs** (`pio run -e wsoft_waveshare43 -e wsoft_cyd28 -e
   wsoft_s3_headless`) and runs `pio test -e native`. A green build on one board is not enough.
3. **If a board cannot do a feature honestly, the page says so in plain words** and offers what
   is possible. Never fake it. (Example: Calibrate on an RS232 scale or a Writer, section 4c.)
4. **Never invent registers, pinouts or calibration steps.** Take them from the manual
   (`weighsoft.wsoft/hardware/manuals/supmeter/`, `hardware/contracts/djb-m1x-rs485.md`) or
   from code that already ran on the bench, and say which in the commit.
5. **Test switches are OFF by default, do nothing while Approval is ON, and mark every weighing
   they touch** so the Hub can tell (section 4c, alarm test switch).
6. **Before a board moves to a newer build, list what its old build had.** Compare the old
   branch with the main line (`git log --oneline <main line>..<old branch>` and the web tabs) and
   carry every feature across, or tell Rhyno which one is dropped and why.
7. **The W-Soft main line is `wsoft-esp32s3`** (renamed from `claude/project-thread-9f4l7x` on 18 Nov 2026). Task branches start from it and
   merge back into it. After merging a *stacked* PR (one whose base is another task branch),
   check its commits reached the main line: `git log --oneline origin/wsoft-esp32s3..origin/<branch>`
   must be empty. If not, open a catch-up PR at once (14 Nov 2026: PRs #48 and #49 landed on a
   side branch; PR #50 brought them across).
8. **Flash a board only with Rhyno's typed OK in the thread.** Merged is not flashed: write down
   which commit each board runs.
9. **Updates over Wi-Fi follow section 0b on every board, make and model.** Off by default, the
   board's own password, never while Approval is ON, every update on the audit counter. A board
   with room for one copy of the software only (the yellow board) updates by cable. No W-Soft
   build may switch on the framework's own OTA service or its firmware upload page.
10. **Every board that gets flashed gets a name: `wsoft/<board make>/<number>`** (section 0c).
    Give the name when the board is flashed and write it in the register in section 0c.

## 0c. Board names (all W-Soft boards)

Rule (Rhyno, 22 Nov 2026): every W-Soft board that gets flashed is called

```
wsoft/<board make>/<number in the sequence>
```

| Part | What goes there | Examples |
|---|---|---|
| `wsoft` | always `wsoft` | `wsoft` |
| board make | the board, small letters, one word | `waveshare` (4.3 inch touch), `cyd` (yellow board), `s3` (S3 dev board, no screen), `s3touch` (S3 dev board + 3.5 inch touch screen) |
| number | the next free number for that make, from 1 | `1`, `2`, `3` |

Examples: `wsoft/waveshare/1`, `wsoft/cyd/2`, `wsoft/s3/1`.

- **One number per board, for life.** The number stays with the board through every new
  build, Wi-Fi update and re-pairing. A number is never given twice, also not when a board breaks
  or is retired.
- **A new make gets a new word** (small letters, no spaces), and its numbers start at 1. Add the
  word to the table above in the same PR as the board's env.
- **Where the name goes:**
  - the sticker on the board or its box;
  - the board's name on the Hub (device page);
  - the board's **Hostname** on the WiFi Connection page. A hostname cannot hold `/`, so there it
    is written with dashes: `wsoft-waveshare-1`.
  - The board's own hotspot keeps its automatic name (`Weighsoft-Esp-Reader` /
    `Weighsoft-Esp-Writer`): the firmware sets that from the board's role.
- **Who:** whoever flashes the board gives the name, in the same session, and adds the row
  below. The boards already on the bench get their number the next time each one is flashed,
  in the order they are flashed.
- No passwords, PINs or pairing keys in the register: this repo is public.

### Register

| Name | Board | Env | Named on | Notes |
|---|---|---|---|---|
| `wsoft/s3touch/1` | S3-N16R8 Sixspan + 3.5" ST7796 touch screen, MAC ends ff:34:70 | `wsoft_s3_35` | 27 Nov 2026 | Hostname `wsoft-s3touch-1`. Screen VCC on 3V3 |
| `wsoft/s3touch/2` | S3-N16R8 Sixspan + 3.5" ST7796 touch screen, MAC ends ff:4d:c8 | `wsoft_s3_35` | 27 Nov 2026 | Hostname `wsoft-s3touch-2`. Screen VCC on 3V3 |

## 0b. Wi-Fi update (all W-Soft boards)

New software can go onto a board over Wi-Fi, so the board does not have to be plugged into a
laptop (Rhyno, 14 Nov 2026). Rules in code: `lib/wsoft_core/src/wsoft_wifi_update.h` (host tests
in `test/test_wsoft_wifi_update`). Board side: `lib/wsoft_esp/src/wifi_update.cpp`.

### Which board can do it

| Board | Env | Wi-Fi update | Why |
|---|---|---|---|
| Waveshare 4.3 inch | `wsoft_waveshare43` | Yes | 16 MB flash, two app slots (`default_16MB.csv`) |
| S3, no screen | `wsoft_s3_headless` | Yes | 16 MB flash, two app slots (`default_16MB.csv`) |
| S3 + 3.5 inch screen | `wsoft_s3_35` | Yes | same board and partitions as the S3 without screen |
| Yellow board | `wsoft_cyd28` | **No, cable only** | 4 MB flash, one 3.25 MB app slot (`partitions_wsoft_cyd.csv`); two copies of a ~2.3 MB build do not fit |

The board asks its own flash at boot (`esp_ota_get_next_update_partition`), so the answer is true
for any future board too: **a board with one app slot is cable only**, and its Settings page says
so in plain words. A new make or model gets Wi-Fi update only by having a partition table with
two app slots that the build fits in. Never shrink the app slot of a 4 MB board to fake it.

### The rules

1. **OFF by default.** A board that was never set up cannot be updated over Wi-Fi.
2. **Each board has its own password**, set on that board (W-Soft > Settings > Wi-Fi update,
   admin). 4 to 64 characters, no spaces. There is no factory or shared password: without its
   own password the switch cannot go ON, and a well-known factory password is refused.
3. **The password is never shown again**, never sent back by the board, never logged, and never
   written in a chat, a commit or a document. Keep it where the other board logins are kept.
4. **Blocked while Approval is ON**, like Calibrate and the scale setup: the switch and the
   password cannot change and the board does not listen for an update. Switching the switch OFF
   is always allowed. To update an approved board: Approval OFF (logged), update, check, Approval ON.
5. **Everything is counted.** Each change of the switch or the password, and each update that
   was installed, adds 1 to the Approval audit counter and writes a line in the Approval log
   (Live tab), for example `9 2026-11-14T18:00:00Z WIFI-UPDATE INSTALLED by=wifi was=0.7.0`.
   A failed or refused update installs nothing and is not counted; it is in the USB log.
6. **This is the only way in over Wi-Fi.** The framework's OTA service (`FT_OTA=0`) and its
   firmware upload page (`FT_UPLOAD_FIRMWARE=0`) are not built into any W-Soft env: the factory
   OTA password (`esp-react`) is public, that page shows the password, and it ignores Approval.

### First time on each board

The switch itself has to get onto the board first, and that needs **one last cable flash per
board** of a build that has it. After that, Waveshare and S3 boards update over Wi-Fi.

1. Open the board's web page, sign in as admin, W-Soft > Settings, scroll to **Wi-Fi update**.
2. Type the board's own password twice, **Set password**.
3. Switch **Allow updates over Wi-Fi?** on. The chip shows "ON, ready for an update" when the
   board is on Wi-Fi and Approval is OFF.

### Sending an update (laptop on the same network as the board)

```
pio run -e wsoft_waveshare43 -t upload --upload-protocol espota --upload-port <board address> --upload-flags=--port=3232 --upload-flags=--auth=$env:WSOFT_UPDATE_PASSWORD
```

Use `-e wsoft_s3_headless` for the S3 board, `-e wsoft_s3_35` for the S3 with the 3.5 inch screen. The board restarts on the new software by itself.

- `WSOFT_UPDATE_PASSWORD` is an environment variable of that one PowerShell window, filled in
  from a hidden prompt or from the file the other board logins are kept in. The password is
  never typed into the command itself, a script, a log or the chat, and never committed.
  (espota still receives it as an argument on the laptop; close the window afterwards.)
- The board connects back to the laptop to fetch the software. If Windows Firewall asks, allow
  it for private networks.
- During the update the weight stands still, the relays drop to OFF and the Hub link pauses.
  Do not update while someone is weighing.
- Wrong password: nothing is installed, the USB log says `WIFI-UPDATE error ... (wrong password)`.
- **After a Wi-Fi update the board runs from its second app slot.** A later cable flash must be
  a full PlatformIO upload (it also writes `boot_app0.bin` at 0xE000, which points the board back
  at the first slot). An app-only `esptool write_flash 0x10000` would be ignored until then.
- Settings, the PIN, the Hub pairing and Wi-Fi are kept: a Wi-Fi update writes only the app.

Not bench-tested yet (15 Nov 2026): built and host-tested in the cloud only. The first update
over Wi-Fi on a real board is the bench test.

## 1. What is where

| Part | Path | Notes |
|---|---|---|
| Pure logic (host-tested) | `lib/wsoft_core/` | `trade_logic.*` (identical), `wsoft_view.*`, `wsoft_settings.*`, `wsoft_switch.*`, `wsoft_pin.*`, `wsoft_sha256.*`, `wsoft_scale_setup.*`, `wsoft_hub_commands.*`, the screen: `wsoft_gfx.*`, `wsoft_ui_paint.*`, `wsoft_ui_model.*`, `gen/` |
| ESP firmware | `lib/wsoft_esp/` | `approval.h`, `hub.h` identical; `approval.cpp` and `hub.cpp` guarded; `wsoft_screen.cpp` = the weigh loop of the old `main.cpp`; new: `switches.*`, `pin.*`, `scale.*`, `approval_base.h`, `wsoft_ui.*` (the screen, [WSOFT-SCREEN.md](WSOFT-SCREEN.md); the old `fonts.h` and `screen_rle.h` are gone) |
| Services | `src/examples/wsoft/` | `WSoftStatusService` (live), `WSoftSettingsService` (options), `WSoftSwitchesService` (switches, PIN, scale setup) |
| Wiring | `src/main.cpp` | under `FT_WSOFT` only |
| Web pages | `interface/src/project/wsoft/` | menu **W-Soft**: Live, Products, Scale setup, Calibrate (admin), Settings (admin), Information; menu **Hub** |
| Build | `platformio.ini` | `[env:wsoft_waveshare43]`, `[env:native]` |

Check that the copied files still match the source:

```bash
for f in approval.h hub.h; do
  git -C ../weighsoft.wsoft show cfcd012:esp/src/$f | diff -q - lib/wsoft_esp/src/$f; done
for f in trade_logic.cpp trade_logic.h; do
  git -C ../weighsoft.wsoft show cfcd012:esp/src/$f | diff -q - lib/wsoft_core/src/$f; done
for f in approval.cpp hub.cpp; do
  unifdef -UWSOFT_ON_BASE lib/wsoft_esp/src/$f | diff -q - <(git -C ../weighsoft.wsoft show cfcd012:esp/src/$f); done
```

## 2. Bench steps (laptop, not the cloud container)

1. `pio test -e native` — host tests (trade logic, live view, settings). Needs `g++` on PATH.
2. `pio run -e wsoft_waveshare43` — builds on Arduino-ESP32 3.1.1 (bench, 26 Oct 2026:
   RAM 16.6 %, flash 35.0 %; ESPAsyncWebServer 3.12.1, AsyncTCP 3.5.0, AsyncMqttClient 0.9.0,
   ArduinoJson 6.21.6, WebSockets 2.7.3, ESP32_Display_Panel 1.0.5). The framework needed small
   core-3 fixes (handler casts, WiFi.h / esp_mac.h includes, readIP, mDNS rename), all also
   valid on core 2. The first build downloads toolchains (~45 min). Also build two other envs to prove nothing else broke:
   `pio run -e nodemcu_esp32 -e esp32s3` (`wsoft_esp` is in `lib_ignore` for every env but
   this one).
   **Before you build (bench laptop, measured 31 Oct 2026):** a build is either about 2 min
   or about 30 min, and which one is known before it starts. PlatformIO deletes the env's
   build folder, so every one of about 320 files recompiles, when a `.c/.cpp/.h` file was
   added or removed under `include/`, `src/` or `lib/`, when `platformio.ini` changed, or on
   a new env. Otherwise only the changed files recompile. Run **one build per folder at a
   time**: a second `pio run` in the same folder collides with the first. A build that is
   killed before it ends loses its record of finished files and the next run is nearly
   full again. See `docs/aar/aar-2026-10-31-wsoft-two-hour-build.md`.
3. Plug the board's **UART** USB port (CH343, `COM11` on the bench) and flash:
   `pio run -e wsoft_waveshare43 -t upload`. (The `upload_port` in the env says `COM11`.)
   Flashing is an ASKED gate: only with Rhyno's go.
4. `pio device monitor -b 115200`. Expect `[9/10] W-Soft services loaded OK`, `display ready`,
   then `DJB ... LIVE` lines.
5. Wi-Fi: join the AP `Weighsoft-Esp-NEW` (password in `factory_settings.ini`), open
   `http://192.168.4.1`, log in, set Wi-Fi under **Wi-Fi Connection**. **Required:** change the
   admin password and the AP password. The factory ones are in this public repo.
   Since 7 Dec 2026 a phone that joins the hotspot opens the board's page by itself (captive
   portal), and the screen's Wi-Fi page (tap CONNECT) shows the hotspot name, its password and
   the address, with a QR code to join. The password shows there only while the board has no Wi-Fi.
6. Open **W-Soft → Live**. Check the screen journey on the panel and on the page:

   | Bench action | Panel | Live page |
   |---|---|---|
   | Power on | boot, then the weigh screen | `link: starting`, then `live` |
   | Load on the scale | weight + gauge | weight text and grams |
   | Pull the RS485 cable | `NO SIGNAL`, `----` | `No reply`, then `No signal`; weight `----` (null) |
   | DJB alarm | `DJB ALARM` | `DJB alarm` chip |
   | Approval OFF (default) | `NOT FOR TRADE`, `APPROVAL OFF` | `Not for trade`, Approval OFF |

   If the panel stays dark while the Live page shows a weight, the panel failed to start: the
   scale is still read, saved and sent to the Hub (since the 18 Nov 2026 merge; before it the
   page stayed on `Starting`). Check the serial log for `display failed` / panel errors.

7. Hub pairing (if needed): web page **Hub** menu item (admin): paste the key from the Hub
   (Devices > the device > New pairing code > Copy code), press **Connect**. The board
   restarts and the status chip should turn `HUB ONLINE`. Or over USB: `HUB PAIR <code>`
   then `HUB SAVE`. `GET /rest/wsoftHub` shows the Hub address and ids only; the key is
   write-only. The key holds the board's signing secret, so only admins see this tab.

## 3. USB commands (UART0, 115200 8N1)

| Command | What it does on this build |
|---|---|
| `APPROVAL STATUS` | Prints ON/OFF, audit counter, trade check, next sequence, queue size |
| `APPROVAL LOG` | Prints the last approval switches |
| `APPROVAL ON <technician> <reason>` | Switches approval on (logged with `where=usb`, audit counter +1). Same rules as section 4b: refused with `APPROVAL_ERR SETUP_INCOMPLETE ...` while the RS485 setup is not complete |
| `APPROVAL OFF <technician> <reason>` | Switches approval off (logged with `where=usb`, audit counter +1) |
| `HUB PAIR <code>` | Checks a Hub pairing code and holds it |
| `HUB SAVE` | Saves the held pairing code to flash and restarts |
| `HUB CLEAR` | Forgets the Hub settings and restarts |
| `HUB WIFI` / `HUB PASS` / `HUB OTA` | **No-op here.** Replies `HUB_ERR not used on this build`. Use the web pages (Wi-Fi update: section 0b) |

Approval can be switched from the screen, the browser, the Hub and this USB line; Auto save
from the first three. All go through `switches.h` and the same rules (section 4b). There is still no MQTT or
BLE write path.

## 4. Web, WebSocket and MQTT

| Path | Who | What |
|---|---|---|
| `GET /rest/wsoftStatus` | logged-in user | Live view (JSON below) |
| `POST /rest/djb` | admin | One DJB register read or write (below). The screen task runs it on Serial1 |
| WebSocket `/ws/wsoftStatus` | logged-in user | Same JSON, pushed when it changes |
| `GET/POST /rest/wsoftSettings` | admin | Options; a bad topic or name returns 400 and keeps the old values |
| `GET /rest/wsoftSwitches` | logged-in user | Approval and Auto save state, whether Approval can go ON, PIN state, the last 8 approval log lines |
| `POST /rest/wsoftSwitches` | admin | `{"switch":"approval"\|"auto_save","on":true\|false,"reason":"text"}` (section 4b) |
| `POST /rest/wsoftPin` | admin | `{"pin":"1234"}`: sets the screen PIN. Never sent back or logged |
| `GET /rest/wsoftWifiUpdate` | admin | The Wi-Fi update switch: `possible`, `on`, `password_set`, `approval_on`, `listening`, `blocked`. Never the password (section 0b) |
| `POST /rest/wsoftWifiUpdate` | admin | `{"on":true\|false}` and/or `{"password":"text"}`. 409 `APPROVAL_ON`, `ONE_COPY`, `PASSWORD_REQUIRED`, `BUSY`; 400 `PASSWORD_FORMAT`, `PASSWORD_FACTORY` |
| `GET /rest/wsoftScaleSetup` | logged-in user | The board's part of the RS485 setup, what is missing, and the card's e as last read |
| `POST /rest/wsoftScaleSetup` | admin | `{"board":{...},"reason":"text"}`; a key that is not sent keeps its value |
| WebSocket `/ws/wsoftSettings` | admin | Same options |
| File `/config/wsoftSettings.json` | – | Saved options (LittleFS) |

Live JSON fields: `ready`, `display_ready`, `link` (`starting` / `no_signal` / `no_reply` /
`alarm` / `live`), `linked`, `weight_g` (whole grams, **null** when not linked or the last poll
failed), `weight_text`, `unit`, `decimals`, `stable`, `alarm`, `approval_on`, `for_trade`,
`trade_check`, `audit_counter`, `last_trade_seq`, `trade_queue`, `hub`, `hub_online`, `polls`,
`alarm_allowed`, `alarm_note`, `alarm_word_hex`, `alarm_changes`, `alarm_test` (the alarm test
switch is on, section 4c), `source`, `role`, `notice_*`.

`POST /rest/djb` body: `{"op":"read","channel":1,"field":"weight"}`,
`{"op":"write","channel":1,"field":"ad","value":0}`, or `{"op":"read","field":"unit"}`.
`field` is `ad`, `weight`, `alarm` (channel 1–16), or `unused`, `unit`, `decimal`,
`division`, `stability_range`, `stability_time`, `zero_track_limit`, `zero_track_time`,
`zero_display`, `sampling`, `filter1`, `filter2`, `address`, `baud`, `byte_order`,
`com1_mode`. Addresses are the 41xxx map. Signed long, byte order 4321. Weight and alarm
are read-only. Alarm reads add `alarm_raw_hex` and `alarm_bits` (high-word bits 0, 1, 13,
14, 15). Sampling and both filters are the raw long. Any call is refused (409
`NO_CARD`, "No weighing card: the scale is on RS232.") in RS232 mode, and (409 `not_linked`)
while the scale is not linked, and every write is refused (409 `approval_on`)
while approval is on: an `ad` write is a calibration (0 zero, CW > 0 load) and the scale
parameters are metrological. Out-of-range writes return 400 `ad_range` / `range`: `ad`
0..1000000, `unit` 0..3, `decimal` 0..4, `address` 1..10 (the link scan range), `baud`
0..2, `byte_order` 0 and `com1_mode` 1 (the poll needs both). Writing `address` or `baud`
drops the link until the scan finds the scale again. After a write the poll re-reads unit,
decimals and division at once, and every successful write adds 1 to `setup_audit`.

Options:

| Option | Default | Rule |
|---|---|---|
| `publish_interval_ms` | 1000 | Clamped to 250..60000 |
| `mqtt_enabled` | true | MQTT itself is off until the broker is set on the MQTT page |
| `mqtt_base_path` | `weighsoft/wsoft/#{unique_id}` | ≤ 96 chars, no spaces or `+`, `#` only as `#{...}` |
| `mqtt_name` | `wsoft-#{unique_id}` | ≤ 48 chars. Home Assistant entity name |
| `mqtt_unique_id` | `wsoft-#{unique_id}` | ≤ 48 chars, no spaces. Home Assistant unique id |
| `alarm_test_save` | false | TEST ONLY. Section 4c. A page that does not send it switches it off |

MQTT topic: `<mqtt_base_path>/status`, retained, same JSON as the Live view.

Home Assistant discovery (like the LED example): a retained weight sensor in grams at
`homeassistant/sensor/<mqtt_unique_id>/weight/config`, reading `weight_g` from the status topic.
`weight_g` is null with no valid, fresh weight, so the entity shows unknown. When MQTT is
switched off or the topic changes, the old status and discovery messages are cleared (empty
retained message), so no stale weight stays on the broker.

`weight_g` is still sent while the DJB alarm is set (with `alarm: true`). This matches the panel.
Whether a weight during an alarm should go out on MQTT is open for Rhyno.

## 4b. Switches, screen PIN and the RS485 scale setup

Errors are 409 (or 400 for a bad shape) with `{"error":"CODE","message":"plain words"}`.

**Switches.** The board holds the true state; the screen, the web page and the Hub show it.

- Approval needs a reason: 1 to 80 printable characters (ASCII 0x20 to 0x7e) after trimming.
  Auto save takes one but does not need it.
- Approval cannot go ON while the RS485 setup is not complete (`SETUP_INCOMPLETE`). On RS232
  the indicator owns the setup, so this check does not apply.
- Codes: `ALREADY`, `SETUP_INCOMPLETE`, `REASON_REQUIRED`, `REASON_TOO_LONG`, `WHO_REQUIRED`,
  `BUSY` (the screen task did not take the change within 1 s, or another change is in the
  box: **not applied**) and `UNCONFIRMED` (taken, but no answer 5 s later: it **may** have
  been applied; read the state again).
- Every approval switch is one log line in NVS `approval`:
  `<audit> <time> OFF->ON by=<user> where=<screen|browser|hub|usb> why=<reason>`.
  A name over 64 characters is cut and ends in `~`. Auto save switches go to the USB log
  as `SWITCH auto_save ...`.
- The screen task applies every change (it is the only flash writer). Other tasks hand it
  the change through a one-slot mailbox with a ticket each, so no caller gets another's
  answer, and wait for it. Once taken, a change is waited for until it is done.

**Screen PIN.** 4 to 6 digits, set by an admin in the browser. Stored as SHA-256 of a random
16-byte salt plus the PIN (NVS `pin`). After 5 wrong tries the pad locks for 300 s; the
count is kept across a restart, so 5 stored wrong tries lock the pad again for 300 s after a
restart, until the right PIN. The USB log says `PIN wrong try n of 5`, never the digits.
Setting the PIN answers 409 `BUSY` if a try on the screen holds it for more than 0.5 s.

**Screen MENU.** Tap **MENU** on the live page. The tiles show what each switch is set to:
APPROVAL, AUTO SAVE, TARE and PRESET TARE (RS485 only), PRODUCT, SCREEN (dark or light), WI-FI,
and BACK. Approval opens a phone-style number pad (DEL, BACK, OK); dots show how many digits are
typed. After 30 s with no tap the screen goes back to the live weight. Taps log
`TOUCH screen=x,y` on USB. The whole screen: [WSOFT-SCREEN.md](WSOFT-SCREEN.md).

**RS485 scale setup** (NVS `scale`). Board keys:

| Key | Rule |
|---|---|
| `sa_number` | 1 to 32 printable characters |
| `max_kg`, `min_kg` | kg text, a multiple of e, `max > e`, `min >= e`, `min < max` |
| `blank_below_e`, `blank_above_e` | counts of e, 0 to 100 (`blank_above_e` defaults to 9) |
| `stable_samples` | 3 to 20 (default 3) |
| `tare_enabled`, `tare_max_kg`, `preset_tare_kg` | `tare_max <= max`, `preset <= tare_max` |

- e = the card's division in its decimals and unit (register 41307, read by the poll).
- **DJB-W1X (no display, Rhyno 23 Nov 2026):** it has no unit, decimal or division registers and
  reads 0 for all of them (writes are echoed but not kept). A division of 0 (an M1X keeps 1 to 500)
  marks a card with no format: the board then keeps decimals (0 to 4), e (in card steps 1, 2, 5 ...
  500) and unit itself in NVS `scale` keys `fdec`, `fdiv`, `funit`, sent as A5
  `"format":{"decimal":2,"division":1,"unit":1}` (refused with Approval ON; a change adds 1 to
  `setup_audit`). A4 says `format_on_board: true` and `card` then holds those values. USB log:
  `SETUP format kept on the board dec= step= unit=`.
- **Stable, auto zero and filters (Rhyno, 23 Nov 2026).** A5 takes an optional
  `"tuning":{"stable_range":2,"stable_time":5,"zero_track_range":1,"zero_track_time":10}` (ranges
  in digits of the last place, times in tenths of a second; NVS `scale` keys `srng`, `stim`, `ztr`,
  `ztt`). The board always judges stable itself with them (range 0 and time 0 = the old rule: no
  movement, `stable_samples` readings). Auto zero runs on the board only for a card with no format
  registers (W1X): while stable and within the range of zero for the time, the zero follows, never
  more than 20 x the range from the set zero. An M1X does its own: the page writes the M1X
  registers 41303..41315 instead (`/rest/djb`), and Filter 1 / Filter 2 (41321 / 41323, protocol
  V2.0) on both cards. Each write is read back; the page's check table shows the card's answer.
  The time scaling of the M1X registers (tenths) is read from the manual's 0.1 to 9.9 s range,
  not bench-proven.
- **ZERO on RS485 (main screen).** Takes the card's weight now as the board's zero (NVS `scale`
  keys `zset`, `zraw`, `zdec`, `zunit`). Refused with Approval ON, a tare on, no signal or not
  steady (the same words as the load cell). Nothing is written to the card; Calibrate's Zero is
  still the card's own zero calibration. A4 shows `zero` and `zero_on_board`.
- Codes: `SETUP_LOCKED` (approval ON or RS232), `SETUP_ORDER`, `SETUP_NUMBER`, `SETUP_TEXT`,
  `SETUP_RANGE`, `REASON_REQUIRED`, `REASON_TOO_LONG`, `BUSY` (the setup lock was not free
  within 0.5 s).
- `complete` = `sa_number`, `max_kg`, `min_kg` and `blank_below_e` are set and the card has
  been read. `missing` lists what is not.
- Every saved change adds 1 to `setup_audit`. Saving clears the tare.
- On RS485 the screen and the saver hold the weight: `OUT OF RANGE` (below
  `-blank_below_e` x e, or above Max + `blank_above_e` x e, on the gross), `BELOW MIN` (a
  NET load above 0 but under Min; with a tare on this is stricter than the gross, **to
  confirm against the SA rule**), or moving until `stable_samples` readings match. With a
  complete setup, a reading that is not an exact kg value is `OUT OF RANGE` too. Such a
  weight is not for trade and is not saved (below Min still saves while approval is off).
- Tare (RS485): TARE takes the stable gross, TARE again clears it, PRESET TARE uses the
  saved preset. A tared weighing goes to the Hub as gross / tare / net with basis `NT`.

**Hub commands.** While the Hub is online the board posts to `POST /api/v1/ingest/commands`
every 10 s, signed like the heartbeat. The answer is checked against
`scale-models-hub-command-v1` before anything is applied. Commands run in id order through
the same rules (`where=hub`); the last applied id is kept in NVS `hub` (key `cmd`), and is
removed whenever the pairing changes (web Connect or Forget, USB `HUB PAIR` + `HUB SAVE`,
`HUB CLEAR`). `BUSY` is asked again at the next pull; `UNCONFIRMED` counts as handled.
The results waiting to go to the Hub are kept in RAM only: after a restart they are lost,
and the Hub marks those commands expired. A switch from any place sends a heartbeat at
once, with `auto_save` and `scale_setup_complete` in `health`.

**Hi-Lo products (Hub ADR 0008).** The Hub sets Hi-Lo limits per product (Setup, Hi-Lo
ranges, "No container") and a default product per scale (device page, "Hi-Lo product").
While the Hub is online the board posts `{"current":"<code>"|null}` to
`POST /api/v1/ingest/hilo` once a minute (2 s after the operator picks a product, 15 s after
a failed pull). The answer (at most 50 products and the default) is checked against
`scale-models-hub-hilo-v1` and parsed strictly; anything else changes nothing. List and pick
are kept in NVS `hilo`, so the board still checks weights while the Hub is away.
Last change wins: a Hub default is applied once (by its `set_at`); after that the operator
can pick another product with PRODUCT on the menu (none, first, ..., last, none). A product
the Hub no longer lists is dropped. The live page shows the product and its limits under the
title, the gauge's green third is the product's limits, and the word under it is OK, TOO LOW,
TOO HIGH or NO PRODUCT (exact, on the net weight). With a product picked, Auto save saves only a weight
inside the limits (outside, it waits). A Save tap outside the limits shows "Tap again: save";
a second tap within 5 s on the same weight saves it as an operator override (Rhyno, 8 Nov 2026),
sent as `"operator_override":true` in the `hi_lo` block's `tolerance`. Each saved weighing keeps its Hi-Lo result
(product, limits, LOW / PASS / HIGH, auto save or tap) in NVS `weigh` and sends it as the
weighing's `hi_lo` block, which the Hub's Hi-Lo dashboard reads.

**Waveshare live page (9 Nov 2026).** Like the yellow board: the ZONE box (bottom right) is
the SAVE button (tap it to save; its second line shows the last result for 3 s, the queue, or
AUTO SAVE ON), and the product with its limits is painted over the background's fixed
"Target 1.000 - 2.000 kg" line. Text is upper case because the panel font has no lower case.
The zone word stays under the gauge. Not yet checked on the board.

When something stops a save, a big band across the card (over the trade band and the product
line, right above the weight) says what to do and why, the same words as the yellow board: see
"Big notice over the weight" in `docs/WSOFT-CYD28.md`.

**Update note.** Auto save moved from W-Soft > Settings to the switches (NVS `weigh`). At
the first boot after the update the board reads the old `auto_save` once from
`/config/wsoftSettings.json` and keeps it.

## 4c. Calibrate, backup Hub addresses and the alarm test switch (all W-Soft boards)

Brought back on 14 Nov 2026 (Rhyno) from the 2 Nov Waveshare branch (`wsoft-waveshare43`),
which had them and the newer main line did not. They are shared code, so every W-Soft board
has them.

| | Waveshare | Yellow board | S3 headless | RS232 scale | Writer |
|---|---|---|---|---|---|
| Calibrate tab | ✅ | ✅ on RS485 | ✅ on RS485 | ❌ note: calibrate the scale's own indicator | ❌ note: calibrate on the weigh board |
| Backup Hub addresses | ✅ | ✅ | ✅ | ✅ | ✅ |
| Alarm test switch | ✅ | ✅ on RS485 | ✅ on RS485 | has no alarm to skip | never saves |

### Calibrate (W-Soft > Calibrate, admin)

- What it does: zero, then span with a known test weight, then a check. Three steps on the page,
  each write asks "Yes, calibrate" first.
- Where the rule comes from: DJB-W/M1-16 Communication Protocol V2.0, LC1 AD Value register
  41003, command 10. Write 0 = zero calibration with the scale empty. Write the calibrating
  weight CW (> 0) = load calibration with that weight on. CW is the weight as the box shows it,
  without the decimal point (2.000 kg at 3 decimals = 2000), as the 2 Nov tab sent it.
- It goes through `POST /rest/djb` (`{"op":"write","field":"ad","value":...}`), which already
  refuses it with Approval ON (`approval_on`), on RS232 (`NO_CARD`) and with no link
  (`not_linked`), and adds 1 to the audit counter for every write that goes through.
- RS232 scale or Writer: the tab shows a plain note instead of the steps. An RS232 scale is
  calibrated on its own indicator; the board only reads what it sends.
- Bench check still open: the span step has not been run on a real test weight on the main line.
  Do zero, span and check once on the Waveshare and write the result here.

### Backup Hub addresses (menu Hub)

- It is the **same Hub on its other addresses** (for example its Wi-Fi and its cable address),
  not a second Hub. One pairing key belongs to one Hub.
- A Hub with 2+ addresses puts them all in the pairing key (`hub_urls`; Hub
  `registry/advertise.ts`, env `HUB_ADVERTISE_URLS`). The board keeps up to 4 LAN ones, the Hub's
  main address first. Tailscale (100.64.0.0/10) and localhost are skipped: the board is not on
  Tailscale. A key with one address works as before.
- When the Hub gives **no answer at all** (refused, timed out, no route), the board tries the
  next address on its next call. Any answer, even an error, keeps the address. The log says
  `HUB no answer from <a>, trying backup address <b>`.
- The Hub page shows the address in use and the backups. No backups shown? Make a new key on
  the Hub (it must know its addresses) and connect again.
- Code: `wsoft_hub_code.*` (parser and failover, host-tested), `hub.cpp` (`hub_base`,
  `record_hub_answer`).

### Alarm test switch (W-Soft > Settings, admin)

- **TEST ONLY, OFF by default.** When ON and Approval is OFF, a junction box alarm that would
  block a save (load cell fault, over range) no longer stops Save or Auto save.
- With Approval ON it does nothing. Those weighings are never for trade (the trade check still
  sees the alarm).
- Every weighing saved through an alarm is kept with a mark and reaches the Hub with
  `"alarm_test_override": true` in its payload. The board log says
  `saved THROUGH A JUNCTION BOX ALARM`. The Live tab shows a yellow TEST MODE note while it is on.
- How it plays with the **allowed-alarm list** (PR #49): the EEPROM factory flag is allowed
  always, with or without this switch, and is still shown as "allowed, monitoring". The switch is
  only for the other alarms, on a bench, for a short test. Switch it off after.
- RS232 scales send no junction box alarm, so the switch changes nothing there.
- Code: `wsoft_alarm_test_gate` (`wsoft_weighing.*`, host-tested), `weighings.cpp`.

## 5. How it runs

- The W-Soft screen loop (Modbus poll, up to ~600 ms, plus panel draw, up to ~1 s) runs in its
  own FreeRTOS task on core 1 (8 KB stack, 5 ms pause per pass). The Arduino loop keeps the web
  server, MQTT and the framework moving.
- After every poll the screen task writes a snapshot under a spinlock. `WSoftStatusService::loop()`
  copies it and publishes only when something changed, at most once per publish interval.
- The framework owns Wi-Fi and NTP (`-D WSOFT_ON_BASE`). Updates over Wi-Fi are W-Soft's own
  switch (section 0b, NVS namespace `wifiupd`); the framework's OTA service is not built. Approval, the Hub queue, the
  weighings, the PIN and the scale setup use NVS (`Preferences`, namespaces `approval`, `hub`,
  `weigh`, `pin` and `scale`) beside the framework's LittleFS.
- RS485 is `Serial1` RX15/TX16 and belongs to W-Soft. The Serial1 services of this branch are
  not created on this board.

## 6. Known gaps

- **The ESP's Wi-Fi link is slow and the cause is NOT yet known (bench, 31 Oct 2026).** Most
  of the time the ESP answers ping in 222-307 ms on average (up to 1.4 s) and serves its web page
  at 2.8-15 KB/s, while other hosts on the same LAN answer in 1-3 ms. Effect: a Wi-Fi firmware
  update stalls ("premature end", 1-24 %) and the web pages load slowly. Measurements so far,
  not yet explained together:
  - 20:1x, a build that never started the panel: ping 5 ms, 745 KB/s, and a Wi-Fi update to it
    completed.
  - 21:09, panel deleted at the start of an update: the upload ran in bursts and stalled (11 %).
  - 21:27, a boot that never started the panel ("update mode", not committed): ping 307 ms,
    15 KB/s, and updates still failed.
  So the panel alone does not explain it; the Wi-Fi network "W-Soft" (the access point, its
  channel, other traffic) is an equal suspect. Wi-Fi power saving is already off
  (`WiFiSettingsService`). Next: an independent check of the access point and a test of the
  same board on a different access point. Until then flash over USB.
- **After a successful Wi-Fi update the board boots from `app1`.** A plain
  `esptool write_flash 0x10000` then writes `app0`, which the bootloader ignores. Use
  `pio run -e wsoft_waveshare43 -t upload` (it rewrites the boot selection), or erase `otadata`
  first: `esptool.py --chip esp32s3 --port COMx erase_region 0xe000 0x2000`.

- Flashed on the bench board (26 Oct 2026, COM10, no backup of the old firmware). The first
  flash boot-looped: on core 3 `sntp_stop()` asserts without the lwIP core lock, and the
  framework calls it at boot when there is no Wi-Fi. `NTPSettingsService` now takes the lock
  (same pattern as the core's `configTime()`), and `WiFiSettingsService` skips
  `WiFi.mode(WIFI_MODE_MAX)`, which core 3 rejects. After that: 0 reboots in 105 s.
- The board's COM10 port is the ESP32-S3 USB-Serial-JTAG (boot ROM and `ESP_LOG` only). The
  app's `Serial` log goes to UART0, the board's other USB-C port.
- Framework OTA is not built (`FT_OTA=0`). Updates over Wi-Fi use the Wi-Fi update switch
  (section 0b). The update runs inside the screen task, so the screen and the weight stand
  still until the board restarts. Not bench-tested yet.
- `default_16MB.csv` is not a project file, so `scripts/clear_otadata.py` skips the otadata
  erase. After a Wi-Fi update, flash by cable with a full PlatformIO upload (section 0b); never
  erase the whole flash for this, it wipes the PIN, the Hub pairing and Wi-Fi.
- The W-Soft menu shows on every board (like the other device menus); on other boards its
  pages get 404. The reverse is also true: on the W-Soft board the Serial, Diagnostics and
  Weight Forwarder menus show, and their pages get 404 (those services own Serial1 and are
  not created here).
- Web firmware upload is off on this board (`FT_UPLOAD_FIRMWARE=0`): flash over USB only, so
  nobody on the AP can load other firmware.
- The app watchdog does not restart this board for lost Wi-Fi (an offline site still weighs);
  it still restarts on low heap.
- The core-2 envs are pinned to `espressif32@6.13.0` (Arduino 2.0.17). Unpinned, a fresh
  PlatformIO install now resolves Arduino-ESP32 3.3.x and `nodemcu_esp32` fails on BLE.
  Bench 26 Oct 2026 on the pin: nodemcu_esp32 RAM 20.0 % / flash 75.9 %, esp32s3 RAM 19.3 % /
  flash 68.1 %.
- No CI job runs `pio test -e native` yet; `verify_build.yml` only runs for PRs into `master`
  (and on GitHub-hosted runners, a pre-existing gap). Run the host tests by hand.
- **No CI job builds the firmware either.** PR #30 (on `wsoft-waveshare43`) merged a Hub
  failover change that did not compile and every check stayed green. Build all three W-Soft envs
  on the laptop before merging (section 0, rule 2).
- **Open from the PR #30 review (2 Nov 2026), still to check on this line:**
  - An unreadable trade-queue slot in flash comes back as `seq=0`. If it is the last one in a
    heartbeat batch, the ack covers nothing and the trade queue never drains.
  - The live poll in `wsoft_screen.cpp` has its own Modbus CRC and frame code instead of the
    tested `wsoft_djb_*`, with no exception-frame handling.
  - `handleDjb` waits for the screen task inside the async web server (up to about 3 s with a
    1.5 s write window), so other requests and WebSocket pushes stall meanwhile.

## 7. What came across from `wsoft-waveshare43` (merged 18 Nov 2026)

The 2 Nov Waveshare line had 44 commits this line did not. Rule 6 of section 0: every feature is
carried across or named here as dropped.

| Waveshare feature | On this line now |
|---|---|
| Multi-address Hub pairing and failover (`b9e2ab1`, `b2695c0`, `c39c6c8`) | Already here as backup Hub addresses (section 4c, `wsoft_hub_code.*`). Theirs (`hub_pairing.*`) not taken: one parser only |
| Saved weighings sent to the active Hub address (`cc83b3b`) | Already here: every Hub request goes through `hub_base()` |
| Save weighings: touch SAVE, web Save, auto-save, flash queue (`b556145`, `0cc24d3`, `713ca8e`) | This line's own (sections 4 and 4b, `weighings.*`, the Auto save switch). Theirs (`save_logic.*`, `save_queue.*`, settings `auto_save` / `auto_save_stable_s`) not taken: two queues would send one load twice |
| Calibrate tab (`41d345a`) | Already here (section 4c) |
| Bench test mode, save through an alarm (`3de1648`) | Already here as the alarm test switch (section 4c) |
| Hub tab on the web page (`c49a592`) | Already here (menu **Hub**, `hub_web.h`). Theirs (`WSoftHubService`, `WSoftHub.tsx`) not taken |
| DJB write answer window 1.5 s (`0b05eb7`) | **Taken** (`wsoft_screen.cpp` `run_job`): SET ZERO came back short at 200 ms on the bench |
| Review fixes (`5a1515d`) | **Taken:** a failed panel only stops the drawing; the heartbeat sends a weight only from a fresh poll; the trade seq moves past every queued slot after a power cut; the USB line fits a full pairing code |
| Framework OTA fixes (`9d2199c`, `c007afc`, `688149a`) | **Taken** in `lib/framework/OTASettingsService.cpp` (10 s per chunk, radio awake, task watchdog off for the upload). W-Soft boards do not build that service (`FT_OTA=0`); their Wi-Fi update (section 0b) already waits 10 s per chunk and runs on the screen task, which the task watchdog does not watch |
| Windows host tests (`2b82d0d`) | **Taken:** `-D__MINGW_USE_VC2005_COMPAT` in `[env:native]` |
| `[env:wsoft_waveshare43_ota]` (framework OTA, port 8266) | **Not taken:** that service is not built on W-Soft boards and the env carried the public factory password. Use section 0b |
| Clock from the Hub when there is no internet time (`c49a592`) | **Not taken, needs Rhyno.** It sets the board clock from the unsigned `Date` header of `GET /api/v1/health`. That clock stamps weighings and trade weights. Without it a site with no internet time stays on `HUB CLOCK` |
| List of the last 10 saved weighings on the Live page (`713ca8e`) | **Not taken:** built on theirs' save queue. The Live page shows the last weighing and how many wait; the Hub has the full list |
