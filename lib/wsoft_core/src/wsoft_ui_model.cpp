#include "wsoft_ui_model.h"

#include <stdio.h>
#include <string.h>

#include "wsoft_view.h"

// Copies text into a model field, cut to the room it has.
template <size_t N>
static void put(char (&field)[N], const char *text) {
  size_t n = 0;
  for (; text != nullptr && text[n] && n + 1 < N; n++) field[n] = text[n];
  field[n] = 0;
}

// Capitals for the screen. A character the letters do not hold becomes one '?'.
template <size_t N>
static void put_upper(char (&field)[N], const char *text) {
  size_t n = 0;
  for (const char *p = text; p != nullptr && *p && n + 1 < N; p++) {
    unsigned char ch = (unsigned char)*p;
    if (ch >= 0x80) {
      if ((ch & 0xC0) == 0xC0) field[n++] = '?';  // the first byte of a UTF-8 letter; the rest are dropped
    } else if (ch < 0x20) {
      field[n++] = '?';
    } else if (ch == '`') {
      field[n++] = '\'';  // a backtick stands taller than a capital and would leave its row
    } else {
      field[n++] = ch >= 'a' && ch <= 'z' ? (char)(ch - 32) : (char)ch;
    }
  }
  field[n] = 0;
}

int wsoft_ui_wifi_bars(int rssi) {
  return rssi >= -55 ? 4 : rssi >= -67 ? 3 : rssi >= -75 ? 2 : 1;
}

void wsoft_ui_plate_text(const WsoftScaleSetup &setup, const WsoftCardFormat &card, char *sa, size_t sa_size, char *limits,
                         size_t limits_size) {
  if (sa == nullptr || sa_size == 0 || limits == nullptr || limits_size == 0) return;
  sa[0] = limits[0] = 0;
  if (setup.sa_number[0] == 0 && setup.max_kg == WSOFT_KG_UNSET) return;
  char max_text[24], min_text[24], e_text[24] = "?";
  wsoft_kg_text(setup.max_kg, max_text, sizeof max_text);
  wsoft_kg_text(setup.min_kg, min_text, sizeof min_text);
  int64_t e;
  if (wsoft_card_e(card, &e)) wsoft_kg_text(e, e_text, sizeof e_text);
  snprintf(sa, sa_size, "SA %s", setup.sa_number[0] ? setup.sa_number : "-");
  snprintf(limits, limits_size, "MAX %s MIN %s E %s KG", max_text[0] ? max_text : "-", min_text[0] ? min_text : "-", e_text);
}

// Why it is not for trade, or the number of the last trade weight.
static const char *trade_reason(const WsoftUiInput &in, char *line, size_t size, uint8_t *tone) {
  *tone = WSOFT_UI_TONE_WAIT;
  if (in.check != TRADE_OFF && in.hold == WSOFT_HOLD_BLANK) return "OUT OF RANGE";
  if (in.check != TRADE_OFF && in.hold == WSOFT_HOLD_BELOW_MIN) return "BELOW MIN";
  switch (in.check) {
    case TRADE_OK:
      snprintf(line, size, "SEQ %lu", (unsigned long)in.trade_seq);
      *tone = WSOFT_UI_TONE_OK;
      return line;
    case TRADE_OFF:
      *tone = WSOFT_UI_TONE_SOFT;
      return "";  // the star says it (Rhyno, 14 Nov 2026: the words were too much)
    case TRADE_NO_SIGNAL: return "NO SIGNAL";
    case TRADE_STALE: return "NO REPLY";
    case TRADE_QUEUE_FULL: return "QUEUE FULL";
    case TRADE_ALARM: return "ALARM";
    case TRADE_MOTION: return "MOTION";
    case TRADE_EMPTY: return "EMPTY";
    case TRADE_NO_CLOCK: return "NO CLOCK";
  }
  return "CHECK";
}

static void bar(const WsoftUiInput &in, WsoftUiModel *m) {
  m->wifi_up = in.wifi_up;
  m->wifi_bars = in.wifi_up ? (uint8_t)wsoft_ui_wifi_bars(in.rssi) : 0;
  put(m->ip, in.wifi_up ? in.ip : "NO WI-FI");
  // Online is just "HUB". A fault shows its own words; with Wi-Fi down the bar already says
  // why, so the Hub is only red.
  if (in.hub_online && in.wifi_up) {
    put(m->hub, "HUB");
    m->hub_tone = WSOFT_UI_TONE_OK;
  } else if (in.hub_setup) {
    put(m->hub, in.hub_text);
    m->hub_tone = WSOFT_UI_TONE_SOFT;
  } else {
    put(m->hub, in.wifi_up ? in.hub_text : "HUB");
    m->hub_tone = WSOFT_UI_TONE_BAD;
  }
  put(m->link, strcmp(in.source, "LOADCELL") == 0 ? "CELL" : in.source);
  m->link_tone = !in.linked ? WSOFT_UI_TONE_BAD : in.alarm ? WSOFT_UI_TONE_WAIT : WSOFT_UI_TONE_OK;
}

// The band above the weight: a red save notice first (nothing saves until the person acts),
// then the Wi-Fi alert, then a yellow notice. "All is well" notices never take the band. In auto
// pack mode a bag outside every size is saved as a miss when it comes off: the band says so.
static void slot(const WsoftUiInput &in, WsoftUiModel *m) {
  WsoftSaveNotice notice;
  const char *unit_label = in.packer_on && in.pack_unit[0] ? in.pack_unit : "bags";
  bool on = wsoft_save_notice_lift(in.waiting, unit_label, in.lift_off, &notice) && notice.level != WSOFT_NOTICE_INFO;
  if (on && notice.level == WSOFT_NOTICE_STOP) m->slot = WSOFT_UI_SLOT_STOP;
  else if (in.wifi_alert) m->slot = WSOFT_UI_SLOT_WIFI;
  else if (on) m->slot = WSOFT_UI_SLOT_WAIT;
  if (m->slot == WSOFT_UI_SLOT_STOP || m->slot == WSOFT_UI_SLOT_WAIT) {
    put(m->slot_title, notice.title);
    put(m->slot_detail, notice.detail);
  }
}

static void top(const WsoftUiInput &in, WsoftUiModel *m) {
  char line[18];
  m->trade_ok = in.check == TRADE_OK;
  put(m->reason, trade_reason(in, line, sizeof line, &m->reason_tone));
  if (!in.linked) {
    put(m->steady, "NO SIGNAL");
    m->steady_tone = WSOFT_UI_TONE_BAD;
  } else if (in.alarm) {
    put(m->steady, "ALARM");
    m->steady_tone = WSOFT_UI_TONE_BAD;
  } else {
    put(m->steady, in.stable ? "STABLE" : "UNSTABLE");
    m->steady_tone = in.stable ? WSOFT_UI_TONE_OK : WSOFT_UI_TONE_WAIT;
  }
  put(m->plate_sa, in.plate_sa);
  put(m->plate_limits, in.plate_limits);
  snprintf(m->audit, sizeof m->audit, "AUDIT %lu", (unsigned long)in.audit);
}

static void weight(const WsoftUiInput &in, WsoftUiModel *m) {
  char value[16];
  put(m->label, in.tared ? "NET (TARE)" : "NET");
  m->live = in.linked;
  put(m->unit, weight_unit_text(in.unit));
  // A failed poll or a blanked reading is never a number.
  if (in.linked && in.hold != WSOFT_HOLD_BLANK) {
    format_weight(in.net, in.decimals, value, sizeof value);
    put(m->weight, value);
  } else {
    put(m->weight, "----");
  }
  if (in.linked) {
    format_weight(in.gross, in.decimals, value, sizeof value);
    snprintf(m->gross, sizeof m->gross, "%s %s", value, weight_unit_text(in.unit));
  } else {
    put(m->gross, "----");
  }
  // ZERO in the place of GROSS, on a board that weighs itself. Not under a tare: then the
  // gross is worth showing and a zero is refused anyway.
  m->zero_btn = in.zero && !in.tared;
  if (m->zero_btn) put(m->zero_line, in.zero_note[0] ? in.zero_note : "TAP: SET TO 0");
}

static void kg_text(int32_t grams, char *out, size_t size) {
  if (!wsoft_weight_kg_text(grams, 3, 1, out, size)) snprintf(out, size, "?");
}

// The word, the product and the marker. The colour (zone) is the relays' own zone, so the
// screen and the relays always agree; with no zone the word says why.
static void hilo(const WsoftUiInput &in, WsoftUiModel *m) {
  m->zone = (uint8_t)in.zone;
  m->product_on = in.product != nullptr;
  m->pointer = -1;
  bool shown = in.linked && !in.alarm && in.hold != WSOFT_HOLD_BLANK;
  if (in.zone == WSOFT_RELAY_LOW) {
    put(m->word, "TOO LOW");
    m->word_tone = WSOFT_UI_TONE_WAIT;
  } else if (in.zone == WSOFT_RELAY_OK) {
    put(m->word, "OK");
    m->word_tone = WSOFT_UI_TONE_OK;
  } else if (in.zone == WSOFT_RELAY_HIGH) {
    put(m->word, "TOO HIGH");
    m->word_tone = WSOFT_UI_TONE_BAD;
  } else if (!in.linked) {
    put(m->word, "WAITING");
  } else if (in.alarm) {
    put(m->word, "ALARM");
    m->word_tone = WSOFT_UI_TONE_BAD;
  } else if (in.product == nullptr) {
    put(m->word, "NO PRODUCT");
  } else if (in.hold == WSOFT_HOLD_BLANK) {
    put(m->word, "OUT OF RANGE");
    m->word_tone = WSOFT_UI_TONE_BAD;
  } else if (in.net <= 0) {
    put(m->word, "EMPTY");
  } else {
    // A load is on and the relays have not switched yet: the word of the check, uncoloured.
    WsoftHiloState state = wsoft_hilo_check(*in.product, in.net, in.decimals, in.unit);
    put(m->word, state == WSOFT_HILO_NONE ? "--" : wsoft_hilo_state_words(state));
  }
  if (in.product == nullptr) {
    put(m->target, in.product_count > 0 ? "PICK ONE IN THE MENU" : "SET LIMITS ON THE HUB");
    return;
  }
  char text[16];
  put_upper(m->product, in.product->name[0] ? in.product->name : in.product->code);
  kg_text(in.product->target_g, text, sizeof text);
  snprintf(m->target, sizeof m->target, "TARGET %s KG", text);
  kg_text(in.product->low_g, m->low, sizeof m->low);
  kg_text(in.product->high_g, m->high, sizeof m->high);
  int64_t grams;
  if (shown && wsoft_weight_grams(in.net, in.decimals, in.unit, &grams)) {
    m->pointer = (int16_t)wsoft_ui_pointer(grams, in.product->low_g, in.product->high_g);
  }
}

// The auto save countdown as one digit: the screen has room for 9 at most.
static int countdown_digit(const WsoftUiInput &in) { return in.countdown > 9 ? 9 : in.countdown; }

// The SAVE button's second line: the last result for its 3 s, then "take it off", then the
// queue, then whether a tap or Auto save does the saving. Capitals, like the rest.
static void save(const WsoftUiInput &in, WsoftUiModel *m) {
  m->save_look = WSOFT_UI_LOOK_ON;
  // A Writer's SAVE is saved by the weigh board (Rhyno, 14 Nov 2026): its results show here,
  // the weighing number and the queue stay on the weigh board.
  if (in.writer && in.recent == WSOFT_SAVE_SAVED) {
    put(m->save_line, "SAVED");
  } else if (in.recent == WSOFT_SAVE_SAVED) {
    snprintf(m->save_line, sizeof m->save_line, "SAVED #%lu", (unsigned long)in.saved_seq);
  } else if (in.recent == WSOFT_SAVE_NO_BAGS && in.packer_on && in.pack_unit[0]) {
    char unit_up[12];
    put_upper(unit_up, in.pack_unit);
    snprintf(m->save_line, sizeof m->save_line, "NO %s LEFT", unit_up);
    m->save_look = WSOFT_UI_LOOK_BAD;
  } else if (in.recent != WSOFT_SAVE_NONE) {
    put_upper(m->save_line, wsoft_save_result_text(in.recent));
    m->save_look = in.recent == WSOFT_SAVE_ALREADY || in.recent == WSOFT_SAVE_NEED_ZERO ? WSOFT_UI_LOOK_BTN : WSOFT_UI_LOOK_BAD;
  } else if (in.waiting == WSOFT_SAVE_ALREADY) {
    put(m->save_line, "TAKE LOAD OFF");
    m->save_look = WSOFT_UI_LOOK_BTN;
  } else if (in.waiting == WSOFT_SAVE_LIFT) {
    // Auto pack mode (Hub ADR 0013): the bag on the scale counted, and saves as it comes off.
    put(m->save_line, "LIFT TO SAVE");
    m->save_look = WSOFT_UI_LOOK_BTN;
  } else if (!in.writer && in.auto_save && in.countdown > 0) {
    snprintf(m->save_line, sizeof m->save_line, in.lift_off ? "READY IN %d" : "SAVING IN %d", countdown_digit(in));
  } else if (!in.writer && in.pending > 0) {
    snprintf(m->save_line, sizeof m->save_line, "%u TO SEND", (unsigned)in.pending);
  } else {
    put(m->save_line, !in.writer && in.auto_save ? "AUTO SAVE ON" : "TAP TO SAVE");
  }
}

static void tile(WsoftUiModel *m, uint8_t id, const char *caption, const char *value, bool on) {
  if (m->tile_count >= WSOFT_UI_TILES_MAX) return;
  WsoftUiTile &t = m->tiles[m->tile_count++];
  t.id = id;
  t.look = on ? WSOFT_UI_LOOK_ON : WSOFT_UI_LOOK_BTN;
  put(t.caption, caption);
  put(t.value, value);
}

// Each menu button shows what it is set to now; green means on.
static void menu(const WsoftUiInput &in, WsoftUiModel *m) {
  // No APPROVAL tile (Rhyno, 28 Nov 2026: not needed on the board; set it on the web page).
  tile(m, WSOFT_UI_TILE_AUTO, "AUTO SAVE", in.auto_save ? "ON" : "OFF", in.auto_save);
  if (in.rs485) {
    char value[16], text[26] = "OFF";
    if (in.tare_on) {
      format_weight(in.tare_value, in.decimals, value, sizeof value);
      snprintf(text, sizeof text, "%s %s", value, weight_unit_text(in.unit));
    }
    tile(m, WSOFT_UI_TILE_TARE, "TARE", text, in.tare_on);
    if (in.preset_on) tile(m, WSOFT_UI_TILE_PRESET, "PRESET TARE", in.preset_text, false);
  }
  // No ZERO tile: the ZERO button sits on the weigh screen itself (Rhyno, 28 Nov 2026).
  if (in.packer_on) {
    const char *active_name = "NONE";
    bool active_on = false;
    for (int i = 0; i < m->strip_count && i < WSOFT_UI_STRIP_MAX; i++) {
      if (m->strip[i].active) {
        active_name = m->strip[i].name;
        active_on = true;
        break;
      }
    }
    tile(m, WSOFT_UI_TILE_PACKER, "PACKER", active_name, active_on);
  }
  if (in.product_count == 0) {
    tile(m, WSOFT_UI_TILE_PRODUCT, "PRODUCT", "NONE ON THE HUB", false);
  } else if (in.product == nullptr) {
    tile(m, WSOFT_UI_TILE_PRODUCT, "PRODUCT", "NONE", false);
  } else {
    tile(m, WSOFT_UI_TILE_PRODUCT, "PRODUCT", m->product, true);
  }
  tile(m, WSOFT_UI_TILE_THEME, "SCREEN",
       in.style == WSOFT_UI_STYLE_COLOUR ? "MINI EDGE" : in.style == WSOFT_UI_STYLE_DIAL ? "DIAL" : in.dark ? "DARK" : "LIGHT", false);
  // The menu holds 7 tiles; WI-FI is last. A tap on the Wi-Fi bars at the top of the screen
  // opens the same page.
  tile(m, WSOFT_UI_TILE_WIFI, "WI-FI", in.wifi_up ? in.ip : "OFF", false);
}

// What to do, next to the Hi-Lo word (Rhyno, 22 Nov 2026). Inside the limits the Full Colour
// and Dial screens say what the save is doing instead of OK.
static void hint(const WsoftUiInput &in, WsoftUiModel *m) {
  if (m->zone == WSOFT_UI_ZONE_LOW) {
    put(m->hint, "ADD MORE");
  } else if (m->zone == WSOFT_UI_ZONE_HIGH) {
    put(m->hint, "REMOVE PRODUCT");
  } else if (m->zone == WSOFT_UI_ZONE_OK) {
    // Auto pack mode saves a bag as it comes off (Hub ADR 0013): a load on the scale just after
    // that SAVED is the next bag, not the saved one (a tap's save still says ALREADY).
    bool done = (in.recent == WSOFT_SAVE_SAVED && !in.lift_off) || in.waiting == WSOFT_SAVE_ALREADY;
    bool saving = !done && !in.writer && in.auto_save && in.waiting == WSOFT_SAVE_NONE;
    bool lift = !done && in.waiting == WSOFT_SAVE_LIFT;  // Hub ADR 0013: it saves as it comes off
    put(m->hint, done ? "TAKE IT OFF" : lift ? "LIFT IT OFF" : saving ? "HOLD STILL" : in.waiting == WSOFT_SAVE_NONE ? "TAP SAVE" : "");
    if (saving && in.countdown > 0) snprintf(m->hint, sizeof m->hint, "IN %d", countdown_digit(in));
    // Auto pack mode never saves while the bag is on: the count is until it is ready to lift.
    if (m->style != WSOFT_UI_STYLE_CLASSIC) put(m->word, done ? "DONE" : saving ? (in.lift_off ? "READY" : "SAVING") : "GOOD");
  }
}

static void packer_fields(const WsoftUiInput &in, WsoftUiModel *m) {
  if (!in.packer_on) return;
  m->packer_on = true;
  put_upper(m->pack_unit, in.pack_unit[0] ? in.pack_unit : "bags");
  m->strip_count = in.strip_count > WSOFT_UI_STRIP_MAX ? WSOFT_UI_STRIP_MAX : in.strip_count;
  for (int i = 0; i < m->strip_count; i++) {
    put(m->strip[i].code, in.strip[i].code);
    put_upper(m->strip[i].name, in.strip[i].name[0] ? in.strip[i].name : in.strip[i].code);
    m->strip[i].remaining = in.strip[i].remaining;
    m->strip[i].active = in.strip[i].active;
    if (m->strip[i].active) m->has_active_packer = true;
  }
  m->pin_for_packer = in.pin_for_packer;
  m->picker_count = in.picker_count > WSOFT_UI_PICKER_MAX ? WSOFT_UI_PICKER_MAX : in.picker_count;
  m->picker_pages = in.picker_pages;
  m->picker_page = (m->picker_pages > 0 && in.picker_page >= m->picker_pages) ? (uint8_t)(m->picker_pages - 1) : in.picker_page;
  for (int i = 0; i < m->picker_count; i++) {
    put(m->picker[i].code, in.picker[i].code);
    put_upper(m->picker[i].name, in.picker[i].name[0] ? in.picker[i].name : in.picker[i].code);
    m->picker[i].remaining = in.picker[i].remaining;
    m->picker[i].signed_in = in.picker[i].signed_in;
    m->picker[i].active = in.picker[i].active;
    m->picker[i].has_batch = in.picker[i].has_batch;
  }
  put(m->floor_code, in.floor_code);
  put_upper(m->floor_name, in.floor_name[0] ? in.floor_name : in.floor_code);
  m->floor_issued = in.floor_issued;
  m->floor_remaining = in.floor_remaining;
  m->floor_has_batch = in.floor_has_batch;
  m->floor_total = in.floor_total;
  m->floor_index = (m->floor_total > 0 && in.floor_index >= m->floor_total) ? 0 : in.floor_index;
  m->handin_lost = in.handin_lost < 0 ? 0 : in.handin_lost;
  m->handin_returned = in.handin_returned < 0 ? 0 : in.handin_returned;
  put_upper(m->handin_reason, in.handin_reason[0] ? in.handin_reason : "RIPPED");
}

void wsoft_ui_model(const WsoftUiInput &in, WsoftUiModel *m) {
  static const char *const TITLES[] = {"", "MENU", "ENTER PIN", "APPROVAL", "WI-FI", "PACKERS", "FLOOR MGR", "HAND-IN"};
  memset(m, 0, sizeof *m);
  m->dark = in.dark;
  m->style = (uint8_t)(in.style > WSOFT_UI_STYLE_CLASSIC && in.style < WSOFT_UI_STYLE_COUNT ? in.style : WSOFT_UI_STYLE_CLASSIC);
  m->page = (uint8_t)(in.page >= WSOFT_UI_PAGE_LIVE && in.page < WSOFT_UI_PAGE_COUNT ? in.page : WSOFT_UI_PAGE_LIVE);
  bar(in, m);
  slot(in, m);
  top(in, m);
  weight(in, m);
  hilo(in, m);
  save(in, m);
  hint(in, m);
  packer_fields(in, m);
  menu(in, m);
  if (m->page == WSOFT_UI_PAGE_PIN && in.packer_on && in.pin_for_packer) {
    put(m->title, in.pin_for_mgr ? "MGR PIN" : "PACKER PIN");
  } else {
    put(m->title, TITLES[m->page]);
  }
  put(m->message, in.message);
  int max_pin = (in.packer_on && in.pin_for_packer) ? 4 : 6;
  m->pin_count = (uint8_t)(in.pin_count < 0 ? 0 : in.pin_count > max_pin ? max_pin : in.pin_count);
  put(m->address, in.address);
  put(m->ap_name, in.ap_name);
  put(m->ap_password, in.ap_password);
}

// ---------- the model as JSON ----------

namespace {
struct JsonOut {
  char *out;
  size_t size;
  size_t used = 0;
  bool full = false;
  bool first = true;

  JsonOut(char *o, size_t s) : out(o), size(s) {}

  void ch(char c) {
    if (used + 1 >= size) full = true;
    else out[used++] = c;
  }
  void raw(const char *text) {
    while (*text) ch(*text++);
  }
  void quoted(const char *text) {
    ch('"');
    for (; *text; text++) {
      unsigned char c = (unsigned char)*text;
      if (c == '"' || c == '\\') {
        ch('\\');
        ch((char)c);
      } else if (c < 0x20) {
        ch(' ');  // the screen has no control characters; never break the JSON on one
      } else {
        ch((char)c);
      }
    }
    ch('"');
  }
  void key(const char *name) {
    if (!first) ch(',');
    first = false;
    quoted(name);
    ch(':');
  }
  void text(const char *name, const char *value) {
    key(name);
    quoted(value);
  }
  void number(const char *name, long value) {
    char digits[16];
    snprintf(digits, sizeof digits, "%ld", value);
    key(name);
    raw(digits);
  }
  void flag(const char *name, bool value) {
    key(name);
    raw(value ? "true" : "false");
  }
};
}  // namespace

size_t wsoft_ui_model_json(const WsoftUiModel &m, char *out, size_t size) {
  if (out == nullptr || size == 0) return 0;
  JsonOut j(out, size);
  j.ch('{');
  j.flag("dark", m.dark);
  j.number("page", m.page);
  j.number("style", m.style);
  j.flag("wifi_up", m.wifi_up);
  j.number("wifi_bars", m.wifi_bars);
  j.text("ip", m.ip);
  j.text("hub", m.hub);
  j.number("hub_tone", m.hub_tone);
  j.text("link", m.link);
  j.number("link_tone", m.link_tone);
  j.number("slot", m.slot);
  j.text("slot_title", m.slot_title);
  j.text("slot_detail", m.slot_detail);
  j.flag("trade_ok", m.trade_ok);
  j.text("reason", m.reason);
  j.number("reason_tone", m.reason_tone);
  j.text("steady", m.steady);
  j.number("steady_tone", m.steady_tone);
  j.text("plate_sa", m.plate_sa);
  j.text("plate_limits", m.plate_limits);
  j.text("audit", m.audit);
  j.text("label", m.label);
  j.text("weight", m.weight);
  j.flag("live", m.live);
  j.text("unit", m.unit);
  j.number("zone", m.zone);
  j.text("word", m.word);
  j.number("word_tone", m.word_tone);
  j.text("hint", m.hint);
  j.flag("product_on", m.product_on);
  j.text("product", m.product);
  j.text("target", m.target);
  j.text("low", m.low);
  j.text("high", m.high);
  j.number("pointer", m.pointer);
  j.text("gross", m.gross);
  j.text("save_line", m.save_line);
  j.number("save_look", m.save_look);
  j.flag("zero_btn", m.zero_btn);
  j.text("zero_line", m.zero_line);
  j.text("title", m.title);
  j.text("message", m.message);
  j.number("tile_count", m.tile_count);
  j.key("tiles");
  j.ch('[');
  for (int i = 0; i < m.tile_count && i < WSOFT_UI_TILES_MAX; i++) {
    if (i) j.ch(',');
    j.ch('{');
    j.first = true;
    j.text("caption", m.tiles[i].caption);
    j.text("value", m.tiles[i].value);
    j.number("look", m.tiles[i].look);
    j.ch('}');
  }
  j.ch(']');
  j.first = false;
  j.number("pin_count", m.pin_count);
  j.text("address", m.address);
  j.text("ap_name", m.ap_name);
  j.text("ap_password", m.ap_password);
  j.flag("packer_on", m.packer_on);
  j.text("pack_unit", m.pack_unit);
  j.number("strip_count", m.strip_count);
  j.key("strip");
  j.ch('[');
  for (int i = 0; i < m.strip_count && i < WSOFT_UI_STRIP_MAX; i++) {
    if (i) j.ch(',');
    j.ch('{');
    j.first = true;
    j.text("code", m.strip[i].code);
    j.text("name", m.strip[i].name);
    j.number("remaining", m.strip[i].remaining);
    j.flag("active", m.strip[i].active);
    j.ch('}');
  }
  j.ch(']');
  j.first = false;
  j.flag("pin_for_packer", m.pin_for_packer);
  j.number("picker_count", m.picker_count);
  j.number("picker_page", m.picker_page);
  j.number("picker_pages", m.picker_pages);
  j.key("picker");
  j.ch('[');
  for (int i = 0; i < m.picker_count && i < WSOFT_UI_PICKER_MAX; i++) {
    if (i) j.ch(',');
    j.ch('{');
    j.first = true;
    j.text("code", m.picker[i].code);
    j.text("name", m.picker[i].name);
    j.number("remaining", m.picker[i].remaining);
    j.flag("signed_in", m.picker[i].signed_in);
    j.flag("active", m.picker[i].active);
    j.flag("has_batch", m.picker[i].has_batch);
    j.ch('}');
  }
  j.ch(']');
  j.first = false;
  j.flag("has_active_packer", m.has_active_packer);
  j.text("floor_code", m.floor_code);
  j.text("floor_name", m.floor_name);
  j.number("floor_issued", m.floor_issued);
  j.number("floor_remaining", m.floor_remaining);
  j.flag("floor_has_batch", m.floor_has_batch);
  j.number("floor_index", m.floor_index);
  j.number("floor_total", m.floor_total);
  j.number("handin_lost", m.handin_lost);
  j.number("handin_returned", m.handin_returned);
  j.text("handin_reason", m.handin_reason);
  j.ch('}');
  if (j.full) {
    out[0] = 0;
    return 0;
  }
  out[j.used] = 0;
  return j.used;
}
