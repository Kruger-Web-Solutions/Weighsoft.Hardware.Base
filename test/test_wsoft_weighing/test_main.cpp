// Host tests for weighings sent to the Hub (lib/wsoft_core/src/wsoft_weighing.cpp).
// Run: pio test -e native   (needs a host g++ on PATH)

#include <unity.h>

#include <stdio.h>
#include <string.h>

#include "wsoft_weighing.h"

void setUp() {}
void tearDown() {}

static const char *kg(int32_t value, int decimals, int unit) {
  static char out[24];
  if (!wsoft_weight_kg_text(value, decimals, unit, out, sizeof out)) return "REFUSED";
  return out;
}

void test_kg_text_for_each_unit() {
  TEST_ASSERT_EQUAL_STRING("1520", kg(1520, 0, 1));
  TEST_ASSERT_EQUAL_STRING("1.234", kg(1234, 3, 1));
  TEST_ASSERT_EQUAL_STRING("1.5", kg(1500, 3, 1));   // trailing zeros dropped
  TEST_ASSERT_EQUAL_STRING("1520", kg(1520, 3, 2));  // 1.520 t
  TEST_ASSERT_EQUAL_STRING("15200", kg(152, 1, 2));  // 15.2 t
  TEST_ASSERT_EQUAL_STRING("1.52", kg(1520, 0, 3));  // 1520 g
  TEST_ASSERT_EQUAL_STRING("0.0152", kg(152, 1, 3));  // 15.2 g
  TEST_ASSERT_EQUAL_STRING("-2820", kg(-2820, 0, 1));
}

void test_kg_text_refuses_what_the_hub_would_reject() {
  TEST_ASSERT_EQUAL_STRING("REFUSED", kg(100000, 0, 1));  // over 99999.99999
  TEST_ASSERT_EQUAL_STRING("REFUSED", kg(101000, 3, 2));  // 101 t
  TEST_ASSERT_EQUAL_STRING("REFUSED", kg(1, 3, 3));       // 0.000001 kg, 6 decimals
  TEST_ASSERT_EQUAL_STRING("REFUSED", kg(10, 0, 0));      // unknown unit
  TEST_ASSERT_EQUAL_STRING("99999", kg(99999, 0, 1));
}

static TradeWeight weight(uint32_t seq, int32_t value, int decimals, int unit, int64_t at) {
  TradeWeight w;
  w.valid = true;
  w.seq = seq;
  w.value = value;
  w.decimals = decimals;
  w.unit = unit;
  w.at = at;
  return w;
}

static const WsoftWeighingMeta META = {"6CC8404560F4", "rs232", "wsoft-cyd28", false};

void test_json_matches_the_hub_contract() {
  char out[512];
  TEST_ASSERT_TRUE(wsoft_weighing_json(weight(7, 3120, 0, 1, 1762520400), META, out, sizeof out));
  TEST_ASSERT_EQUAL_STRING(
      "{\"weighing_id\":\"6CC8404560F4-1762520400-7\",\"committed_at\":\"2025-11-07T13:00:00Z\","
      "\"gross_kg\":3120,\"tare_kg\":0,\"net_kg\":3120,\"basis\":\"GS\","
      "\"payload\":{\"seq\":7,\"reading\":\"3120\",\"unit\":\"kg\",\"source\":\"rs232\","
      "\"station_model\":\"wsoft-cyd28\",\"for_trade\":false}}",
      out);
}

void test_json_keeps_decimals_and_for_trade() {
  char out[512];
  WsoftWeighingMeta meta = META;
  meta.for_trade = true;
  TEST_ASSERT_TRUE(wsoft_weighing_json(weight(1, 1234, 3, 1, 1762520400), meta, out, sizeof out));
  TEST_ASSERT_TRUE(strstr(out, "\"gross_kg\":1.234,") != nullptr);
  TEST_ASSERT_TRUE(strstr(out, "\"reading\":\"1.234\"") != nullptr);
  TEST_ASSERT_TRUE(strstr(out, "\"for_trade\":true") != nullptr);
}

void test_json_with_a_tare_sends_gross_tare_net_and_nt() {
  char out[512];
  WsoftWeighingMeta meta = META;
  meta.tared = true;
  meta.tare_value = 1205;  // 120.5 kg, same decimals as the reading
  TEST_ASSERT_TRUE(wsoft_weighing_json(weight(9, 31205, 1, 1, 1762520400), meta, out, sizeof out));
  TEST_ASSERT_TRUE(strstr(out, "\"gross_kg\":3120.5,\"tare_kg\":120.5,\"net_kg\":3000,\"basis\":\"NT\",") != nullptr);
  // A tare bigger than the gross gives a negative net, which the Hub takes.
  TEST_ASSERT_TRUE(wsoft_weighing_json(weight(9, 1000, 1, 1, 1762520400), meta, out, sizeof out));
  TEST_ASSERT_TRUE(strstr(out, "\"net_kg\":-20.5,") != nullptr);
  // A tare of zero or less is not a tare.
  meta.tare_value = 0;
  TEST_ASSERT_FALSE(wsoft_weighing_json(weight(9, 31205, 1, 1, 1762520400), meta, out, sizeof out));
}

void test_json_carries_the_hi_lo_result_on_the_net_weight() {
  char out[900];
  WsoftHiloStamp stamp;
  stamp.on = true;
  strcpy(stamp.code, "MAIZE");
  stamp.target_g = 50000;
  stamp.low_g = 49000;
  stamp.high_g = 51000;
  stamp.state = WSOFT_HILO_PASS;
  WsoftWeighingMeta meta = META;
  meta.tared = true;
  meta.tare_value = 5;  // 0.5 kg bag
  meta.hilo = &stamp;
  TEST_ASSERT_TRUE(wsoft_weighing_json(weight(3, 505, 1, 1, 1762520400), meta, out, sizeof out));
  TEST_ASSERT_TRUE(strstr(out,
                          "\"for_trade\":false},\"hi_lo\":{\"state\":\"PASS\",\"reading_kg\":50,\"target_kg\":50,"
                          "\"low_limit_kg\":49,\"high_limit_kg\":51,\"deadband_kg\":0,\"tolerance\":{\"source\":\"hub-hilo-v1\"},"
                          "\"auto_saved\":false,\"product_code\":\"MAIZE\"}}") != nullptr);
  // No product picked: no block, same body as before.
  stamp.on = false;
  TEST_ASSERT_TRUE(wsoft_weighing_json(weight(3, 505, 1, 1, 1762520400), meta, out, sizeof out));
  TEST_ASSERT_TRUE(strstr(out, "hi_lo") == nullptr);
  TEST_ASSERT_TRUE(strstr(out, "\"for_trade\":false}}") != nullptr);
}

void test_json_refuses_unsendable_weighings() {
  char out[512];
  TEST_ASSERT_FALSE(wsoft_weighing_json(TradeWeight(), META, out, sizeof out));                 // not valid
  TEST_ASSERT_FALSE(wsoft_weighing_json(weight(1, 0, 0, 1, 1762520400), META, out, sizeof out));  // empty
  TEST_ASSERT_FALSE(wsoft_weighing_json(weight(1, 50, 0, 1, 1000), META, out, sizeof out));       // no clock
  TEST_ASSERT_FALSE(wsoft_weighing_json(weight(1, 100000, 0, 1, 1762520400), META, out, sizeof out));
  WsoftWeighingMeta bad = META;
  bad.device_tag = "a\"b";
  TEST_ASSERT_FALSE(wsoft_weighing_json(weight(1, 50, 0, 1, 1762520400), bad, out, sizeof out));
  TEST_ASSERT_FALSE(wsoft_weighing_json(weight(1, 50, 0, 1, 1762520400), META, out, 40));  // too small
}

// A name comes from a person (a packer's name on the Hub may hold any character). The weighing
// JSON refuses a text with ", \ or a control character, and a refused weighing is lost (the board
// drops it). wsoft_make_weighing_safe swaps them for ', / and a space, in place.
void test_names_are_made_safe_for_the_weighing() {
  const char *raw[] = {"Thandi \"TJ\" Mokoena", "Back\\slash Ndlovu", "Tab\tInside"};
  const char *safe[] = {"Thandi 'TJ' Mokoena", "Back/slash Ndlovu", "Tab Inside"};
  char out[640];
  for (int i = 0; i < 3; i++) {
    WsoftWeighingMeta meta = META;
    meta.packer_id = "P001";
    meta.packer_name = raw[i];
    // As it is: refused, so the weighing would be lost.
    TEST_ASSERT_FALSE(wsoft_weighing_json(weight(7, 3120, 0, 1, 1762520400), meta, out, sizeof out));
    char name[49];
    snprintf(name, sizeof name, "%s", raw[i]);
    wsoft_make_weighing_safe(name);
    TEST_ASSERT_EQUAL_STRING(safe[i], name);
    // Made safe: the weighing builds and carries the new name.
    meta.packer_name = name;
    TEST_ASSERT_TRUE(wsoft_weighing_json(weight(7, 3120, 0, 1, 1762520400), meta, out, sizeof out));
    char want[80];
    snprintf(want, sizeof want, ",\"packer_id\":\"P001\",\"packer_name\":\"%s\"}", safe[i]);
    TEST_ASSERT_TRUE(strstr(out, want) != nullptr);
  }
  // Every byte below 0x20 becomes a space.
  char control[] = "a\x01" "b\nc\x1f" "d\re";
  wsoft_make_weighing_safe(control);
  TEST_ASSERT_EQUAL_STRING("a b c d e", control);
  // A name that is already safe stays byte for byte, UTF-8 and 0x7f too.
  char kept[] = "Zo\xC3\xAB M\x7Fller O'Neil/2";
  wsoft_make_weighing_safe(kept);
  TEST_ASSERT_EQUAL_STRING("Zo\xC3\xAB M\x7Fller O'Neil/2", kept);
  char empty[] = "";
  wsoft_make_weighing_safe(empty);
  TEST_ASSERT_EQUAL_STRING("", empty);
  wsoft_make_weighing_safe(nullptr);  // nothing to change
}

// Feeds `count` readings 250 ms apart; returns how many weighings were saved.
struct Bench {
  WsoftWeighingSaver saver{1};
  uint32_t t = 0;
  int64_t now = 1762520400;
  TradeWeight issued;
  WsoftSaveResult last = WSOFT_SAVE_NONE;
  bool limits = false;  // a Hi-Lo product of 3000 to 3200 kg is picked

  WsoftHiloState state(int32_t value) const {
    if (!limits) return WSOFT_HILO_NONE;
    return value < 3000 ? WSOFT_HILO_LOW : value > 3200 ? WSOFT_HILO_HIGH : WSOFT_HILO_PASS;
  }

  int feed(int32_t value, int count, bool auto_save, bool linked = true) {
    int saved = 0;
    for (int i = 0; i < count; i++, t += 250) {
      last = saver.update({true, linked, true, false, value, 0, 1, t, now}, auto_save, false, false, &issued,
                           WSOFT_SAVE_NONE, state(value));
      if (last == WSOFT_SAVE_SAVED) saved++;
    }
    return saved;
  }
  WsoftSaveResult tap(int32_t value, bool queue_full = false) {
    t += 250;
    last = saver.update({true, true, true, false, value, 0, 1, t, now}, false, true, queue_full, &issued, WSOFT_SAVE_NONE,
                         state(value));
    return last;
  }
};

void test_auto_save_once_per_settled_load() {
  Bench b;
  b.feed(0, 4, true);
  TEST_ASSERT_EQUAL(1, b.feed(3120, 20, true));
  TEST_ASSERT_EQUAL_UINT32(1, b.saver.last().seq);
  TEST_ASSERT_EQUAL(0, b.feed(3120, 20, true));  // still on the scale: no second save
  b.feed(0, 4, true);                            // emptied
  TEST_ASSERT_EQUAL(1, b.feed(3120, 20, true));  // same weight, new load
  TEST_ASSERT_EQUAL(0, b.feed(3200, 20, true));  // weight changed, but no 0 in between: no save
  b.feed(0, 4, true);
  TEST_ASSERT_EQUAL(1, b.feed(3200, 20, true));
  TEST_ASSERT_EQUAL_UINT32(4, b.saver.next_seq());
}

// Rhyno, 22 Nov 2026: auto save counts 3, 2, 1 while the weight stands still, then saves.
void test_auto_save_counts_down_before_it_saves() {
  Bench b;
  b.feed(0, 4, true);
  TEST_ASSERT_EQUAL(0, b.saver.countdown());  // nothing on the scale
  TEST_ASSERT_EQUAL(0, b.feed(3120, 1, true));  // the load arrives: 3 s to go
  TEST_ASSERT_EQUAL(3, b.saver.countdown());
  TEST_ASSERT_EQUAL(0, b.feed(3120, 4, true));  // 1 s still
  TEST_ASSERT_EQUAL(2, b.saver.countdown());
  TEST_ASSERT_EQUAL(0, b.feed(3120, 4, true));  // 2 s still
  TEST_ASSERT_EQUAL(1, b.saver.countdown());
  TEST_ASSERT_EQUAL(0, b.feed(3120, 3, true));  // 2.75 s: not yet
  TEST_ASSERT_EQUAL(1, b.feed(3120, 1, true));  // 3 s: saved
  TEST_ASSERT_EQUAL(0, b.saver.countdown());
  TEST_ASSERT_EQUAL(0, b.feed(3120, 8, true));  // the saved load stays on: no count, no save
  TEST_ASSERT_EQUAL(0, b.saver.countdown());
  // The weight moves: the count starts again.
  b.feed(0, 4, true);
  b.feed(3120, 9, true);
  TEST_ASSERT_EQUAL(1, b.saver.countdown());
  TEST_ASSERT_EQUAL(0, b.feed(3130, 1, true));
  TEST_ASSERT_EQUAL(3, b.saver.countdown());
  // Auto save off: no count. A tap saves after the usual steady second, without the wait.
  Bench c;
  c.feed(0, 4, false);
  c.feed(3120, 5, false);
  TEST_ASSERT_EQUAL(0, c.saver.countdown());
  TEST_ASSERT_EQUAL(WSOFT_SAVE_SAVED, c.tap(3120));
  // Outside the Hi-Lo limits auto save waits: no count.
  Bench d;
  d.limits = true;
  d.feed(0, 4, true);
  d.feed(2900, 6, true);
  TEST_ASSERT_EQUAL(0, d.saver.countdown());
}

// Hub ADR 0012: auto pack mode makes the auto-save wait the Hub's steady time (1 to 9 s). A saver
// nobody sets keeps WSOFT_AUTO_SAVE_MS, so every board that never uses pack sizes is unchanged.
void test_auto_save_wait_defaults_to_three_seconds_and_is_clamped() {
  WsoftWeighingSaver saver{1};
  TEST_ASSERT_EQUAL_UINT32(WSOFT_AUTO_SAVE_MS, saver.auto_save_ms());
  TEST_ASSERT_EQUAL_UINT32(3000, saver.auto_save_ms());
  const uint32_t asked[] = {0, 999, 1000, 4500, 9000, 9001, 0xFFFFFFFFu, WSOFT_AUTO_SAVE_MS};
  const uint32_t kept[] = {1000, 1000, 1000, 4500, 9000, 9000, 9000, 3000};
  for (size_t i = 0; i < sizeof asked / sizeof asked[0]; i++) {
    saver.set_auto_save_ms(asked[i]);
    TEST_ASSERT_EQUAL_UINT32(kept[i], saver.auto_save_ms());
  }
  TEST_ASSERT_EQUAL_UINT32(1000, WSOFT_AUTO_SAVE_MIN_MS);
  TEST_ASSERT_EQUAL_UINT32(9000, WSOFT_AUTO_SAVE_MAX_MS);
}

void test_auto_save_after_a_one_second_steady_time() {
  Bench b;
  b.saver.set_auto_save_ms(1000);
  b.feed(0, 4, true);
  TEST_ASSERT_EQUAL(0, b.feed(1002, 1, true));  // the load arrives: 1 s to go
  TEST_ASSERT_EQUAL(1, b.saver.countdown());
  TEST_ASSERT_EQUAL(0, b.feed(1002, 3, true));  // 0.75 s still: not yet
  TEST_ASSERT_EQUAL(1, b.saver.countdown());
  TEST_ASSERT_EQUAL(1, b.feed(1002, 1, true));  // 1 s: saved
  TEST_ASSERT_EQUAL(0, b.saver.countdown());
  TEST_ASSERT_EQUAL(0, b.feed(1002, 8, true));  // the saved load stays on: once only
}

void test_auto_save_after_a_nine_second_steady_time() {
  Bench b;
  b.saver.set_auto_save_ms(9000);
  b.feed(0, 4, true);
  TEST_ASSERT_EQUAL(0, b.feed(5010, 1, true));  // the load arrives: the count starts at 9
  TEST_ASSERT_EQUAL(9, b.saver.countdown());
  TEST_ASSERT_EQUAL(0, b.feed(5010, 4, true));  // 1 s still
  TEST_ASSERT_EQUAL(8, b.saver.countdown());
  TEST_ASSERT_EQUAL(0, b.feed(5010, 12, true));  // 4 s still
  TEST_ASSERT_EQUAL(5, b.saver.countdown());
  TEST_ASSERT_EQUAL(0, b.feed(5010, 19, true));  // 8.75 s still: not yet
  TEST_ASSERT_EQUAL(1, b.saver.countdown());
  TEST_ASSERT_EQUAL(1, b.feed(5010, 1, true));  // 9 s: saved
  TEST_ASSERT_EQUAL(0, b.saver.countdown());
  // A tap never waits for it: the usual steady second is enough.
  Bench c;
  c.saver.set_auto_save_ms(9000);
  c.feed(0, 4, false);
  c.feed(5010, 5, false);
  TEST_ASSERT_EQUAL(WSOFT_SAVE_SAVED, c.tap(5010));
}

// The wait is read on every reading: back at WSOFT_AUTO_SAVE_MS (auto pack mode off) the next
// load saves after 3 s again, and a load already still that long saves on the next reading.
void test_auto_save_wait_follows_the_latest_setting() {
  Bench b;
  b.saver.set_auto_save_ms(9000);
  b.feed(0, 4, true);
  TEST_ASSERT_EQUAL(0, b.feed(3120, 13, true));  // 3 s still: under the 9 s wait
  TEST_ASSERT_EQUAL(6, b.saver.countdown());
  b.saver.set_auto_save_ms(WSOFT_AUTO_SAVE_MS);
  TEST_ASSERT_EQUAL(1, b.feed(3120, 1, true));  // 3.25 s still >= 3 s: saved at once
  b.feed(0, 4, true);
  TEST_ASSERT_EQUAL(0, b.feed(3120, 1, true));
  TEST_ASSERT_EQUAL(3, b.saver.countdown());  // 3, 2, 1 as before
  TEST_ASSERT_EQUAL(0, b.feed(3120, 11, true));  // 2.75 s
  TEST_ASSERT_EQUAL(1, b.feed(3120, 1, true));   // 3 s
}

// weighings_update() sets the saver's wait from wsoft_auto_save_wait_ms on every reading: the
// Hub's steady time only in auto pack mode, the board's own 3 s otherwise (a steady time handed in
// then counts for nothing).
void test_the_wait_is_the_steady_time_only_in_auto_pack_mode() {
  TEST_ASSERT_EQUAL_UINT32(9000, wsoft_auto_save_wait_ms(true, 9000));
  TEST_ASSERT_EQUAL_UINT32(1000, wsoft_auto_save_wait_ms(true, 1000));
  TEST_ASSERT_EQUAL_UINT32(WSOFT_AUTO_SAVE_MS, wsoft_auto_save_wait_ms(false, 9000));
  TEST_ASSERT_EQUAL_UINT32(WSOFT_AUTO_SAVE_MS, wsoft_auto_save_wait_ms(false, 1000));
  // On a saver, as weighings_update() sets it.
  Bench off;
  off.saver.set_auto_save_ms(wsoft_auto_save_wait_ms(false, 9000));
  off.feed(0, 4, true);
  TEST_ASSERT_EQUAL(0, off.feed(1002, 1, true));
  TEST_ASSERT_EQUAL(3, off.saver.countdown());
  Bench pack;
  pack.saver.set_auto_save_ms(wsoft_auto_save_wait_ms(true, 9000));
  pack.feed(0, 4, true);
  TEST_ASSERT_EQUAL(0, pack.feed(1002, 1, true));
  TEST_ASSERT_EQUAL(9, pack.saver.countdown());
}

// Rhyno, 8 Nov 2026: no second weighing (auto save or tap) until the scale went back to 0.
void test_a_second_weighing_needs_the_scale_back_at_zero() {
  Bench b;
  b.feed(0, 4, false);
  b.feed(3120, 8, false);
  TEST_ASSERT_EQUAL(WSOFT_SAVE_SAVED, b.tap(3120));
  b.feed(3500, 8, false);  // more added, never back at 0
  TEST_ASSERT_EQUAL(WSOFT_SAVE_NEED_ZERO, b.tap(3500));
  TEST_ASSERT_EQUAL_STRING("Take load off", wsoft_save_result_text(b.last));
  b.feed(40, 8, false);  // nearly empty is not empty
  TEST_ASSERT_EQUAL(WSOFT_SAVE_NEED_ZERO, b.tap(40));
  b.feed(0, 2, false, false);  // a 0 with no live signal does not count
  b.feed(3500, 8, false);
  TEST_ASSERT_EQUAL(WSOFT_SAVE_NEED_ZERO, b.tap(3500));
  b.feed(0, 1, false);  // one live 0 reading is enough
  b.feed(3500, 8, false);
  TEST_ASSERT_EQUAL(WSOFT_SAVE_SAVED, b.tap(3500));
}

void test_after_boot_the_scale_must_show_zero_first() {
  Bench b;  // board just started with a load already on
  TEST_ASSERT_EQUAL(0, b.feed(3120, 20, true));
  b.feed(3120, 8, false);
  TEST_ASSERT_EQUAL(WSOFT_SAVE_NEED_ZERO, b.tap(3120));
  b.feed(0, 4, true);
  TEST_ASSERT_EQUAL(1, b.feed(3120, 20, true));
}

void test_auto_save_off_saves_nothing_by_itself() {
  Bench b;
  b.feed(0, 4, false);
  TEST_ASSERT_EQUAL(0, b.feed(3120, 40, false));
}

void test_tap_saves_a_settled_load_once() {
  Bench b;
  b.feed(0, 4, false);
  b.feed(3120, 8, false);  // 2 s: settled
  TEST_ASSERT_EQUAL(WSOFT_SAVE_SAVED, b.tap(3120));
  TEST_ASSERT_EQUAL(3120, b.issued.value);
  TEST_ASSERT_EQUAL(WSOFT_SAVE_ALREADY, b.tap(3120));
  TEST_ASSERT_EQUAL_STRING("Already saved", wsoft_save_result_text(b.last));
}

void test_tap_explains_why_it_cannot_save() {
  Bench b;
  b.feed(0, 8, false);
  TEST_ASSERT_EQUAL(WSOFT_SAVE_EMPTY, b.tap(0));
  b.feed(3120, 1, false);
  TEST_ASSERT_EQUAL(WSOFT_SAVE_NOT_STABLE, b.tap(3120));  // only 0.5 s unchanged
  b.feed(3120, 1, false, false);
  TEST_ASSERT_EQUAL(WSOFT_SAVE_NOT_STABLE, b.tap(3120));  // stability restarts after a lost signal
  b.feed(3120, 8, false);
  b.now = 1000;  // clock not set
  TEST_ASSERT_EQUAL(WSOFT_SAVE_NO_CLOCK, b.tap(3120));
  b.now = 1762520400;
  TEST_ASSERT_EQUAL(WSOFT_SAVE_FULL, b.tap(3120, true));
  TEST_ASSERT_EQUAL(WSOFT_SAVE_SAVED, b.tap(3120));
}

void test_no_signal() {
  Bench b;
  b.feed(3120, 8, false, false);
  TEST_ASSERT_EQUAL(WSOFT_SAVE_NO_SIGNAL, b.saver.update({true, false, true, false, 3120, 0, 1, b.t, b.now}, false, true, false, &b.issued));
}

void test_a_held_reading_is_not_saved() {
  Bench b;
  b.feed(0, 4, false);
  b.feed(31205, 8, false);  // settled
  b.t += 250;
  // Blanked: refused with its own words, and auto save does nothing.
  TEST_ASSERT_EQUAL(WSOFT_SAVE_BLANK, b.saver.update({true, true, true, false, 31205, 0, 1, b.t, b.now}, true, true,
                                                     false, &b.issued, WSOFT_SAVE_BLANK));
  TEST_ASSERT_FALSE(b.issued.valid);
  TEST_ASSERT_EQUAL(WSOFT_SAVE_NONE, b.saver.update({true, true, true, false, 31205, 0, 1, b.t, b.now}, true, false,
                                                    false, &b.issued, WSOFT_SAVE_BLANK));
  // Below Min (only passed in while Approval is ON) and too few stable samples.
  TEST_ASSERT_EQUAL(WSOFT_SAVE_BELOW_MIN, b.saver.update({true, true, true, false, 31205, 0, 1, b.t, b.now}, false,
                                                         true, false, &b.issued, WSOFT_SAVE_BELOW_MIN));
  TEST_ASSERT_EQUAL(WSOFT_SAVE_NOT_STABLE, b.saver.update({true, true, true, false, 31205, 0, 1, b.t, b.now}, false,
                                                          true, false, &b.issued, WSOFT_SAVE_NOT_STABLE));
  // No signal still says no signal, whatever the hold.
  TEST_ASSERT_EQUAL(WSOFT_SAVE_NO_SIGNAL, b.saver.update({true, false, true, false, 31205, 0, 1, b.t, b.now}, false,
                                                         true, false, &b.issued, WSOFT_SAVE_BLANK));
  // Nothing held: it saves.
  b.feed(31205, 8, false);
  TEST_ASSERT_EQUAL(WSOFT_SAVE_SAVED, b.tap(31205));
}

void test_auto_save_only_saves_inside_the_hi_lo_limits() {
  Bench b;
  b.limits = true;
  b.feed(0, 4, true);
  TEST_ASSERT_EQUAL(0, b.feed(2900, 20, true));  // too low: auto save waits
  TEST_ASSERT_EQUAL(0, b.feed(3300, 20, true));  // too high: still waits
  TEST_ASSERT_EQUAL(1, b.feed(3100, 20, true));  // topped up to inside the limits: saved
  TEST_ASSERT_FALSE(b.saver.last_overridden());
  b.feed(0, 4, true);
  TEST_ASSERT_EQUAL(1, b.feed(3000, 20, true));  // exactly at the low limit is inside
  // No product picked: auto save as before, whatever the weight.
  b.limits = false;
  b.feed(0, 4, true);
  TEST_ASSERT_EQUAL(1, b.feed(9999, 20, true));
}

void test_tap_outside_the_limits_needs_a_second_tap() {
  Bench b;
  b.limits = true;
  b.feed(0, 4, false);
  b.feed(3300, 20, false);
  TEST_ASSERT_EQUAL(WSOFT_SAVE_OUT_OF_LIMITS, b.tap(3300));
  TEST_ASSERT_EQUAL(WSOFT_SAVE_SAVED, b.tap(3300));  // second tap within 5 s: the operator overrides
  TEST_ASSERT_TRUE(b.saver.last_overridden());
  TEST_ASSERT_EQUAL(WSOFT_SAVE_ALREADY, b.tap(3300));

  // Too late: the second tap after 5 s only arms again.
  b.feed(0, 4, false);
  b.feed(2900, 20, false);
  TEST_ASSERT_EQUAL(WSOFT_SAVE_OUT_OF_LIMITS, b.tap(2900));
  b.t += WSOFT_OVERRIDE_MS;
  TEST_ASSERT_EQUAL(WSOFT_SAVE_OUT_OF_LIMITS, b.tap(2900));
  TEST_ASSERT_EQUAL(WSOFT_SAVE_SAVED, b.tap(2900));

  // The weight changed between the taps: the override does not carry over.
  b.feed(0, 4, false);
  b.feed(2900, 20, false);
  TEST_ASSERT_EQUAL(WSOFT_SAVE_OUT_OF_LIMITS, b.tap(2900));
  b.feed(3350, 20, false);
  TEST_ASSERT_EQUAL(WSOFT_SAVE_OUT_OF_LIMITS, b.tap(3350));

  // Inside the limits one tap saves, not marked as an override.
  b.feed(0, 4, false);
  b.feed(3100, 20, false);
  TEST_ASSERT_EQUAL(WSOFT_SAVE_SAVED, b.tap(3100));
  TEST_ASSERT_FALSE(b.saver.last_overridden());
}

void test_every_result_has_words() {
  for (int r = WSOFT_SAVE_SAVED; r <= WSOFT_SAVE_LIFT; r++) {
    size_t length = strlen(wsoft_save_result_text((WsoftSaveResult)r));
    TEST_ASSERT_TRUE(length > 0 && length <= 16);
  }
}

// Rhyno, 9 Nov 2026: the reason a save cannot happen is shown big over the weight, all the
// time, not only after a tap. These pin which reason wins.
void test_notice_after_boot_says_take_the_load_off_even_while_moving() {
  Bench b;  // board started with a load already on, and it still wobbles
  b.feed(3120, 1, true);
  b.feed(3125, 1, true);
  TEST_ASSERT_EQUAL(WSOFT_SAVE_NEED_ZERO, b.saver.waiting());
  // A tap while it moves gives the same real reason, not "Wait: moving".
  TEST_ASSERT_EQUAL(WSOFT_SAVE_NEED_ZERO, b.tap(3130));
  b.feed(3130, 40, true);  // settled for 10 s: still the same reason, nothing saved
  TEST_ASSERT_EQUAL(WSOFT_SAVE_NEED_ZERO, b.saver.waiting());
  b.feed(0, 2, true);  // emptied: no notice
  TEST_ASSERT_EQUAL(WSOFT_SAVE_NONE, b.saver.waiting());
  TEST_ASSERT_EQUAL(1, b.feed(3120, 20, true));
  TEST_ASSERT_EQUAL(WSOFT_SAVE_ALREADY, b.saver.waiting());  // saved: take it off for the next
  b.feed(3500, 4, true);  // more added on top
  TEST_ASSERT_EQUAL(WSOFT_SAVE_NEED_ZERO, b.saver.waiting());
}

void test_notice_moving_only_after_three_seconds() {
  Bench b;
  b.feed(0, 4, false);
  for (int i = 0; i < 11; i++) b.feed(3000 + i, 1, false);  // 2.75 s of movement
  TEST_ASSERT_EQUAL(WSOFT_SAVE_NONE, b.saver.waiting());
  b.feed(3020, 1, false);
  b.feed(3021, 1, false);  // past 3 s
  TEST_ASSERT_EQUAL(WSOFT_SAVE_NOT_STABLE, b.saver.waiting());
  b.feed(3021, 8, false);  // settled: a tap would save, so no notice
  TEST_ASSERT_EQUAL(WSOFT_SAVE_NONE, b.saver.waiting());
}

void test_notice_for_signal_clock_full_and_limits() {
  Bench b;
  b.feed(0, 4, false, false);
  TEST_ASSERT_EQUAL(WSOFT_SAVE_NO_SIGNAL, b.saver.waiting());
  b.now = 1000;  // clock not set: shown even with an empty scale
  b.feed(0, 4, false);
  TEST_ASSERT_EQUAL(WSOFT_SAVE_NO_CLOCK, b.saver.waiting());
  b.now = 1762520400;
  b.feed(0, 4, false);
  TEST_ASSERT_EQUAL(WSOFT_SAVE_NONE, b.saver.waiting());  // empty scale: nothing to say
  b.t += 250;
  b.saver.update({true, true, true, false, 3120, 0, 1, b.t, b.now}, false, false, true, &b.issued);
  TEST_ASSERT_EQUAL(WSOFT_SAVE_FULL, b.saver.waiting());
  b.limits = true;
  b.feed(3300, 8, true);  // auto save waits outside the limits: say so
  TEST_ASSERT_EQUAL(WSOFT_SAVE_OUT_OF_LIMITS, b.saver.waiting());
  b.t += 250;
  b.saver.update({true, true, true, false, 3300, 0, 1, b.t, b.now}, false, false, false, &b.issued, WSOFT_SAVE_BLANK,
                 WSOFT_HILO_HIGH);
  TEST_ASSERT_EQUAL(WSOFT_SAVE_BLANK, b.saver.waiting());
}

void test_every_notice_fits_the_screens() {
  WsoftSaveNotice n;
  TEST_ASSERT_FALSE(wsoft_save_notice(WSOFT_SAVE_NONE, &n));
  TEST_ASSERT_FALSE(wsoft_save_notice(WSOFT_SAVE_SAVED, &n));
  TEST_ASSERT_FALSE(wsoft_save_notice(WSOFT_SAVE_EMPTY, &n));
  for (int r = WSOFT_SAVE_SAVED; r <= WSOFT_SAVE_LIFT; r++) {
    if (r == WSOFT_SAVE_EMPTY || r == WSOFT_SAVE_SAVED) continue;
    TEST_ASSERT_TRUE(wsoft_save_notice((WsoftSaveResult)r, &n));
    TEST_ASSERT_TRUE(strlen(n.title) > 0 && strlen(n.title) <= 20);
    TEST_ASSERT_TRUE(strlen(n.detail) > 0 && strlen(n.detail) <= 32);
    TEST_ASSERT_TRUE(strlen(n.code) > 0);
  }
  TEST_ASSERT_TRUE(wsoft_save_notice(WSOFT_SAVE_NEED_ZERO, &n));
  TEST_ASSERT_EQUAL_STRING("TAKE THE LOAD OFF", n.title);
  TEST_ASSERT_EQUAL_STRING("The scale must show 0 kg first", n.detail);
  TEST_ASSERT_EQUAL(WSOFT_NOTICE_STOP, n.level);

  // Dynamic pack_unit for WSOFT_SAVE_NO_BAGS (defaults to BAGS, uppercased when provided).
  TEST_ASSERT_TRUE(wsoft_save_notice(WSOFT_SAVE_NO_BAGS, &n));
  TEST_ASSERT_EQUAL_STRING("NO_BAGS", n.code);
  TEST_ASSERT_EQUAL_STRING("NO BAGS LEFT", n.title);
  TEST_ASSERT_EQUAL_STRING("Call Floor Manager", n.detail);
  TEST_ASSERT_EQUAL(WSOFT_NOTICE_STOP, n.level);
  TEST_ASSERT_TRUE(wsoft_save_notice_unit(WSOFT_SAVE_NO_BAGS, "pockets", &n));
  TEST_ASSERT_EQUAL_STRING("NO POCKETS LEFT", n.title);
  TEST_ASSERT_EQUAL_STRING("Call Floor Manager", n.detail);
  TEST_ASSERT_TRUE(wsoft_save_notice_unit(WSOFT_SAVE_NO_BAGS, "", &n));
  TEST_ASSERT_EQUAL_STRING("NO BAGS LEFT", n.title);

  // The words of a board in auto pack mode fit too (wsoft_save_notice_lift, Hub ADR 0013).
  for (int r = WSOFT_SAVE_SAVED; r <= WSOFT_SAVE_LIFT; r++) {
    if (r == WSOFT_SAVE_EMPTY || r == WSOFT_SAVE_SAVED) continue;
    for (int lift = 0; lift < 2; lift++) {
      TEST_ASSERT_TRUE(wsoft_save_notice_lift((WsoftSaveResult)r, "BAGS", lift == 1, &n));
      TEST_ASSERT_TRUE(strlen(n.title) > 0 && strlen(n.title) <= 20);
      TEST_ASSERT_TRUE(strlen(n.detail) > 0 && strlen(n.detail) <= 32);
      TEST_ASSERT_TRUE(strlen(n.code) > 0);
    }
  }
}

// Rhyno, 12 Nov 2026: a board in Writer mode shows the weigh board's weight but never saves,
// not by a tap and not by auto save, so the Hub counts each weighing once (on the weigh board).
void test_writer_mode_never_saves() {
  WsoftWeighingSaver saver{1};
  TradeWeight issued;
  uint32_t t = 0;
  int64_t now = 1762520400;
  for (int i = 0; i < 4; i++, t += 250) {
    saver.update({true, true, true, false, 0, 0, 1, t, now}, true, false, false, &issued, WSOFT_SAVE_WRITER);
  }
  for (int i = 0; i < 20; i++, t += 250) {  // a settled load with auto save on
    TEST_ASSERT_EQUAL(WSOFT_SAVE_NONE, saver.update({true, true, true, false, 3120, 0, 1, t, now}, true, false, false,
                                                    &issued, WSOFT_SAVE_WRITER));
  }
  t += 250;
  TEST_ASSERT_EQUAL(WSOFT_SAVE_WRITER, saver.update({true, true, true, false, 3120, 0, 1, t, now}, false, true, false,
                                                    &issued, WSOFT_SAVE_WRITER));
  TEST_ASSERT_EQUAL(WSOFT_SAVE_WRITER, saver.waiting());
  TEST_ASSERT_EQUAL_UINT32(1, saver.next_seq());  // nothing issued
  WsoftSaveNotice n;
  TEST_ASSERT_TRUE(wsoft_save_notice(WSOFT_SAVE_WRITER, &n));
  TEST_ASSERT_EQUAL_STRING("WRITER", n.code);
  TEST_ASSERT_EQUAL(WSOFT_NOTICE_INFO, n.level);
}

// Rhyno, 14 Nov 2026: a junction box alarm on a still load said "WEIGHT IS MOVING". The alarm
// gets its own reason and notice; nothing saves while it alarms, by tap or by auto save.
void test_alarm_says_alarm_not_moving() {
  Bench b;
  b.feed(0, 4, true);
  for (int i = 0; i < 20; i++) {  // 5 s of a dead still load while the box alarms
    b.t += 250;
    TEST_ASSERT_EQUAL(WSOFT_SAVE_NONE, b.saver.update({true, true, true, true, 3120, 0, 1, b.t, b.now}, true, false,
                                                      false, &b.issued));
    TEST_ASSERT_FALSE(b.issued.valid);
  }
  TEST_ASSERT_EQUAL(WSOFT_SAVE_ALARM, b.saver.waiting());
  b.t += 250;
  TEST_ASSERT_EQUAL(WSOFT_SAVE_ALARM, b.saver.update({true, true, true, true, 3120, 0, 1, b.t, b.now}, false, true,
                                                     false, &b.issued));
  TEST_ASSERT_FALSE(b.issued.valid);
  WsoftSaveNotice n;
  TEST_ASSERT_TRUE(wsoft_save_notice(WSOFT_SAVE_ALARM, &n));
  TEST_ASSERT_EQUAL_STRING("ALARM", n.code);
  TEST_ASSERT_EQUAL(WSOFT_NOTICE_STOP, n.level);
  TEST_ASSERT_EQUAL_STRING("Scale alarm", wsoft_save_result_text(WSOFT_SAVE_ALARM));
  // The alarm clears on the same still load: it saves at once, the load was already settled.
  TEST_ASSERT_EQUAL(1, b.feed(3120, 1, true));
}

// Alarm test switch (Rhyno, 14 Nov 2026): OFF by default, never with Approval ON, and every
// weighing it lets through is marked for the Hub.
void test_alarm_test_gate_only_with_the_switch_on_and_approval_off() {
  WsoftAlarmGate g = wsoft_alarm_test_gate(true, false, false);  // switch off: the alarm blocks
  TEST_ASSERT_TRUE(g.alarm);
  TEST_ASSERT_FALSE(g.overridden);
  g = wsoft_alarm_test_gate(true, true, true);  // Approval ON: the switch does nothing
  TEST_ASSERT_TRUE(g.alarm);
  TEST_ASSERT_FALSE(g.overridden);
  g = wsoft_alarm_test_gate(true, true, false);  // switch on, Approval off: saves go through, marked
  TEST_ASSERT_FALSE(g.alarm);
  TEST_ASSERT_TRUE(g.overridden);
  g = wsoft_alarm_test_gate(false, true, false);  // no alarm: nothing to mark
  TEST_ASSERT_FALSE(g.alarm);
  TEST_ASSERT_FALSE(g.overridden);
}

void test_alarm_test_switch_lets_a_save_through_the_alarm() {
  Bench b;
  b.feed(0, 4, false);
  WsoftAlarmGate g = wsoft_alarm_test_gate(true, true, false);
  for (int i = 0; i < 8; i++, b.t += 250) {
    b.saver.update({true, true, true, g.alarm, 3120, 0, 1, b.t, b.now}, false, false, false, &b.issued);
  }
  TEST_ASSERT_EQUAL(WSOFT_SAVE_SAVED, b.saver.update({true, true, true, g.alarm, 3120, 0, 1, b.t, b.now}, false, true,
                                                      false, &b.issued));
}

void test_json_marks_a_weighing_saved_through_an_alarm() {
  char out[512];
  WsoftWeighingMeta meta = META;
  meta.alarm_test_override = true;
  TEST_ASSERT_TRUE(wsoft_weighing_json(weight(7, 3120, 0, 1, 1762520400), meta, out, sizeof out));
  TEST_ASSERT_TRUE(strstr(out, "\"for_trade\":false,\"alarm_test_override\":true}}") != nullptr);
  // Off: the payload is byte for byte what it was before the switch existed.
  TEST_ASSERT_TRUE(wsoft_weighing_json(weight(7, 3120, 0, 1, 1762520400), META, out, sizeof out));
  TEST_ASSERT_TRUE(strstr(out, "alarm_test_override") == nullptr);
}

void test_save_notice_copy_keeps_title_buf_bound() {
  WsoftSaveNotice a;
  TEST_ASSERT_TRUE(wsoft_save_notice_unit(WSOFT_SAVE_NO_BAGS, "pockets", &a));
  WsoftSaveNotice b(a);
  WsoftSaveNotice c;
  c = a;
  a.title_buf[0] = 'X';
  TEST_ASSERT_TRUE(b.title == b.title_buf);
  TEST_ASSERT_TRUE(c.title == c.title_buf);
  TEST_ASSERT_EQUAL_STRING("NO POCKETS LEFT", b.title);
  TEST_ASSERT_EQUAL_STRING("NO POCKETS LEFT", c.title);
}

// ---------- lift-off mode (Hub ADR 0013: auto pack mode on a W-Soft board) ----------

// One pack size of 3000 to 3200 kg (target 3100), auto save on (auto pack mode saves by itself), a
// reading every 250 ms. bag() is what the board asks wsoft_packing_nearer_empty: a load outside the
// size and under half its target is not a bag. As the board does, no live signal means no Hi-Lo state.
// low and high are the size's limits as the Hub sets them (a test may change them; the target stays).
// range is the RS485 card's stable range in digits (0: the old rule, the reading must not change).
// decimals is the reading's number of decimals (0 unless a test changes it).
struct Lift {
  WsoftWeighingSaver saver{1};
  uint32_t t = 0;
  int64_t now = 1762520400;
  TradeWeight issued;
  WsoftSaveResult last = WSOFT_SAVE_NONE;
  WsoftSaveResult hold = WSOFT_SAVE_NONE;
  bool full = false;  // the outbox holds 32 unsent weighings
  bool linked = true;
  bool fresh = true;
  bool alarm = false;
  int32_t range = 0;
  int32_t low = 3000;
  int32_t high = 3200;
  int decimals = 0;

  Lift() { saver.set_lift_off(true); }

  WsoftHiloState state(int32_t value) const {
    return value < low ? WSOFT_HILO_LOW : value > high ? WSOFT_HILO_HIGH : WSOFT_HILO_PASS;
  }
  bool bag(int32_t value) const { return state(value) == WSOFT_HILO_PASS || 2 * value >= 3100; }

  WsoftSaveResult step(int32_t value, bool tap) {
    last = saver.update({true, linked, fresh, alarm, value, decimals, 1, t, now, range, 0}, true, tap, full, &issued,
                        hold, linked ? state(value) : WSOFT_HILO_NONE, bag(value));
    t += 250;
    return last;
  }
  // count readings of value; returns how many weighings were saved.
  int feed(int32_t value, int count) {
    int saved = 0;
    for (int i = 0; i < count; i++) {
      if (step(value, false) == WSOFT_SAVE_SAVED) saved++;
    }
    return saved;
  }
  WsoftSaveResult tap(int32_t value) { return step(value, true); }
};

// Off until the board turns it on (auto pack mode): every other board saves at the steady moment,
// as before, and the bag flag counts for nothing then.
void test_lift_off_is_off_by_default() {
  WsoftWeighingSaver saver{1};
  TEST_ASSERT_FALSE(saver.lift_off());
  TEST_ASSERT_FALSE(saver.has_pending());
  TEST_ASSERT_EQUAL_UINT32(0, saver.pending_gen());
  TEST_ASSERT_FALSE(saver.last_lift_off());
  TradeWeight issued;
  uint32_t t = 0;
  int saved = 0;
  for (int i = 0; i < 4; i++, t += 250) {
    saver.update({true, true, true, false, 0, 0, 1, t, 1762520400}, true, false, false, &issued, WSOFT_SAVE_NONE,
                 WSOFT_HILO_NONE, false);
  }
  for (int i = 0; i < 13; i++, t += 250) {
    if (saver.update({true, true, true, false, 1000, 0, 1, t, 1762520400}, true, false, false, &issued, WSOFT_SAVE_NONE,
                     WSOFT_HILO_NONE, false) == WSOFT_SAVE_SAVED) {
      saved++;
    }
  }
  TEST_ASSERT_EQUAL(1, saved);  // saved at 3 s, with the load still on
  TEST_ASSERT_FALSE(saver.last_lift_off());
  TEST_ASSERT_FALSE(saver.has_pending());
  saver.set_lift_off(true);
  TEST_ASSERT_TRUE(saver.lift_off());
}

// Jurien, 2 Dec 2026: "IT MUST STILL WAIT FOR THE 2-3SEC STABLE AND THEN SAVE IT". A bag still for
// the steady time is not saved then: it waits as the pending load and is saved when the scale shows
// 0, with its own weight and the time it stood still.
void test_lift_off_saves_a_steady_bag_when_it_comes_off() {
  Lift b;
  b.feed(0, 4);
  TEST_ASSERT_EQUAL(0, b.feed(3100, 12));  // 2.75 s still
  TEST_ASSERT_FALSE(b.saver.has_pending());
  int64_t steady_at = b.now;
  TEST_ASSERT_EQUAL(0, b.feed(3100, 1));  // 3 s: it counts, nothing is saved yet
  TEST_ASSERT_TRUE(b.saver.has_pending());
  TEST_ASSERT_EQUAL_UINT32(1, b.saver.pending_gen());
  TEST_ASSERT_EQUAL(WSOFT_SAVE_LIFT, b.saver.waiting());
  TEST_ASSERT_EQUAL_UINT32(1, b.saver.next_seq());
  b.now += 5;
  TEST_ASSERT_EQUAL(0, b.feed(3100, 40));  // 10 s more on the scale: one load, counted once
  TEST_ASSERT_EQUAL_UINT32(1, b.saver.pending_gen());
  b.now += 60;  // lifted a minute later
  TEST_ASSERT_EQUAL(WSOFT_SAVE_SAVED, b.step(0, false));
  TEST_ASSERT_TRUE(b.issued.valid);
  TEST_ASSERT_EQUAL_UINT32(1, b.issued.seq);
  TEST_ASSERT_EQUAL(3100, b.issued.value);
  TEST_ASSERT_EQUAL(0, b.issued.decimals);
  TEST_ASSERT_EQUAL(1, b.issued.unit);
  TEST_ASSERT_TRUE(b.issued.at == steady_at);  // the time it stood still, not the lift
  TEST_ASSERT_EQUAL_UINT32(1, b.saver.last().seq);
  TEST_ASSERT_EQUAL_UINT32(2, b.saver.next_seq());
  TEST_ASSERT_TRUE(b.saver.last_lift_off());
  TEST_ASSERT_FALSE(b.saver.last_overridden());
  TEST_ASSERT_FALSE(b.saver.has_pending());
  TEST_ASSERT_EQUAL(WSOFT_SAVE_NONE, b.saver.waiting());
  TEST_ASSERT_EQUAL(0, b.feed(0, 8));  // saved once
  // The next bag: the 0 the last one came off with is the 0 it needs.
  b.feed(3150, 13);
  TEST_ASSERT_EQUAL_UINT32(2, b.saver.pending_gen());
  TEST_ASSERT_EQUAL(1, b.feed(0, 1));
  TEST_ASSERT_EQUAL_UINT32(2, b.issued.seq);
  TEST_ASSERT_EQUAL(3150, b.issued.value);
}

// The count is the time until the bag counts (the screen says READY IN 3), LOW and HIGH too; 0 once
// it is the pending load, and none for a load that is not a bag or cannot be saved.
void test_lift_off_counts_down_to_the_pending_load() {
  Lift b;
  b.feed(0, 4);
  b.feed(3100, 1);
  TEST_ASSERT_EQUAL(3, b.saver.countdown());
  b.feed(3100, 4);  // 1 s still
  TEST_ASSERT_EQUAL(2, b.saver.countdown());
  b.feed(3100, 7);  // 2.75 s
  TEST_ASSERT_EQUAL(1, b.saver.countdown());
  b.feed(3100, 1);  // 3 s: the pending load
  TEST_ASSERT_TRUE(b.saver.has_pending());
  TEST_ASSERT_EQUAL(0, b.saver.countdown());
  b.feed(3100, 8);
  TEST_ASSERT_EQUAL(0, b.saver.countdown());
  b.feed(3180, 1);  // topped up: a new still period counts again
  TEST_ASSERT_EQUAL(3, b.saver.countdown());
  const int32_t misses[] = {2000, 3300};  // too light, too heavy: saved as misses, so counted down
  for (int32_t w : misses) {
    Lift m;
    m.feed(0, 4);
    m.feed(w, 5);
    TEST_ASSERT_EQUAL(2, m.saver.countdown());
  }
  Lift scoop;  // not a bag
  scoop.feed(0, 4);
  scoop.feed(1000, 5);
  TEST_ASSERT_EQUAL(0, scoop.saver.countdown());
  Lift full;  // nothing can be saved
  full.feed(0, 4);
  full.full = true;
  full.feed(3100, 5);
  TEST_ASSERT_EQUAL(0, full.saver.countdown());
  Lift held;
  held.feed(0, 4);
  held.hold = WSOFT_SAVE_NEED_PACKER;
  held.feed(3100, 5);
  TEST_ASSERT_EQUAL(0, held.saver.countdown());
}

// The fake 1 kg count: a packer pauses part-way (still for the steady time) and fills on. The pause
// does not save any more: the last steady weight replaces it, and one lift is one weighing.
void test_lift_off_the_last_steady_weight_wins() {
  Lift b;
  b.feed(0, 4);
  b.feed(2000, 13);  // a pause at 2000 kg (LOW), 3 s still
  TEST_ASSERT_TRUE(b.saver.has_pending());
  TEST_ASSERT_EQUAL_UINT32(1, b.saver.pending_gen());
  TEST_ASSERT_EQUAL(WSOFT_SAVE_OUT_OF_LIMITS, b.saver.waiting());  // a miss waits with today's notice
  b.feed(2600, 2);  // filling on
  b.feed(3050, 2);
  TEST_ASSERT_TRUE(b.saver.has_pending());  // kept while it moves
  TEST_ASSERT_EQUAL(WSOFT_SAVE_NONE, b.saver.waiting());
  b.now += 30;
  int64_t full_at = b.now;
  TEST_ASSERT_EQUAL(0, b.feed(3120, 13));  // full and still for 3 s: it replaces the pause
  TEST_ASSERT_EQUAL_UINT32(2, b.saver.pending_gen());
  TEST_ASSERT_EQUAL(WSOFT_SAVE_LIFT, b.saver.waiting());
  b.now += 5;
  TEST_ASSERT_EQUAL(1, b.feed(0, 4));  // one lift: one weighing, the full one
  TEST_ASSERT_EQUAL(3120, b.saver.last().value);
  TEST_ASSERT_TRUE(b.saver.last().at == full_at);
  TEST_ASSERT_EQUAL_UINT32(2, b.saver.next_seq());
}

// Known limit (Hub ADR 0013): a bag lifted before its last weight stood still is saved with the last
// weight that did.
void test_lift_off_a_quick_lift_saves_the_last_steady_weight() {
  Lift b;
  b.feed(0, 4);
  b.feed(3100, 13);
  b.feed(3190, 6);  // topped up and lifted 1.5 s later, before it stood still for 3 s
  TEST_ASSERT_EQUAL(1, b.feed(0, 1));
  TEST_ASSERT_EQUAL(3100, b.issued.value);
}

// Rule 2: a newer bag that stood still but cannot be saved drops the pending load: no older weight
// stands in for it. A hold on the same still load keeps it, and "not steady yet" only waits. When the
// block clears with the newer bag still on and still, that bag counts then.
void test_lift_off_a_newer_bag_that_cannot_be_saved_drops_the_pending_load() {
  const WsoftSaveResult holds[] = {WSOFT_SAVE_NEED_PACKER, WSOFT_SAVE_NO_BAGS, WSOFT_SAVE_BLANK, WSOFT_SAVE_BELOW_MIN};
  for (WsoftSaveResult hold : holds) {
    Lift b;
    b.feed(0, 4);
    b.feed(3050, 13);
    TEST_ASSERT_TRUE(b.saver.has_pending());
    b.hold = hold;
    b.feed(3050, 8);  // held, the same still load: kept
    TEST_ASSERT_TRUE(b.saver.has_pending());
    b.feed(3150, 12);  // topped up: 2.75 s still
    TEST_ASSERT_TRUE(b.saver.has_pending());
    b.feed(3150, 1);  // 3 s still and held: dropped
    TEST_ASSERT_FALSE(b.saver.has_pending());
    b.hold = WSOFT_SAVE_NONE;  // cleared with the bag still on and still: it counts now
    b.feed(3150, 1);
    TEST_ASSERT_TRUE(b.saver.has_pending());
    TEST_ASSERT_EQUAL(1, b.feed(0, 1));
    TEST_ASSERT_EQUAL(3150, b.issued.value);
  }
  // An alarm, no clock and a full outbox block it the same way.
  for (int i = 0; i < 3; i++) {
    Lift b;
    b.feed(0, 4);
    b.feed(3050, 13);
    b.feed(3150, 12);
    if (i == 0) b.alarm = true;
    else if (i == 1) b.now = 1000;
    else b.full = true;
    b.feed(3150, 1);
    TEST_ASSERT_FALSE(b.saver.has_pending());
    b.alarm = false;
    b.now = 1762520400;
    b.full = false;
    b.feed(3150, 1);
    TEST_ASSERT_TRUE(b.saver.has_pending());
    TEST_ASSERT_EQUAL(1, b.feed(0, 1));
    TEST_ASSERT_EQUAL(3150, b.issued.value);
  }
  // Not steady yet (the RS485 card's own stable samples) only waits: the older weight stays until
  // the newer one is steady, then the newer one wins.
  Lift b;
  b.feed(0, 4);
  b.feed(3050, 13);
  b.hold = WSOFT_SAVE_NOT_STABLE;
  b.feed(3150, 20);
  TEST_ASSERT_TRUE(b.saver.has_pending());
  TEST_ASSERT_EQUAL_UINT32(1, b.saver.pending_gen());
  b.hold = WSOFT_SAVE_NONE;
  b.feed(3150, 1);
  TEST_ASSERT_EQUAL_UINT32(2, b.saver.pending_gen());
  TEST_ASSERT_EQUAL(1, b.feed(0, 1));
  TEST_ASSERT_EQUAL(3150, b.issued.value);
}

// Rule 3: a load nearer to empty than to every size (an empty bag, a scoop, a hand) never waits to be
// saved, and never drops a pending load: a scoop left on after the bag came off does not lose the bag.
void test_lift_off_a_load_that_is_not_a_bag_never_waits() {
  Lift b;
  b.feed(0, 4);
  TEST_ASSERT_EQUAL(0, b.feed(1000, 40));
  TEST_ASSERT_FALSE(b.saver.has_pending());
  TEST_ASSERT_EQUAL(0, b.feed(0, 4));
  b.feed(3100, 13);
  TEST_ASSERT_TRUE(b.saver.has_pending());
  b.hold = WSOFT_SAVE_NEED_PACKER;  // even with a hold that would drop it for a bag
  TEST_ASSERT_EQUAL(0, b.feed(400, 40));  // the bag is off, the scoop stays on
  TEST_ASSERT_TRUE(b.saver.has_pending());
  TEST_ASSERT_EQUAL_UINT32(1, b.saver.pending_gen());
  TEST_ASSERT_EQUAL(1, b.feed(0, 1));  // the scoop comes off: the bag is saved
  TEST_ASSERT_EQUAL(3100, b.issued.value);
}

// Rule 4: the lift is a live reading of 0. Whatever holds the scale then (a hold, the packer guard,
// an alarm, a lost clock) does not stop the save: all that was checked when the bag stood still.
void test_lift_off_nothing_at_the_zero_stops_the_save() {
  for (int i = 0; i < 7; i++) {
    Lift b;
    b.feed(0, 4);
    int64_t steady_at = b.now;
    b.feed(3100, 13);
    if (i == 0) b.hold = WSOFT_SAVE_NEED_PACKER;
    else if (i == 1) b.hold = WSOFT_SAVE_NO_BAGS;
    else if (i == 2) b.hold = WSOFT_SAVE_BLANK;
    else if (i == 3) b.hold = WSOFT_SAVE_BELOW_MIN;
    else if (i == 4) b.hold = WSOFT_SAVE_NOT_STABLE;
    else if (i == 5) b.alarm = true;
    else b.now = 1000;
    TEST_ASSERT_EQUAL(WSOFT_SAVE_SAVED, b.step(0, false));
    TEST_ASSERT_EQUAL(3100, b.issued.value);
    TEST_ASSERT_TRUE(b.issued.at == steady_at);
  }
}

// A 0 with no live signal, or carried over from an earlier poll, is never the lift (the rule since
// 8 Nov 2026). A bag lifted in such a gap is saved at the first live 0 after it.
void test_lift_off_a_zero_without_a_live_signal_is_not_the_lift() {
  Lift b;
  b.feed(0, 4);
  b.feed(3100, 13);
  b.linked = false;
  TEST_ASSERT_EQUAL(0, b.feed(0, 20));
  TEST_ASSERT_TRUE(b.saver.has_pending());
  TEST_ASSERT_EQUAL(WSOFT_SAVE_NO_SIGNAL, b.saver.waiting());
  b.linked = true;
  b.fresh = false;
  TEST_ASSERT_EQUAL(0, b.feed(0, 4));
  TEST_ASSERT_TRUE(b.saver.has_pending());
  b.fresh = true;
  TEST_ASSERT_EQUAL(1, b.feed(0, 1));
  TEST_ASSERT_EQUAL(3100, b.issued.value);
}

// A full outbox as the bag comes off: there is no room, so the load is lost (the board logs it) and
// the result is FULL. Nothing is saved for it later.
void test_lift_off_a_full_outbox_at_the_lift_loses_the_load() {
  Lift b;
  b.feed(0, 4);
  b.feed(3100, 13);
  b.full = true;
  TEST_ASSERT_EQUAL(WSOFT_SAVE_FULL, b.step(0, false));
  TEST_ASSERT_FALSE(b.issued.valid);
  TEST_ASSERT_FALSE(b.saver.has_pending());
  b.full = false;
  TEST_ASSERT_EQUAL(0, b.feed(0, 8));
  TEST_ASSERT_EQUAL_UINT32(1, b.saver.next_seq());
  b.feed(3100, 13);  // the next bag saves as usual
  TEST_ASSERT_EQUAL(1, b.feed(0, 1));
  TEST_ASSERT_EQUAL_UINT32(1, b.issued.seq);
}

// Rule 5: a bag outside every size is saved as it comes off too, as a miss: LOW or HIGH, never an
// operator override.
void test_lift_off_saves_a_miss_low_or_high() {
  const int32_t misses[] = {2000, 3300};
  for (int32_t w : misses) {
    Lift b;
    b.feed(0, 4);
    b.feed(w, 13);
    TEST_ASSERT_TRUE(b.saver.has_pending());
    TEST_ASSERT_EQUAL(WSOFT_SAVE_OUT_OF_LIMITS, b.saver.waiting());
    b.feed(w, 4);  // a miss that waits keeps its notice on the polls after it counted, never LIFT
    TEST_ASSERT_TRUE(b.saver.has_pending());
    TEST_ASSERT_EQUAL(WSOFT_SAVE_OUT_OF_LIMITS, b.saver.waiting());
    TEST_ASSERT_EQUAL(1, b.feed(0, 1));
    TEST_ASSERT_EQUAL(w, b.issued.value);
    TEST_ASSERT_TRUE(b.saver.last_lift_off());
    TEST_ASSERT_FALSE(b.saver.last_overridden());
  }
}

// Rule 6: a Save tap saves the load on the scale at once, as before, the second-tap override too. A
// tap that saves drops the pending load: that load is saved, and the scale must show 0 again.
void test_lift_off_taps_save_as_before_and_drop_the_pending_load() {
  Lift b;
  b.feed(0, 4);
  b.feed(3100, 13);
  b.feed(3140, 6);  // moved: steady for a tap (1.5 s), not yet for the wait
  b.now += 10;
  TEST_ASSERT_EQUAL(WSOFT_SAVE_SAVED, b.tap(3140));
  TEST_ASSERT_EQUAL(3140, b.issued.value);  // the reading now, not the pending load
  TEST_ASSERT_TRUE(b.issued.at == b.now);
  TEST_ASSERT_FALSE(b.saver.last_lift_off());
  TEST_ASSERT_FALSE(b.saver.has_pending());
  TEST_ASSERT_EQUAL(WSOFT_SAVE_ALREADY, b.saver.waiting());
  TEST_ASSERT_EQUAL(0, b.feed(0, 4));  // lifted: nothing more
  TEST_ASSERT_EQUAL_UINT32(2, b.saver.next_seq());
  // Outside the limits: the first tap arms, the second saves as the operator's override.
  b.feed(2000, 13);
  TEST_ASSERT_TRUE(b.saver.has_pending());
  TEST_ASSERT_EQUAL(WSOFT_SAVE_OUT_OF_LIMITS, b.tap(2000));
  TEST_ASSERT_TRUE(b.saver.has_pending());
  TEST_ASSERT_EQUAL(WSOFT_SAVE_SAVED, b.tap(2000));
  TEST_ASSERT_TRUE(b.saver.last_overridden());
  TEST_ASSERT_FALSE(b.saver.last_lift_off());
  TEST_ASSERT_FALSE(b.saver.has_pending());
  TEST_ASSERT_EQUAL(0, b.feed(0, 4));
  // A tap does not ask whether it is a bag.
  b.feed(1000, 5);
  TEST_ASSERT_EQUAL(WSOFT_SAVE_OUT_OF_LIMITS, b.tap(1000));
  TEST_ASSERT_EQUAL(WSOFT_SAVE_SAVED, b.tap(1000));
  TEST_ASSERT_EQUAL(1000, b.issued.value);
  // A tap on the 0 the pending bag came off with: the lift saves the bag.
  b.feed(0, 4);
  b.feed(3100, 13);
  TEST_ASSERT_EQUAL(WSOFT_SAVE_SAVED, b.tap(0));
  TEST_ASSERT_EQUAL(3100, b.issued.value);
  TEST_ASSERT_TRUE(b.saver.last_lift_off());
}

// Rule 7: dropped, never saved, when auto pack mode goes off or the board is a Writer. The board sets
// lift-off on every reading: setting it on again keeps the pending load.
void test_lift_off_a_writer_or_mode_off_drops_the_pending_load() {
  Lift b;
  b.feed(0, 4);
  b.feed(3100, 13);
  b.saver.set_lift_off(true);
  TEST_ASSERT_TRUE(b.saver.has_pending());
  b.saver.set_lift_off(false);
  TEST_ASSERT_FALSE(b.saver.has_pending());
  TEST_ASSERT_FALSE(b.saver.lift_off());
  b.saver.set_lift_off(true);
  TEST_ASSERT_EQUAL(0, b.feed(0, 4));
  TEST_ASSERT_EQUAL_UINT32(1, b.saver.next_seq());
  b.feed(3100, 13);
  TEST_ASSERT_TRUE(b.saver.has_pending());
  b.hold = WSOFT_SAVE_WRITER;
  TEST_ASSERT_EQUAL(0, b.feed(3100, 1));
  TEST_ASSERT_FALSE(b.saver.has_pending());
  TEST_ASSERT_EQUAL(0, b.feed(0, 4));
  b.hold = WSOFT_SAVE_NONE;
  TEST_ASSERT_EQUAL(0, b.feed(0, 4));
  TEST_ASSERT_EQUAL_UINT32(1, b.saver.next_seq());
}

// The notice while a pack waits to come off: LIFT, an info (no band on the screen). What stops a
// save still wins, and the notice goes when the load moves or comes off.
void test_lift_off_notice_says_lift_the_bag_off() {
  Lift b;
  b.feed(0, 4);
  b.feed(3100, 13);
  TEST_ASSERT_EQUAL(WSOFT_SAVE_LIFT, b.saver.waiting());
  b.feed(3100, 8);
  TEST_ASSERT_EQUAL(WSOFT_SAVE_LIFT, b.saver.waiting());
  b.full = true;
  b.feed(3100, 1);
  TEST_ASSERT_EQUAL(WSOFT_SAVE_FULL, b.saver.waiting());
  b.full = false;
  b.hold = WSOFT_SAVE_NEED_PACKER;
  b.feed(3100, 1);
  TEST_ASSERT_EQUAL(WSOFT_SAVE_NEED_PACKER, b.saver.waiting());
  b.hold = WSOFT_SAVE_NONE;
  b.feed(3100, 1);
  TEST_ASSERT_EQUAL(WSOFT_SAVE_LIFT, b.saver.waiting());
  TEST_ASSERT_TRUE(b.saver.has_pending());
  b.feed(3150, 1);  // it moves: not the load that waits any more
  TEST_ASSERT_EQUAL(WSOFT_SAVE_NONE, b.saver.waiting());
  b.feed(3150, 12);
  TEST_ASSERT_EQUAL(WSOFT_SAVE_LIFT, b.saver.waiting());
  b.feed(0, 1);
  TEST_ASSERT_EQUAL(WSOFT_SAVE_NONE, b.saver.waiting());
  TEST_ASSERT_EQUAL_STRING("Lift to save", wsoft_save_result_text(WSOFT_SAVE_LIFT));
  WsoftSaveNotice n;
  TEST_ASSERT_TRUE(wsoft_save_notice(WSOFT_SAVE_LIFT, &n));
  TEST_ASSERT_EQUAL_STRING("LIFT", n.code);
  TEST_ASSERT_EQUAL_STRING("LIFT THE BAG OFF", n.title);
  TEST_ASSERT_EQUAL_STRING("It saves when it comes off", n.detail);
  TEST_ASSERT_EQUAL(WSOFT_NOTICE_INFO, n.level);
  // Last in the list: the Writer feed sends these as numbers, and an older Writer shows nothing for 16.
  TEST_ASSERT_EQUAL(16, (int)WSOFT_SAVE_LIFT);
  TEST_ASSERT_EQUAL(15, (int)WSOFT_SAVE_NO_BAGS);
}

// Rule A: a miss that waits is judged again when the Hi-Lo state of the reading changes in the same
// still period (a top-up inside the RS485 stable range, new limits from the Hub). The new verdict
// replaces it at once, as auto save saved a load the moment it turned PASS.
void test_lift_off_a_miss_is_judged_again_when_its_state_changes() {
  Lift b;
  b.range = 3;
  b.feed(0, 4);
  b.feed(2998, 15);  // still for 3.5 s: a miss (LOW) waits
  TEST_ASSERT_EQUAL_UINT32(1, b.saver.pending_gen());
  TEST_ASSERT_EQUAL(WSOFT_SAVE_OUT_OF_LIMITS, b.saver.waiting());
  b.now += 5;
  int64_t judged_at = b.now;
  b.feed(3001, 1);  // topped up by 3: inside the stable range, so the still period goes on
  TEST_ASSERT_EQUAL_UINT32(2, b.saver.pending_gen());  // at once: now it is a pack
  TEST_ASSERT_EQUAL(WSOFT_SAVE_LIFT, b.saver.waiting());
  TEST_ASSERT_EQUAL(0, b.saver.countdown());
  b.feed(3001, 8);
  TEST_ASSERT_EQUAL_UINT32(2, b.saver.pending_gen());
  TEST_ASSERT_EQUAL(1, b.feed(0, 1));
  TEST_ASSERT_EQUAL(3001, b.issued.value);
  TEST_ASSERT_TRUE(b.issued.at == judged_at);
  TEST_ASSERT_EQUAL_UINT32(2, b.saver.next_seq());  // one weighing

  Lift h;  // too heavy, taken down inside the stable range to a weight inside the size
  h.range = 4;
  h.feed(0, 4);
  h.feed(3203, 13);
  TEST_ASSERT_EQUAL(WSOFT_SAVE_OUT_OF_LIMITS, h.saver.waiting());
  h.feed(3199, 1);
  TEST_ASSERT_EQUAL_UINT32(2, h.saver.pending_gen());
  TEST_ASSERT_EQUAL(WSOFT_SAVE_LIFT, h.saver.waiting());
  TEST_ASSERT_EQUAL(1, h.feed(0, 1));
  TEST_ASSERT_EQUAL(3199, h.issued.value);

  Lift m;  // the Hub widens the size while a miss waits: the same weight is a pack now
  m.feed(0, 4);
  m.feed(3250, 13);
  TEST_ASSERT_EQUAL_UINT32(1, m.saver.pending_gen());
  TEST_ASSERT_EQUAL(WSOFT_SAVE_OUT_OF_LIMITS, m.saver.waiting());
  m.high = 3300;
  m.feed(3250, 1);
  TEST_ASSERT_EQUAL_UINT32(2, m.saver.pending_gen());
  TEST_ASSERT_EQUAL(WSOFT_SAVE_LIFT, m.saver.waiting());
  TEST_ASSERT_EQUAL(1, m.feed(0, 1));
  TEST_ASSERT_EQUAL(3250, m.issued.value);
  TEST_ASSERT_EQUAL_UINT32(2, m.saver.next_seq());
}

// Rule A, the other side: a pack that waits stays the pack for the rest of its still period, as
// auto save saved it at that moment.
void test_lift_off_a_pack_that_waits_stays_the_pack() {
  Lift b;  // a reading that flickers on the low edge of the size
  b.range = 2;
  b.feed(0, 4);
  for (int i = 0; i < 40; i++) {  // 10 s of 2999, 3000, 2999, ...
    b.feed(i % 2 == 0 ? 2999 : 3000, 1);
    if (i == 12) TEST_ASSERT_EQUAL_UINT32(1, b.saver.pending_gen());  // still for 3 s on a 2999: a miss
    if (i >= 13) TEST_ASSERT_EQUAL_UINT32(2, b.saver.pending_gen());  // the 3000 makes it a pack, once
  }
  TEST_ASSERT_EQUAL(WSOFT_SAVE_LIFT, b.saver.waiting());
  TEST_ASSERT_EQUAL(1, b.feed(0, 1));
  TEST_ASSERT_EQUAL(3000, b.issued.value);
  TEST_ASSERT_EQUAL_UINT32(2, b.saver.next_seq());

  Lift d;  // a pack that drifts to just under the size keeps its weight
  d.range = 2;
  d.feed(0, 4);
  d.feed(3001, 13);
  d.feed(2999, 8);
  TEST_ASSERT_EQUAL_UINT32(1, d.saver.pending_gen());
  TEST_ASSERT_EQUAL(WSOFT_SAVE_LIFT, d.saver.waiting());
  TEST_ASSERT_EQUAL(1, d.feed(0, 1));
  TEST_ASSERT_EQUAL(3001, d.issued.value);

  Lift n;  // the Hub narrows the size under a pack that waits: it stays the pack
  n.feed(0, 4);
  int64_t steady_at = n.now;
  n.feed(3150, 13);
  n.high = 3100;
  n.now += 5;
  n.feed(3150, 8);
  TEST_ASSERT_EQUAL_UINT32(1, n.saver.pending_gen());
  TEST_ASSERT_EQUAL(WSOFT_SAVE_LIFT, n.saver.waiting());
  TEST_ASSERT_EQUAL(1, n.feed(0, 1));
  TEST_ASSERT_EQUAL(3150, n.issued.value);
  TEST_ASSERT_TRUE(n.issued.at == steady_at);

  // Known limit (Hub ADR 0013): with an RS485 stable range, a pack topped up inside that range keeps
  // the weight it counted with.
  Lift k;
  k.range = 3;
  k.feed(0, 4);
  k.feed(3100, 13);
  k.feed(3103, 24);
  TEST_ASSERT_EQUAL_UINT32(1, k.saver.pending_gen());
  TEST_ASSERT_EQUAL(1, k.feed(0, 1));
  TEST_ASSERT_EQUAL(3100, k.issued.value);
}

// Rule B: a lost poll or a short signal gap starts a new still period while the load does not move.
// The load that waits is still the same load: it keeps its weight and time, and a hold since then
// (no packer, no bags left, an alarm) cannot drop it.
void test_lift_off_a_lost_poll_or_a_signal_gap_keeps_the_waiting_load() {
  for (int i = 0; i < 3; i++) {
    Lift b;
    b.feed(0, 4);
    int64_t steady_at = b.now;
    b.feed(3100, 13);
    TEST_ASSERT_EQUAL_UINT32(1, b.saver.pending_gen());
    b.now += 10;
    if (i == 0) b.hold = WSOFT_SAVE_NEED_PACKER;
    else if (i == 1) b.hold = WSOFT_SAVE_NO_BAGS;
    else b.alarm = true;
    b.fresh = false;  // one lost poll
    b.feed(3100, 1);
    b.fresh = true;
    TEST_ASSERT_EQUAL(0, b.feed(3100, 16));  // 4 s more: longer than the steady time
    TEST_ASSERT_TRUE(b.saver.has_pending());
    TEST_ASSERT_EQUAL_UINT32(1, b.saver.pending_gen());
    TEST_ASSERT_EQUAL(WSOFT_SAVE_SAVED, b.step(0, false));  // lifted while it is still held
    TEST_ASSERT_EQUAL(3100, b.issued.value);
    TEST_ASSERT_TRUE(b.issued.at == steady_at);
  }
  Lift b;  // no hold: it says LIFT again at once, with no count
  b.feed(0, 4);
  int64_t steady_at = b.now;
  b.feed(3100, 13);
  b.now += 10;
  b.fresh = false;
  b.feed(3100, 1);
  b.fresh = true;
  b.feed(3100, 1);
  TEST_ASSERT_EQUAL(WSOFT_SAVE_LIFT, b.saver.waiting());
  TEST_ASSERT_EQUAL(0, b.saver.countdown());
  b.feed(3100, 16);
  TEST_ASSERT_EQUAL_UINT32(1, b.saver.pending_gen());
  b.linked = false;  // a short signal gap with the same bag on
  b.feed(3100, 4);
  b.linked = true;
  b.feed(3100, 16);
  TEST_ASSERT_EQUAL_UINT32(1, b.saver.pending_gen());
  TEST_ASSERT_EQUAL(WSOFT_SAVE_LIFT, b.saver.waiting());
  TEST_ASSERT_EQUAL(1, b.feed(0, 1));
  TEST_ASSERT_EQUAL(3100, b.issued.value);
  TEST_ASSERT_TRUE(b.issued.at == steady_at);
}

// Rule A under a hold: a miss that waits is judged again when its Hi-Lo state changes, but a hold or
// an alarm that started since stops the new verdict from replacing it. The bag has not moved (the
// reading is within the stable range of the waiting weight), so it is still the bag that counted:
// nothing drops it, and it is saved as it counted when it comes off. Once the hold clears with the
// bag still on, the new verdict replaces it at once.
void test_lift_off_a_miss_judged_again_under_a_hold_is_still_saved() {
  for (int i = 0; i < 3; i++) {
    Lift b;
    b.range = 2;
    b.feed(0, 4);
    int64_t steady_at = b.now;
    b.feed(2999, 16);  // a miss (LOW) waits
    TEST_ASSERT_EQUAL_UINT32(1, b.saver.pending_gen());
    if (i == 0) b.hold = WSOFT_SAVE_NEED_PACKER;
    else if (i == 1) b.hold = WSOFT_SAVE_NO_BAGS;
    else b.alarm = true;
    b.now += 30;
    b.feed(3000, 1);  // one poll on the limit, inside the stable range: the bag did not move
    b.feed(2999, 8);
    TEST_ASSERT_TRUE(b.saver.has_pending());
    TEST_ASSERT_EQUAL_UINT32(1, b.saver.pending_gen());
    TEST_ASSERT_EQUAL(WSOFT_SAVE_SAVED, b.step(0, false));  // lifted while it is still held
    TEST_ASSERT_EQUAL(2999, b.issued.value);
    TEST_ASSERT_TRUE(b.issued.at == steady_at);
    TEST_ASSERT_EQUAL_UINT32(2, b.saver.next_seq());
  }
  Lift m;  // the Hub widens the size under a hold while a HIGH miss waits
  m.feed(0, 4);
  m.feed(3250, 13);
  m.hold = WSOFT_SAVE_NEED_PACKER;
  m.high = 3300;
  m.feed(3250, 8);
  TEST_ASSERT_TRUE(m.saver.has_pending());
  TEST_ASSERT_EQUAL_UINT32(1, m.saver.pending_gen());
  TEST_ASSERT_EQUAL(WSOFT_SAVE_SAVED, m.step(0, false));
  TEST_ASSERT_EQUAL(3250, m.issued.value);
  Lift c;  // the hold clears with the bag still on: now it is a pack, at once
  c.feed(0, 4);
  c.feed(3250, 13);
  c.hold = WSOFT_SAVE_NEED_PACKER;
  c.high = 3300;
  c.feed(3250, 8);
  c.hold = WSOFT_SAVE_NONE;
  c.now += 30;
  int64_t judged_at = c.now;
  c.feed(3250, 1);
  TEST_ASSERT_EQUAL_UINT32(2, c.saver.pending_gen());
  TEST_ASSERT_EQUAL(WSOFT_SAVE_LIFT, c.saver.waiting());
  TEST_ASSERT_EQUAL(1, c.feed(0, 1));
  TEST_ASSERT_EQUAL(3250, c.issued.value);
  TEST_ASSERT_TRUE(c.issued.at == judged_at);
}

// Rule B holds only while the reading is back within the RS485 stable range of the waiting weight.
// One digit past it is a new steady weight: a hold stops it from counting, so it drops the waiting
// bag. A pack that waits and settles much lighter is a new steady weight too (the last one wins),
// and a reading back with other decimals is never the waiting load.
void test_lift_off_rule_b_holds_within_the_stable_range_only() {
  const int32_t inside[] = {3102, 3098};
  for (int32_t back : inside) {
    Lift b;
    b.range = 2;
    b.feed(0, 4);
    int64_t steady_at = b.now;
    b.feed(3100, 13);
    b.hold = WSOFT_SAVE_NEED_PACKER;
    b.now += 10;
    b.fresh = false;  // one lost poll
    b.feed(3100, 1);
    b.fresh = true;
    b.feed(back, 16);  // 4 s more: longer than the steady time
    TEST_ASSERT_TRUE(b.saver.has_pending());
    TEST_ASSERT_EQUAL_UINT32(1, b.saver.pending_gen());
    TEST_ASSERT_EQUAL(WSOFT_SAVE_SAVED, b.step(0, false));
    TEST_ASSERT_EQUAL(3100, b.issued.value);
    TEST_ASSERT_TRUE(b.issued.at == steady_at);
  }
  const int32_t outside[] = {3103, 3097};
  for (int32_t back : outside) {
    Lift b;
    b.range = 2;
    b.feed(0, 4);
    b.feed(3100, 13);
    b.hold = WSOFT_SAVE_NEED_PACKER;
    b.fresh = false;
    b.feed(3100, 1);
    b.fresh = true;
    b.feed(back, 16);
    TEST_ASSERT_FALSE(b.saver.has_pending());
    TEST_ASSERT_EQUAL(0, b.feed(0, 1));
  }
  Lift l;  // a pack that waits settles much lighter: the lighter weight is saved (here a miss)
  l.range = 2;
  l.feed(0, 4);
  l.feed(3100, 13);
  l.feed(2500, 2);
  l.feed(2950, 16);
  TEST_ASSERT_EQUAL_UINT32(2, l.saver.pending_gen());
  TEST_ASSERT_EQUAL(1, l.feed(0, 1));
  TEST_ASSERT_EQUAL(2950, l.issued.value);
  Lift d;  // back with other decimals after a lost poll: not the waiting load
  d.range = 2;
  d.feed(0, 4);
  d.feed(3100, 13);
  d.fresh = false;
  d.feed(3100, 1);
  d.fresh = true;
  d.decimals = 3;
  d.feed(3100, 16);
  TEST_ASSERT_EQUAL_UINT32(2, d.saver.pending_gen());
}

// In auto pack mode a load that is not a bag (an empty bag, a scoop, a bag under half full) never
// counts, so it gets no OUTSIDE HI-LO LIMITS notice: "it counts as a miss" would not be true. A bag
// outside every size does. With lift-off off, every load outside the limits gets it, as before.
void test_lift_off_a_load_that_is_not_a_bag_gets_no_miss_notice() {
  const int32_t empties[] = {25, 700, 1540};
  for (int32_t v : empties) {
    Lift b;
    b.feed(0, 4);
    TEST_ASSERT_EQUAL(0, b.feed(v, 16));  // still for 4 s
    TEST_ASSERT_EQUAL(WSOFT_SAVE_NONE, b.saver.waiting());
    TEST_ASSERT_EQUAL(0, b.saver.countdown());
    TEST_ASSERT_FALSE(b.saver.has_pending());
  }
  Lift m;  // half the target or more is a bag: the notice is back
  m.feed(0, 4);
  m.feed(1550, 13);
  TEST_ASSERT_TRUE(m.saver.has_pending());
  TEST_ASSERT_EQUAL(WSOFT_SAVE_OUT_OF_LIMITS, m.saver.waiting());
  Lift o;  // lift-off off: as before
  o.saver.set_lift_off(false);
  o.feed(0, 4);
  o.feed(25, 16);
  TEST_ASSERT_EQUAL(WSOFT_SAVE_OUT_OF_LIMITS, o.saver.waiting());
}

// PROBE 1: the bag counted as a miss (LOW) in this still period. A hold starts. The reading stays
// inside the RS485 stable range of the still period's own start (the bag never moved: the still
// period goes on), but drifts more than the stable range away from the waiting weight and crosses
// the limit. The round-2 intent: a hold that starts after the bag counted must not throw it away.
void test_lift_off_a_hold_in_the_bags_own_still_period_keeps_the_miss() {
  for (int i = 0; i < 3; i++) {
    Lift b;
    b.range = 2;
    b.feed(0, 4);
    int64_t steady_at = b.now;
    b.feed(2998, 12);  // the still period starts at 2998 (2.75 s)
    TEST_ASSERT_FALSE(b.saver.has_pending());
    b.feed(2996, 1);   // 3 s, still inside 2998 +/- 2: the miss counts at 2996
    TEST_ASSERT_TRUE(b.saver.has_pending());
    TEST_ASSERT_EQUAL_UINT32(1, b.saver.pending_gen());
    if (i == 0) b.hold = WSOFT_SAVE_NEED_PACKER;
    else if (i == 1) b.hold = WSOFT_SAVE_NO_BAGS;
    else b.alarm = true;
    b.feed(3000, 1);   // still inside 2998 +/- 2: the same still period, the bag did not move
    TEST_ASSERT_TRUE_MESSAGE(b.saver.has_pending(), "the miss that counted was dropped in its own still period");
    TEST_ASSERT_EQUAL(WSOFT_SAVE_SAVED, b.step(0, false));  // lifted while it is still held
    TEST_ASSERT_EQUAL(2996, b.issued.value);
    TEST_ASSERT_TRUE(b.issued.at == steady_at);
  }
}
// Third review round (the API reference, round 2: "A lost poll or a short signal gap keeps the bag that waits
// ... when the weight comes back the same ... A different weight is a new steady weight."): the bag
// is topped up in a signal gap and comes back 4 digits heavier (range 2). One noisy reading of the
// new weight lands within the range of the old one.
void test_lift_off_a_different_weight_after_a_gap_is_a_new_steady_weight() {
  Lift b;
  b.range = 2;
  b.feed(0, 4);
  b.feed(3100, 13);  // the pack waits at 3100
  TEST_ASSERT_EQUAL_UINT32(1, b.saver.pending_gen());
  b.linked = false;  // a short signal gap; the packer tops the bag up to 3104 in it
  b.feed(3100, 4);
  b.linked = true;
  b.feed(3104, 1);   // back with a different weight
  b.feed(3102, 1);   // noise inside 3104 +/- 2 (the scale calls it still)
  b.feed(3104, 16);  // 4.25 s still at 3104
  TEST_ASSERT_EQUAL_UINT32_MESSAGE(2, b.saver.pending_gen(), "a different weight after the gap never became a new steady weight");
  TEST_ASSERT_EQUAL(1, b.feed(0, 1));
  TEST_ASSERT_EQUAL(3104, b.issued.value);
}

// Third review round ("a load that moves and stands still again replaces it: the last steady weight wins"):
// a pack waits at 3001 (size 3000-3200, range 2). The packer takes product out: the bag moves 4
// digits (more than the range) to 2997, a LOW, and stands still there. One noisy reading at 2999.
void test_lift_off_a_pack_that_moves_to_a_miss_and_stands_still_is_replaced() {
  Lift b;
  b.range = 2;
  b.feed(0, 4);
  b.feed(3001, 13);  // a pack waits
  TEST_ASSERT_EQUAL_UINT32(1, b.saver.pending_gen());
  TEST_ASSERT_EQUAL(WSOFT_SAVE_LIFT, b.saver.waiting());
  b.feed(2997, 1);   // moved by 4: a new still period, LOW
  b.feed(2999, 1);   // noise inside 2997 +/- 2
  b.feed(2997, 16);  // 4.25 s still at 2997
  TEST_ASSERT_EQUAL_UINT32_MESSAGE(2, b.saver.pending_gen(), "the newer steady weight (a miss) never replaced the pack");
  TEST_ASSERT_EQUAL(1, b.feed(0, 1));
  TEST_ASSERT_EQUAL(2997, b.issued.value);
}
// Third review round (header: "A newer still weight (outside that range) that cannot be saved ... drops it"):
// a pack waits at 3100 (range 2), a packer hold starts, the bag is topped up by 4 and stands still
// at 3104 with one noisy reading at 3102.
void test_lift_off_a_newer_weight_under_a_hold_drops_the_pack() {
  Lift b;
  b.range = 2;
  b.feed(0, 4);
  b.feed(3100, 13);
  TEST_ASSERT_EQUAL_UINT32(1, b.saver.pending_gen());
  b.hold = WSOFT_SAVE_NEED_PACKER;
  b.feed(3104, 1);
  b.feed(3102, 1);
  b.feed(3104, 16);
  TEST_ASSERT_FALSE_MESSAGE(b.saver.has_pending(), "a newer still weight outside the range did not drop the waiting pack");
}

// Rule C: the bag came off but the empty scoop stayed on, so the scale never showed 0. The notice
// says take the load off, a tap is refused (it never saves the scoop in the bag's place), and the
// bag that waits is saved at the 0. A packer hold does not change that; an alarm, blanking and a
// lost signal still come first. A scoop alone, with nothing waiting, never counts: no NEED_ZERO and
// no OUT_OF_LIMITS notice for it.
void test_lift_off_a_scoop_left_on_says_take_the_load_off() {
  const int32_t waits[] = {3100, 2000};  // a pack, a miss
  for (int32_t w : waits) {
    for (int held = 0; held < 2; held++) {
      Lift b;
      b.feed(0, 4);
      b.feed(w, 13);
      TEST_ASSERT_TRUE(b.saver.has_pending());
      if (held == 1) b.hold = WSOFT_SAVE_NEED_PACKER;
      b.feed(40, 8);  // the bag is off, the empty scoop stays on, still for 2 s
      TEST_ASSERT_EQUAL(WSOFT_SAVE_NEED_ZERO, b.saver.waiting());
      TEST_ASSERT_TRUE(b.saver.has_pending());
      TEST_ASSERT_EQUAL(WSOFT_SAVE_NEED_ZERO, b.tap(40));
      TEST_ASSERT_EQUAL(WSOFT_SAVE_NEED_ZERO, b.tap(40));  // a second tap is no override either
      TEST_ASSERT_TRUE(b.saver.has_pending());
      TEST_ASSERT_EQUAL(WSOFT_SAVE_SAVED, b.step(0, false));  // the scoop comes off
      TEST_ASSERT_EQUAL(w, b.issued.value);
      TEST_ASSERT_TRUE(b.saver.last_lift_off());
      TEST_ASSERT_FALSE(b.saver.last_overridden());
      TEST_ASSERT_EQUAL_UINT32(2, b.saver.next_seq());
    }
  }
  Lift a;  // an alarm and blanking still come first, and a tap with no signal says so
  a.feed(0, 4);
  a.feed(3100, 13);
  a.alarm = true;
  a.feed(40, 8);
  TEST_ASSERT_EQUAL(WSOFT_SAVE_ALARM, a.saver.waiting());
  a.alarm = false;
  a.hold = WSOFT_SAVE_BLANK;
  a.feed(40, 2);
  TEST_ASSERT_EQUAL(WSOFT_SAVE_BLANK, a.saver.waiting());
  a.hold = WSOFT_SAVE_NONE;
  a.linked = false;
  TEST_ASSERT_EQUAL(WSOFT_SAVE_NO_SIGNAL, a.tap(40));
  TEST_ASSERT_TRUE(a.saver.has_pending());
  a.linked = true;
  TEST_ASSERT_EQUAL(1, a.feed(0, 1));
  TEST_ASSERT_EQUAL(3100, a.issued.value);

  Lift s;  // nothing waits
  s.feed(0, 4);
  for (int i = 0; i < 20; i++) {
    s.feed(40, 1);
    TEST_ASSERT_NOT_EQUAL(WSOFT_SAVE_NEED_ZERO, s.saver.waiting());
  }
  TEST_ASSERT_EQUAL(WSOFT_SAVE_NONE, s.saver.waiting());  // it never counts: no notice at all
  s.feed(0, 4);  // nor after a bag was saved as it came off
  s.feed(3100, 13);
  TEST_ASSERT_EQUAL(1, s.feed(0, 1));
  for (int i = 0; i < 20; i++) {
    s.feed(40, 1);
    TEST_ASSERT_NOT_EQUAL(WSOFT_SAVE_NEED_ZERO, s.saver.waiting());
  }
}

// A load saved by a tap and left on, and a load on the scale at boot, never wait: neither is saved
// when it comes off.
void test_lift_off_a_tapped_load_or_a_load_on_at_boot_is_not_saved_at_the_lift() {
  Lift b;
  b.feed(0, 4);
  b.feed(3100, 6);  // 1.5 s: steady for a tap, not yet for the wait
  TEST_ASSERT_EQUAL(WSOFT_SAVE_SAVED, b.tap(3100));
  b.feed(3100, 20);  // left on for 5 s
  TEST_ASSERT_FALSE(b.saver.has_pending());
  TEST_ASSERT_EQUAL(WSOFT_SAVE_ALREADY, b.saver.waiting());
  TEST_ASSERT_EQUAL(0, b.feed(0, 1));
  TEST_ASSERT_EQUAL_UINT32(2, b.saver.next_seq());
  Lift boot;
  boot.feed(3100, 20);  // on the scale at boot: it never showed 0
  TEST_ASSERT_FALSE(boot.saver.has_pending());
  TEST_ASSERT_EQUAL(WSOFT_SAVE_NEED_ZERO, boot.saver.waiting());
  TEST_ASSERT_EQUAL(0, boot.feed(0, 1));
  TEST_ASSERT_EQUAL_UINT32(1, boot.saver.next_seq());
}

// A tap after a lift-off save is a tap save, not a lift-off save: one tap, and the two-tap override.
void test_lift_off_a_tap_after_a_lift_off_save_is_not_a_lift_off_save() {
  Lift b;
  b.feed(0, 4);
  b.feed(3100, 13);
  TEST_ASSERT_EQUAL(1, b.feed(0, 1));
  TEST_ASSERT_TRUE(b.saver.last_lift_off());
  b.feed(0, 3);
  b.feed(3150, 6);
  TEST_ASSERT_EQUAL(WSOFT_SAVE_SAVED, b.tap(3150));  // one tap, before the steady time
  TEST_ASSERT_FALSE(b.saver.last_lift_off());
  TEST_ASSERT_FALSE(b.saver.last_overridden());
  TEST_ASSERT_EQUAL(0, b.feed(0, 4));  // lifted: nothing more, it was saved by the tap
  b.feed(3100, 13);
  TEST_ASSERT_EQUAL(1, b.feed(0, 1));  // the next bag: a lift-off save again
  TEST_ASSERT_TRUE(b.saver.last_lift_off());
  b.feed(0, 3);
  b.feed(2000, 6);
  TEST_ASSERT_EQUAL(WSOFT_SAVE_OUT_OF_LIMITS, b.tap(2000));
  TEST_ASSERT_EQUAL(WSOFT_SAVE_SAVED, b.tap(2000));  // the second tap: the operator's override
  TEST_ASSERT_TRUE(b.saver.last_overridden());
  TEST_ASSERT_FALSE(b.saver.last_lift_off());
}

// The lift ends a first tap's arm (the next bag needs two taps of its own), and a lift-off save is
// never an override, also right after one.
void test_lift_off_the_lift_ends_a_first_tap_and_is_never_an_override() {
  Lift b;
  b.feed(0, 4);
  b.feed(2000, 13);  // a miss waits
  TEST_ASSERT_EQUAL(WSOFT_SAVE_OUT_OF_LIMITS, b.tap(2000));  // the first tap of an override
  TEST_ASSERT_EQUAL(WSOFT_SAVE_SAVED, b.step(0, false));     // lifted instead: saved as a miss
  TEST_ASSERT_FALSE(b.saver.last_overridden());
  b.feed(0, 1);
  b.feed(2000, 6);  // the next bag, the same weight, within 5 s of that first tap
  TEST_ASSERT_EQUAL(WSOFT_SAVE_OUT_OF_LIMITS, b.tap(2000));  // one tap does not save it
  Lift o;
  o.feed(0, 4);
  o.feed(2000, 6);
  TEST_ASSERT_EQUAL(WSOFT_SAVE_OUT_OF_LIMITS, o.tap(2000));
  TEST_ASSERT_EQUAL(WSOFT_SAVE_SAVED, o.tap(2000));
  TEST_ASSERT_TRUE(o.saver.last_overridden());
  o.feed(0, 4);
  o.feed(3100, 13);
  TEST_ASSERT_EQUAL(1, o.feed(0, 1));
  TEST_ASSERT_TRUE(o.saver.last_lift_off());
  TEST_ASSERT_FALSE(o.saver.last_overridden());
}

// Known limit (Hub ADR 0013): bag A waits, the signal goes, A comes off and bag B goes on in the gap.
// B is on when the signal comes back, so no live 0 was seen: B counts and replaces A, as in a quick
// swap. One weighing for two bags.
void test_lift_off_a_bag_put_on_in_a_signal_gap_replaces_the_waiting_one() {
  Lift b;
  b.feed(0, 4);
  b.feed(3100, 13);  // A waits
  TEST_ASSERT_TRUE(b.saver.has_pending());
  b.linked = false;
  b.feed(0, 8);     // A comes off in the gap
  b.feed(3150, 8);  // B goes on in the gap
  b.linked = true;
  TEST_ASSERT_EQUAL(0, b.feed(3150, 13));  // the signal is back with B on, still for 3 s
  TEST_ASSERT_EQUAL_UINT32(2, b.saver.pending_gen());
  TEST_ASSERT_EQUAL(1, b.feed(0, 1));
  TEST_ASSERT_EQUAL(3150, b.issued.value);
  TEST_ASSERT_EQUAL_UINT32(2, b.saver.next_seq());  // A was never saved
}

// In auto pack mode a bag outside every size is saved as a miss when it comes off, so the notice
// says so; two taps would save it as a pack. Every other notice is the same as without lift-off.
void test_lift_off_notice_for_a_miss_says_fix_it() {
  WsoftSaveNotice n;
  TEST_ASSERT_TRUE(wsoft_save_notice_lift(WSOFT_SAVE_OUT_OF_LIMITS, "bags", true, &n));
  TEST_ASSERT_EQUAL_STRING("OUT_OF_LIMITS", n.code);
  TEST_ASSERT_EQUAL_STRING("OUTSIDE HI-LO LIMITS", n.title);
  TEST_ASSERT_EQUAL_STRING("Fix it or it counts as a miss", n.detail);
  TEST_ASSERT_EQUAL(WSOFT_NOTICE_WAIT, n.level);
  TEST_ASSERT_TRUE(wsoft_save_notice_lift(WSOFT_SAVE_OUT_OF_LIMITS, "bags", false, &n));
  TEST_ASSERT_EQUAL_STRING("OUTSIDE HI-LO LIMITS", n.title);
  TEST_ASSERT_EQUAL_STRING("Tap SAVE twice to save anyway", n.detail);
  for (int r = WSOFT_SAVE_NONE; r <= WSOFT_SAVE_LIFT; r++) {
    if (r == WSOFT_SAVE_OUT_OF_LIMITS) continue;
    WsoftSaveNotice want;
    bool shown = wsoft_save_notice_unit((WsoftSaveResult)r, "pockets", &want);
    for (int lift = 0; lift < 2; lift++) {
      WsoftSaveNotice got;
      TEST_ASSERT_EQUAL(shown, wsoft_save_notice_lift((WsoftSaveResult)r, "pockets", lift == 1, &got));
      if (!shown) continue;
      TEST_ASSERT_EQUAL_STRING(want.code, got.code);
      TEST_ASSERT_EQUAL_STRING(want.title, got.title);
      TEST_ASSERT_EQUAL_STRING(want.detail, got.detail);
      TEST_ASSERT_EQUAL(want.level, got.level);
    }
  }
  TEST_ASSERT_TRUE(wsoft_save_notice_lift(WSOFT_SAVE_OUT_OF_LIMITS, "bags", true, nullptr));  // out may be null
  TEST_ASSERT_FALSE(wsoft_save_notice_lift(WSOFT_SAVE_NONE, "bags", true, nullptr));
}

int main(int, char **) {
  UNITY_BEGIN();
  RUN_TEST(test_kg_text_for_each_unit);
  RUN_TEST(test_kg_text_refuses_what_the_hub_would_reject);
  RUN_TEST(test_json_matches_the_hub_contract);
  RUN_TEST(test_json_keeps_decimals_and_for_trade);
  RUN_TEST(test_json_with_a_tare_sends_gross_tare_net_and_nt);
  RUN_TEST(test_json_carries_the_hi_lo_result_on_the_net_weight);
  RUN_TEST(test_json_refuses_unsendable_weighings);
  RUN_TEST(test_names_are_made_safe_for_the_weighing);
  RUN_TEST(test_auto_save_once_per_settled_load);
  RUN_TEST(test_auto_save_counts_down_before_it_saves);
  RUN_TEST(test_auto_save_wait_defaults_to_three_seconds_and_is_clamped);
  RUN_TEST(test_auto_save_after_a_one_second_steady_time);
  RUN_TEST(test_auto_save_after_a_nine_second_steady_time);
  RUN_TEST(test_auto_save_wait_follows_the_latest_setting);
  RUN_TEST(test_the_wait_is_the_steady_time_only_in_auto_pack_mode);
  RUN_TEST(test_a_second_weighing_needs_the_scale_back_at_zero);
  RUN_TEST(test_after_boot_the_scale_must_show_zero_first);
  RUN_TEST(test_auto_save_off_saves_nothing_by_itself);
  RUN_TEST(test_tap_saves_a_settled_load_once);
  RUN_TEST(test_tap_explains_why_it_cannot_save);
  RUN_TEST(test_no_signal);
  RUN_TEST(test_a_held_reading_is_not_saved);
  RUN_TEST(test_auto_save_only_saves_inside_the_hi_lo_limits);
  RUN_TEST(test_tap_outside_the_limits_needs_a_second_tap);
  RUN_TEST(test_every_result_has_words);
  RUN_TEST(test_notice_after_boot_says_take_the_load_off_even_while_moving);
  RUN_TEST(test_notice_moving_only_after_three_seconds);
  RUN_TEST(test_notice_for_signal_clock_full_and_limits);
  RUN_TEST(test_every_notice_fits_the_screens);
  RUN_TEST(test_writer_mode_never_saves);
  RUN_TEST(test_alarm_says_alarm_not_moving);
  RUN_TEST(test_alarm_test_gate_only_with_the_switch_on_and_approval_off);
  RUN_TEST(test_alarm_test_switch_lets_a_save_through_the_alarm);
  RUN_TEST(test_json_marks_a_weighing_saved_through_an_alarm);
  RUN_TEST(test_save_notice_copy_keeps_title_buf_bound);
  RUN_TEST(test_lift_off_is_off_by_default);
  RUN_TEST(test_lift_off_saves_a_steady_bag_when_it_comes_off);
  RUN_TEST(test_lift_off_counts_down_to_the_pending_load);
  RUN_TEST(test_lift_off_the_last_steady_weight_wins);
  RUN_TEST(test_lift_off_a_quick_lift_saves_the_last_steady_weight);
  RUN_TEST(test_lift_off_a_newer_bag_that_cannot_be_saved_drops_the_pending_load);
  RUN_TEST(test_lift_off_a_load_that_is_not_a_bag_never_waits);
  RUN_TEST(test_lift_off_nothing_at_the_zero_stops_the_save);
  RUN_TEST(test_lift_off_a_zero_without_a_live_signal_is_not_the_lift);
  RUN_TEST(test_lift_off_a_full_outbox_at_the_lift_loses_the_load);
  RUN_TEST(test_lift_off_saves_a_miss_low_or_high);
  RUN_TEST(test_lift_off_taps_save_as_before_and_drop_the_pending_load);
  RUN_TEST(test_lift_off_a_writer_or_mode_off_drops_the_pending_load);
  RUN_TEST(test_lift_off_notice_says_lift_the_bag_off);
  RUN_TEST(test_lift_off_a_miss_is_judged_again_when_its_state_changes);
  RUN_TEST(test_lift_off_a_pack_that_waits_stays_the_pack);
  RUN_TEST(test_lift_off_a_lost_poll_or_a_signal_gap_keeps_the_waiting_load);
  RUN_TEST(test_lift_off_a_miss_judged_again_under_a_hold_is_still_saved);
  RUN_TEST(test_lift_off_rule_b_holds_within_the_stable_range_only);
  RUN_TEST(test_lift_off_a_load_that_is_not_a_bag_gets_no_miss_notice);
  RUN_TEST(test_lift_off_a_hold_in_the_bags_own_still_period_keeps_the_miss);
  RUN_TEST(test_lift_off_a_different_weight_after_a_gap_is_a_new_steady_weight);
  RUN_TEST(test_lift_off_a_pack_that_moves_to_a_miss_and_stands_still_is_replaced);
  RUN_TEST(test_lift_off_a_newer_weight_under_a_hold_drops_the_pack);
  RUN_TEST(test_lift_off_a_scoop_left_on_says_take_the_load_off);
  RUN_TEST(test_lift_off_a_tapped_load_or_a_load_on_at_boot_is_not_saved_at_the_lift);
  RUN_TEST(test_lift_off_a_tap_after_a_lift_off_save_is_not_a_lift_off_save);
  RUN_TEST(test_lift_off_the_lift_ends_a_first_tap_and_is_never_an_override);
  RUN_TEST(test_lift_off_a_bag_put_on_in_a_signal_gap_replaces_the_waiting_one);
  RUN_TEST(test_lift_off_notice_for_a_miss_says_fix_it);
  return UNITY_END();
}
