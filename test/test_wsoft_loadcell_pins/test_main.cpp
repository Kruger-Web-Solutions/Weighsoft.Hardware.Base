// Host tests for the HX711 pin choices (lib/wsoft_core/src/wsoft_loadcell_pins.cpp).
// Run: pio test -e native

#include <unity.h>

#include "wsoft_loadcell_pins.h"

void setUp() {}
void tearDown() {}

static const WsoftPinBoard ALL[] = {WSOFT_PIN_BOARD_S3_HEADLESS, WSOFT_PIN_BOARD_S3_35, WSOFT_PIN_BOARD_CYD,
                                    WSOFT_PIN_BOARD_WAVESHARE43};

static bool listed(WsoftPinBoard board, int pin) { return wsoft_loadcell_pin_allowed(board, pin); }

// The pins each board used before 1 Dec 2026 (platformio.ini) stay its default.
void test_defaults_match_the_old_build_pins() {
  WsoftPinChoices c = wsoft_loadcell_pin_choices(WSOFT_PIN_BOARD_S3_HEADLESS);
  TEST_ASSERT_EQUAL_INT(1, c.default_dt);
  TEST_ASSERT_EQUAL_INT(2, c.default_sck);
  c = wsoft_loadcell_pin_choices(WSOFT_PIN_BOARD_S3_35);
  TEST_ASSERT_EQUAL_INT(1, c.default_dt);
  TEST_ASSERT_EQUAL_INT(2, c.default_sck);
  c = wsoft_loadcell_pin_choices(WSOFT_PIN_BOARD_CYD);
  TEST_ASSERT_EQUAL_INT(22, c.default_dt);
  TEST_ASSERT_EQUAL_INT(27, c.default_sck);
  c = wsoft_loadcell_pin_choices(WSOFT_PIN_BOARD_WAVESHARE43);
  TEST_ASSERT_EQUAL_INT(6, c.default_dt);
  TEST_ASSERT_EQUAL_INT(9, c.default_sck);
}

void test_every_default_is_on_its_own_list_and_lists_are_sorted() {
  for (WsoftPinBoard b : ALL) {
    WsoftPinChoices c = wsoft_loadcell_pin_choices(b);
    TEST_ASSERT_TRUE(c.count >= 2);
    TEST_ASSERT_TRUE(c.count <= WSOFT_LOADCELL_PIN_CHOICES_MAX);
    TEST_ASSERT_TRUE(listed(b, c.default_dt));
    TEST_ASSERT_TRUE(listed(b, c.default_sck));
    for (uint8_t i = 1; i < c.count; i++) TEST_ASSERT_TRUE(c.pins[i - 1] < c.pins[i]);
  }
}

// S3-N16R8: strapping, native USB, flash, octal PSRAM and UART0 are never offered.
void test_s3_lists_skip_unsafe_pins() {
  const int unsafe[] = {0, 3, 19, 20, 26, 27, 28, 29, 30, 31, 32, 33, 34, 35, 36, 37, 43, 44, 45, 46};
  for (int pin : unsafe) {
    TEST_ASSERT_FALSE(listed(WSOFT_PIN_BOARD_S3_HEADLESS, pin));
    TEST_ASSERT_FALSE(listed(WSOFT_PIN_BOARD_S3_35, pin));
  }
}

// Pins the S3 envs already use: scale UART 17/18, relays 4/5/6, RGB LED 48; the 3.5" screen 7..16.
void test_s3_lists_skip_pins_the_board_uses() {
  const int used[] = {4, 5, 6, 17, 18, 48};
  for (int pin : used) {
    TEST_ASSERT_FALSE(listed(WSOFT_PIN_BOARD_S3_HEADLESS, pin));
    TEST_ASSERT_FALSE(listed(WSOFT_PIN_BOARD_S3_35, pin));
  }
  for (int pin = 7; pin <= 16; pin++) {
    TEST_ASSERT_TRUE(listed(WSOFT_PIN_BOARD_S3_HEADLESS, pin));
    TEST_ASSERT_FALSE(listed(WSOFT_PIN_BOARD_S3_35, pin));
  }
}

// Classic ESP32 (yellow board): flash 6..11, strapping 0/2/12/15, UART0 1/3 never offered.
void test_cyd_offers_cn1_only() {
  const int unsafe[] = {0, 1, 2, 3, 6, 7, 8, 9, 10, 11, 12, 15};
  for (int pin : unsafe) TEST_ASSERT_FALSE(listed(WSOFT_PIN_BOARD_CYD, pin));
  TEST_ASSERT_EQUAL_UINT8(2, wsoft_loadcell_pin_choices(WSOFT_PIN_BOARD_CYD).count);
}

void test_valid_pairs() {
  TEST_ASSERT_TRUE(wsoft_loadcell_pins_valid(WSOFT_PIN_BOARD_S3_HEADLESS, -1, -1));
  TEST_ASSERT_TRUE(wsoft_loadcell_pins_valid(WSOFT_PIN_BOARD_S3_HEADLESS, 1, 2));
  TEST_ASSERT_TRUE(wsoft_loadcell_pins_valid(WSOFT_PIN_BOARD_S3_HEADLESS, 2, 1));
  TEST_ASSERT_TRUE(wsoft_loadcell_pins_valid(WSOFT_PIN_BOARD_S3_HEADLESS, 38, 39));
  TEST_ASSERT_TRUE(wsoft_loadcell_pins_valid(WSOFT_PIN_BOARD_CYD, 27, 22));
}

void test_invalid_pairs() {
  TEST_ASSERT_FALSE(wsoft_loadcell_pins_valid(WSOFT_PIN_BOARD_S3_HEADLESS, 1, 1));   // same pin twice
  TEST_ASSERT_FALSE(wsoft_loadcell_pins_valid(WSOFT_PIN_BOARD_S3_HEADLESS, 1, -1));  // half a choice
  TEST_ASSERT_FALSE(wsoft_loadcell_pins_valid(WSOFT_PIN_BOARD_S3_HEADLESS, -1, 2));
  TEST_ASSERT_FALSE(wsoft_loadcell_pins_valid(WSOFT_PIN_BOARD_S3_HEADLESS, 17, 2));  // scale UART
  TEST_ASSERT_FALSE(wsoft_loadcell_pins_valid(WSOFT_PIN_BOARD_S3_35, 10, 2));        // screen
  TEST_ASSERT_FALSE(wsoft_loadcell_pins_valid(WSOFT_PIN_BOARD_CYD, 1, 2));           // S3 pins on the CYD
}

void test_resolve_uses_stored_pins_or_falls_back() {
  int dt = 0, sck = 0;
  wsoft_loadcell_pins_resolve(WSOFT_PIN_BOARD_S3_HEADLESS, -1, -1, &dt, &sck);
  TEST_ASSERT_EQUAL_INT(1, dt);
  TEST_ASSERT_EQUAL_INT(2, sck);
  wsoft_loadcell_pins_resolve(WSOFT_PIN_BOARD_S3_HEADLESS, 38, 39, &dt, &sck);
  TEST_ASSERT_EQUAL_INT(38, dt);
  TEST_ASSERT_EQUAL_INT(39, sck);
  // Settings carried over from the yellow board: not valid on an S3, so the S3's defaults.
  wsoft_loadcell_pins_resolve(WSOFT_PIN_BOARD_S3_HEADLESS, 22, 27, &dt, &sck);
  TEST_ASSERT_EQUAL_INT(1, dt);
  TEST_ASSERT_EQUAL_INT(2, sck);
}

int main(int, char **) {
  UNITY_BEGIN();
  RUN_TEST(test_defaults_match_the_old_build_pins);
  RUN_TEST(test_every_default_is_on_its_own_list_and_lists_are_sorted);
  RUN_TEST(test_s3_lists_skip_unsafe_pins);
  RUN_TEST(test_s3_lists_skip_pins_the_board_uses);
  RUN_TEST(test_cyd_offers_cn1_only);
  RUN_TEST(test_valid_pairs);
  RUN_TEST(test_invalid_pairs);
  RUN_TEST(test_resolve_uses_stored_pins_or_falls_back);
  return UNITY_END();
}
