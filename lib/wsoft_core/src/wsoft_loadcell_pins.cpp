#include "wsoft_loadcell_pins.h"

// ESP32-S3 (N16R8) plain I/O, minus what the boards below use.
// Never: 0/3/45/46 (strapping), 19/20 (native USB), 26-32 (flash), 33-37 (octal PSRAM),
// 43/44 (UART0). Both S3 envs use 17/18 (scale UART), 4/5/6 (relays) and 48 (RGB LED).
static const int8_t S3_HEADLESS_PINS[] = {1, 2, 7, 8, 9, 10, 11, 12, 13, 14, 15, 16, 21, 38, 39, 40, 41, 42, 47};
// The 3.5" screen takes 7..16 (touch and SPI panel).
static const int8_t S3_35_PINS[] = {1, 2, 21, 38, 39, 40, 41, 42, 47};
// The yellow board: every other free pin is the screen, touch, SD card or LED. CN1 only.
static const int8_t CYD_PINS[] = {22, 27};
// The Waveshare 4.3: only the Sensor plug (GPIO6) and the I2C plug's SCL (GPIO9) are free.
static const int8_t WAVESHARE43_PINS[] = {6, 9};

#define WSOFT_COUNT(a) (uint8_t)(sizeof(a) / sizeof((a)[0]))

WsoftPinChoices wsoft_loadcell_pin_choices(WsoftPinBoard board) {
  switch (board) {
    case WSOFT_PIN_BOARD_S3_HEADLESS:
      return {S3_HEADLESS_PINS, WSOFT_COUNT(S3_HEADLESS_PINS), 1, 2};
    case WSOFT_PIN_BOARD_S3_35:
      return {S3_35_PINS, WSOFT_COUNT(S3_35_PINS), 1, 2};
    case WSOFT_PIN_BOARD_CYD:
      return {CYD_PINS, WSOFT_COUNT(CYD_PINS), 22, 27};
    default:
      return {WAVESHARE43_PINS, WSOFT_COUNT(WAVESHARE43_PINS), 6, 9};
  }
}

bool wsoft_loadcell_pin_allowed(WsoftPinBoard board, int pin) {
  WsoftPinChoices choices = wsoft_loadcell_pin_choices(board);
  for (uint8_t i = 0; i < choices.count; i++) {
    if (choices.pins[i] == pin) return true;
  }
  return false;
}

bool wsoft_loadcell_pins_valid(WsoftPinBoard board, int dt, int sck) {
  if (dt == -1 && sck == -1) return true;
  if (dt == sck) return false;
  return wsoft_loadcell_pin_allowed(board, dt) && wsoft_loadcell_pin_allowed(board, sck);
}

void wsoft_loadcell_pins_resolve(WsoftPinBoard board, int stored_dt, int stored_sck, int *dt, int *sck) {
  WsoftPinChoices choices = wsoft_loadcell_pin_choices(board);
  bool own = !(stored_dt == -1 && stored_sck == -1) && wsoft_loadcell_pins_valid(board, stored_dt, stored_sck);
  *dt = own ? stored_dt : choices.default_dt;
  *sck = own ? stored_sck : choices.default_sck;
}
