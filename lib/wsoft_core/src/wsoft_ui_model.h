#pragma once

// From the facts to the words on the screen. Pure C++ (no Arduino), host-tested
// (test/test_wsoft_ui). The board code reads the facts from its services into a WsoftUiInput
// every poll; wsoft_ui_model() turns them into the WsoftUiModel that wsoft_ui_paint draws.
// Every rule about what the screen says lives here, so it can be tested without a board.

#include <stddef.h>
#include <stdint.h>

#include "trade_logic.h"
#include "wsoft_hilo.h"
#include "wsoft_relay.h"
#include "wsoft_scale_setup.h"
#include "wsoft_ui_paint.h"
#include "wsoft_weighing.h"

struct WsoftUiInput {
  bool dark = true;
  int style = WSOFT_UI_STYLE_CLASSIC;  // WSOFT_UI_STYLE_*
  int page = WSOFT_UI_PAGE_LIVE;

  // Wi-Fi and Hub
  bool wifi_up = false;
  int rssi = 0;               // dBm, while up
  const char *ip = "";        // the board's address on the Wi-Fi, while up
  bool wifi_alert = false;    // Wi-Fi is down, the alert is due and nobody dismissed it
  bool hub_online = false;
  bool hub_setup = false;     // not paired with a Hub yet: not a fault
  const char *hub_text = "";  // the Hub state in words (hub_state_text)

  // the scale
  const char *source = "RS485";  // RS485, RS232, WRITER or LOADCELL (shown as CELL: the bar has room for 7 letters)
  bool linked = false;
  bool alarm = false;
  bool stable = false;
  int32_t gross = 0;          // in decimals and unit
  int32_t net = 0;            // gross less the tare (the gross when no tare is on)
  bool tared = false;
  int decimals = 3;
  int unit = 1;               // 1 kg, 2 t, 3 g
  WsoftScaleHold hold = WSOFT_HOLD_NONE;

  // trade
  TradeCheck check = TRADE_OFF;
  uint32_t trade_seq = 0;     // the last trade weight
  uint32_t audit = 0;
  const char *plate_sa = "";      // wsoft_ui_plate_text: "SA 1234/56", "" when there is no plate
  const char *plate_limits = "";  // "MAX 150 MIN 1 E 0.05 KG"

  // Hi-Lo
  WsoftRelayZone zone = WSOFT_RELAY_NONE;       // the zone the relays are driven with
  const WsoftHiloProduct *product = nullptr;    // the product in use, or nullptr
  size_t product_count = 0;                     // products the Hub gave this board

  // saving
  bool writer = false;        // Writer mode: this board never saves
  bool auto_save = false;
  // Auto pack mode (Hub ADR 0013): a bag saves as it comes off, so the countdown is the time until
  // the bag counts ("READY IN 3"), not until a save.
  bool lift_off = false;
  int countdown = 0;          // seconds until auto save saves this load (3, 2, 1); 0 = none
  size_t pending = 0;         // saved, not yet taken by the Hub
  WsoftSaveResult recent = WSOFT_SAVE_NONE;     // the last Save result while under 3 s old
  uint32_t saved_seq = 0;                       // the number of the last saved weighing
  WsoftSaveResult waiting = WSOFT_SAVE_NONE;    // what stops a save right now

  // the menu
  bool approval_on = false;
  bool rs485 = false;         // our weighing card: TARE is there
  bool tare_on = false;
  int32_t tare_value = 0;     // in decimals and unit
  bool preset_on = false;     // the setup has a preset tare
  bool zero = false;          // the board weighs itself (load cell): ZERO is there
  const char *zero_note = ""; // what the last ZERO tap did, while it is fresh ("ZERO SET", "NOT STEADY")
  const char *preset_text = "";  // "2.5 kg"

  // the pages
  const char *message = "";   // the page's top-right line
  int pin_count = 0;          // digits typed
  const char *address = "";   // to open in a browser: the no-PIN note and the Wi-Fi page; "" when there is none
  const char *ap_name = "";   // the board's own hotspot; "" when it is off
  const char *ap_password = "";  // its password while the board has no Wi-Fi (the join steps); "" otherwise

  // packer strip & floor manager (zero / false when packer_on == false)
  bool packer_on = false;
  const char *pack_unit = "";
  uint8_t strip_count = 0;
  WsoftUiStripEntry strip[WSOFT_UI_STRIP_MAX] = {};
  bool pin_for_packer = false;
  bool pin_for_mgr = false;
  uint8_t picker_count = 0;
  uint8_t picker_page = 0;
  uint8_t picker_pages = 0;
  WsoftUiPickerEntry picker[WSOFT_UI_PICKER_MAX] = {};
  const char *floor_code = "";
  const char *floor_name = "";
  int32_t floor_issued = 0;
  int32_t floor_remaining = 0;
  bool floor_has_batch = false;
  uint8_t floor_index = 0;
  uint8_t floor_total = 0;
  int32_t handin_lost = 0;
  int32_t handin_returned = 0;
  const char *handin_reason = "";
};

// Fills *model (every byte of it) from the facts.
void wsoft_ui_model(const WsoftUiInput &in, WsoftUiModel *model);

// The model as JSON, for the copy of the screen in the browser (Rhyno, 22 Nov 2026: one
// screen, two places). The keys are the model's own field names, the same names the reference
// drawing tools/wsoft-ui/ref.js paints from, so the browser paints the board's words with that
// drawing. A tile is {"caption","value","look"}. Returns the length written (without the
// ending 0), or 0 when out is too small (WSOFT_UI_JSON_MAX bytes always holds it).
size_t wsoft_ui_model_json(const WsoftUiModel &model, char *out, size_t size);
static const size_t WSOFT_UI_JSON_MAX = 3840;

// Wi-Fi bars from the signal in dBm: 4 from -55, 3 from -67, 2 from -75, else 1.
int wsoft_ui_wifi_bars(int rssi);

// The plate, in two parts so the screen can cut a long SA number without ever cutting a
// limit: "SA 1234/56" and "MAX 150 MIN 1 E 0.05 KG". Both "" when the setup has neither an SA
// number nor a Max. What is not known shows as '-' (e: '?').
void wsoft_ui_plate_text(const WsoftScaleSetup &setup, const WsoftCardFormat &card, char *sa, size_t sa_size, char *limits,
                         size_t limits_size);
