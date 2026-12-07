#pragma once

// A QR code a phone camera reads as "join this Wi-Fi", for the board's Wi-Fi page (Rhyno and
// Tikas, 7 Dec 2026: a technician could not get onto the hotspot without being told the
// password). Pure C++, host-tested (test/test_wsoft_ui). The symbol comes from Project Nayuki's
// QR library (qrcodegen.cpp); the reference drawing (tools/wsoft-ui/ref.js) carries the same
// library in JavaScript, so both give the same squares.

#include <stddef.h>
#include <stdint.h>

// The text for SSID + password: WIFI:T:WPA;S:<ssid>;P:<password>;; with \ ; , : " escaped by a
// backslash. No password: WIFI:T:nopass;S:<ssid>;; (an open hotspot). False when out is too small.
bool wsoft_wifi_qr_text(const char *ssid, const char *password, char *out, size_t size);

// A 32-character name and a 64-character password, every character escaped, plus the 18
// characters around them and the ending 0.
static const size_t WSOFT_WIFI_QR_TEXT_MAX = 18 + 2 * 32 + 2 * 64 + 1;

// The biggest symbol drawn: version 10, 57 x 57 squares. Holds the longest text above.
static const int WSOFT_QR_MAX_VERSION = 10;
static const size_t WSOFT_QR_BUF = ((size_t)(WSOFT_QR_MAX_VERSION * 4 + 17) * (WSOFT_QR_MAX_VERSION * 4 + 17) + 7) / 8 + 1;

// Makes the symbol for text into qr: low error correction (raised while the size stays the
// same) and the best mask, as qrcodegen.QrCode.encodeText(text, Ecc.LOW) in JavaScript.
// Returns the side in squares, or 0 when the text does not fit version 10.
int wsoft_qr_encode(const char *text, uint8_t qr[WSOFT_QR_BUF]);

// True when square (x, y) of a symbol wsoft_qr_encode() made is dark.
bool wsoft_qr_dark(const uint8_t *qr, int x, int y);
