# The W-Soft board screen

One screen layout for every W-Soft board with a panel: the yellow CYD 2.8" (320 x 240,
`wsoft_cyd28`) and the Waveshare 4.3" (800 x 480, `wsoft_waveshare43`). The look follows the
Weighsoft Edge bench screen. Design: [spec](superpowers/specs/2026-11-13-wsoft-screen-redesign-design.md).
Pictures of every test screen on both panels: [img/wsoft-screen](img/wsoft-screen).

![The live page on the yellow board](img/wsoft-screen/yellow-00.png)

## 1. The live page

| Part | Shows |
|---|---|
| Status bar | Wi-Fi bars and the board's address, or `NO WI-FI` in red. `HUB` with a dot: green online, red with its state when not, grey `HUB SETUP` before pairing. The scale source (`RS485`, `RS232`, `WRITER`) with a dot: green live, red no signal, yellow alarm |
| Trade row | `TRADE CHECKS ON` (green) or `NOT FOR TRADE` (red), then why, `SEQ n` or `APPROVAL OFF`. `STABLE` / `UNSTABLE` / `ALARM` / `NO SIGNAL`. Under it the plate (`SA ...   MAX ... MIN ... E ... KG`) once the RS485 setup has one, and `AUDIT n` |
| The band | Takes the trade row's place when needed, first match wins: a red save notice (nothing saves until the person acts), the Wi-Fi alert, a yellow save notice. Same words as the Edge and the web page |
| Weight | `NET` or `NET (TARE)`, the net weight, the unit. `----` when the reading is blanked or no weight arrives. **The panel is yellow, green or red with the Hi-Lo relay zone** (LOW, OK, HIGH) and plain when the relays are off |
| Hi-Lo | The word (`TOO LOW`, `OK`, `TOO HIGH`; else `WAITING`, `ALARM`, `NO PRODUCT`, `OUT OF RANGE`, `EMPTY`), the product and its target, the LOW / OK / HIGH bar with the marker and both limits |
| Bottom | `GROSS` read-out (on a load cell board with no tare on: the **ZERO** button, with what the last tap did under it), **MENU**, **SAVE** with its result line (`SAVED #n`, `TAP AGAIN: SAVE`, `TAKE LOAD OFF`, `SAVING IN n`, `READY IN n` and `LIFT TO SAVE` in auto pack mode, `n TO SEND`, `AUTO SAVE ON`, `TAP TO SAVE`, `WRITER: NO SAVE`) |

The weight panel and the word use `relay_zone()`, the zone the relays are driven with, so the
screen and the relays always agree. The relays (and so the colour) are off unless a product is
picked, the weight is live and above zero, and no alarm or blanking is on. The zone is judged
on the net weight, like the saved weighing.

Auto pack mode (the Hub's pack sizes with its auto switch on, Hub ADR 0013) saves a bag when it
comes off the scale:

- The bag must stand still for the Hub's steady time first. The SAVE line counts it down, for
  example `READY IN 3`, 2, 1.
- Then a bag inside a size says `LIFT TO SAVE`. The bag is saved when the scale shows 0.
- A bag outside every size gets the yellow notice `OUTSIDE HI-LO LIMITS` with
  `Fix it or it counts as a miss`. Fix it on the scale. If it stood still like that for the steady
  time, it is saved as a miss when it comes off. An empty bag or scoop (under half the nearest
  size) never counts by itself, so it gets no `OUTSIDE HI-LO LIMITS` notice; the light still shows its colour.
- The bag came off, but an empty scoop stayed on: the red notice says `TAKE THE LOAD OFF`. A tap
  on SAVE does not save the scoop. The bag is saved when the scale shows 0.

## 2. Wi-Fi

- The address and signal are always on the status bar.
- Wi-Fi down for 15 s after start, or lost later: a yellow alert, `WI-FI IS OFF`, with
  **CONNECT** and **X**. X hides it until Wi-Fi has been up again.
- CONNECT, a tap on the Wi-Fi part of the status bar, or MENU > WI-FI open the Wi-Fi page: the
  board's hotspot name, the address to open and what to tap. The firmware keeps looking for
  its saved Wi-Fi by itself, so there is no retry button. Connected: the page shows the address.
- A red `CLOCK NOT SET` notice opens the same page while Wi-Fi is down.
- The screen never shows a password.

### Clock from the Hub (no internet time)

Many site networks have no internet, so internet time (NTP) never arrives. While the board has
no clock, it asks its Hub (`GET <hub>/api/v1/health`) every 5 s and sets the clock from the
reply's `Date` header. Internet time still wins whenever it works. The web page (W-Soft > Hub)
then says "Clock set from the Hub". The log shows `HUB clock set from hub: ...`.

- The Hub checks every signature against its own clock (300 s window), so the Hub's clock is
  the one that has to match.
- The `Date` header is **not signed**. Whatever answers on the Hub's address sets the clock,
  and weighings and trade weights saved meanwhile carry that time. Approval stays OFF.
- No answer at all moves to a backup Hub address, as for a heartbeat.
- Code: `lib/wsoft_core/src/wsoft_http_date.*` (host tests `test/test_wsoft_http_date`) and
  `set_clock_from_hub()` in `lib/wsoft_esp/src/hub.cpp`. Ported from the Waveshare branch
  (`c49a592`) on 18 Nov 2026.

## 3. MENU

Each tile shows what it is set to now; green is on. APPROVAL (asks for the screen PIN on a
phone-style pad; with no PIN set, a note says where to set it), AUTO SAVE, TARE and PRESET
TARE (RS485 only), PRODUCT (steps through the Hub's Hi-Lo products), SCREEN (steps DARK, LIGHT,
COLOUR, DIAL; kept in flash: NVS `wsoft_ui` / `dark` and `style`; see 3a), WI-FI, BACK. The top right line says what the last
tap did. After 30 s without a tap the screen goes back to the live page (the Wi-Fi page after
3 minutes).

## 3a. Three looks for the live page (Rhyno, 22 Nov 2026)

MENU > SCREEN steps through them. The rows, the tap boxes and the words are the same in all
three; only what a row draws differs. The menu pages look the same in every look.

| SCREEN says | Look | Pictures |
|---|---|---|
| DARK / LIGHT | Classic: the five rows of section 1. The default | `yellow-00` to `yellow-27` |
| COLOUR | Full Colour, the mini Edge look: navy deck fading down, a navy status bar with a teal line, the weight floating with no box and a thick zone-colour outline, black words on a zone-colour pill, glass buttons with a cyan edge and a blue SAVE | `yellow-28` to `yellow-37`, `yellow-47` |
| DIAL | The Hi-Lo bar bent into a gauge over the weight, with a marker that moves along it | `yellow-38` to `yellow-46`, `yellow-48`, `yellow-49`, `yellow-52` |

![Full Colour](img/wsoft-screen/yellow-29.png) ![Dial](img/wsoft-screen/yellow-39.png)

Both say what to do next to the word (Rhyno, 22 Nov 2026), with an arrow the way to go:

| Weight | They say | Sign |
|---|---|---|
| Too low | TOO LOW  ADD MORE | arrow up |
| Too high | TOO HIGH  REMOVE PRODUCT | arrow down |
| Good, Auto save on | SAVING  IN 3, then IN 2, IN 1 | tick |
| Good, auto pack mode | READY  IN 3, then IN 2, IN 1, then GOOD  LIFT IT OFF | tick |
| Good and saved | DONE  TAKE IT OFF | tick |
| Good, Auto save off or a Writer | GOOD  TAP SAVE | tick |

Auto save counts down (Rhyno, 22 Nov 2026): the weight must stand still for 3 seconds
(`WSOFT_AUTO_SAVE_MS`, it was 1), and every look shows SAVING IN 3, 2, 1 on the SAVE button.
A tap on SAVE does not wait. In auto pack mode (Hub ADR 0013) the count is until the bag counts:
READY IN 3, 2, 1, then LIFT TO SAVE. The bag is saved when it comes off. There is no DONE after
that save: the next load on the scale is the next bag. A tap on SAVE still saves at once, and
then shows DONE. The classic screen keeps its words (TOO LOW, OK, TOO HIGH). The words come from the model's
`word` and `hint`.

On the Dial the weight takes a soft tint of its zone (yellow, green, red).

Light mode follows the Weighsoft brand palette (Rhyno, 22 Nov 2026; `brand.md` of the repo-review kit): Paper `#F7F8FC` ground, white cards, Bunting `#1B1446` ink and status bar, Slate second ink, Sky-200 buttons, and the brand status colours (success `#15803D`, warning `#B45309`, danger `#B60205`).

Colour and Dial are dark screens. With no Hi-Lo product picked they show a plain dark screen
with the weight. Two letter sizes were added for them (HUGE: the weight's digits, XL: the
Hi-Lo word): 27 KB on the yellow board, 104 KB on the Waveshare. The whole firmware is now
2,386,184 bytes on the yellow board (58,920 more than before) and 2,860,270 on the Waveshare
(136,696 more), built 22 Nov 2026 against `d07b1b0`.

Not tried on a board yet (22 Nov 2026): how fast the dial repaints on the yellow board, which
paints its arc dot by dot. A weight of 7 characters (100.000) is drawn in the smaller letters
on the Dial.

## 4. How it is built

| Layer | Where | What |
|---|---|---|
| Words | `lib/wsoft_core/src/wsoft_ui_model.*` | From the facts (scale, trade, Hi-Lo, relay zone, save state, Wi-Fi, Hub) to a `WsoftUiModel`: every word and state on the screen. Every rule about what the screen says is here |
| Layout | `lib/wsoft_core/src/wsoft_ui_paint.*` | Paints a model row by row in a 320 x 240 layout; the tap boxes; `wsoft_ui_row_key` says when a row must be painted again |
| Drawing | `lib/wsoft_core/src/wsoft_gfx.*` | Round boxes, discs and letters into 16-bit dots, into a whole frame or one band of lines |
| Generated | `lib/wsoft_core/src/gen/` | Letters for each panel size, the colours, the test screens |
| Board | `lib/wsoft_esp/src/wsoft_ui.*` | Reads the facts every poll, paints the rows that changed, pages and taps, each board's panel and touch |

The first three layers are pure C++ and run in the host tests. The yellow board has no memory
for a frame: a row is drawn 16 lines at a time and pushed over SPI, each band complete, so
nothing flickers. The Waveshare draws into a frame in PSRAM and pushes it whole. The
Waveshare scales the layout 2.5 x 2 with letters twice the size.

Letters: Manrope (words) and Sora (the weight), both under the SIL Open Font License 1.1,
drawn once into 4-bit coverage maps by `tools/wsoft-ui/gen.mjs`. About 28 KB on the yellow
board and 100 KB on the Waveshare, and as much again for the two sizes of section 3a.

## 5. The reference drawing and the tests

`tools/wsoft-ui/ref.js` is the screen as it must look, runnable in a browser: the same
drawing engine, layout, colours and test screens. The firmware paint code is its
line-for-line port.

| Command | Does |
|---|---|
| `node tools/wsoft-ui/gen.mjs` | Runs `ref.js` in headless Edge or Chrome and writes the letters, colours, test screens, `test/test_wsoft_ui/golden.h` (the CRC-32 of every test screen), the pictures in `docs/img/wsoft-screen` and the mock-up page `tools/wsoft-ui/out/mockup.html`. Needs the internet for the fonts. With `WSOFT_UI_KEEP_FONTS=1` it keeps the letters of `fonts.json` (no internet, the same on any computer): use that when only the screens changed |
| `pio test -e native -f test_wsoft_ui` | Paints every test screen on both panel sizes, whole and in bands, and holds each to its CRC; tests the wording rules, the row keys, the tap boxes and the engine. Needs a host g++ on PATH (`%USERPROFILE%\.platformio\packages\toolchain-gccmingw32\bin` on the laptop) |
| `powershell -File tools/wsoft-ui/shoot.ps1 0 1 2` | Pictures of test screens from the mock-up page, to look at |

Change the look in `ref.js` first, run `gen.mjs`, see `test_wsoft_ui` fail, then change
`wsoft_ui_paint.cpp` the same way until it passes.

## 5a. The same screen in the browser (Rhyno, 22 Nov 2026)

The **Live** tab of the board's web page is the board's screen: one screen, two places. It is
not a second screen written for the browser.

| Step | Where | What |
|---|---|---|
| 1 | `wsoft_ui_model_json` (`wsoft_ui_model.*`) | The board's `WsoftUiModel` as JSON, the model's own field names |
| 2 | `GET /rest/wsoftScreen` (logged in) | The words on the screen now. The page asks 4 times a second |
| 3 | `interface/src/project/wsoft/gen/wsoftScreen.js` | `ref.js` as it is plus the letters of both panels, written by `gen.mjs`. The page paints the words with the Waveshare's letters onto an 800 x 480 canvas, so the picture stays sharp on a big screen (Rhyno, 22 Nov 2026: the blocky 320 x 240 picture looked horrible) |
| 4 | `POST /rest/wsoftScreen {x, y}` (logged in) | A click, in layout units. The screen loop runs the board's own `tap()`, like a finger on the panel (`TOUCH web=x,y` in the log) |

Why not the same C++ in the browser: the browser cannot run the board's compiled code, so it
runs the reference drawing the C++ is a port of. The host test holds the C++ to the checksums
in `golden.h`; `screen.test.ts` holds the browser copy to the same checksums (both sizes) and checks that
the copy in the page is `ref.js` itself. All the rules (what a tap does, what the
screen says) stay on the board, once.

A board with no panel (`wsoft_s3_headless`) still makes the words and takes the taps: the
browser is its screen. Every board shows the same layout in the browser, painted at the Waveshare's size.
Under the screen the Live tab keeps the old page's other parts (Rhyno, 23 Nov 2026): the
Approval and Auto save switches with the approval log, SAVE WEIGHING, the alarm test note and
the status table (trade check, audit counter, last trade sequence, waiting for the Hub, Hub,
junction box alarm, screen), from `/rest/wsoftSwitches`, `/rest/wsoftSave` and the
`wsoftStatus` socket. The old big weight and chips are not back: the screen shows them. **Not tried on a board yet.**

## 5b. The same screen on the Hub's Control room (26 Nov 2026)

The Weighsoft Hub has a **Control room** page: the screens of many boards on one wall, like a
camera room (Hub ADR 0010, `Kruger-Web-Solutions/Weighsoft.Indicator.Hub`). The Hub never
connects to a board, so a paired board **pushes** its screen.

| What | Where |
|---|---|
| The words | the same JSON as `GET /rest/wsoftScreen` (`ui_model_json`) |
| The request | `POST <hub>/api/v1/ingest/screen`, signed like a heartbeat: `{"sent_at":"<UTC>","screen":<JSON>}` |
| When | the screen changed and 3 s since the last push, or 30 s since the last push; only while the Hub is online and no firmware upload runs |
| Rules | `lib/wsoft_core/src/wsoft_hub_screen.*`, host test `test/test_wsoft_hub_screen` with the shared vector `hub-screen-v1-fixtures.json` (byte-identical to the Hub's copy) |
| The board side | `push_screen()` in `lib/wsoft_esp/src/hub.cpp`, in the hub task |

- The Hub answers 202 and keeps only the latest screen (in memory). A Hub without the Control
  room answers 404: the board waits 10 minutes before it tries again. Any other refusal (4xx:
  too many, too big, not allowed): 1 minute. No answer or a Hub error (5xx): the changed screen
  is tried again 3 s later.
- The push runs in the hub task, like the heartbeat: while one waits for the Hub (up to the 8 s
  timeout), the heartbeat, command pull and weighings in that task wait behind it. The screen
  and the weigh loop do not wait. A push with no answer also counts toward moving to a backup
  Hub address, like every other Hub request.
- The JSON carries `pin_count` (how many digits were typed), never a PIN digit.
- `ui_model_json` is now called by two tasks (web server and hub task), so its copy buffer has a
  mutex.
- The Hub paints the words with a copy of `gen/wsoftScreen.js`. A change to `ref.js` or the JSON
  needs the Hub's copy updated too (its golden test goes red until it is).
- **Not tried on a board yet** (26 Nov 2026): built for the yellow board and the Waveshare only.

## 6. Checking a board over USB

USB technician commands (115200 baud, the board's log port), handled by `ui_handle_command`:

| Command | Does |
|---|---|
| `SCREEN CRC` | Paints every test screen on the board and prints `SCREEN_CRC n XXXXXXXX`. They must equal `golden.h` |
| `SCREEN SHOT` | Sends the screen as it is now as run-length text |
| `SCREEN SHOT n` | Sends test screen n |
| `SCREEN PIXEL x y` | One dot as the panel has it (panel dots). The yellow board reads it back from the panel's own memory, so it proves what is on the glass; the Waveshare answers from its frame |
| `SCREEN TAP x y` | A tap at layout position x, y (320 x 240), the same as a finger |

`tools/wsoft-ui/shot.ps1` runs them and saves the pictures:

```
powershell -File tools/wsoft-ui/shot.ps1 -Port COM13 -Panel yellow -Do CRC,SHOT
powershell -File tools/wsoft-ui/shot.ps1 -Port COM11 -Panel wave -Do "TAP 156 213",SHOT
```

**Bench use only, with the scale idle.** While the test screens are painted (a few seconds) or a
picture is sent (about 10 s on the yellow board, longer on the Waveshare) the weigh loop waits:
the relays rest because their zone goes stale, the web page, MQTT and a Writer keep the last
weight, and a save or switch from the web page times out. `SCREEN TAP` can do whatever a finger
can, SAVE included. A log line from another task can land inside a picture; `shot.ps1` then
reports a checksum that differs and takes the picture again.

`shot.ps1 -Do SHOT,GLASS` reads 48 dots back from the yellow board's panel and holds them to the
picture: the only check of the glass itself that needs nobody at the board. If the panel does
not answer reads, it says so; that is not a fault of the screen.

## 7. On the two bench boards (14 Nov 2026)

Both boards were flashed with commit `cc41e7a` (app only at 0x10000, nothing erased) and checked
over USB with `shot.ps1`. Pictures sent by the boards themselves:

| Yellow board, COM13, MAC 6c:c8:40:45:60:f4 | Waveshare, COM11, MAC 94:a9:90:02:96:68 |
|---|---|
| ![yellow live](img/wsoft-screen/board-yellow-live.png) | ![waveshare live](img/wsoft-screen/board-waveshare-live.png) |
| ![yellow menu](img/wsoft-screen/board-yellow-menu.png) | ![waveshare menu](img/wsoft-screen/board-waveshare-menu.png) |

| Check | Yellow board | Waveshare |
|---|---|---|
| Boots, settings kept (source, Wi-Fi, Hub pairing, product, auto save) | yes | yes |
| `SCREEN CRC`: all 25 test screens (48 now; the 23 newer ones not run on a board) equal `golden.h` | yes | yes |
| `SCREEN TAP`: MENU, SCREEN light and back, WI-FI page, status bar tap, BACK | yes | yes |
| `GLASS`: 48 dots read back from the panel equal the picture | yes, 48 of 48 | not possible on this panel |
| Firmware size | 2,261,952 of 3,407,872 bytes (66%) | 2,642,480 of 6,553,600 bytes (40%) |
| Not checked: a finger on the touch screen, and eyes on the Waveshare glass | | |

The yellow board showed a red TOO HIGH panel because its RS232 line was sending 982760 kg
against Maize at 7000 to 7200 kg; the Waveshare showed ALARM because its junction box
reports a blocking alarm at -0.3 kg. Both are the boards' real inputs that night.

## 8. Known gaps

- No Wi-Fi setup on the screen itself: the phone steps only.
- The saver's "the scale must show 0 first" rule looks at the gross weight; the screen's EMPTY
  and the relays look at the net. With a tared container left on, the screen says NET 0 and
  EMPTY while the red note says TAKE THE LOAD OFF.
- The Wi-Fi alert comes back at every start without Wi-Fi until X is tapped.
- A panel that fails to start still stops the weigh loop on a board with a screen
  (`wsoft_screen_loop`), as before.
