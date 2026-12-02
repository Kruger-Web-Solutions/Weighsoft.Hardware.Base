// Host tests for the board side of the Hub pack sizes per scale (Hub ADR 0012, contract P1,
// lib/wsoft_core/src/wsoft_packing.cpp). The signed vector is the shared fixture
// hub-packing-v1-fixtures.json (next to this file, byte-identical to the Hub's
// server/test/fixtures copy), generated once with Node crypto and checked with openssl. The
// strings below are copied from it; nothing is read at run time.
// Run: pio test -e native -f test_wsoft_packing   (needs a host g++ on PATH)

#include <unity.h>

#include <stdio.h>
#include <string.h>

#include <type_traits>

#include "wsoft_hub_commands.h"
#include "wsoft_json_reader.h"
#include "wsoft_packing.h"
#include "wsoft_sha256.h"
#include "wsoft_weighing.h"

// The board keeps the last good config in flash as raw bytes (lib/wsoft_esp packing.cpp).
static_assert(std::is_trivially_copyable<WsoftPackingConfig>::value, "WsoftPackingConfig is stored as raw bytes");

void setUp() {}
void tearDown() {}

static const char *KEY_ID = "k-packing-fixture";
static const char *NONCE = "fedcba9876543210fedcba9876543210";
static const char *REQUEST_SIGNATURE = "sha256=b2581edd515500dbdd4063d3ca60456d8697e1a28144c75914612b2533261b82";
static const char *ANSWER_SIGNATURE = "sha256=633e95b43b054d52655510dbbd756c87cfd6ab1ba8a8b9621c33dac406dc6fef";
static const char *ANSWER =
    "{\"auto\":true,\"steady_s\":3,\"sizes\":[{\"code\":\"BAG1KG\",\"name\":\"1 kg bag\",\"target_g\":1000,"
    "\"low_g\":980,\"high_g\":1050},{\"code\":\"BAG3KG\",\"name\":\"3 kg bag\",\"target_g\":3000,\"low_g\":2970,"
    "\"high_g\":3100},{\"code\":\"BAG5KG\",\"name\":\"5 kg bag\",\"target_g\":5000,\"low_g\":4950,\"high_g\":5150}],"
    "\"packer\":{\"code\":\"P001\",\"name\":\"Thandi\"}}";

// Pieces for hand-made answers.
#define HEAD "{\"auto\":true,\"steady_s\":3,"
#define BAG1 "{\"code\":\"BAG1KG\",\"name\":\"1 kg bag\",\"target_g\":1000,\"low_g\":980,\"high_g\":1050}"
#define BAG3 "{\"code\":\"BAG3KG\",\"name\":\"3 kg bag\",\"target_g\":3000,\"low_g\":2970,\"high_g\":3100}"
#define BAG5 "{\"code\":\"BAG5KG\",\"name\":\"5 kg bag\",\"target_g\":5000,\"low_g\":4950,\"high_g\":5150}"
#define THANDI "{\"code\":\"P001\",\"name\":\"Thandi\"}"

static bool parse(const char *body, WsoftPackingConfig *cfg) { return wsoft_packing_parse(body, strlen(body), cfg); }

static WsoftPackingConfig fixture_config() {
  WsoftPackingConfig cfg;
  TEST_ASSERT_TRUE(parse(ANSWER, &cfg));
  return cfg;
}

static void expect_size(const WsoftHiloProduct &p, const char *code, const char *name, int32_t target, int32_t low,
                        int32_t high) {
  TEST_ASSERT_EQUAL_STRING(code, p.code);
  TEST_ASSERT_EQUAL_STRING(name, p.name);
  TEST_ASSERT_EQUAL(target, p.target_g);
  TEST_ASSERT_EQUAL(low, p.low_g);
  TEST_ASSERT_EQUAL(high, p.high_g);
}

// ---------- the signed exchange ----------

void test_fixture_both_ways() {
  const char *secret = "wsoft-packing-fixture-secret";
  uint8_t key[32];
  wsoft_sha256((const uint8_t *)secret, strlen(secret), key);

  char body[WSOFT_PACKING_REQUEST_MAX];
  TEST_ASSERT_TRUE(wsoft_packing_request(body, sizeof body));
  TEST_ASSERT_EQUAL_STRING("{}", body);
  char sig[WSOFT_CMD_SIGNATURE_SIZE];
  wsoft_hub_signature(key, "scale-models-hub-v1", KEY_ID, "1796126400", NONCE, body, strlen(body), sig);
  TEST_ASSERT_EQUAL_STRING(REQUEST_SIGNATURE, sig);

  size_t n = strlen(ANSWER);
  TEST_ASSERT_EQUAL_STRING("scale-models-hub-packing-v1", WSOFT_HUB_PACKING_PREFIX);
  TEST_ASSERT_TRUE(wsoft_hub_verify_answer(key, WSOFT_HUB_PACKING_PREFIX, KEY_ID, NONCE, KEY_ID, "1796126405", NONCE,
                                           ANSWER_SIGNATURE, ANSWER, n));
  // Each answer type has its own prefix: the Hi-Lo or the request prefix must not verify it.
  TEST_ASSERT_FALSE(wsoft_hub_verify_answer(key, WSOFT_HUB_HILO_PREFIX, KEY_ID, NONCE, KEY_ID, "1796126405", NONCE,
                                            ANSWER_SIGNATURE, ANSWER, n));
  TEST_ASSERT_FALSE(wsoft_hub_verify_answer(key, "scale-models-hub-v1", KEY_ID, NONCE, KEY_ID, "1796126405", NONCE,
                                            ANSWER_SIGNATURE, ANSWER, n));
  // An answer to another request (another nonce) is refused, whether it says so or not.
  const char *other = "ffffffffffffffffffffffffffffffff";
  TEST_ASSERT_FALSE(wsoft_hub_verify_answer(key, WSOFT_HUB_PACKING_PREFIX, KEY_ID, NONCE, KEY_ID, "1796126405", other,
                                            ANSWER_SIGNATURE, ANSWER, n));
  TEST_ASSERT_FALSE(wsoft_hub_verify_answer(key, WSOFT_HUB_PACKING_PREFIX, KEY_ID, other, KEY_ID, "1796126405", other,
                                            ANSWER_SIGNATURE, ANSWER, n));
  // Another key id, another time or one byte less of the body: refused.
  TEST_ASSERT_FALSE(wsoft_hub_verify_answer(key, WSOFT_HUB_PACKING_PREFIX, KEY_ID, NONCE, "k-other", "1796126405",
                                            NONCE, ANSWER_SIGNATURE, ANSWER, n));
  TEST_ASSERT_FALSE(wsoft_hub_verify_answer(key, WSOFT_HUB_PACKING_PREFIX, KEY_ID, NONCE, KEY_ID, "1796126406", NONCE,
                                            ANSWER_SIGNATURE, ANSWER, n));
  TEST_ASSERT_FALSE(wsoft_hub_verify_answer(key, WSOFT_HUB_PACKING_PREFIX, KEY_ID, NONCE, KEY_ID, "1796126405", NONCE,
                                            ANSWER_SIGNATURE, ANSWER, n - 1));
}

void test_request_body() {
  char out[WSOFT_PACKING_REQUEST_MAX];
  memset(out, 'x', sizeof out);
  TEST_ASSERT_TRUE(wsoft_packing_request(out, sizeof out));
  TEST_ASSERT_EQUAL_STRING("{}", out);
  TEST_ASSERT_TRUE(wsoft_packing_request(out, 3));
  TEST_ASSERT_EQUAL_STRING("{}", out);
  TEST_ASSERT_FALSE(wsoft_packing_request(out, 2));
  TEST_ASSERT_FALSE(wsoft_packing_request(out, 0));
  TEST_ASSERT_FALSE(wsoft_packing_request(nullptr, sizeof out));
}

// ---------- the answer ----------

void test_parse_fixture_answer() {
  WsoftPackingConfig cfg;
  TEST_ASSERT_TRUE(parse(ANSWER, &cfg));
  TEST_ASSERT_TRUE(cfg.auto_on);
  TEST_ASSERT_EQUAL(3, cfg.steady_s);
  TEST_ASSERT_EQUAL(3, cfg.count);
  expect_size(cfg.sizes[0], "BAG1KG", "1 kg bag", 1000, 980, 1050);
  expect_size(cfg.sizes[1], "BAG3KG", "3 kg bag", 3000, 2970, 3100);
  expect_size(cfg.sizes[2], "BAG5KG", "5 kg bag", 5000, 4950, 5150);
  TEST_ASSERT_TRUE(cfg.has_packer);
  TEST_ASSERT_EQUAL_STRING("P001", cfg.packer_code);
  TEST_ASSERT_EQUAL_STRING("Thandi", cfg.packer_name);
  TEST_ASSERT_TRUE(wsoft_packing_active(cfg));
  TEST_ASSERT_EQUAL_UINT32(3000, wsoft_packing_steady_ms(cfg));
  TEST_ASSERT_TRUE(wsoft_packing_valid(cfg));
  TEST_ASSERT_FALSE(wsoft_packing_parse(nullptr, 0, &cfg));
  TEST_ASSERT_FALSE(wsoft_packing_parse(ANSWER, strlen(ANSWER), nullptr));
}

// What the Hub sends for a scale nobody set up; it also replaces a config that had everything.
void test_parse_nothing_set_replaces_everything() {
  WsoftPackingConfig cfg = fixture_config();
  TEST_ASSERT_TRUE(parse("{\"auto\":false,\"steady_s\":3,\"sizes\":[],\"packer\":null}", &cfg));
  TEST_ASSERT_FALSE(cfg.auto_on);
  TEST_ASSERT_EQUAL(3, cfg.steady_s);
  TEST_ASSERT_EQUAL(0, cfg.count);
  TEST_ASSERT_FALSE(cfg.has_packer);
  TEST_ASSERT_EQUAL_STRING("", cfg.packer_code);  // no stale packer left to stamp
  TEST_ASSERT_EQUAL_STRING("", cfg.packer_name);
  TEST_ASSERT_FALSE(wsoft_packing_active(cfg));
  TEST_ASSERT_TRUE(wsoft_packing_same(cfg, WsoftPackingConfig()));
}

void test_parse_any_key_order_spaces_null_packer_and_auto_off() {
  WsoftPackingConfig cfg;
  TEST_ASSERT_TRUE(parse(" { \"packer\" : null , \"sizes\" : [ { \"high_g\" : 1050 , \"low_g\" : 980 , "
                         "\"target_g\" : 1000 , \"name\" : \"\" , \"code\" : \"BAG1KG\" } ] , \"steady_s\" : 9 , "
                         "\"auto\" : true }\r\n",
                         &cfg));
  TEST_ASSERT_TRUE(cfg.auto_on);
  TEST_ASSERT_EQUAL(9, cfg.steady_s);
  TEST_ASSERT_EQUAL(1, cfg.count);
  expect_size(cfg.sizes[0], "BAG1KG", "", 1000, 980, 1050);
  TEST_ASSERT_FALSE(cfg.has_packer);
  TEST_ASSERT_EQUAL_UINT32(9000, wsoft_packing_steady_ms(cfg));
  // Sizes with auto off: kept, but not auto pack mode.
  TEST_ASSERT_TRUE(parse("{\"auto\":false,\"steady_s\":1,\"sizes\":[" BAG1 "],\"packer\":" THANDI "}", &cfg));
  TEST_ASSERT_EQUAL(1, cfg.count);
  TEST_ASSERT_EQUAL(1, cfg.steady_s);
  TEST_ASSERT_TRUE(cfg.has_packer);
  TEST_ASSERT_FALSE(wsoft_packing_active(cfg));
}

void test_parse_edges_that_are_allowed() {
  WsoftPackingConfig cfg;
  // One gram apart is not touching; the smallest low and the largest high are allowed.
  TEST_ASSERT_TRUE(parse(HEAD "\"sizes\":[{\"code\":\"A\",\"name\":\"a\",\"target_g\":1,\"low_g\":1,\"high_g\":1050},"
                              "{\"code\":\"B\",\"name\":\"b\",\"target_g\":1051,\"low_g\":1051,\"high_g\":1100},"
                              "{\"code\":\"C\",\"name\":\"c\",\"target_g\":99999999,\"low_g\":99999000,"
                              "\"high_g\":99999999}],\"packer\":{\"code\":\"a.b_c-9\",\"name\":\"T\"}}",
                         &cfg));
  TEST_ASSERT_EQUAL(3, cfg.count);
  TEST_ASSERT_EQUAL(1, cfg.sizes[0].low_g);
  TEST_ASSERT_EQUAL(99999999, cfg.sizes[2].high_g);
  TEST_ASSERT_EQUAL_STRING("a.b_c-9", cfg.packer_code);
  // A 32-character code fits, for a size and for the packer.
  TEST_ASSERT_TRUE(parse(HEAD "\"sizes\":[{\"code\":\"12345678901234567890123456789012\",\"name\":\"\","
                              "\"target_g\":2,\"low_g\":1,\"high_g\":3}],"
                              "\"packer\":{\"code\":\"12345678901234567890123456789012\",\"name\":\"T\"}}",
                         &cfg));
  TEST_ASSERT_EQUAL(32, (int)strlen(cfg.sizes[0].code));
  TEST_ASSERT_EQUAL(32, (int)strlen(cfg.packer_code));
}

void test_at_most_8_sizes() {
  char body[2048];
  size_t n = (size_t)snprintf(body, sizeof body, HEAD "\"sizes\":[");
  for (int i = 0; i < 9; i++) {
    int target = (i + 1) * 1000;
    n += (size_t)snprintf(body + n, sizeof body - n,
                          "%s{\"code\":\"S%d\",\"name\":\"size %d\",\"target_g\":%d,\"low_g\":%d,\"high_g\":%d}",
                          i ? "," : "", i, i, target, target - 100, target + 100);
    if (i == 7) {
      char eight[sizeof body + 32];
      snprintf(eight, sizeof eight, "%s],\"packer\":null}", body);
      WsoftPackingConfig cfg;
      TEST_ASSERT_TRUE(parse(eight, &cfg));
      TEST_ASSERT_EQUAL(8, cfg.count);
      expect_size(cfg.sizes[7], "S7", "size 7", 8000, 7900, 8100);
    }
  }
  snprintf(body + n, sizeof body - n, "],\"packer\":null}");
  WsoftPackingConfig cfg;
  TEST_ASSERT_FALSE(parse(body, &cfg));
}

void test_long_names_are_cut_not_refused() {
  WsoftPackingConfig cfg;
  TEST_ASSERT_TRUE(parse(HEAD "\"sizes\":[{\"code\":\"X\",\"name\":\"Yellow maize grade one sixty kilo bag\","
                              "\"target_g\":2,\"low_g\":1,\"high_g\":3}],"
                              "\"packer\":{\"code\":\"P001\",\"name\":\"Thandi Nomvula Mokoena-Dlamini of the "
                              "Tuesday night shift\"}}",
                         &cfg));
  TEST_ASSERT_EQUAL(WSOFT_HILO_NAME_MAX, (int)strlen(cfg.sizes[0].name));
  TEST_ASSERT_EQUAL('~', cfg.sizes[0].name[WSOFT_HILO_NAME_MAX - 1]);
  TEST_ASSERT_EQUAL(WSOFT_PACKER_NAME_MAX, (int)strlen(cfg.packer_name));
  TEST_ASSERT_EQUAL('~', cfg.packer_name[WSOFT_PACKER_NAME_MAX - 1]);
  TEST_ASSERT_EQUAL(0, strncmp(cfg.packer_name, "Thandi Nomvula Mokoena-Dlamini", 30));
  // Exactly 48 fits whole.
  TEST_ASSERT_TRUE(parse(HEAD "\"sizes\":[],\"packer\":{\"code\":\"P001\",\"name\":"
                              "\"123456789012345678901234567890123456789012345678\"}}",
                         &cfg));
  TEST_ASSERT_EQUAL_STRING("123456789012345678901234567890123456789012345678", cfg.packer_name);
}

static const WsoftWeighingMeta META = {"6CC8404560F4", "rs485", "wsoft-s3-headless", false};

static TradeWeight a_weighing() {
  TradeWeight w;
  w.valid = true;
  w.seq = 7;
  w.value = 1002;
  w.decimals = 3;
  w.unit = 1;
  w.at = 1796126400;
  return w;
}

// The Hub allows any character in a packer name. The assigned packer's name goes into every
// weighing saved in auto pack mode, and wsoft_weighing_json refuses ", \ and control characters
// (a weighing it refuses is lost), so the parser replaces them.
void test_packer_name_is_made_safe_for_the_weighing() {
  WsoftPackingConfig cfg;
  TEST_ASSERT_TRUE(parse(HEAD "\"sizes\":[],\"packer\":{\"code\":\"P001\",\"name\":\"Thandi \\\"T\\\" M\\\\N\\tX\\u0001\"}}",
                         &cfg));
  TEST_ASSERT_EQUAL_STRING("Thandi 'T' M/N X ", cfg.packer_name);
  TEST_ASSERT_TRUE(wsoft_packing_valid(cfg));
  WsoftWeighingMeta meta = META;
  meta.packer_id = cfg.packer_code;
  meta.packer_name = cfg.packer_name;
  char out[1024];
  TEST_ASSERT_TRUE(wsoft_weighing_json(a_weighing(), meta, out, sizeof out));
  TEST_ASSERT_TRUE(strstr(out, ",\"packer_id\":\"P001\",\"packer_name\":\"Thandi 'T' M/N X \"}") != nullptr);
}

// A name that is not plain ASCII (raw UTF-8 from JSON.stringify, or a \u escape, which the reader
// keeps as 0x7f) is kept and still gives a weighing.
void test_packer_name_with_bytes_above_0x7e_still_gives_a_weighing() {
  WsoftPackingConfig cfg;
  TEST_ASSERT_TRUE(parse(HEAD "\"sizes\":[],\"packer\":{\"code\":\"P001\",\"name\":\"Zo\xC3\xAB"
                              " M\\u00fcller\"}}",
                         &cfg));
  TEST_ASSERT_EQUAL_STRING("Zo\xC3\xAB M\x7Fller", cfg.packer_name);
  TEST_ASSERT_TRUE(wsoft_packing_valid(cfg));
  WsoftWeighingMeta meta = META;
  meta.packer_id = cfg.packer_code;
  meta.packer_name = cfg.packer_name;
  char out[1024];
  TEST_ASSERT_TRUE(wsoft_weighing_json(a_weighing(), meta, out, sizeof out));
  TEST_ASSERT_TRUE(strstr(out, ",\"packer_name\":\"Zo\xC3\xAB M\x7Fller\"}") != nullptr);
}

// Valid UTF-8 (no check for overlong forms; enough to see a character cut in half).
static bool utf8_ok(const char *s) {
  const unsigned char *p = (const unsigned char *)s;
  while (*p) {
    int more = *p < 0x80 ? 0 : (*p & 0xE0) == 0xC0 ? 1 : (*p & 0xF0) == 0xE0 ? 2 : (*p & 0xF8) == 0xF0 ? 3 : -1;
    if (more < 0) return false;
    p++;
    for (int i = 0; i < more; i++, p++) {
      if ((*p & 0xC0) != 0x80) return false;  // also stops at the end of the text
    }
  }
  return true;
}

// The reader keeps at most cap - 1 bytes of a string. A cut string ends in '~', put where the last
// character that reached the end of the room started, whole or not: never half a character.
void test_a_cut_never_splits_a_utf8_character() {
  struct Case {
    const char *json;
    size_t cap;
    const char *kept;
  };
  const Case cases[] = {
      {"\"abcdef\"", 4, "ab~"},                                  // plain ASCII: as before
      {"\"ab\xC3\xA9xyz\"", 6, "ab\xC3\xA9~"},                   // e-acute whole, then the '~'
      {"\"ab\xC3\xA9xyz\"", 5, "ab~"},                           // e-acute at the end of the room
      {"\"ab\xC3\xA9xyz\"", 4, "ab~"},                           // e-acute cut after its first byte
      {"\"a\xE2\x82\xAC\xE2\x82\xAC\"", 7, "a\xE2\x82\xAC~"},  // euro: 2nd cut after 2 bytes
      {"\"a\xE2\x82\xAC\xE2\x82\xAC\"", 6, "a\xE2\x82\xAC~"},  // 2nd cut after 1 byte
      {"\"a\xE2\x82\xAC\xE2\x82\xAC\"", 5, "a~"},              // 1st whole at the end of the room
      {"\"a\xF0\x9F\x98\x80" "b\"", 6, "a~"},                   // a 4-byte character
      {"\"\xE2\x82\xAC\xE2\x82\xAC\"", 3, "~"},                 // nothing whole fits
      {"\"a\xC3\xA9\"", 4, "a\xC3\xA9"},                         // fits exactly: not cut
  };
  for (const Case &c : cases) {
    char out[16];
    memset(out, 'X', sizeof out);
    WsoftJsonReader r{c.json, c.json + strlen(c.json)};
    TEST_ASSERT_TRUE(r.string(out, c.cap));
    TEST_ASSERT_EQUAL_STRING(c.kept, out);
    TEST_ASSERT_TRUE(utf8_ok(out));
    TEST_ASSERT_TRUE(r.p == r.end);  // the whole string was read, whatever was kept
  }
}

// A long packer name in raw UTF-8 (JSON.stringify sends e-acute as 2 bytes, the euro sign as 3) is
// cut to 48 bytes and stays valid UTF-8, so the weighings it goes into stay valid JSON text.
void test_a_long_packer_name_is_cut_on_a_whole_character() {
  struct Case {
    const char *piece;
    int times;
    const char *lead;
    size_t kept_bytes;
  };
  const Case cases[] = {
      {"\xC3\xA9", 30, "", 47},       // 60 bytes: 23 whole e-acutes and the '~'
      {"\xE2\x82\xAC", 20, "", 46},   // 60 bytes: 15 euros and the '~'
      {"\xE2\x82\xAC", 20, "a", 47},  // 61 bytes: the 16th euro cut in half goes
  };
  for (const Case &c : cases) {
    char name[128] = "";
    strcat(name, c.lead);
    for (int i = 0; i < c.times; i++) strcat(name, c.piece);
    char body[256];
    snprintf(body, sizeof body, HEAD "\"sizes\":[],\"packer\":{\"code\":\"P001\",\"name\":\"%s\"}}", name);
    WsoftPackingConfig cfg;
    TEST_ASSERT_TRUE(parse(body, &cfg));
    TEST_ASSERT_EQUAL((int)c.kept_bytes, (int)strlen(cfg.packer_name));
    TEST_ASSERT_EQUAL('~', cfg.packer_name[c.kept_bytes - 1]);
    TEST_ASSERT_EQUAL(0, strncmp(cfg.packer_name, name, c.kept_bytes - 1));
    TEST_ASSERT_TRUE(utf8_ok(cfg.packer_name));
    TEST_ASSERT_TRUE(wsoft_packing_valid(cfg));
    WsoftWeighingMeta meta = META;
    meta.packer_id = cfg.packer_code;
    meta.packer_name = cfg.packer_name;
    char out[1024];
    TEST_ASSERT_TRUE(wsoft_weighing_json(a_weighing(), meta, out, sizeof out));
    TEST_ASSERT_TRUE(utf8_ok(out));
  }
}

// Pack sizes in flash are used only with the pairing that fetched them (packing_bind_pairing at
// boot), so a board moved to another Hub, or left with none, never starts with the old Hub's sizes.
void test_stored_sizes_belong_to_their_pairing() {
  TEST_ASSERT_TRUE(wsoft_packing_same_pairing("k-packing-fixture", KEY_ID));
  TEST_ASSERT_FALSE(wsoft_packing_same_pairing("k-old-hub", KEY_ID));  // paired again, another key
  TEST_ASSERT_FALSE(wsoft_packing_same_pairing(KEY_ID, ""));           // not paired any more
  TEST_ASSERT_FALSE(wsoft_packing_same_pairing("", KEY_ID));           // a copy stored with no key id
  TEST_ASSERT_FALSE(wsoft_packing_same_pairing("", ""));
  TEST_ASSERT_FALSE(wsoft_packing_same_pairing(nullptr, KEY_ID));
  TEST_ASSERT_FALSE(wsoft_packing_same_pairing(KEY_ID, nullptr));
  TEST_ASSERT_FALSE(wsoft_packing_same_pairing("K-PACKING-FIXTURE", KEY_ID));  // exact, not a code
}

// The boot's choice for what flash holds (fresh-eyes check, round 3): a cleared namespace is
// nothing (no clear, no log at every start), and only a whole copy saved for this pairing is used
// (round 4: one key, so a write that fails or is cut short leaves the last whole copy).
void test_boot_uses_only_a_whole_copy_saved_for_this_pairing() {
  // No copy: never written, or cleared (the namespace stays, empty).
  TEST_ASSERT_EQUAL(WSOFT_PACKING_BOOT_NOTHING, wsoft_packing_boot(false, false, "", KEY_ID));
  TEST_ASSERT_EQUAL(WSOFT_PACKING_BOOT_NOTHING, wsoft_packing_boot(false, false, "", ""));
  TEST_ASSERT_EQUAL(WSOFT_PACKING_BOOT_NOTHING, wsoft_packing_boot(false, true, KEY_ID, KEY_ID));
  // A whole copy for this pairing: used.
  TEST_ASSERT_EQUAL(WSOFT_PACKING_BOOT_USE, wsoft_packing_boot(true, true, KEY_ID, KEY_ID));
  // Another pairing, not paired now, or a copy with no key id: cleared.
  TEST_ASSERT_EQUAL(WSOFT_PACKING_BOOT_CLEAR, wsoft_packing_boot(true, true, "k-old-hub", KEY_ID));
  TEST_ASSERT_EQUAL(WSOFT_PACKING_BOOT_CLEAR, wsoft_packing_boot(true, true, KEY_ID, ""));
  TEST_ASSERT_EQUAL(WSOFT_PACKING_BOOT_CLEAR, wsoft_packing_boot(true, true, "", KEY_ID));
  TEST_ASSERT_EQUAL(WSOFT_PACKING_BOOT_CLEAR, wsoft_packing_boot(true, true, KEY_ID, nullptr));
  // Not whole (another build's version or size, a broken copy): cleared, even with a matching key id.
  TEST_ASSERT_EQUAL(WSOFT_PACKING_BOOT_CLEAR, wsoft_packing_boot(true, false, KEY_ID, KEY_ID));
  TEST_ASSERT_EQUAL(WSOFT_PACKING_BOOT_CLEAR, wsoft_packing_boot(true, false, "", ""));
}

void test_parse_is_strict_and_leaves_the_old_config_alone() {
  const char *bad[] = {
      "",
      "   ",
      "{}",
      "null",
      "[]",
      "{\"steady_s\":3,\"sizes\":[],\"packer\":null}",                         // auto missing
      "{\"auto\":true,\"sizes\":[],\"packer\":null}",                          // steady_s missing
      "{\"auto\":true,\"steady_s\":3,\"packer\":null}",                        // sizes missing
      "{\"auto\":true,\"steady_s\":3,\"sizes\":[]}",                           // packer missing
      "{\"auto\":true,\"steady_s\":3,\"sizes\":[],\"packer\":null,\"extra\":1}",  // unknown key
      "{\"Auto\":true,\"steady_s\":3,\"sizes\":[],\"packer\":null}",           // keys are exact
      "{\"current\":null}",                                                    // a Hi-Lo request
      "{\"auto\":true,\"steady_s\":3,\"sizes\":[],\"packer\":null,\"auto\":false}",  // twice
      "{\"auto\":true,\"steady_s\":3,\"sizes\":[],\"packer\":null} x",         // trailing text
      "{\"auto\":true,\"steady_s\":3,\"sizes\":[],\"packer\":null}{}",
      "{\"auto\":true,\"steady_s\":3,\"sizes\":[],\"packer\":null,}",
      "{\"auto\":true,\"steady_s\":3,\"sizes\":[],\"packer\":null",            // not closed
      // auto and steady_s types and range
      "{\"auto\":1,\"steady_s\":3,\"sizes\":[],\"packer\":null}",
      "{\"auto\":\"true\",\"steady_s\":3,\"sizes\":[],\"packer\":null}",
      "{\"auto\":null,\"steady_s\":3,\"sizes\":[],\"packer\":null}",
      HEAD "\"sizes\":[],\"packer\":null,\"steady_s\":3}",  // steady_s twice
      "{\"auto\":true,\"steady_s\":\"3\",\"sizes\":[],\"packer\":null}",
      "{\"auto\":true,\"steady_s\":3.0,\"sizes\":[],\"packer\":null}",
      "{\"auto\":true,\"steady_s\":3e0,\"sizes\":[],\"packer\":null}",
      "{\"auto\":true,\"steady_s\":-3,\"sizes\":[],\"packer\":null}",
      "{\"auto\":true,\"steady_s\":03,\"sizes\":[],\"packer\":null}",
      "{\"auto\":true,\"steady_s\":true,\"sizes\":[],\"packer\":null}",
      "{\"auto\":true,\"steady_s\":null,\"sizes\":[],\"packer\":null}",
      "{\"auto\":true,\"steady_s\":0,\"sizes\":[],\"packer\":null}",
      "{\"auto\":true,\"steady_s\":10,\"sizes\":[],\"packer\":null}",
      "{\"auto\":true,\"steady_s\":300,\"sizes\":[],\"packer\":null}",
      // sizes: types
      HEAD "\"sizes\":{},\"packer\":null}",
      HEAD "\"sizes\":null,\"packer\":null}",
      HEAD "\"sizes\":\"BAG1KG\",\"packer\":null}",
      HEAD "\"sizes\":[1],\"packer\":null}",
      HEAD "\"sizes\":[null],\"packer\":null}",
      HEAD "\"sizes\":[" BAG1 ",],\"packer\":null}",
      HEAD "\"sizes\":[" BAG1 "," BAG3 ",\"packer\":null}",  // array not closed
      // sizes: one code twice, in any case
      HEAD "\"sizes\":[" BAG1 ",{\"code\":\"BAG1KG\",\"name\":\"\",\"target_g\":5000,\"low_g\":4950,"
           "\"high_g\":5150}],\"packer\":null}",
      HEAD "\"sizes\":[" BAG1 ",{\"code\":\"bag1kg\",\"name\":\"\",\"target_g\":5000,\"low_g\":4950,"
           "\"high_g\":5150}],\"packer\":null}",
      // sizes: ranges that overlap or touch (limits count)
      HEAD "\"sizes\":[" BAG1 ",{\"code\":\"X\",\"name\":\"\",\"target_g\":1050,\"low_g\":1000,"
           "\"high_g\":1100}],\"packer\":null}",
      HEAD "\"sizes\":[" BAG1 ",{\"code\":\"X\",\"name\":\"\",\"target_g\":1075,\"low_g\":1050,"
           "\"high_g\":1100}],\"packer\":null}",  // X.low == BAG1.high
      HEAD "\"sizes\":[{\"code\":\"X\",\"name\":\"\",\"target_g\":950,\"low_g\":900,\"high_g\":980}," BAG1
           "],\"packer\":null}",  // X.high == BAG1.low
      HEAD "\"sizes\":[{\"code\":\"X\",\"name\":\"\",\"target_g\":1500,\"low_g\":900,\"high_g\":2000}," BAG1
           "],\"packer\":null}",  // BAG1 inside X
      HEAD "\"sizes\":[" BAG1 ",{\"code\":\"X\",\"name\":\"\",\"target_g\":1000,\"low_g\":980,"
           "\"high_g\":1050}],\"packer\":null}",  // the same range
      HEAD "\"sizes\":[" BAG1 "," BAG3 "," BAG5 ",{\"code\":\"X\",\"name\":\"\",\"target_g\":3100,"
           "\"low_g\":3100,\"high_g\":3200}],\"packer\":null}",  // only the last pair touches
      // sizes: limits
      HEAD "\"sizes\":[{\"code\":\"Z\",\"name\":\"\",\"target_g\":1000,\"low_g\":0,\"high_g\":1050}],"
           "\"packer\":null}",  // low 0
      HEAD "\"sizes\":[{\"code\":\"Z\",\"name\":\"\",\"target_g\":0,\"low_g\":0,\"high_g\":0}],\"packer\":null}",
      HEAD "\"sizes\":[{\"code\":\"Z\",\"name\":\"\",\"target_g\":99999999,\"low_g\":99999000,"
           "\"high_g\":100000000}],\"packer\":null}",  // high over 99999999
      HEAD "\"sizes\":[{\"code\":\"Z\",\"name\":\"\",\"target_g\":970,\"low_g\":980,\"high_g\":1050}],"
           "\"packer\":null}",  // target under low
      HEAD "\"sizes\":[{\"code\":\"Z\",\"name\":\"\",\"target_g\":1060,\"low_g\":980,\"high_g\":1050}],"
           "\"packer\":null}",  // target over high
      HEAD "\"sizes\":[{\"code\":\"Z\",\"name\":\"\",\"target_g\":1000.5,\"low_g\":980,\"high_g\":1050}],"
           "\"packer\":null}",
      HEAD "\"sizes\":[{\"code\":\"Z\",\"name\":\"\",\"target_g\":1000,\"low_g\":-980,\"high_g\":1050}],"
           "\"packer\":null}",
      HEAD "\"sizes\":[{\"code\":\"Z\",\"name\":\"\",\"target_g\":1000,\"low_g\":980,\"high_g\":1000000001}],"
           "\"packer\":null}",
      // sizes: the Hi-Lo product rules
      HEAD "\"sizes\":[{\"code\":\"Z\",\"name\":\"\",\"target_g\":1000,\"low_g\":980}],\"packer\":null}",
      HEAD "\"sizes\":[{\"code\":\"Z\",\"name\":\"\",\"target_g\":1000,\"low_g\":980,\"high_g\":1050,"
           "\"spare\":1}],\"packer\":null}",
      HEAD "\"sizes\":[{\"code\":\"Z\",\"name\":\"\",\"target_g\":1000,\"low_g\":980,\"high_g\":1050,"
           "\"low_g\":980}],\"packer\":null}",
      HEAD "\"sizes\":[{\"code\":\"BAG 1KG\",\"name\":\"\",\"target_g\":1000,\"low_g\":980,\"high_g\":1050}],"
           "\"packer\":null}",
      HEAD "\"sizes\":[{\"code\":\"\",\"name\":\"\",\"target_g\":1000,\"low_g\":980,\"high_g\":1050}],"
           "\"packer\":null}",
      HEAD "\"sizes\":[{\"code\":\"123456789012345678901234567890123\",\"name\":\"\",\"target_g\":1000,"
           "\"low_g\":980,\"high_g\":1050}],\"packer\":null}",
      HEAD "\"sizes\":[{\"code\":\"P.1\",\"name\":\"\",\"target_g\":1000,\"low_g\":980,\"high_g\":1050}],"
           "\"packer\":null}",  // a dot is a packer code character, not a product code one
      HEAD "\"sizes\":[{\"code\":\"Z\",\"name\":null,\"target_g\":1000,\"low_g\":980,\"high_g\":1050}],"
           "\"packer\":null}",
      // packer
      HEAD "\"sizes\":[],\"packer\":true}",
      HEAD "\"sizes\":[],\"packer\":\"P001\"}",
      HEAD "\"sizes\":[],\"packer\":[]}",
      HEAD "\"sizes\":[],\"packer\":{}}",
      HEAD "\"sizes\":[],\"packer\":0}",
      HEAD "\"sizes\":[],\"packer\":nul}",
      HEAD "\"sizes\":[],\"packer\":{\"code\":\"P 001\",\"name\":\"Thandi\"}}",
      HEAD "\"sizes\":[],\"packer\":{\"code\":\"\",\"name\":\"Thandi\"}}",
      HEAD "\"sizes\":[],\"packer\":{\"code\":\"123456789012345678901234567890123\",\"name\":\"Thandi\"}}",
      HEAD "\"sizes\":[],\"packer\":{\"code\":\"P\\\"1\",\"name\":\"Thandi\"}}",
      HEAD "\"sizes\":[],\"packer\":{\"code\":\"P/1\",\"name\":\"Thandi\"}}",
      HEAD "\"sizes\":[],\"packer\":{\"code\":\"P001\",\"name\":\"Thandi\",\"id\":\"p-1\"}}",
      HEAD "\"sizes\":[],\"packer\":{\"code\":\"P001\"}}",
      HEAD "\"sizes\":[],\"packer\":{\"name\":\"Thandi\"}}",
      HEAD "\"sizes\":[],\"packer\":{\"code\":\"P001\",\"name\":\"\"}}",
      HEAD "\"sizes\":[],\"packer\":{\"code\":\"P001\",\"code\":\"P002\",\"name\":\"Thandi\"}}",
      HEAD "\"sizes\":[],\"packer\":{\"code\":\"P001\",\"name\":5}}",
      HEAD "\"sizes\":[],\"packer\":{\"code\":\"P001\",\"name\":null}}",
      HEAD "\"sizes\":[],\"packer\":{\"code\":\"P001\",\"name\":\"Tha\\u0000ndi\"}}",
      HEAD "\"sizes\":[],\"packer\":{\"code\":\"P001\",\"name\":\"Thandi}}",
  };
  WsoftPackingConfig cfg = fixture_config();
  unsigned char before[sizeof(WsoftPackingConfig)];
  memcpy(before, &cfg, sizeof before);
  for (size_t i = 0; i < sizeof bad / sizeof bad[0]; i++) {
    if (parse(bad[i], &cfg)) {
      printf("  accepted: %s\n", bad[i]);
      TEST_ASSERT_TRUE(false);
    }
    if (memcmp(before, &cfg, sizeof before) != 0) {  // not one byte of the old config changed
      printf("  changed the config: %s\n", bad[i]);
      TEST_ASSERT_TRUE(false);
    }
  }
  // The good twin of that list still parses (so each refusal above is for its own reason).
  TEST_ASSERT_TRUE(parse(HEAD "\"sizes\":[" BAG1 "," BAG3 "," BAG5 "],\"packer\":" THANDI "}", &cfg));
  TEST_ASSERT_TRUE(wsoft_packing_same(cfg, fixture_config()));
}

// ---------- the pick ----------

static void expect_pick(const WsoftPackingConfig &cfg, int32_t net, int decimals, int unit, size_t index,
                        WsoftHiloState state) {
  char what[80];
  snprintf(what, sizeof what, "net=%ld decimals=%d unit=%d", (long)net, decimals, unit);
  size_t got_index = 99;
  WsoftHiloState got_state = WSOFT_HILO_NONE;
  TEST_ASSERT_TRUE_MESSAGE(wsoft_packing_pick(cfg, net, decimals, unit, &got_index, &got_state), what);
  TEST_ASSERT_EQUAL_MESSAGE((int)index, (int)got_index, what);
  TEST_ASSERT_EQUAL_MESSAGE(state, got_state, what);
}

// The five edges of every size in a reading where one digit is step_g grams: one step under
// low, low, target, high and one step over high.
static void expect_edges(const WsoftPackingConfig &cfg, int decimals, int unit, int32_t step_g) {
  for (size_t i = 0; i < cfg.count; i++) {
    const WsoftHiloProduct &p = cfg.sizes[i];
    TEST_ASSERT_EQUAL(0, p.low_g % step_g);  // the test's own premise
    TEST_ASSERT_EQUAL(0, p.target_g % step_g);
    TEST_ASSERT_EQUAL(0, p.high_g % step_g);
    expect_pick(cfg, p.low_g / step_g - 1, decimals, unit, i, WSOFT_HILO_LOW);
    expect_pick(cfg, p.low_g / step_g, decimals, unit, i, WSOFT_HILO_PASS);
    expect_pick(cfg, p.target_g / step_g, decimals, unit, i, WSOFT_HILO_PASS);
    expect_pick(cfg, p.high_g / step_g, decimals, unit, i, WSOFT_HILO_PASS);
    expect_pick(cfg, p.high_g / step_g + 1, decimals, unit, i, WSOFT_HILO_HIGH);
  }
}

void test_pick_at_every_edge_kg_with_3_decimals() {
  WsoftPackingConfig cfg = fixture_config();
  expect_pick(cfg, 979, 3, 1, 0, WSOFT_HILO_LOW);  // 0.979 kg
  expect_pick(cfg, 980, 3, 1, 0, WSOFT_HILO_PASS);
  expect_pick(cfg, 1000, 3, 1, 0, WSOFT_HILO_PASS);
  expect_pick(cfg, 1050, 3, 1, 0, WSOFT_HILO_PASS);
  expect_pick(cfg, 1051, 3, 1, 0, WSOFT_HILO_HIGH);
  expect_edges(cfg, 3, 1, 1);
}

void test_pick_at_every_edge_kg_with_2_decimals() {
  WsoftPackingConfig cfg = fixture_config();
  expect_pick(cfg, 97, 2, 1, 0, WSOFT_HILO_LOW);  // 0.97 kg
  expect_pick(cfg, 98, 2, 1, 0, WSOFT_HILO_PASS);
  expect_pick(cfg, 105, 2, 1, 0, WSOFT_HILO_PASS);
  expect_pick(cfg, 106, 2, 1, 0, WSOFT_HILO_HIGH);  // 1.06 kg
  expect_edges(cfg, 2, 1, 10);
}

void test_pick_at_every_edge_grams() {
  WsoftPackingConfig cfg = fixture_config();
  expect_pick(cfg, 2969, 0, 3, 1, WSOFT_HILO_LOW);
  expect_pick(cfg, 2970, 0, 3, 1, WSOFT_HILO_PASS);
  expect_pick(cfg, 3100, 0, 3, 1, WSOFT_HILO_PASS);
  expect_pick(cfg, 3101, 0, 3, 1, WSOFT_HILO_HIGH);
  expect_edges(cfg, 0, 3, 1);
  // Tenths of a gram: exact, never rounded to the gram (979.9 g is under 980 g).
  expect_pick(cfg, 9799, 1, 3, 0, WSOFT_HILO_LOW);
  expect_pick(cfg, 9800, 1, 3, 0, WSOFT_HILO_PASS);
  expect_pick(cfg, 10500, 1, 3, 0, WSOFT_HILO_PASS);
  expect_pick(cfg, 10501, 1, 3, 0, WSOFT_HILO_HIGH);
}

void test_pick_at_every_edge_tonnes() {
  WsoftPackingConfig big;
  TEST_ASSERT_TRUE(parse(HEAD "\"sizes\":[{\"code\":\"T1\",\"name\":\"1 t bag\",\"target_g\":1000000,"
                              "\"low_g\":990000,\"high_g\":1020000},{\"code\":\"T2\",\"name\":\"2 t bag\","
                              "\"target_g\":2000000,\"low_g\":1980000,\"high_g\":2040000}],\"packer\":null}",
                         &big));
  expect_pick(big, 989, 3, 2, 0, WSOFT_HILO_LOW);  // 0.989 t
  expect_pick(big, 990, 3, 2, 0, WSOFT_HILO_PASS);
  expect_pick(big, 1000, 3, 2, 0, WSOFT_HILO_PASS);
  expect_pick(big, 1020, 3, 2, 0, WSOFT_HILO_PASS);
  expect_pick(big, 1021, 3, 2, 0, WSOFT_HILO_HIGH);
  expect_pick(big, 1979, 3, 2, 1, WSOFT_HILO_LOW);
  expect_pick(big, 2041, 3, 2, 1, WSOFT_HILO_HIGH);
  expect_edges(big, 3, 2, 1000);  // tonnes, kg steps
  expect_edges(big, 2, 2, 10000);  // tonnes, 10 kg steps
  expect_edges(big, 0, 1, 1000);  // the same bags in whole kg
  // The small bags in tonnes with 6 decimals (gram steps), and the largest size there is.
  expect_edges(fixture_config(), 6, 2, 1);
  WsoftPackingConfig top;
  TEST_ASSERT_TRUE(parse(HEAD "\"sizes\":[{\"code\":\"TOP\",\"name\":\"\",\"target_g\":99999999,"
                              "\"low_g\":99999000,\"high_g\":99999999}],\"packer\":null}",
                         &top));
  expect_pick(top, 99999999, 6, 2, 0, WSOFT_HILO_PASS);  // 99.999999 t
  expect_pick(top, 100000000, 6, 2, 0, WSOFT_HILO_HIGH);
  expect_pick(top, 99999998, 0, 3, 0, WSOFT_HILO_PASS);
}

// Between sizes the nearest target decides LOW or HIGH, exactly; a tie goes to the earlier size.
void test_pick_in_a_gap_takes_the_nearest_target() {
  WsoftPackingConfig cfg = fixture_config();
  expect_pick(cfg, 1999, 3, 1, 0, WSOFT_HILO_HIGH);  // 999 g over 1 kg, 1001 g under 3 kg
  expect_pick(cfg, 2000, 3, 1, 0, WSOFT_HILO_HIGH);  // a tie: the earlier size
  expect_pick(cfg, 2001, 3, 1, 1, WSOFT_HILO_LOW);
  expect_pick(cfg, 4000, 3, 1, 1, WSOFT_HILO_HIGH);  // a tie between 3 kg and 5 kg
  expect_pick(cfg, 4001, 3, 1, 2, WSOFT_HILO_LOW);
  expect_pick(cfg, 500, 3, 1, 0, WSOFT_HILO_LOW);  // under every size
  expect_pick(cfg, 9000, 3, 1, 2, WSOFT_HILO_HIGH);  // over every size
  expect_pick(cfg, 0, 3, 1, 0, WSOFT_HILO_LOW);  // an empty scale is LOW, as with Hi-Lo
  expect_pick(cfg, -100, 3, 1, 0, WSOFT_HILO_LOW);
  // Exact, not rounded to the gram: 2000.1 g is nearer 3 kg.
  expect_pick(cfg, 19999, 4, 1, 0, WSOFT_HILO_HIGH);
  expect_pick(cfg, 20000, 4, 1, 0, WSOFT_HILO_HIGH);
  expect_pick(cfg, 20001, 4, 1, 1, WSOFT_HILO_LOW);
}

// The index is the Hub's order, and so is "earlier" for a tie.
void test_pick_follows_the_hub_order() {
  WsoftPackingConfig cfg;
  TEST_ASSERT_TRUE(parse(HEAD "\"sizes\":[" BAG5 "," BAG1 "," BAG3 "],\"packer\":null}", &cfg));
  expect_pick(cfg, 5000, 3, 1, 0, WSOFT_HILO_PASS);
  expect_pick(cfg, 1000, 3, 1, 1, WSOFT_HILO_PASS);
  expect_pick(cfg, 3000, 3, 1, 2, WSOFT_HILO_PASS);
  expect_pick(cfg, 2000, 3, 1, 1, WSOFT_HILO_HIGH);  // a tie: 1 kg is listed before 3 kg
  expect_pick(cfg, 4000, 3, 1, 0, WSOFT_HILO_LOW);   // a tie: 5 kg is listed before 3 kg
}

void test_pick_is_off_when_not_active_or_the_unit_is_unknown() {
  WsoftPackingConfig cfg;  // cleared: off
  size_t index = 77;
  WsoftHiloState state = WSOFT_HILO_PASS;
  TEST_ASSERT_FALSE(wsoft_packing_pick(cfg, 1000, 3, 1, &index, &state));
  TEST_ASSERT_EQUAL(WSOFT_HILO_NONE, state);
  TEST_ASSERT_EQUAL(77, (int)index);  // left alone
  cfg = fixture_config();
  cfg.auto_on = false;  // sizes but auto off
  state = WSOFT_HILO_PASS;
  TEST_ASSERT_FALSE(wsoft_packing_pick(cfg, 1000, 3, 1, &index, &state));
  TEST_ASSERT_EQUAL(WSOFT_HILO_NONE, state);
  cfg = fixture_config();
  cfg.count = 0;  // auto on but no sizes
  TEST_ASSERT_FALSE(wsoft_packing_pick(cfg, 1000, 3, 1, &index, &state));
  cfg = fixture_config();
  const int units[] = {0, 4, 9, -1};
  for (size_t i = 0; i < sizeof units / sizeof units[0]; i++) {
    state = WSOFT_HILO_PASS;
    TEST_ASSERT_FALSE(wsoft_packing_pick(cfg, 1000, 3, units[i], &index, &state));
    TEST_ASSERT_EQUAL(WSOFT_HILO_NONE, state);
  }
  TEST_ASSERT_FALSE(wsoft_packing_pick(cfg, 1000, -1, 1, &index, &state));
  TEST_ASSERT_FALSE(wsoft_packing_pick(cfg, 1000, 10, 1, &index, &state));
  TEST_ASSERT_EQUAL(77, (int)index);
  // Either out pointer may be null.
  TEST_ASSERT_TRUE(wsoft_packing_pick(cfg, 1000, 3, 1, nullptr, nullptr));
  TEST_ASSERT_TRUE(wsoft_packing_pick(cfg, 1000, 3, 1, &index, nullptr));
  TEST_ASSERT_EQUAL(0, (int)index);
  TEST_ASSERT_TRUE(wsoft_packing_pick(cfg, 3000, 3, 1, nullptr, &state));
  TEST_ASSERT_EQUAL(WSOFT_HILO_PASS, state);
}

// A count past 8 (a damaged copy) never reads past the array.
void test_pick_reads_at_most_8_sizes() {
  WsoftPackingConfig cfg = fixture_config();
  cfg.count = 200;
  size_t index = 99;
  WsoftHiloState state = WSOFT_HILO_NONE;
  TEST_ASSERT_TRUE(wsoft_packing_pick(cfg, 5000, 3, 1, &index, &state));
  TEST_ASSERT_TRUE(index < WSOFT_PACKING_MAX);
  TEST_ASSERT_TRUE(wsoft_packing_pick(cfg, 99999, 3, 1, &index, &state));
  TEST_ASSERT_TRUE(index < WSOFT_PACKING_MAX);
  TEST_ASSERT_FALSE(wsoft_packing_valid(cfg));
}

// ---------- the small helpers ----------

void test_steady_ms_and_active() {
  WsoftPackingConfig cfg;
  const uint8_t steady[] = {1, 3, 9, 0, 10, 255};
  const uint32_t ms[] = {1000, 3000, 9000, 1000, 9000, 9000};
  for (size_t i = 0; i < sizeof steady / sizeof steady[0]; i++) {
    cfg.steady_s = steady[i];
    TEST_ASSERT_EQUAL_UINT32(ms[i], wsoft_packing_steady_ms(cfg));
  }
  wsoft_packing_clear(&cfg);
  TEST_ASSERT_FALSE(wsoft_packing_active(cfg));
  cfg.auto_on = true;  // auto on, no sizes
  TEST_ASSERT_FALSE(wsoft_packing_active(cfg));
  cfg.count = 1;
  TEST_ASSERT_TRUE(wsoft_packing_active(cfg));
  cfg.auto_on = false;  // a size, auto off
  TEST_ASSERT_FALSE(wsoft_packing_active(cfg));
}

void test_clear_and_defaults_are_off() {
  WsoftPackingConfig fresh;
  TEST_ASSERT_FALSE(fresh.auto_on);
  TEST_ASSERT_EQUAL(WSOFT_PACKING_STEADY_DEFAULT_S, fresh.steady_s);
  TEST_ASSERT_EQUAL(3, fresh.steady_s);
  TEST_ASSERT_EQUAL(0, fresh.count);
  TEST_ASSERT_FALSE(fresh.has_packer);
  TEST_ASSERT_EQUAL_STRING("", fresh.packer_code);
  TEST_ASSERT_EQUAL_STRING("", fresh.packer_name);
  TEST_ASSERT_TRUE(wsoft_packing_valid(fresh));
  WsoftPackingConfig cfg = fixture_config();
  wsoft_packing_clear(&cfg);
  TEST_ASSERT_TRUE(wsoft_packing_same(cfg, fresh));
  TEST_ASSERT_EQUAL_STRING("", cfg.sizes[0].code);
  TEST_ASSERT_EQUAL_STRING("", cfg.packer_code);
  TEST_ASSERT_EQUAL_STRING("", cfg.packer_name);
  TEST_ASSERT_TRUE(wsoft_packing_valid(cfg));
  wsoft_packing_clear(nullptr);  // no crash
}

void test_same_compares_fields_not_bytes() {
  WsoftPackingConfig a = fixture_config();
  WsoftPackingConfig b = fixture_config();
  TEST_ASSERT_TRUE(wsoft_packing_same(a, b));
  b.sizes[0].name[10] = 'x';  // after the end of "1 kg bag": not part of the name
  b.packer_name[20] = 'x';
  b.sizes[5].low_g = 7;  // past count
  TEST_ASSERT_TRUE(wsoft_packing_same(a, b));
  b = fixture_config();
  b.auto_on = false;
  TEST_ASSERT_FALSE(wsoft_packing_same(a, b));
  b = fixture_config();
  b.steady_s = 4;
  TEST_ASSERT_FALSE(wsoft_packing_same(a, b));
  b = fixture_config();
  b.count = 2;
  TEST_ASSERT_FALSE(wsoft_packing_same(a, b));
  b = fixture_config();
  strcpy(b.sizes[2].code, "BAG6KG");
  TEST_ASSERT_FALSE(wsoft_packing_same(a, b));
  b = fixture_config();
  strcpy(b.sizes[1].name, "3 kg sack");
  TEST_ASSERT_FALSE(wsoft_packing_same(a, b));
  b = fixture_config();
  b.sizes[1].target_g++;
  TEST_ASSERT_FALSE(wsoft_packing_same(a, b));
  b = fixture_config();
  b.sizes[1].low_g++;
  TEST_ASSERT_FALSE(wsoft_packing_same(a, b));
  b = fixture_config();
  b.sizes[1].high_g++;
  TEST_ASSERT_FALSE(wsoft_packing_same(a, b));
  b = fixture_config();
  b.has_packer = false;
  TEST_ASSERT_FALSE(wsoft_packing_same(a, b));
  b = fixture_config();
  strcpy(b.packer_code, "P002");
  TEST_ASSERT_FALSE(wsoft_packing_same(a, b));
  b = fixture_config();
  strcpy(b.packer_name, "Koos");
  TEST_ASSERT_FALSE(wsoft_packing_same(a, b));
  // With no packer the packer fields are not compared.
  a.has_packer = false;
  b = a;
  strcpy(b.packer_code, "P002");
  TEST_ASSERT_TRUE(wsoft_packing_same(a, b));
}

// What the board checks before it uses a copy read back from flash.
void test_valid_checks_a_stored_copy() {
  WsoftPackingConfig good = fixture_config();
  TEST_ASSERT_TRUE(wsoft_packing_valid(good));
  // Stored as raw bytes and read back: the same, and still valid.
  unsigned char flash[sizeof(WsoftPackingConfig)];
  memcpy(flash, &good, sizeof flash);
  WsoftPackingConfig back;
  memcpy(&back, flash, sizeof back);
  TEST_ASSERT_TRUE(wsoft_packing_same(good, back));
  TEST_ASSERT_TRUE(wsoft_packing_valid(back));

  WsoftPackingConfig c = good;
  c.steady_s = 0;
  TEST_ASSERT_FALSE(wsoft_packing_valid(c));
  c = good;
  c.steady_s = 10;
  TEST_ASSERT_FALSE(wsoft_packing_valid(c));
  c = good;
  c.count = 9;
  TEST_ASSERT_FALSE(wsoft_packing_valid(c));
  c = good;
  strcpy(c.sizes[1].code, "BAG 3KG");
  TEST_ASSERT_FALSE(wsoft_packing_valid(c));
  c = good;
  c.sizes[1].code[0] = 0;
  TEST_ASSERT_FALSE(wsoft_packing_valid(c));
  c = good;
  strcpy(c.sizes[1].code, "bag1kg");  // the same code as size 0, in another case
  TEST_ASSERT_FALSE(wsoft_packing_valid(c));
  c = good;
  c.sizes[0].low_g = 0;
  TEST_ASSERT_FALSE(wsoft_packing_valid(c));
  c = good;
  c.sizes[2].high_g = WSOFT_PACKING_GRAMS_MAX + 1;
  TEST_ASSERT_FALSE(wsoft_packing_valid(c));
  c = good;
  c.sizes[0].target_g = 970;  // under low
  TEST_ASSERT_FALSE(wsoft_packing_valid(c));
  c = good;
  c.sizes[1].low_g = 1050;  // touches size 0
  TEST_ASSERT_FALSE(wsoft_packing_valid(c));
  c = good;
  memset(c.sizes[0].name, 'x', sizeof c.sizes[0].name);  // no end
  TEST_ASSERT_FALSE(wsoft_packing_valid(c));
  c = good;
  memset(c.sizes[2].code, 'A', sizeof c.sizes[2].code);
  TEST_ASSERT_FALSE(wsoft_packing_valid(c));
  c = good;
  strcpy(c.packer_code, "P 001");
  TEST_ASSERT_FALSE(wsoft_packing_valid(c));
  c = good;
  c.packer_name[0] = 0;
  TEST_ASSERT_FALSE(wsoft_packing_valid(c));
  c = good;
  strcpy(c.packer_name, "Thandi \"T\"");  // would make the weighing unsendable
  TEST_ASSERT_FALSE(wsoft_packing_valid(c));
  c = good;
  c.has_packer = false;
  memset(c.packer_name, 'x', sizeof c.packer_name);  // even with no packer, every string must end
  TEST_ASSERT_FALSE(wsoft_packing_valid(c));
  c = good;
  memset(&c.auto_on, 2, 1);  // a bool byte that is neither 0 nor 1
  TEST_ASSERT_FALSE(wsoft_packing_valid(c));
  c = good;
  memset(&c.has_packer, 0xff, 1);
  TEST_ASSERT_FALSE(wsoft_packing_valid(c));
}

// ---------- auto pack mode, end to end ----------

// The board's loop in short (lib/wsoft_esp): one pick per reading, the picked size's state goes
// to the saver, auto save is on and waits the Hub's steady time, and a save is stamped with the
// size, packing on, and the assigned packer.
struct PackBench {
  WsoftPackingConfig cfg;
  WsoftWeighingSaver saver{1};
  uint32_t t = 0;
  TradeWeight issued;
  size_t index = 0;
  WsoftHiloState state = WSOFT_HILO_NONE;

  // count readings 250 ms apart of a net weight in grams (kg with 3 decimals); how many saved.
  int feed(int32_t grams, int count) {
    int saved = 0;
    for (int i = 0; i < count; i++, t += 250) {
      state = WSOFT_HILO_NONE;
      bool picked = wsoft_packing_pick(cfg, grams, 3, 1, &index, &state);
      saver.set_auto_save_ms(picked ? wsoft_packing_steady_ms(cfg) : WSOFT_AUTO_SAVE_MS);
      if (saver.update({true, true, true, false, grams, 3, 1, t, 1796126400}, true, false, false, &issued,
                       WSOFT_SAVE_NONE, state) == WSOFT_SAVE_SAVED) {
        saved++;
      }
    }
    return saved;
  }
};

void test_auto_pack_mode_counts_each_bag_once_inside_its_size() {
  PackBench b;
  b.cfg = fixture_config();
  b.cfg.steady_s = 2;
  b.feed(0, 4);
  TEST_ASSERT_EQUAL(0, b.feed(1002, 8));  // 1.75 s still: under the 2 s steady time
  TEST_ASSERT_EQUAL(1, b.saver.countdown());
  TEST_ASSERT_EQUAL(1, b.feed(1002, 1));  // 2 s: a 1 kg bag
  TEST_ASSERT_EQUAL(1002, b.issued.value);
  TEST_ASSERT_EQUAL(0, (int)b.index);
  TEST_ASSERT_EQUAL(WSOFT_HILO_PASS, b.state);
  TEST_ASSERT_EQUAL(0, b.feed(1002, 20));  // the bag stays on: counted once
  b.feed(0, 2);
  // A 3 kg bag still being filled: the scale stops at 2.5 kg (in the gap) and waits for it.
  TEST_ASSERT_EQUAL(0, b.feed(2500, 20));
  TEST_ASSERT_EQUAL(1, (int)b.index);
  TEST_ASSERT_EQUAL(WSOFT_HILO_LOW, b.state);
  TEST_ASSERT_EQUAL(WSOFT_SAVE_OUT_OF_LIMITS, b.saver.waiting());
  // A short stop at 1 kg on the way up (1.75 s) is not long enough to count as a 1 kg bag.
  TEST_ASSERT_EQUAL(0, b.feed(1000, 8));
  TEST_ASSERT_EQUAL(0, b.feed(3050, 8));  // topped up into the 3 kg range: 1.75 s ...
  TEST_ASSERT_EQUAL(1, b.feed(3050, 1));  // ... 2 s: counted as 3 kg
  TEST_ASSERT_EQUAL(1, (int)b.index);
  TEST_ASSERT_EQUAL(WSOFT_HILO_PASS, b.state);

  WsoftHiloStamp stamp;
  const WsoftHiloProduct &size = b.cfg.sizes[b.index];
  stamp.on = true;
  strcpy(stamp.code, size.code);
  stamp.target_g = size.target_g;
  stamp.low_g = size.low_g;
  stamp.high_g = size.high_g;
  stamp.state = b.state;
  stamp.auto_saved = true;
  stamp.packing = true;
  WsoftWeighingMeta meta = META;
  meta.hilo = &stamp;
  meta.packer_id = b.cfg.packer_code;
  meta.packer_name = b.cfg.packer_name;
  char out[1024];
  TEST_ASSERT_TRUE(wsoft_weighing_json(b.issued, meta, out, sizeof out));
  TEST_ASSERT_TRUE(strstr(out,
                          "\"for_trade\":false},\"hi_lo\":{\"state\":\"PASS\",\"reading_kg\":3.05,\"target_kg\":3,"
                          "\"low_limit_kg\":2.97,\"high_limit_kg\":3.1,\"deadband_kg\":0,"
                          "\"tolerance\":{\"source\":\"hub-packing-v1\"},\"auto_saved\":true,"
                          "\"product_code\":\"BAG3KG\"},\"packer_id\":\"P001\",\"packer_name\":\"Thandi\"}") !=
                   nullptr);
}

// Off: the same loads with the pick off are judged like any load without a product (NONE).
void test_auto_pack_mode_off_changes_nothing() {
  PackBench b;  // cleared config
  b.feed(0, 4);
  TEST_ASSERT_EQUAL(0, b.feed(2500, 12));  // 2.75 s: the board's usual 3 s wait
  TEST_ASSERT_EQUAL(WSOFT_HILO_NONE, b.state);
  TEST_ASSERT_EQUAL_UINT32(WSOFT_AUTO_SAVE_MS, b.saver.auto_save_ms());
  TEST_ASSERT_EQUAL(1, b.feed(2500, 1));  // any settled load, as before
}

int main(int, char **) {
  UNITY_BEGIN();
  RUN_TEST(test_fixture_both_ways);
  RUN_TEST(test_request_body);
  RUN_TEST(test_parse_fixture_answer);
  RUN_TEST(test_parse_nothing_set_replaces_everything);
  RUN_TEST(test_parse_any_key_order_spaces_null_packer_and_auto_off);
  RUN_TEST(test_parse_edges_that_are_allowed);
  RUN_TEST(test_at_most_8_sizes);
  RUN_TEST(test_long_names_are_cut_not_refused);
  RUN_TEST(test_packer_name_is_made_safe_for_the_weighing);
  RUN_TEST(test_packer_name_with_bytes_above_0x7e_still_gives_a_weighing);
  RUN_TEST(test_a_cut_never_splits_a_utf8_character);
  RUN_TEST(test_a_long_packer_name_is_cut_on_a_whole_character);
  RUN_TEST(test_stored_sizes_belong_to_their_pairing);
  RUN_TEST(test_boot_uses_only_a_whole_copy_saved_for_this_pairing);
  RUN_TEST(test_parse_is_strict_and_leaves_the_old_config_alone);
  RUN_TEST(test_pick_at_every_edge_kg_with_3_decimals);
  RUN_TEST(test_pick_at_every_edge_kg_with_2_decimals);
  RUN_TEST(test_pick_at_every_edge_grams);
  RUN_TEST(test_pick_at_every_edge_tonnes);
  RUN_TEST(test_pick_in_a_gap_takes_the_nearest_target);
  RUN_TEST(test_pick_follows_the_hub_order);
  RUN_TEST(test_pick_is_off_when_not_active_or_the_unit_is_unknown);
  RUN_TEST(test_pick_reads_at_most_8_sizes);
  RUN_TEST(test_steady_ms_and_active);
  RUN_TEST(test_clear_and_defaults_are_off);
  RUN_TEST(test_same_compares_fields_not_bytes);
  RUN_TEST(test_valid_checks_a_stored_copy);
  RUN_TEST(test_auto_pack_mode_counts_each_bag_once_inside_its_size);
  RUN_TEST(test_auto_pack_mode_off_changes_nothing);
  return UNITY_END();
}
