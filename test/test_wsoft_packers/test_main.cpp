// Host tests for W-Soft packer strip, 3-4 digit PIN pad (45 s lock), hard stop at 0 bags,
// Floor Manager ISSUE/HANDIN, and Sprint 2 Hub signed fixtures (lib/wsoft_core/src/wsoft_packers.cpp).
// Run: pio test -e native -f test_wsoft_packers

#include <unity.h>

#include <stdio.h>
#include <string.h>

#include "wsoft_packers.h"
#include "wsoft_sha256.h"
#include "wsoft_weighing.h"

void setUp() {}
void tearDown() {}

static const char *hex(const uint8_t *data, size_t n) {
  static char out[200];
  for (size_t i = 0; i < n; i++) snprintf(out + i * 2, 3, "%02x", data[i]);
  out[n * 2] = 0;
  return out;
}

// Frozen Sprint 2 golden vectors from Weighsoft.Indicator.Hub/server/test/fixtures/hub-packers-v1-fixtures.json
void test_frozen_fixture_pin_hash_and_all_three_signed_exchanges() {
  const char *secret = "wsoft-packers-fixture-secret";
  uint8_t key[32];
  wsoft_sha256((const uint8_t *)secret, strlen(secret), key);
  const char *key_id = "k-packers-fixture";
  const char *nonce = "0123456789abcdef0123456789abcdef";

  // 1. Offline verifier hash for PIN "1234" + sample_salt_hex.
  uint8_t salt[WSOFT_PACKER_PIN_SALT_SIZE];
  TEST_ASSERT_TRUE(wsoft_packer_hex_decode("00112233445566778899aabbccddeeff", salt, sizeof salt));
  uint8_t pin_hash[32];
  wsoft_packer_pin_hash(salt, "1234", pin_hash);
  TEST_ASSERT_EQUAL_STRING("8c8fb15e510c23192b9ecceb9cc163a6062c5c05faa10a68d900fe73cb0af2f3", hex(pin_hash, 32));
  TEST_ASSERT_TRUE(wsoft_packer_pin_matches(salt, pin_hash, "1234"));
  TEST_ASSERT_FALSE(wsoft_packer_pin_matches(salt, pin_hash, "1235"));

  // 2. /api/v1/ingest/packers request & signed response.
  char req[WSOFT_PACKERS_REQUEST_MAX];
  TEST_ASSERT_TRUE(wsoft_packers_request((const char *const *)nullptr, 0, req, sizeof req));
  TEST_ASSERT_EQUAL_STRING("{\"signed_in_codes\":[]}", req);

  char sig[WSOFT_CMD_SIGNATURE_SIZE];
  wsoft_hub_signature(key, "scale-models-hub-v1", key_id, "1795780800", nonce, req, strlen(req), sig);
  TEST_ASSERT_EQUAL_STRING("sha256=c5b39b1f03d7f4b730967f54c49f9fff438e253476e6531cdea98e39e96bb943", sig);

  const char *packers_resp =
      "{\"require_packer_bags\":true,\"pack_unit_label\":\"bags\",\"packers\":[{\"packer_id\":\"p-koos-1\","
      "\"code\":\"1\",\"name\":\"Koos\",\"floor_manager\":false,\"pin_salt\":\"00112233445566778899aabbccddeeff\","
      "\"pin_sha256\":\"8c8fb15e510c23192b9ecceb9cc163a6062c5c05faa10a68d900fe73cb0af2f3\","
      "\"batch_id\":\"b-koos-1\",\"issued\":100,\"remaining\":100,\"signed_in_here\":false}],\"evicted_codes\":[]}";
  TEST_ASSERT_TRUE(wsoft_hub_packers_verify(
      key, key_id, nonce, key_id, "1795780805", nonce,
      "sha256=7a53086bcfb203e43373b316af49530ee3ee5c2a09cfb657a47b8252c2ed294f", packers_resp, strlen(packers_resp)));
  // Wrong prefix must fail.
  TEST_ASSERT_FALSE(wsoft_hub_packer_auth_verify(
      key, key_id, nonce, key_id, "1795780805", nonce,
      "sha256=7a53086bcfb203e43373b316af49530ee3ee5c2a09cfb657a47b8252c2ed294f", packers_resp, strlen(packers_resp)));

  WsoftPackerRoster roster;
  TEST_ASSERT_TRUE(wsoft_packers_parse(packers_resp, strlen(packers_resp), &roster));
  TEST_ASSERT_TRUE(roster.require_packer_bags);
  TEST_ASSERT_EQUAL_STRING("bags", roster.pack_unit_label);
  TEST_ASSERT_EQUAL(1, (int)roster.count);
  TEST_ASSERT_EQUAL_STRING("p-koos-1", roster.packers[0].packer_id);
  TEST_ASSERT_EQUAL_STRING("1", roster.packers[0].code);
  TEST_ASSERT_EQUAL_STRING("Koos", roster.packers[0].name);
  TEST_ASSERT_FALSE(roster.packers[0].floor_manager);
  TEST_ASSERT_TRUE(roster.packers[0].has_verifier);
  TEST_ASSERT_TRUE(wsoft_packer_pin_matches(roster.packers[0].pin_salt, roster.packers[0].pin_sha256, "1234"));
  TEST_ASSERT_EQUAL_STRING("b-koos-1", roster.packers[0].batch_id);
  TEST_ASSERT_EQUAL(100, (int)roster.packers[0].issued);
  TEST_ASSERT_EQUAL(100, (int)roster.packers[0].remaining);
  TEST_ASSERT_FALSE(roster.packers[0].signed_in_here);
  TEST_ASSERT_EQUAL(0, (int)roster.evicted_count);

  // 3. /api/v1/ingest/packer-auth request & signed response.
  char auth_req[WSOFT_PACKER_AUTH_REQUEST_MAX];
  TEST_ASSERT_TRUE(wsoft_packer_auth_sign_in_request("1", "1234", auth_req, sizeof auth_req));
  TEST_ASSERT_EQUAL_STRING("{\"action\":\"sign_in\",\"code\":\"1\",\"pin\":\"1234\"}", auth_req);
  wsoft_hub_signature(key, "scale-models-hub-v1", key_id, "1795780800", nonce, auth_req, strlen(auth_req), sig);
  TEST_ASSERT_EQUAL_STRING("sha256=bb1a96e21b3394c812e99892fb9be507659c00854ed1ab37db3e2a42128fcecf", sig);

  const char *auth_resp =
      "{\"ok\":true,\"action\":\"sign_in\",\"packer_id\":\"p-koos-1\",\"code\":\"1\",\"name\":\"Koos\","
      "\"floor_manager\":false,\"batch_id\":\"b-koos-1\",\"issued\":100,\"remaining\":100,"
      "\"transferred_from_device_id\":null}";
  TEST_ASSERT_TRUE(wsoft_hub_packer_auth_verify(
      key, key_id, nonce, key_id, "1795780805", nonce,
      "sha256=dc936b4e01336497e9d475fbd752e21a5df5943e042d09553f580130d6c604f9", auth_resp, strlen(auth_resp)));
  WsoftPackerAuthReply auth_reply;
  TEST_ASSERT_TRUE(wsoft_packer_auth_parse(auth_resp, strlen(auth_resp), &auth_reply));
  TEST_ASSERT_TRUE(auth_reply.ok);
  TEST_ASSERT_EQUAL_STRING("sign_in", auth_reply.action);
  TEST_ASSERT_EQUAL_STRING("1", auth_reply.code);
  TEST_ASSERT_EQUAL(100, (int)auth_reply.remaining);

  // 4. /api/v1/ingest/bag-events request & signed response.
  WsoftBagEvent ev;
  strcpy(ev.event_id, "ev-fix-1");
  ev.type = WSOFT_BAG_ISSUE;
  strcpy(ev.packer_code, "1");
  strcpy(ev.actor_packer_code, "9");
  ev.quantity = 50;
  char bag_req[512];
  TEST_ASSERT_TRUE(wsoft_bag_events_request(&ev, 1, bag_req, sizeof bag_req));
  TEST_ASSERT_EQUAL_STRING(
      "{\"events\":[{\"event_id\":\"ev-fix-1\",\"event_type\":\"ISSUE\",\"packer_code\":\"1\","
      "\"actor_packer_code\":\"9\",\"quantity\":50}]}",
      bag_req);
  wsoft_hub_signature(key, "scale-models-hub-v1", key_id, "1795780800", nonce, bag_req, strlen(bag_req), sig);
  TEST_ASSERT_EQUAL_STRING("sha256=4080e97be086d862626216de8f9aa279edef72fb8c8777329d770a35cac4bd15", sig);

  const char *bag_resp =
      "{\"results\":[{\"event_id\":\"ev-fix-1\",\"status\":\"accepted\",\"batch_id\":\"b-koos-1\",\"remaining\":150}]}";
  TEST_ASSERT_TRUE(wsoft_hub_bag_events_verify(
      key, key_id, nonce, key_id, "1795780805", nonce,
      "sha256=3f85f5472005e885e0e0b43bb8e13ccaf2784f232441b4a5ba6dde2f7be7f792", bag_resp, strlen(bag_resp)));
  WsoftBagEventResult bag_results[4];
  size_t res_count = 0;
  TEST_ASSERT_TRUE(wsoft_bag_events_parse(bag_resp, strlen(bag_resp), bag_results, 4, &res_count));
  TEST_ASSERT_EQUAL(1, (int)res_count);
  TEST_ASSERT_EQUAL_STRING("ev-fix-1", bag_results[0].event_id);
  TEST_ASSERT_EQUAL(WSOFT_BAG_RES_ACCEPTED, bag_results[0].status);
  TEST_ASSERT_EQUAL_STRING("b-koos-1", bag_results[0].batch_id);
  TEST_ASSERT_TRUE(bag_results[0].has_remaining);
  TEST_ASSERT_EQUAL(150, (int)bag_results[0].remaining);
}

void test_packer_pin_format_is_3_to_4_digits_and_45s_lock() {
  TEST_ASSERT_TRUE(wsoft_packer_pin_format_ok("123"));
  TEST_ASSERT_TRUE(wsoft_packer_pin_format_ok("007"));
  TEST_ASSERT_TRUE(wsoft_packer_pin_format_ok("1234"));
  TEST_ASSERT_FALSE(wsoft_packer_pin_format_ok("12"));
  TEST_ASSERT_FALSE(wsoft_packer_pin_format_ok("12345"));
  TEST_ASSERT_FALSE(wsoft_packer_pin_format_ok("12a"));
  TEST_ASSERT_FALSE(wsoft_packer_pin_format_ok(""));
  TEST_ASSERT_FALSE(wsoft_packer_pin_format_ok(nullptr));

  uint8_t salt[WSOFT_PACKER_PIN_SALT_SIZE] = {1, 2, 3, 4};
  uint8_t hash[32];
  wsoft_packer_pin_hash(salt, "456", hash);
  TEST_ASSERT_TRUE(wsoft_packer_pin_matches(salt, hash, "456"));

  WsoftPackerPinGuard guard;
  uint32_t t = 10000;
  for (int i = 1; i <= 4; i++) {
    TEST_ASSERT_EQUAL(WSOFT_PACKER_PIN_WRONG, wsoft_packer_pin_try(&guard, true, salt, hash, "999", t));
    TEST_ASSERT_EQUAL(5 - i, guard.tries_left());
  }
  TEST_ASSERT_EQUAL(WSOFT_PACKER_PIN_LOCKED, wsoft_packer_pin_try(&guard, true, salt, hash, "999", t));
  TEST_ASSERT_EQUAL(45, (int)guard.locked_s(t));
  TEST_ASSERT_EQUAL(WSOFT_PACKER_PIN_LOCKED, wsoft_packer_pin_try(&guard, true, salt, hash, "456", t + 1000));
  TEST_ASSERT_EQUAL(44, (int)guard.locked_s(t + 1000));
  TEST_ASSERT_EQUAL(1, (int)guard.locked_s(t + 44999));
  TEST_ASSERT_EQUAL(0, (int)guard.locked_s(t + 45000));
  TEST_ASSERT_EQUAL(WSOFT_PACKER_PIN_OK, wsoft_packer_pin_try(&guard, true, salt, hash, "456", t + 45000));
  TEST_ASSERT_EQUAL(5, guard.tries_left());
}

void test_strip_8_slots_select_idle_timeout_and_eviction() {
  WsoftPackerStrip strip;
  for (int i = 1; i <= 8; i++) {
    char code[8];
    snprintf(code, sizeof code, "P%d", i);
    TEST_ASSERT_TRUE(strip.sign_in(code, (uint32_t)(i * 1000)));
  }
  TEST_ASSERT_EQUAL(8, (int)strip.count());
  TEST_ASSERT_EQUAL_STRING("P8", strip.active());
  TEST_ASSERT_FALSE(strip.sign_in("P9", 9000));  // 8 slots max

  // 1-tap select refreshes timestamp and selects active.
  TEST_ASSERT_TRUE(strip.select_code("p1", 10000));  // case-insensitive match
  TEST_ASSERT_EQUAL_STRING("P1", strip.active());

  // Idle timeout expires older slots while keeping recently active ones.
  // P2..P8 last activity was 2000..8000; at 305000 with 300000 ms timeout, P2..P5 (<=5000) expire.
  TEST_ASSERT_EQUAL(4, (int)strip.expire_idle(305000, 300000));
  TEST_ASSERT_EQUAL(4, (int)strip.count());  // P1, P6, P7, P8 remain
  TEST_ASSERT_EQUAL_STRING("P1", strip.active());

  // Eviction via evicted_codes removes from strip and clears active if evicted.
  char evicted[2][WSOFT_PACKER_CODE_MAX + 1] = {"P1", "P7"};
  TEST_ASSERT_EQUAL(2, (int)strip.apply_evicted(evicted, 2));
  TEST_ASSERT_EQUAL(2, (int)strip.count());
  TEST_ASSERT_EQUAL_STRING("", strip.active());
  TEST_ASSERT_FALSE(strip.contains("P1"));
  TEST_ASSERT_FALSE(strip.contains("P7"));
  TEST_ASSERT_TRUE(strip.contains("P6"));
  TEST_ASSERT_TRUE(strip.contains("P8"));
}

void test_hard_stop_count_rules_and_void_credit() {
  WsoftPackerRoster roster;
  TEST_ASSERT_FALSE(roster.require_packer_bags);  // OFF by default!
  WsoftPackerStrip strip;
  TEST_ASSERT_EQUAL(WSOFT_SAVE_NONE, wsoft_packer_save_hold(roster, strip));

  // Enable packer bag enforcement with 1 packer having 2 bags.
  roster.require_packer_bags = true;
  roster.count = 1;
  strcpy(roster.packers[0].packer_id, "p-1");
  strcpy(roster.packers[0].code, "1");
  strcpy(roster.packers[0].name, "Koos");
  strcpy(roster.packers[0].batch_id, "b-1");
  roster.packers[0].has_batch = true;
  roster.packers[0].issued = 2;
  roster.packers[0].remaining = 2;

  // No active packer on strip -> NEED_PACKER blocks both manual and auto-save.
  TEST_ASSERT_EQUAL(WSOFT_SAVE_NEED_PACKER, wsoft_packer_save_hold(roster, strip));
  WsoftWeighingSaver saver{1};
  TradeWeight issued;
  uint32_t t = 0;
  int64_t now = 1762520400;
  for (int i = 0; i < 4; i++, t += 250) {
    saver.update({true, true, true, false, 0, 0, 1, t, now}, true, false, false, &issued,
                 wsoft_packer_save_hold(roster, strip));
  }
  for (int i = 0; i < 20; i++, t += 250) {
    TEST_ASSERT_EQUAL(WSOFT_SAVE_NONE,
                      saver.update({true, true, true, false, 5000, 1, 1, t, now}, true, false, false, &issued,
                                   wsoft_packer_save_hold(roster, strip)));
  }
  t += 250;
  TEST_ASSERT_EQUAL(WSOFT_SAVE_NEED_PACKER,
                    saver.update({true, true, true, false, 5000, 1, 1, t, now}, false, true, false, &issued,
                                 wsoft_packer_save_hold(roster, strip)));
  TEST_ASSERT_EQUAL(WSOFT_SAVE_NEED_PACKER, saver.waiting());

  // Sign in Koos -> plain save (no Hi-Lo) counts 1 bag.
  TEST_ASSERT_TRUE(strip.sign_in("1", t));
  TEST_ASSERT_EQUAL(WSOFT_SAVE_NONE, wsoft_packer_save_hold(roster, strip));
  t += 250;
  TEST_ASSERT_EQUAL(WSOFT_SAVE_SAVED,
                    saver.update({true, true, true, false, 5000, 1, 1, t, now}, false, true, false, &issued,
                                 wsoft_packer_save_hold(roster, strip)));
  TEST_ASSERT_TRUE(wsoft_packer_record_save(&roster, "1", nullptr));
  TEST_ASSERT_EQUAL(1, (int)roster.packers[0].remaining);

  // Second save with Hi-Lo PASS (or operator_override) counts 1 bag -> remaining hits 0.
  WsoftHiloStamp hilo_pass;
  hilo_pass.on = true;
  hilo_pass.state = WSOFT_HILO_PASS;
  TEST_ASSERT_TRUE(wsoft_packer_record_save(&roster, "1", &hilo_pass));
  TEST_ASSERT_EQUAL(0, (int)roster.packers[0].remaining);

  // At 0 remaining -> NO_BAGS blocks both manual SAVE and Auto-Save.
  TEST_ASSERT_EQUAL(WSOFT_SAVE_NO_BAGS, wsoft_packer_save_hold(roster, strip));
  for (int i = 0; i < 4; i++, t += 250) {
    saver.update({true, true, true, false, 0, 0, 1, t, now}, true, false, false, &issued,
                 wsoft_packer_save_hold(roster, strip));
  }
  for (int i = 0; i < 20; i++, t += 250) {
    TEST_ASSERT_EQUAL(WSOFT_SAVE_NONE,
                      saver.update({true, true, true, false, 5000, 1, 1, t, now}, true, false, false, &issued,
                                   wsoft_packer_save_hold(roster, strip)));
  }
  t += 250;
  TEST_ASSERT_EQUAL(WSOFT_SAVE_NO_BAGS,
                    saver.update({true, true, true, false, 5000, 1, 1, t, now}, false, true, false, &issued,
                                 wsoft_packer_save_hold(roster, strip)));
  TEST_ASSERT_EQUAL(WSOFT_SAVE_NO_BAGS, saver.waiting());

  // Void returns +1 bag and clears hard stop.
  TEST_ASSERT_TRUE(wsoft_packer_record_void(&roster, "1", "b-1"));
  TEST_ASSERT_EQUAL(1, (int)roster.packers[0].remaining);
  TEST_ASSERT_EQUAL(WSOFT_SAVE_NONE, wsoft_packer_save_hold(roster, strip));

  // operator_override also counts 1 bag.
  WsoftHiloStamp hilo_ov;
  hilo_ov.on = true;
  hilo_ov.state = WSOFT_HILO_HIGH;
  hilo_ov.overridden = true;
  TEST_ASSERT_TRUE(wsoft_packer_record_save(&roster, "1", &hilo_ov));
  TEST_ASSERT_EQUAL(0, (int)roster.packers[0].remaining);
}

// Hub ADR 0012: a screenless scale has no strip to tap a name on. With bag tracking on, the packer
// the Hub assigned to the scale stands in while nobody is active on the strip, under the same
// NEED_PACKER / NO_BAGS rules. A packer active on the strip always wins.
static void two_packer_roster(WsoftPackerRoster *roster) {
  roster->require_packer_bags = true;
  roster->count = 2;
  strcpy(roster->packers[0].packer_id, "p-thandi");
  strcpy(roster->packers[0].code, "P001");
  strcpy(roster->packers[0].name, "Thandi");
  strcpy(roster->packers[0].batch_id, "b-thandi");
  roster->packers[0].has_batch = true;
  roster->packers[0].issued = 5;
  roster->packers[0].remaining = 5;
  strcpy(roster->packers[1].packer_id, "p-koos");
  strcpy(roster->packers[1].code, "P002");
  strcpy(roster->packers[1].name, "Koos");
  roster->packers[1].remaining = 0;
}

void test_save_hold_falls_back_to_the_hub_assigned_packer() {
  WsoftPackerRoster roster;
  WsoftPackerStrip strip;
  // Bag tracking off (the default): nothing holds, assigned or not.
  TEST_ASSERT_EQUAL(WSOFT_SAVE_NONE, wsoft_packer_save_hold(roster, strip, "P001"));
  two_packer_roster(&roster);
  // No assigned packer: exactly today's rules.
  TEST_ASSERT_EQUAL(WSOFT_SAVE_NEED_PACKER, wsoft_packer_save_hold(roster, strip));
  TEST_ASSERT_EQUAL(WSOFT_SAVE_NEED_PACKER, wsoft_packer_save_hold(roster, strip, nullptr));
  TEST_ASSERT_EQUAL(WSOFT_SAVE_NEED_PACKER, wsoft_packer_save_hold(roster, strip, ""));
  // Assigned, with bags left: saves go through (codes match case-insensitively, like the strip).
  TEST_ASSERT_EQUAL(WSOFT_SAVE_NONE, wsoft_packer_save_hold(roster, strip, "P001"));
  TEST_ASSERT_EQUAL(WSOFT_SAVE_NONE, wsoft_packer_save_hold(roster, strip, "p001"));
  // Assigned, 0 bags left: the hard stop.
  TEST_ASSERT_EQUAL(WSOFT_SAVE_NO_BAGS, wsoft_packer_save_hold(roster, strip, "P002"));
  // Assigned but not in the roster: no packer to count for.
  TEST_ASSERT_EQUAL(WSOFT_SAVE_NEED_PACKER, wsoft_packer_save_hold(roster, strip, "P009"));
  // A strip packer always wins, whatever the assigned one would say.
  TEST_ASSERT_TRUE(strip.sign_in("P002", 1000));  // 0 bags
  TEST_ASSERT_EQUAL(WSOFT_SAVE_NO_BAGS, wsoft_packer_save_hold(roster, strip, "P001"));
  TEST_ASSERT_TRUE(strip.sign_in("P001", 2000));  // 5 bags
  TEST_ASSERT_EQUAL(WSOFT_SAVE_NONE, wsoft_packer_save_hold(roster, strip, "P002"));
  TEST_ASSERT_TRUE(strip.sign_in("P007", 3000));  // tapped in, but not in the roster
  TEST_ASSERT_EQUAL(WSOFT_SAVE_NEED_PACKER, wsoft_packer_save_hold(roster, strip, "P001"));
}

void test_effective_packer_is_the_strip_packer_else_the_assigned_one() {
  WsoftPackerRoster roster;  // nobody marked signed in here by the Hub
  WsoftPackerStrip strip;
  TEST_ASSERT_EQUAL_STRING("", wsoft_packer_effective_code(roster, strip, nullptr));
  TEST_ASSERT_EQUAL_STRING("", wsoft_packer_effective_code(roster, strip, ""));
  TEST_ASSERT_EQUAL_STRING("P001", wsoft_packer_effective_code(roster, strip, "P001"));
  TEST_ASSERT_TRUE(strip.sign_in("P002", 1000));
  TEST_ASSERT_EQUAL_STRING("P002", wsoft_packer_effective_code(roster, strip, "P001"));
  TEST_ASSERT_EQUAL_STRING("P002", wsoft_packer_effective_code(roster, strip, nullptr));
  // Signed in on the screen, but nobody selected (after a restart the strip is refilled that way):
  // nobody, so the save asks for a tap, as before. The Hub's packer does not take their packs.
  strip.clear_active();
  TEST_ASSERT_EQUAL_STRING("", wsoft_packer_effective_code(roster, strip, "P001"));
  // Everyone signed out: the Hub's packer again.
  TEST_ASSERT_TRUE(strip.sign_out("P002"));
  TEST_ASSERT_EQUAL(0, (int)strip.count());
  TEST_ASSERT_EQUAL_STRING("P001", wsoft_packer_effective_code(roster, strip, "P001"));
}

// The restart case end to end: the roster says P002 is signed in here, so the strip is refilled
// with nobody selected. With the Hub's packer P001 set (5 bags), the save still waits for a tap.
void test_signed_in_packers_come_first_after_a_restart() {
  WsoftPackerRoster roster;
  two_packer_roster(&roster);
  roster.packers[1].remaining = 3;
  roster.packers[1].signed_in_here = true;
  WsoftPackerStrip strip;
  strip.sync_roster(roster, 1000);
  TEST_ASSERT_EQUAL(1, (int)strip.count());
  TEST_ASSERT_EQUAL_STRING("", strip.active());
  TEST_ASSERT_EQUAL(WSOFT_SAVE_NEED_PACKER, wsoft_packer_save_hold(roster, strip, "P001"));
  TEST_ASSERT_TRUE(strip.select_code("P002", 2000));
  TEST_ASSERT_EQUAL(WSOFT_SAVE_NONE, wsoft_packer_save_hold(roster, strip, "P001"));
  TEST_ASSERT_EQUAL_STRING("P002", wsoft_packer_effective_code(roster, strip, "P001"));
}

// The strip drops a packer after 5 minutes without a save, but the Hub keeps the sign-in and the
// next pull puts them back with nobody selected. In between, their packs must not go to the Hub's
// packer: before Hub ADR 0012 an empty strip held the save, and it still does while the Hub says
// a packer is signed in here (fresh-eyes check, round 3).
void test_idle_break_does_not_move_packs_to_the_hub_packer() {
  WsoftPackerRoster roster;
  two_packer_roster(&roster);
  roster.packers[0].remaining = 50;  // P001: the packer the Hub set for this scale
  roster.packers[1].remaining = 50;  // P002: signed in on this scale's screen
  roster.packers[1].signed_in_here = true;
  WsoftPackerStrip strip;
  strip.sync_roster(roster, 1000);
  TEST_ASSERT_TRUE(strip.select_code("P002", 1000));
  TEST_ASSERT_EQUAL(WSOFT_SAVE_NONE, wsoft_packer_save_hold(roster, strip, "P001"));
  TEST_ASSERT_EQUAL_STRING("P002", wsoft_packer_effective_code(roster, strip, "P001"));
  // A 5-minute break: the strip is empty, the Hub still has P002 signed in here.
  TEST_ASSERT_EQUAL(1, (int)strip.expire_idle(1000 + 300000, 300000));
  TEST_ASSERT_EQUAL(0, (int)strip.count());
  TEST_ASSERT_TRUE(wsoft_packer_anyone_here(roster, strip));
  TEST_ASSERT_EQUAL(WSOFT_SAVE_NEED_PACKER, wsoft_packer_save_hold(roster, strip, "P001"));
  TEST_ASSERT_EQUAL_STRING("", wsoft_packer_effective_code(roster, strip, "P001"));
  // No pack is counted while it waits: P001 keeps every bag.
  TEST_ASSERT_FALSE(wsoft_packer_record_save(&roster, wsoft_packer_effective_code(roster, strip, "P001"), nullptr));
  TEST_ASSERT_EQUAL(50, (int)roster.packers[0].remaining);
  // The next pull puts P002 back, nobody selected: the same wait, until a tap.
  strip.sync_roster(roster, 302000);
  TEST_ASSERT_EQUAL(1, (int)strip.count());
  TEST_ASSERT_EQUAL(WSOFT_SAVE_NEED_PACKER, wsoft_packer_save_hold(roster, strip, "P001"));
  TEST_ASSERT_TRUE(strip.select_code("P002", 303000));
  TEST_ASSERT_EQUAL_STRING("P002", wsoft_packer_effective_code(roster, strip, "P001"));
  // P002 signs out on this scale: off the strip and no longer signed in here, so the Hub's packer
  // counts again at once, also while the Hub cannot be reached.
  TEST_ASSERT_TRUE(strip.sign_out("P002"));
  TEST_ASSERT_TRUE(wsoft_packer_mark_signed_out(&roster, "p002"));  // codes match case-insensitively
  TEST_ASSERT_FALSE(wsoft_packer_anyone_here(roster, strip));
  TEST_ASSERT_EQUAL(WSOFT_SAVE_NONE, wsoft_packer_save_hold(roster, strip, "P001"));
  TEST_ASSERT_EQUAL_STRING("P001", wsoft_packer_effective_code(roster, strip, "P001"));
}

// Only packers count as signed in here: a floor manager signs in to issue bags, never to pack.
void test_signed_in_here_counts_packers_not_floor_managers() {
  WsoftPackerRoster roster;
  two_packer_roster(&roster);
  WsoftPackerStrip strip;
  TEST_ASSERT_FALSE(wsoft_packer_anyone_here(roster, strip));
  roster.packers[1].floor_manager = true;
  roster.packers[1].signed_in_here = true;
  TEST_ASSERT_FALSE(wsoft_packer_anyone_here(roster, strip));
  TEST_ASSERT_EQUAL_STRING("P001", wsoft_packer_effective_code(roster, strip, "P001"));
  roster.packers[1].floor_manager = false;
  TEST_ASSERT_TRUE(wsoft_packer_anyone_here(roster, strip));
  TEST_ASSERT_EQUAL_STRING("", wsoft_packer_effective_code(roster, strip, "P001"));
  // A packer past the roster's count is not in the roster.
  roster.packers[1].signed_in_here = false;
  roster.packers[2].signed_in_here = true;
  TEST_ASSERT_FALSE(wsoft_packer_anyone_here(roster, strip));
}

void test_mark_signed_out_changes_only_a_packer_signed_in_here() {
  WsoftPackerRoster roster;
  two_packer_roster(&roster);
  roster.packers[0].signed_in_here = true;
  TEST_ASSERT_FALSE(wsoft_packer_mark_signed_out(nullptr, "P001"));
  TEST_ASSERT_FALSE(wsoft_packer_mark_signed_out(&roster, nullptr));
  TEST_ASSERT_FALSE(wsoft_packer_mark_signed_out(&roster, ""));
  TEST_ASSERT_FALSE(wsoft_packer_mark_signed_out(&roster, "P009"));  // not in the roster
  TEST_ASSERT_FALSE(wsoft_packer_mark_signed_out(&roster, "P002"));  // not signed in here
  TEST_ASSERT_TRUE(wsoft_packer_mark_signed_out(&roster, "P001"));
  TEST_ASSERT_FALSE(roster.packers[0].signed_in_here);
  TEST_ASSERT_FALSE(wsoft_packer_mark_signed_out(&roster, "P001"));  // once only
}

// Round 4: a sign-in the Hub never heard (the PIN checked offline on the board, while the Hub was
// away) sets no signed_in_here. The strip drops the packer after a break and at a restart; without
// the board's own memory (WsoftPackerLocal) the Hub's packer then took their packs unseen.
void test_offline_sign_in_keeps_packs_through_a_break_and_a_restart() {
  WsoftPackerRoster roster;
  two_packer_roster(&roster);
  roster.packers[0].remaining = 50;  // P001: the packer the Hub set for this scale
  roster.packers[1].remaining = 50;  // P002: signs in on this scale while the Hub is away
  WsoftPackerLocal local;
  WsoftPackerStrip strip;
  TEST_ASSERT_TRUE(strip.sign_in("P002", 1000));  // offline: the Hub marks nothing
  TEST_ASSERT_TRUE(wsoft_packer_local_signed_in(&local, "P002"));
  TEST_ASSERT_EQUAL_STRING("P002", wsoft_packer_effective_code(roster, strip, "P001", &local));
  // A 5-minute break: the strip is empty and the Hub knows nothing.
  TEST_ASSERT_EQUAL(1, (int)strip.expire_idle(1000 + 300000, 300000));
  TEST_ASSERT_EQUAL_STRING("P001", wsoft_packer_effective_code(roster, strip, "P001"));  // the old leak
  TEST_ASSERT_TRUE(wsoft_packer_anyone_here(roster, strip, &local));
  TEST_ASSERT_EQUAL_STRING("", wsoft_packer_effective_code(roster, strip, "P001", &local));
  TEST_ASSERT_EQUAL(WSOFT_SAVE_NEED_PACKER, wsoft_packer_save_hold(roster, strip, "P001", &local));
  TEST_ASSERT_TRUE(wsoft_packer_signed_in_here(roster, &local, "p002"));  // so USB PACKER USE may put them back
  // A restart: a new, empty strip. Before the refill the save already waits; the refill brings
  // P002 back with nobody selected, and a tap (or PACKER USE) gives them their packs again.
  WsoftPackerStrip after;
  TEST_ASSERT_EQUAL(WSOFT_SAVE_NEED_PACKER, wsoft_packer_save_hold(roster, after, "P001", &local));
  after.sync_roster(roster, 400000);  // without local: as before, nobody comes back
  TEST_ASSERT_EQUAL(0, (int)after.count());
  after.sync_roster(roster, 400000, &local);
  TEST_ASSERT_EQUAL(1, (int)after.count());
  TEST_ASSERT_EQUAL_STRING("", after.active());
  TEST_ASSERT_EQUAL(WSOFT_SAVE_NEED_PACKER, wsoft_packer_save_hold(roster, after, "P001", &local));
  TEST_ASSERT_TRUE(after.select_code("P002", 401000));
  TEST_ASSERT_EQUAL(WSOFT_SAVE_NONE, wsoft_packer_save_hold(roster, after, "P001", &local));
  TEST_ASSERT_EQUAL_STRING("P002", wsoft_packer_effective_code(roster, after, "P001", &local));
  // P002 signs out here: the Hub's packer counts again at once.
  TEST_ASSERT_TRUE(after.sign_out("P002"));
  TEST_ASSERT_TRUE(wsoft_packer_local_signed_out(&local, roster, "P002"));
  TEST_ASSERT_FALSE(wsoft_packer_anyone_here(roster, after, &local));
  TEST_ASSERT_EQUAL_STRING("P001", wsoft_packer_effective_code(roster, after, "P001", &local));
  TEST_ASSERT_FALSE(wsoft_packer_signed_in_here(roster, &local, "P002"));
}

// Round 4: a sign-out made here while the Hub is away (or lost in a restart before it was sent)
// is not undone by the Hub's next pull: its stale signed_in_here is not believed, the board asks
// again, and the code leaves out only once a pull no longer marks the packer signed in here.
void test_sign_out_here_stands_until_the_hub_agrees() {
  WsoftPackerRoster roster;
  two_packer_roster(&roster);
  roster.packers[0].remaining = 50;
  roster.packers[1].remaining = 50;
  roster.packers[1].signed_in_here = true;  // signed in online earlier: the Hub has the session
  WsoftPackerLocal local;
  TEST_ASSERT_TRUE(wsoft_packer_local_signed_in(&local, "P002"));
  WsoftPackerStrip strip;
  strip.sync_roster(roster, 1000, &local);
  TEST_ASSERT_EQUAL(1, (int)strip.count());  // once, though both lists have them
  TEST_ASSERT_TRUE(strip.select_code("P002", 1000));
  // Sign-out on this scale while the Hub is away.
  TEST_ASSERT_TRUE(strip.sign_out("P002"));
  TEST_ASSERT_TRUE(wsoft_packer_mark_signed_out(&roster, "P002"));
  TEST_ASSERT_TRUE(wsoft_packer_local_signed_out(&local, roster, "P002"));
  TEST_ASSERT_TRUE(wsoft_packer_local_has_out(local, "p002"));
  TEST_ASSERT_FALSE(wsoft_packer_local_has_here(local, "P002"));
  TEST_ASSERT_EQUAL_STRING("P001", wsoft_packer_effective_code(roster, strip, "P001", &local));
  // A restart with a roster whose mark was never saved: the mask takes it off again.
  roster.packers[1].signed_in_here = true;
  // Even before the mask, such a mark never beats the sign-out here (without local it would).
  TEST_ASSERT_FALSE(wsoft_packer_signed_in_here(roster, &local, "P002"));
  TEST_ASSERT_FALSE(wsoft_packer_anyone_here(roster, strip, &local));
  TEST_ASSERT_TRUE(wsoft_packer_signed_in_here(roster, nullptr, "P002"));
  TEST_ASSERT_TRUE(wsoft_packer_anyone_here(roster, strip));
  wsoft_packer_local_mask(local, &roster);
  TEST_ASSERT_FALSE(roster.packers[1].signed_in_here);
  TEST_ASSERT_TRUE(wsoft_packer_local_has_out(local, "P002"));  // only a pull can confirm
  // The Hub is back but never heard the sign-out: its pull still marks P002 signed in here.
  WsoftPackerRoster fresh;
  two_packer_roster(&fresh);
  fresh.packers[0].remaining = 50;
  fresh.packers[1].remaining = 50;
  fresh.packers[1].signed_in_here = true;
  char resend[WSOFT_PACKER_STRIP_MAX][WSOFT_PACKER_CODE_MAX + 1] = {};
  size_t n = 99;
  TEST_ASSERT_FALSE(wsoft_packer_local_take(&local, &fresh, resend, WSOFT_PACKER_STRIP_MAX, &n));
  TEST_ASSERT_EQUAL(1, (int)n);
  TEST_ASSERT_EQUAL_STRING("P002", resend[0]);        // asked again
  TEST_ASSERT_FALSE(fresh.packers[1].signed_in_here);  // not believed
  strip.sync_roster(fresh, 2000, &local);
  TEST_ASSERT_EQUAL(0, (int)strip.count());  // the pull does not put them back
  TEST_ASSERT_EQUAL(WSOFT_SAVE_NONE, wsoft_packer_save_hold(fresh, strip, "P001", &local));
  TEST_ASSERT_EQUAL_STRING("P001", wsoft_packer_effective_code(fresh, strip, "P001", &local));
  // A pull after the Hub heard it: the code leaves out.
  fresh.packers[1].signed_in_here = false;
  TEST_ASSERT_TRUE(wsoft_packer_local_take(&local, &fresh, resend, WSOFT_PACKER_STRIP_MAX, &n));
  TEST_ASSERT_EQUAL(0, (int)n);
  TEST_ASSERT_EQUAL(0, (int)local.out_count);
  // Signing in here again takes a code out of out at once.
  TEST_ASSERT_TRUE(wsoft_packer_local_signed_out(&local, fresh, "P002"));
  TEST_ASSERT_TRUE(wsoft_packer_local_signed_in(&local, "P002"));
  TEST_ASSERT_FALSE(wsoft_packer_local_has_out(local, "P002"));
  TEST_ASSERT_TRUE(wsoft_packer_local_has_here(local, "P002"));
  // A null resend still drops nothing it should keep, and counts nothing.
  TEST_ASSERT_TRUE(wsoft_packer_local_signed_out(&local, fresh, "P002"));
  fresh.packers[1].signed_in_here = true;
  TEST_ASSERT_FALSE(wsoft_packer_local_take(&local, &fresh, nullptr, 0, &n));
  TEST_ASSERT_EQUAL(0, (int)n);
  TEST_ASSERT_TRUE(wsoft_packer_local_has_out(local, "P002"));
}

// A remembered sign-in ends when a pull says the packer is gone: signed in on another scale (the
// Hub evicts the code), not active or deleted (not in the roster), or now a floor manager.
void test_remembered_sign_ins_end_when_a_pull_says_they_are_gone() {
  WsoftPackerLocal local;
  TEST_ASSERT_TRUE(wsoft_packer_local_signed_in(&local, "P001"));
  TEST_ASSERT_TRUE(wsoft_packer_local_signed_in(&local, "P002"));
  TEST_ASSERT_TRUE(wsoft_packer_local_signed_in(&local, "P003"));
  TEST_ASSERT_TRUE(wsoft_packer_local_signed_in(&local, "P004"));
  WsoftPackerRoster fresh;
  two_packer_roster(&fresh);  // P001, P002
  fresh.count = 3;
  strcpy(fresh.packers[2].code, "P003");
  fresh.packers[2].floor_manager = true;  // P003 is now a floor manager; P004 left the roster
  strcpy(fresh.evicted_codes[0], "p002");  // P002 signed in on another scale
  fresh.evicted_count = 1;
  size_t n = 99;
  TEST_ASSERT_TRUE(wsoft_packer_local_take(&local, &fresh, nullptr, 0, &n));
  TEST_ASSERT_EQUAL(0, (int)n);
  TEST_ASSERT_EQUAL(1, (int)local.here_count);
  TEST_ASSERT_EQUAL_STRING("P001", local.here[0]);
  TEST_ASSERT_FALSE(wsoft_packer_local_take(&local, &fresh, nullptr, 0, nullptr));  // nothing left to drop
  // A remembered code the roster does not have, or a floor manager, never counts as signed in here.
  WsoftPackerRoster roster;
  two_packer_roster(&roster);
  WsoftPackerStrip strip;
  WsoftPackerLocal stale;
  TEST_ASSERT_TRUE(wsoft_packer_local_signed_in(&stale, "P009"));
  TEST_ASSERT_FALSE(wsoft_packer_anyone_here(roster, strip, &stale));
  TEST_ASSERT_FALSE(wsoft_packer_signed_in_here(roster, &stale, "P009"));
  roster.packers[1].floor_manager = true;
  TEST_ASSERT_TRUE(wsoft_packer_local_signed_in(&stale, "P002"));
  TEST_ASSERT_FALSE(wsoft_packer_anyone_here(roster, strip, &stale));
  TEST_ASSERT_EQUAL_STRING("P001", wsoft_packer_effective_code(roster, strip, "P001", &stale));
  strip.sync_roster(roster, 1000, &stale);
  TEST_ASSERT_EQUAL(0, (int)strip.count());
}

void test_local_lists_add_once_stay_bounded_and_check_a_flash_copy() {
  WsoftPackerRoster roster;
  two_packer_roster(&roster);
  WsoftPackerLocal local;
  TEST_ASSERT_TRUE(wsoft_packer_local_valid(local));
  TEST_ASSERT_FALSE(wsoft_packer_local_signed_in(nullptr, "P001"));
  TEST_ASSERT_FALSE(wsoft_packer_local_signed_in(&local, ""));
  TEST_ASSERT_FALSE(wsoft_packer_local_signed_in(&local, "bad code"));
  TEST_ASSERT_TRUE(wsoft_packer_local_signed_in(&local, "P001"));
  TEST_ASSERT_FALSE(wsoft_packer_local_signed_in(&local, "p001"));  // once, any case
  TEST_ASSERT_EQUAL(1, (int)local.here_count);
  // here holds 8 (as many as the strip): a 9th makes room by dropping the oldest (round 5; with a
  // strip, the oldest not on it: test_a_sign_in_the_strip_took_is_always_remembered).
  for (int i = 2; i <= 8; i++) {
    char code[8];
    snprintf(code, sizeof code, "P%03d", i);
    TEST_ASSERT_TRUE(wsoft_packer_local_signed_in(&local, code));
  }
  TEST_ASSERT_TRUE(wsoft_packer_local_signed_in(&local, "P009"));
  TEST_ASSERT_EQUAL(8, (int)local.here_count);
  TEST_ASSERT_FALSE(wsoft_packer_local_has_here(local, "P001"));
  TEST_ASSERT_TRUE(wsoft_packer_local_has_here(local, "P009"));
  TEST_ASSERT_TRUE(wsoft_packer_local_valid(local));
  // out: only packers in the roster (not floor managers), as many as the roster can hold, so a
  // sign-out the Hub has not heard is never dropped (round 5: a full out dropped its oldest).
  WsoftPackerLocal outs;
  TEST_ASSERT_FALSE(wsoft_packer_local_signed_out(&outs, roster, "P009"));  // not in the roster
  roster.packers[1].floor_manager = true;
  TEST_ASSERT_FALSE(wsoft_packer_local_signed_out(&outs, roster, "P002"));  // floor manager
  roster.count = 10;
  for (int i = 0; i < 10; i++) {
    snprintf(roster.packers[i].code, sizeof roster.packers[i].code, "Q%02d", i);
    roster.packers[i].floor_manager = false;
  }
  for (int i = 0; i < 10; i++) TEST_ASSERT_TRUE(wsoft_packer_local_signed_out(&outs, roster, roster.packers[i].code));
  TEST_ASSERT_EQUAL(10, (int)outs.out_count);
  TEST_ASSERT_EQUAL_STRING("Q00", outs.out[0]);
  TEST_ASSERT_EQUAL_STRING("Q09", outs.out[9]);
  TEST_ASSERT_FALSE(wsoft_packer_local_signed_out(&outs, roster, "q09"));  // already there
  TEST_ASSERT_TRUE(wsoft_packer_local_valid(outs));
  // A copy from flash is used only while it follows these rules.
  WsoftPackerLocal bad = outs;
  bad.out_count = (uint8_t)(WSOFT_PACKERS_MAX + 1);
  TEST_ASSERT_FALSE(wsoft_packer_local_valid(bad));
  bad = local;
  bad.here_count = 9;
  TEST_ASSERT_FALSE(wsoft_packer_local_valid(bad));
  bad = outs;
  memset(bad.out[3], 'A', sizeof bad.out[3]);  // no end inside its buffer
  TEST_ASSERT_FALSE(wsoft_packer_local_valid(bad));
  bad = outs;
  memset(bad.out[9], 'A', sizeof bad.out[9]);  // the last one too, checked without reading past it
  TEST_ASSERT_FALSE(wsoft_packer_local_valid(bad));
  bad = outs;
  strcpy(bad.out[3], "has space");
  TEST_ASSERT_FALSE(wsoft_packer_local_valid(bad));
  bad = local;
  bad.here_count = 200;
  TEST_ASSERT_FALSE(wsoft_packer_local_valid(bad));
  wsoft_packer_local_clear(&bad);
  TEST_ASSERT_TRUE(wsoft_packer_local_valid(bad));
  TEST_ASSERT_EQUAL(0, (int)bad.here_count);
  TEST_ASSERT_EQUAL(0, (int)bad.out_count);
}

// Round 5 (CodeRabbit): a packer on the strip whom the Hub makes a floor manager leaves the strip
// at the next pull, like one who leaves the roster. Kept, their slot held every save (a floor
// manager has no bags) and the Hub's packer never counted again.
void test_a_packer_made_floor_manager_leaves_the_strip() {
  WsoftPackerRoster roster;
  two_packer_roster(&roster);
  roster.packers[1].remaining = 4;
  WsoftPackerStrip strip;
  TEST_ASSERT_TRUE(strip.sign_in("P002", 1000));
  TEST_ASSERT_EQUAL_STRING("P002", wsoft_packer_effective_code(roster, strip, "P001"));
  roster.packers[1].floor_manager = true;
  roster.packers[1].remaining = 0;
  TEST_ASSERT_EQUAL(1, (int)strip.sync_roster(roster, 2000));
  TEST_ASSERT_EQUAL(0, (int)strip.count());
  TEST_ASSERT_EQUAL_STRING("", strip.active());
  TEST_ASSERT_EQUAL_STRING("P001", wsoft_packer_effective_code(roster, strip, "P001"));
  TEST_ASSERT_EQUAL(WSOFT_SAVE_NONE, wsoft_packer_save_hold(roster, strip, "P001"));
  // A packer who stays a packer keeps their slot (and stays selected).
  roster.packers[1].floor_manager = false;
  TEST_ASSERT_TRUE(strip.sign_in("P002", 3000));
  TEST_ASSERT_EQUAL(0, (int)strip.sync_roster(roster, 4000));
  TEST_ASSERT_EQUAL_STRING("P002", strip.active());
}

// Round 5 (CodeRabbit): a sign-in the strip took is always remembered. here holds 8, like the
// strip; when it is full, the oldest remembered packer who is not on the strip makes room (one
// who left after a break or a restart without signing out). With all 8 on the strip there is no
// room, and the strip could not have taken a 9th either.
void test_a_sign_in_the_strip_took_is_always_remembered() {
  WsoftPackerLocal local;
  WsoftPackerStrip strip;
  for (int i = 1; i <= 8; i++) {
    char code[8];
    snprintf(code, sizeof code, "P%03d", i);
    TEST_ASSERT_TRUE(wsoft_packer_local_signed_in(&local, code, &strip));
    if (i != 1 && i != 3) TEST_ASSERT_TRUE(strip.sign_in(code, 1000));  // P001, P003: on a break
  }
  TEST_ASSERT_EQUAL(8, (int)local.here_count);
  TEST_ASSERT_TRUE(strip.sign_in("P009", 2000));
  TEST_ASSERT_TRUE(wsoft_packer_local_signed_in(&local, "P009", &strip));
  TEST_ASSERT_EQUAL(8, (int)local.here_count);
  TEST_ASSERT_FALSE(wsoft_packer_local_has_here(local, "P001"));  // the oldest one off the strip
  TEST_ASSERT_TRUE(wsoft_packer_local_has_here(local, "P003"));
  TEST_ASSERT_TRUE(wsoft_packer_local_has_here(local, "P009"));
  for (int i = 2; i <= 8; i++) {
    char code[8];
    snprintf(code, sizeof code, "P%03d", i);
    TEST_ASSERT_TRUE(wsoft_packer_local_has_here(local, code));
  }
  // P002 drops off the strip (a break; still remembered): now the oldest one off the strip, so it
  // makes room for P010, before P003 (also off the strip, but newer).
  TEST_ASSERT_TRUE(strip.sign_out("P002"));
  TEST_ASSERT_TRUE(wsoft_packer_local_has_here(local, "P002"));
  TEST_ASSERT_TRUE(strip.sign_in("P010", 3000));
  TEST_ASSERT_TRUE(wsoft_packer_local_signed_in(&local, "P010", &strip));
  TEST_ASSERT_FALSE(wsoft_packer_local_has_here(local, "P002"));
  TEST_ASSERT_TRUE(wsoft_packer_local_has_here(local, "P003"));
  TEST_ASSERT_TRUE(wsoft_packer_local_has_here(local, "P010"));
  TEST_ASSERT_EQUAL(8, (int)local.here_count);
  // All 8 remembered are on the strip: a code the strip does not have finds no room.
  WsoftPackerLocal full;
  WsoftPackerStrip full_strip;
  for (int i = 1; i <= 8; i++) {
    char code[8];
    snprintf(code, sizeof code, "R%03d", i);
    TEST_ASSERT_TRUE(full_strip.sign_in(code, 1000));
    TEST_ASSERT_TRUE(wsoft_packer_local_signed_in(&full, code, &full_strip));
  }
  TEST_ASSERT_FALSE(full_strip.sign_in("R009", 2000));
  TEST_ASSERT_FALSE(wsoft_packer_local_signed_in(&full, "R009", &full_strip));
  TEST_ASSERT_FALSE(wsoft_packer_local_has_here(full, "R009"));
  TEST_ASSERT_EQUAL(8, (int)full.here_count);
}

// Round 5 (CodeRabbit): nine and more sign-outs while the Hub is away. out holds as many as the
// roster, so none is dropped: after a restart the boot mask still covers every one, and each is
// asked again until the Hub agrees (up to resend_max a pull, the rest at the next one).
void test_every_sign_out_the_hub_has_not_heard_is_kept() {
  WsoftPackerRoster roster;
  roster.require_packer_bags = true;
  roster.count = 12;
  for (int i = 0; i < 12; i++) {
    snprintf(roster.packers[i].code, sizeof roster.packers[i].code, "S%02d", i);
    roster.packers[i].signed_in_here = true;
  }
  WsoftPackerLocal local;
  for (int i = 0; i < 12; i++) {
    TEST_ASSERT_TRUE(wsoft_packer_local_signed_out(&local, roster, roster.packers[i].code));
  }
  TEST_ASSERT_EQUAL(12, (int)local.out_count);
  TEST_ASSERT_TRUE(wsoft_packer_local_valid(local));
  // A restart with the roster kept in flash before the sign-outs: every mark is taken off.
  WsoftPackerRoster stored = roster;
  wsoft_packer_local_mask(local, &stored);
  WsoftPackerStrip strip;
  for (int i = 0; i < 12; i++) TEST_ASSERT_FALSE(stored.packers[i].signed_in_here);
  TEST_ASSERT_FALSE(wsoft_packer_anyone_here(stored, strip, &local));
  // The Hub comes back without having heard any: 8 asked again now, 4 at the next pull.
  char resend[WSOFT_PACKER_STRIP_MAX][WSOFT_PACKER_CODE_MAX + 1] = {};
  size_t sent = 99;
  WsoftPackerRoster fresh = roster;
  wsoft_packer_local_take(&local, &fresh, resend, WSOFT_PACKER_STRIP_MAX, &sent);
  TEST_ASSERT_EQUAL(8, (int)sent);
  TEST_ASSERT_EQUAL(12, (int)local.out_count);
  TEST_ASSERT_FALSE(wsoft_packer_anyone_here(fresh, strip, &local));
  // The Hub heard 8 of them: those leave out, the last 4 are asked again.
  fresh = roster;
  for (int i = 0; i < 8; i++) fresh.packers[i].signed_in_here = false;
  wsoft_packer_local_take(&local, &fresh, resend, WSOFT_PACKER_STRIP_MAX, &sent);
  TEST_ASSERT_EQUAL(4, (int)sent);
  for (int i = 8; i < 12; i++) {
    bool asked = false;
    for (size_t k = 0; k < sent; k++) asked = asked || strcmp(resend[k], roster.packers[i].code) == 0;
    TEST_ASSERT_TRUE(asked);
  }
  TEST_ASSERT_EQUAL(4, (int)local.out_count);
  fresh = roster;
  for (int i = 0; i < 12; i++) fresh.packers[i].signed_in_here = false;
  wsoft_packer_local_take(&local, &fresh, resend, WSOFT_PACKER_STRIP_MAX, &sent);
  TEST_ASSERT_EQUAL(0, (int)sent);
  TEST_ASSERT_EQUAL(0, (int)local.out_count);
}

// Round 5 (CodeRabbit): the batch stamped on a weighing is the one its bag comes off. A pull that
// swaps the packer's batch between the stamp and the count must not count it on the new batch
// (the Hub counts a save only on the batch stamped on it).
void test_a_save_counts_only_on_the_batch_stamped_on_it() {
  WsoftPackerRoster roster;
  two_packer_roster(&roster);
  TEST_ASSERT_EQUAL(5, (int)roster.packers[0].remaining);
  TEST_ASSERT_TRUE(wsoft_packer_record_save(&roster, "P001", nullptr, "b-thandi"));
  TEST_ASSERT_EQUAL(4, (int)roster.packers[0].remaining);
  strcpy(roster.packers[0].batch_id, "b-thandi-2");
  roster.packers[0].remaining = 30;
  TEST_ASSERT_FALSE(wsoft_packer_record_save(&roster, "P001", nullptr, "b-thandi"));
  TEST_ASSERT_EQUAL(30, (int)roster.packers[0].remaining);
  TEST_ASSERT_FALSE(wsoft_packer_record_save(&roster, "P001", nullptr, ""));  // stamped with no batch
  TEST_ASSERT_EQUAL(30, (int)roster.packers[0].remaining);
  // No batch given: as before (the packer's open batch).
  TEST_ASSERT_TRUE(wsoft_packer_record_save(&roster, "P001", nullptr));
  TEST_ASSERT_EQUAL(29, (int)roster.packers[0].remaining);
  // A batch the board opened itself before the Hub named it ("" on both sides) still counts.
  roster.packers[0].batch_id[0] = 0;
  TEST_ASSERT_TRUE(wsoft_packer_record_save(&roster, "P001", nullptr, ""));
  TEST_ASSERT_EQUAL(28, (int)roster.packers[0].remaining);
  // A save that does not count (Hi-Lo LOW, not overridden) never does, whatever the batch.
  WsoftHiloStamp low;
  low.on = true;
  low.state = WSOFT_HILO_LOW;
  TEST_ASSERT_FALSE(wsoft_packer_record_save(&roster, "P001", &low, ""));
  TEST_ASSERT_EQUAL(28, (int)roster.packers[0].remaining);
}

// The pull names the strip's packers, then the remembered ones not on the strip, at most 8 in
// all, so the Hub can evict any of them signed in elsewhere.
void test_pull_request_names_remembered_packers_too() {
  WsoftPackerStrip strip;
  WsoftPackerLocal local;
  char out[WSOFT_PACKERS_REQUEST_MAX];
  TEST_ASSERT_TRUE(wsoft_packers_request(strip, out, sizeof out, &local));
  TEST_ASSERT_EQUAL_STRING("{\"signed_in_codes\":[]}", out);
  TEST_ASSERT_TRUE(strip.sign_in("P001", 1000));
  TEST_ASSERT_TRUE(wsoft_packer_local_signed_in(&local, "p001"));  // on the strip already: once
  TEST_ASSERT_TRUE(wsoft_packer_local_signed_in(&local, "P002"));
  TEST_ASSERT_TRUE(wsoft_packers_request(strip, out, sizeof out, &local));
  TEST_ASSERT_EQUAL_STRING("{\"signed_in_codes\":[\"P001\",\"P002\"]}", out);
  TEST_ASSERT_TRUE(wsoft_packers_request(strip, out, sizeof out));  // without local: as before
  TEST_ASSERT_EQUAL_STRING("{\"signed_in_codes\":[\"P001\"]}", out);
  for (int i = 2; i <= 8; i++) {
    char code[8];
    snprintf(code, sizeof code, "S%d", i);
    TEST_ASSERT_TRUE(strip.sign_in(code, (uint32_t)(i * 1000)));
  }
  TEST_ASSERT_TRUE(wsoft_packers_request(strip, out, sizeof out, &local));  // 8 on the strip: P002 waits
  TEST_ASSERT_NULL(strstr(out, "P002"));
  TEST_ASSERT_NOT_NULL(strstr(out, "\"S8\""));
}

// A screenless scale in auto pack mode with bag tracking on: the assigned packer's bags are counted
// down by each auto save, and the hard stop holds auto save at 0 like a tapped-in packer.
void test_assigned_packer_counts_bags_and_stops_at_zero() {
  WsoftPackerRoster roster;
  two_packer_roster(&roster);
  roster.packers[0].remaining = 1;
  WsoftPackerStrip strip;  // nobody taps in on a screenless scale
  const char *assigned = "P001";
  WsoftWeighingSaver saver{1};
  TradeWeight issued;
  uint32_t t = 0;
  int64_t now = 1762520400;
  int saved = 0;
  for (int load = 0; load < 2; load++) {
    for (int i = 0; i < 4; i++, t += 250) {
      saver.update({true, true, true, false, 0, 0, 1, t, now}, true, false, false, &issued,
                   wsoft_packer_save_hold(roster, strip, assigned));
    }
    for (int i = 0; i < 20; i++, t += 250) {
      if (saver.update({true, true, true, false, 1002, 3, 1, t, now}, true, false, false, &issued,
                       wsoft_packer_save_hold(roster, strip, assigned)) == WSOFT_SAVE_SAVED) {
        saved++;
        TEST_ASSERT_TRUE(wsoft_packer_record_save(&roster, wsoft_packer_effective_code(roster, strip, assigned), nullptr));
      }
    }
  }
  TEST_ASSERT_EQUAL(1, saved);  // the second bag is held: none left
  TEST_ASSERT_EQUAL(0, (int)roster.packers[0].remaining);
  TEST_ASSERT_EQUAL(WSOFT_SAVE_NO_BAGS, saver.waiting());
}

void test_floor_manager_issue_and_handin() {
  WsoftPackerRoster roster;
  roster.require_packer_bags = true;
  roster.count = 2;
  strcpy(roster.packers[0].packer_id, "p-1");
  strcpy(roster.packers[0].code, "1");
  strcpy(roster.packers[0].name, "Koos");
  roster.packers[0].floor_manager = false;
  strcpy(roster.packers[1].packer_id, "p-9");
  strcpy(roster.packers[1].code, "9");
  strcpy(roster.packers[1].name, "Sipho");
  roster.packers[1].floor_manager = true;

  WsoftBagEventOutbox outbox;

  // Non-floor-manager cannot issue or handin.
  TEST_ASSERT_EQUAL(WSOFT_BAG_ERR_NOT_FLOOR_MANAGER,
                    wsoft_packer_floor_issue(&roster, &outbox, "ev-1", "1", "1", 50));
  TEST_ASSERT_EQUAL(0, (int)outbox.size());

  // Floor manager issues 50 bags.
  TEST_ASSERT_EQUAL(WSOFT_BAG_OK,
                    wsoft_packer_floor_issue(&roster, &outbox, "ev-1", "9", "1", 50, "morning issue"));
  TEST_ASSERT_EQUAL(1, (int)outbox.size());
  TEST_ASSERT_EQUAL(50, (int)roster.packers[0].issued);
  TEST_ASSERT_EQUAL(50, (int)roster.packers[0].remaining);

  // Lost > 0 requires reason_code; exceeds remaining rejected.
  TEST_ASSERT_EQUAL(WSOFT_BAG_ERR_REASON_REQUIRED,
                    wsoft_packer_floor_handin(&roster, &outbox, "ev-2", "9", "1", 5, 10, nullptr));
  TEST_ASSERT_EQUAL(WSOFT_BAG_ERR_EXCEEDS_REMAINING,
                    wsoft_packer_floor_handin(&roster, &outbox, "ev-2", "9", "1", 10, 45, "RIPPED"));

  // Valid handin closes batch.
  TEST_ASSERT_EQUAL(WSOFT_BAG_OK,
                    wsoft_packer_floor_handin(&roster, &outbox, "ev-2", "9", "1", 2, 8, "RIPPED", "torn", true));
  TEST_ASSERT_EQUAL(2, (int)outbox.size());
  TEST_ASSERT_EQUAL(0, (int)roster.packers[0].remaining);
  TEST_ASSERT_FALSE(roster.packers[0].has_batch);

  char req[WSOFT_BAG_EVENTS_REQUEST_MAX];
  WsoftBagEvent batch[2] = {outbox.at(0), outbox.at(1)};
  TEST_ASSERT_TRUE(wsoft_bag_events_request(batch, 2, req, sizeof req));
  TEST_ASSERT_TRUE(strstr(req, "\"event_id\":\"ev-1\"") != nullptr);
  TEST_ASSERT_TRUE(strstr(req, "\"event_type\":\"HANDIN\"") != nullptr);
  TEST_ASSERT_TRUE(strstr(req, "\"reason_code\":\"RIPPED\"") != nullptr);
  TEST_ASSERT_TRUE(strstr(req, "\"close_batch\":true") != nullptr);

  // Ack removes events from outbox and updates roster.
  WsoftBagEventResult res[2];
  strcpy(res[0].event_id, "ev-1");
  res[0].status = WSOFT_BAG_RES_ACCEPTED;
  res[0].has_batch_id = true;
  strcpy(res[0].batch_id, "b-new");
  res[0].has_remaining = true;
  res[0].remaining = 50;
  strcpy(res[1].event_id, "ev-2");
  res[1].status = WSOFT_BAG_RES_DUPLICATE;
  res[1].has_remaining = true;
  res[1].remaining = 0;
  TEST_ASSERT_EQUAL(2, (int)outbox.apply_results(res, 2, &roster));
  TEST_ASSERT_EQUAL(0, (int)outbox.size());
  TEST_ASSERT_EQUAL_STRING("b-new", roster.packers[0].batch_id);
  TEST_ASSERT_EQUAL(0, (int)roster.packers[0].remaining);
}

void test_weighing_json_unchanged_when_packer_fields_null_or_empty() {
  TradeWeight w;
  w.valid = true;
  w.seq = 7;
  w.value = 3120;
  w.decimals = 0;
  w.unit = 1;
  w.at = 1762520400;

  WsoftWeighingMeta meta_null = {"6CC8404560F4", "rs232", "wsoft-cyd28", false};
  char out_null[512];
  TEST_ASSERT_TRUE(wsoft_weighing_json(w, meta_null, out_null, sizeof out_null));
  TEST_ASSERT_EQUAL_STRING(
      "{\"weighing_id\":\"6CC8404560F4-1762520400-7\",\"committed_at\":\"2025-11-07T13:00:00Z\","
      "\"gross_kg\":3120,\"tare_kg\":0,\"net_kg\":3120,\"basis\":\"GS\","
      "\"payload\":{\"seq\":7,\"reading\":\"3120\",\"unit\":\"kg\",\"source\":\"rs232\","
      "\"station_model\":\"wsoft-cyd28\",\"for_trade\":false}}",
      out_null);

  WsoftWeighingMeta meta_empty = meta_null;
  meta_empty.packer_id = "";
  meta_empty.packer_name = "";
  meta_empty.bag_batch_id = "";
  char out_empty[512];
  TEST_ASSERT_TRUE(wsoft_weighing_json(w, meta_empty, out_empty, sizeof out_empty));
  TEST_ASSERT_EQUAL_STRING(out_null, out_empty);

  WsoftWeighingMeta meta_set = meta_null;
  meta_set.packer_id = "1";
  meta_set.packer_name = "Koos";
  meta_set.bag_batch_id = "b-koos-1";
  char out_set[640];
  TEST_ASSERT_TRUE(wsoft_weighing_json(w, meta_set, out_set, sizeof out_set));
  TEST_ASSERT_TRUE(strstr(out_set, ",\"packer_id\":\"1\",\"packer_name\":\"Koos\",\"bag_batch_id\":\"b-koos-1\"}") !=
                   nullptr);
}

// A packer's name on the Hub may hold any character, and the roster keeps it as the Hub sent it.
// With bag tracking on, the board stamps the active packer's roster name on each weighing: the strip
// packer, else the one the Hub assigned (lib/wsoft_esp packers_active_meta). The weighing JSON
// refuses ", \ and control characters, and a refused weighing is lost (the board drops it). So the
// board copies the name and makes it safe (wsoft_make_weighing_safe) before it stamps it.
void test_roster_name_is_made_safe_before_it_goes_in_a_weighing() {
  const char *body =
      "{\"require_packer_bags\":true,\"pack_unit_label\":\"bags\",\"packers\":["
      "{\"packer_id\":\"p-1\",\"code\":\"P001\",\"name\":\"Thandi \\\"TJ\\\" Mokoena\",\"floor_manager\":false,"
      "\"pin_salt\":null,\"pin_sha256\":null,\"batch_id\":\"b-1\",\"issued\":100,\"remaining\":100,"
      "\"signed_in_here\":false},"
      "{\"packer_id\":\"p-2\",\"code\":\"P002\",\"name\":\"Sipho\\\\Ndlovu\\tJr\",\"floor_manager\":false,"
      "\"pin_salt\":null,\"pin_sha256\":null,\"batch_id\":\"b-2\",\"issued\":100,\"remaining\":100,"
      "\"signed_in_here\":false}],\"evicted_codes\":[]}";
  WsoftPackerRoster roster;
  TEST_ASSERT_TRUE(wsoft_packers_parse(body, strlen(body), &roster));
  TEST_ASSERT_EQUAL_STRING("Thandi \"TJ\" Mokoena", roster.packers[0].name);  // as the Hub sent it
  TEST_ASSERT_EQUAL_STRING("Sipho\\Ndlovu\tJr", roster.packers[1].name);

  TradeWeight w;
  w.valid = true;
  w.seq = 7;
  w.value = 1002;
  w.decimals = 3;
  w.unit = 1;
  w.at = 1762520400;
  WsoftWeighingMeta meta = {"6CC8404560F4", "rs232", "wsoft-s3-headless", false};
  char out[640];
  WsoftPackerStrip strip;  // a screenless scale: nobody on the strip, so the assigned P001 is stamped
  const char *made_safe[2] = {"Thandi 'TJ' Mokoena", "Sipho/Ndlovu Jr"};
  for (int round = 0; round < 2; round++) {
    if (round == 1) TEST_ASSERT_TRUE(strip.sign_in("P002", 1000));  // a strip packer wins
    const WsoftPackerEntry *p = wsoft_packer_find(roster, wsoft_packer_effective_code(roster, strip, "P001"));
    TEST_ASSERT_NOT_NULL(p);
    meta.packer_id = p->code;
    meta.packer_name = p->name;
    meta.bag_batch_id = p->batch_id;
    // The roster's name as it is: refused, so the weighing would be lost.
    TEST_ASSERT_FALSE(wsoft_weighing_json(w, meta, out, sizeof out));
    // As the board stamps it: copied, then made safe. The weighing builds and carries it.
    char name[WSOFT_PACKER_NAME_MAX + 1];
    snprintf(name, sizeof name, "%s", p->name);
    wsoft_make_weighing_safe(name);
    TEST_ASSERT_EQUAL_STRING(made_safe[round], name);
    meta.packer_name = name;
    TEST_ASSERT_TRUE(wsoft_weighing_json(w, meta, out, sizeof out));
    char want[256];
    snprintf(want, sizeof want, ",\"packer_id\":\"%s\",\"packer_name\":\"%s\",\"bag_batch_id\":\"%s\"}", p->code,
             made_safe[round], p->batch_id);
    TEST_ASSERT_TRUE(strstr(out, want) != nullptr);
  }
}

int main(int, char **) {
  UNITY_BEGIN();
  RUN_TEST(test_frozen_fixture_pin_hash_and_all_three_signed_exchanges);
  RUN_TEST(test_packer_pin_format_is_3_to_4_digits_and_45s_lock);
  RUN_TEST(test_strip_8_slots_select_idle_timeout_and_eviction);
  RUN_TEST(test_hard_stop_count_rules_and_void_credit);
  RUN_TEST(test_save_hold_falls_back_to_the_hub_assigned_packer);
  RUN_TEST(test_effective_packer_is_the_strip_packer_else_the_assigned_one);
  RUN_TEST(test_signed_in_packers_come_first_after_a_restart);
  RUN_TEST(test_idle_break_does_not_move_packs_to_the_hub_packer);
  RUN_TEST(test_signed_in_here_counts_packers_not_floor_managers);
  RUN_TEST(test_mark_signed_out_changes_only_a_packer_signed_in_here);
  RUN_TEST(test_offline_sign_in_keeps_packs_through_a_break_and_a_restart);
  RUN_TEST(test_sign_out_here_stands_until_the_hub_agrees);
  RUN_TEST(test_remembered_sign_ins_end_when_a_pull_says_they_are_gone);
  RUN_TEST(test_local_lists_add_once_stay_bounded_and_check_a_flash_copy);
  RUN_TEST(test_a_packer_made_floor_manager_leaves_the_strip);
  RUN_TEST(test_a_sign_in_the_strip_took_is_always_remembered);
  RUN_TEST(test_every_sign_out_the_hub_has_not_heard_is_kept);
  RUN_TEST(test_a_save_counts_only_on_the_batch_stamped_on_it);
  RUN_TEST(test_pull_request_names_remembered_packers_too);
  RUN_TEST(test_assigned_packer_counts_bags_and_stops_at_zero);
  RUN_TEST(test_floor_manager_issue_and_handin);
  RUN_TEST(test_weighing_json_unchanged_when_packer_fields_null_or_empty);
  RUN_TEST(test_roster_name_is_made_safe_before_it_goes_in_a_weighing);
  return UNITY_END();
}
