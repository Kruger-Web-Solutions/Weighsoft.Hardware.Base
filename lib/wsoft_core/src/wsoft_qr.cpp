#include "wsoft_qr.h"

#include "qrcodegen.h"

bool wsoft_wifi_qr_text(const char *ssid, const char *password, char *out, size_t size) {
  if (out == nullptr || size == 0) return false;
  size_t n = 0;
  bool ok = true;
  auto add = [&](char ch) {
    if (n + 1 < size) out[n++] = ch;
    else ok = false;
  };
  auto words = [&](const char *s) {
    for (; *s; s++) add(*s);
  };
  auto escaped = [&](const char *s) {
    for (; s && *s; s++) {
      if (*s == '\\' || *s == ';' || *s == ',' || *s == ':' || *s == '"') add('\\');
      add(*s);
    }
  };
  const bool open = password == nullptr || password[0] == 0;
  words(open ? "WIFI:T:nopass;S:" : "WIFI:T:WPA;S:");
  escaped(ssid);
  if (!open) {
    words(";P:");
    escaped(password);
  }
  words(";;");
  out[n] = 0;
  return ok;
}

int wsoft_qr_encode(const char *text, uint8_t qr[WSOFT_QR_BUF]) {
  static uint8_t temp[WSOFT_QR_BUF];
  if (text == nullptr) return 0;
  if (!qrcodegen_encodeText(text, temp, qr, qrcodegen_Ecc_LOW, qrcodegen_VERSION_MIN, WSOFT_QR_MAX_VERSION,
                            qrcodegen_Mask_AUTO, true)) {
    return 0;
  }
  return qrcodegen_getSize(qr);
}

bool wsoft_qr_dark(const uint8_t *qr, int x, int y) { return qrcodegen_getModule(qr, x, y); }
