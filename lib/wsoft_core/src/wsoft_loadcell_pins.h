#pragma once

// Which GPIO pins the HX711 load cell board may use (Rhyno, 1 Dec 2026: "make it so the user can
// pick the pins he wants to use for the hx711"). Picked on W-Soft > Settings, next to "Weight
// comes from"; a change takes effect after a restart, like the source itself.
//
// Each board has a fixed list of pins that are safe AND free on that board. Anything else is
// refused, never stored: a wrong pin can be the flash chip, the screen or a relay. The lists are
// pure data so the host tests can check them against each chip's unsafe pins and against the
// pins the board's env already uses (platformio.ini).
//
// -1 in the settings = "this board's default" (the pins platformio.ini named before 1 Dec 2026),
// so a board that never saved a pin keeps working exactly as before.

#include <stdint.h>

enum WsoftPinBoard {
  WSOFT_PIN_BOARD_S3_HEADLESS = 0,  // env wsoft_s3_headless: S3-N16R8 DevKitC, no screen
  WSOFT_PIN_BOARD_S3_35 = 1,        // env wsoft_s3_35: the same DevKitC with the 3.5" screen
  WSOFT_PIN_BOARD_CYD = 2,          // env wsoft_cyd28: the yellow 2.8" board, CN1 plug only
  WSOFT_PIN_BOARD_WAVESHARE43 = 3,  // env wsoft_waveshare43: Sensor plug GPIO6 + I2C SCL GPIO9
};

static const uint8_t WSOFT_LOADCELL_PIN_CHOICES_MAX = 24;

struct WsoftPinChoices {
  const int8_t *pins;  // the pins this board allows, lowest first
  uint8_t count;
  int8_t default_dt;
  int8_t default_sck;
};

WsoftPinChoices wsoft_loadcell_pin_choices(WsoftPinBoard board);

// True when the pin is on this board's list.
bool wsoft_loadcell_pin_allowed(WsoftPinBoard board, int pin);

// What the settings may store: -1/-1 (board default), or two different pins from the list.
// One pin set and the other -1 is refused (half a choice is a mistake, not a default).
bool wsoft_loadcell_pins_valid(WsoftPinBoard board, int dt, int sck);

// The pins to use at boot. A stored pair that is not valid on this board (for example settings
// carried over from another board) falls back to the board's default pins.
void wsoft_loadcell_pins_resolve(WsoftPinBoard board, int stored_dt, int stored_sck, int *dt, int *sck);
