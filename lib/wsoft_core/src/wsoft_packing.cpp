#include "wsoft_packing.h"

#include <string.h>

#include "wsoft_json_reader.h"
#include "wsoft_weighing.h"

namespace {

// A bool read from raw flash bytes may hold any byte; look at the byte, never load a bad bool.
bool bool_byte_ok(const bool &b) {
  unsigned char c;
  memcpy(&c, &b, 1);
  return c <= 1;
}

bool ends_inside(const char *s, size_t cap) { return memchr(s, 0, cap) != nullptr; }

// What wsoft_weighing_json refuses in a text field.
bool weighing_safe(const char *s) {
  for (; *s; s++) {
    if (*s == '"' || *s == '\\' || (unsigned char)*s < 0x20) return false;
  }
  return true;
}

// Product codes are unique per organisation on the Hub whatever their case (COLLATE NOCASE).
bool same_code(const char *a, const char *b) {
  for (;; a++, b++) {
    char x = (*a >= 'a' && *a <= 'z') ? (char)(*a - 32) : *a;
    char y = (*b >= 'a' && *b <= 'z') ? (char)(*b - 32) : *b;
    if (x != y) return false;
    if (x == 0) return true;
  }
}

// Closed ranges: touching limits overlap.
bool overlap(const WsoftHiloProduct &a, const WsoftHiloProduct &b) { return a.low_g <= b.high_g && b.low_g <= a.high_g; }

// A size's limits, beyond the Hi-Lo product rules: a weighing can carry them (99999 kg at most)
// and an empty scale never falls inside one.
bool limits_ok(const WsoftHiloProduct &p) {
  return p.low_g >= 1 && p.low_g <= p.target_g && p.target_g <= p.high_g && p.high_g <= WSOFT_PACKING_GRAMS_MAX;
}

bool read_steady(WsoftJsonReader &r, uint8_t *out) {
  int64_t v = 0;
  if (!r.whole(&v, WSOFT_PACKING_STEADY_MAX_S) || v < WSOFT_PACKING_STEADY_MIN_S) return false;
  *out = (uint8_t)v;
  return true;
}

// Each size by the Hi-Lo product rules plus limits_ok. Codes twice and overlaps are left to
// wsoft_packing_valid, which the parse ends with.
bool read_sizes(WsoftJsonReader &r, WsoftPackingConfig *cfg) {
  if (!r.take('[')) return false;
  size_t n = 0;
  if (!r.peek(']')) {
    do {
      if (n == WSOFT_PACKING_MAX) return false;
      cfg->sizes[n] = WsoftHiloProduct();
      if (!wsoft_hilo_read_product(r, &cfg->sizes[n]) || !limits_ok(cfg->sizes[n])) return false;
      n++;
    } while (r.take(','));
  }
  cfg->count = (uint8_t)n;
  return r.take(']');
}

// null, or exactly {"code":..,"name":..}. A long name is cut like the roster's names.
bool read_packer(WsoftJsonReader &r, WsoftPackingConfig *cfg) {
  if (r.word("null")) {
    cfg->has_packer = false;
    cfg->packer_code[0] = 0;
    cfg->packer_name[0] = 0;
    return true;
  }
  if (!r.take('{')) return false;
  enum { CODE = 1, NAME = 2, ALL = 3 };
  int seen = 0;
  do {
    char key[16];
    if (!r.string(key, sizeof key) || !r.take(':')) return false;
    int bit;
    bool ok;
    if (strcmp(key, "code") == 0) {
      bit = CODE;
      char code[WSOFT_PACKER_CODE_MAX + 2];  // one past the limit, so a long code fails the check
      ok = r.string(code, sizeof code) && wsoft_packer_code_ok(code);
      if (ok) strcpy(cfg->packer_code, code);
    } else if (strcmp(key, "name") == 0) {
      bit = NAME;
      ok = r.string(cfg->packer_name, sizeof cfg->packer_name) && cfg->packer_name[0] != 0;
    } else {
      return false;
    }
    if (!ok || (seen & bit)) return false;
    seen |= bit;
  } while (r.take(','));
  if (!r.take('}') || seen != ALL) return false;
  // The packer's name goes into every weighing saved in auto pack mode, and a weighing that
  // wsoft_weighing_json refuses is lost. The Hub allows any character in a name, so ", \ and
  // control characters become ', / and a space.
  wsoft_make_weighing_safe(cfg->packer_name);
  cfg->has_packer = true;
  return true;
}

// Weight in grams = value * per_unit / 10^decimals; wsoft_hilo_check compares value * per_unit
// with grams * 10^decimals, and so does the nearest-target distance, so nothing is rounded.
bool reading_scale(int decimals, int unit, int64_t *per_unit, int64_t *scale) {
  if (decimals < 0 || decimals > 9) return false;
  if (unit == 1) *per_unit = 1000;
  else if (unit == 2) *per_unit = 1000000;
  else if (unit == 3) *per_unit = 1;
  else return false;
  *scale = 1;
  for (int i = 0; i < decimals; i++) *scale *= 10;
  return true;
}

}  // namespace

void wsoft_packing_clear(WsoftPackingConfig *cfg) {
  if (cfg == nullptr) return;
  cfg->auto_on = false;
  cfg->steady_s = WSOFT_PACKING_STEADY_DEFAULT_S;
  cfg->count = 0;
  for (size_t i = 0; i < WSOFT_PACKING_MAX; i++) cfg->sizes[i] = WsoftHiloProduct();
  cfg->has_packer = false;
  memset(cfg->packer_code, 0, sizeof cfg->packer_code);
  memset(cfg->packer_name, 0, sizeof cfg->packer_name);
}

bool wsoft_packing_request(char *out, size_t size) {
  if (out == nullptr || size < 3) return false;
  out[0] = '{';
  out[1] = '}';
  out[2] = 0;
  return true;
}

bool wsoft_packing_parse(const char *body, size_t length, WsoftPackingConfig *out) {
  if (body == nullptr || out == nullptr) return false;
  WsoftPackingConfig cfg;  // *out is written only when the whole answer is good
  wsoft_packing_clear(&cfg);
  WsoftJsonReader r = {body, body + length};
  enum { AUTO = 1, STEADY = 2, SIZES = 4, PACKER = 8, ALL = 15 };
  int seen = 0;
  bool ok = r.take('{');
  while (ok) {
    char key[16];
    if (!r.string(key, sizeof key) || !r.take(':')) {
      ok = false;
      break;
    }
    int bit = 0;
    if (strcmp(key, "auto") == 0) {
      bit = AUTO;
      ok = r.boolean(&cfg.auto_on);
    } else if (strcmp(key, "steady_s") == 0) {
      bit = STEADY;
      ok = read_steady(r, &cfg.steady_s);
    } else if (strcmp(key, "sizes") == 0) {
      bit = SIZES;
      ok = read_sizes(r, &cfg);
    } else if (strcmp(key, "packer") == 0) {
      bit = PACKER;
      ok = read_packer(r, &cfg);
    } else {
      ok = false;
    }
    if (!ok || (seen & bit)) {
      ok = false;
      break;
    }
    seen |= bit;
    if (!r.take(',')) break;
  }
  ok = ok && r.take('}') && r.done() && seen == ALL && wsoft_packing_valid(cfg);
  if (!ok) return false;
  *out = cfg;
  return true;
}

bool wsoft_packing_same(const WsoftPackingConfig &a, const WsoftPackingConfig &b) {
  if (a.auto_on != b.auto_on || a.steady_s != b.steady_s || a.count != b.count || a.has_packer != b.has_packer) {
    return false;
  }
  size_t n = a.count <= WSOFT_PACKING_MAX ? a.count : WSOFT_PACKING_MAX;
  for (size_t i = 0; i < n; i++) {
    const WsoftHiloProduct &x = a.sizes[i], &y = b.sizes[i];
    if (strncmp(x.code, y.code, sizeof x.code) != 0 || strncmp(x.name, y.name, sizeof x.name) != 0 ||
        x.target_g != y.target_g || x.low_g != y.low_g || x.high_g != y.high_g) {
      return false;
    }
  }
  if (a.has_packer && (strncmp(a.packer_code, b.packer_code, sizeof a.packer_code) != 0 ||
                       strncmp(a.packer_name, b.packer_name, sizeof a.packer_name) != 0)) {
    return false;
  }
  return true;
}

bool wsoft_packing_valid(const WsoftPackingConfig &cfg) {
  if (!bool_byte_ok(cfg.auto_on) || !bool_byte_ok(cfg.has_packer)) return false;
  if (cfg.steady_s < WSOFT_PACKING_STEADY_MIN_S || cfg.steady_s > WSOFT_PACKING_STEADY_MAX_S) return false;
  if (cfg.count > WSOFT_PACKING_MAX) return false;
  for (size_t i = 0; i < cfg.count; i++) {
    const WsoftHiloProduct &p = cfg.sizes[i];
    if (!ends_inside(p.code, sizeof p.code) || !ends_inside(p.name, sizeof p.name)) return false;
    if (!wsoft_hilo_code_ok(p.code) || !limits_ok(p)) return false;
    for (size_t j = 0; j < i; j++) {
      if (same_code(cfg.sizes[j].code, p.code) || overlap(cfg.sizes[j], p)) return false;
    }
  }
  if (!ends_inside(cfg.packer_code, sizeof cfg.packer_code) || !ends_inside(cfg.packer_name, sizeof cfg.packer_name)) {
    return false;
  }
  if (!cfg.has_packer) return true;
  return wsoft_packer_code_ok(cfg.packer_code) && cfg.packer_name[0] != 0 && weighing_safe(cfg.packer_name);
}

bool wsoft_packing_active(const WsoftPackingConfig &cfg) { return cfg.auto_on && cfg.count > 0; }

bool wsoft_packing_same_pairing(const char *stored_key_id, const char *key_id) {
  return stored_key_id != nullptr && key_id != nullptr && stored_key_id[0] != 0 &&
         strcmp(stored_key_id, key_id) == 0;
}

WsoftPackingBoot wsoft_packing_boot(bool has_copy, bool copy_ok, const char *stored_key_id,
                                    const char *key_id) {
  if (!has_copy) return WSOFT_PACKING_BOOT_NOTHING;
  if (copy_ok && wsoft_packing_same_pairing(stored_key_id, key_id)) return WSOFT_PACKING_BOOT_USE;
  return WSOFT_PACKING_BOOT_CLEAR;
}

uint32_t wsoft_packing_steady_ms(const WsoftPackingConfig &cfg) {
  uint32_t s = cfg.steady_s;
  if (s < WSOFT_PACKING_STEADY_MIN_S) s = WSOFT_PACKING_STEADY_MIN_S;
  if (s > WSOFT_PACKING_STEADY_MAX_S) s = WSOFT_PACKING_STEADY_MAX_S;
  return s * 1000u;
}

bool wsoft_packing_pick(const WsoftPackingConfig &cfg, int32_t net_value, int decimals, int unit,
                        size_t *index_out, WsoftHiloState *state_out) {
  if (state_out != nullptr) *state_out = WSOFT_HILO_NONE;
  int64_t per_unit = 0, scale = 0;
  if (!wsoft_packing_active(cfg) || !reading_scale(decimals, unit, &per_unit, &scale)) return false;
  size_t n = cfg.count <= WSOFT_PACKING_MAX ? cfg.count : WSOFT_PACKING_MAX;
  size_t pick = 0;
  WsoftHiloState state = WSOFT_HILO_NONE;
  for (size_t i = 0; i < n && state != WSOFT_HILO_PASS; i++) {
    if (wsoft_hilo_check(cfg.sizes[i], net_value, decimals, unit) == WSOFT_HILO_PASS) {
      pick = i;
      state = WSOFT_HILO_PASS;
    }
  }
  if (state != WSOFT_HILO_PASS) {
    // |value| <= 2^31 times 10^6, and any int32 target times 10^9: both well inside int64.
    const int64_t weight = (int64_t)net_value * per_unit;
    int64_t best = -1;
    for (size_t i = 0; i < n; i++) {
      int64_t distance = weight - (int64_t)cfg.sizes[i].target_g * scale;
      if (distance < 0) distance = -distance;
      if (best < 0 || distance < best) {  // strictly nearer: a tie keeps the earlier size
        best = distance;
        pick = i;
      }
    }
    state = wsoft_hilo_check(cfg.sizes[pick], net_value, decimals, unit);
  }
  if (state == WSOFT_HILO_NONE) return false;
  if (index_out != nullptr) *index_out = pick;
  if (state_out != nullptr) *state_out = state;
  return true;
}

bool wsoft_packing_nearer_empty(const WsoftHiloProduct &size, int32_t net_value, int decimals, int unit) {
  int64_t per_unit = 0, scale = 0;
  if (net_value <= 0 || !reading_scale(decimals, unit, &per_unit, &scale)) return true;
  if (wsoft_hilo_check(size, net_value, decimals, unit) == WSOFT_HILO_PASS) return false;
  // grams = net * per_unit / 10^decimals, so 2 * grams < target is 2 * net * per_unit < target *
  // 10^decimals: nothing is rounded. 2 * 2^31 * 10^6 and any int32 target times 10^9 fit in int64.
  return 2 * (int64_t)net_value * per_unit < (int64_t)size.target_g * scale;
}

WsoftPackingTally wsoft_packing_tally(const WsoftPackingConfig &cfg, const WsoftHiloStamp &stamp, size_t *index_out) {
  if (!stamp.on || stamp.code[0] == 0) return WSOFT_PACKING_TALLY_NONE;
  if (stamp.state == WSOFT_HILO_PASS || stamp.overridden) {
    size_t n = cfg.count <= WSOFT_PACKING_MAX ? cfg.count : WSOFT_PACKING_MAX;
    for (size_t i = 0; i < n; i++) {
      if (strcmp(cfg.sizes[i].code, stamp.code) != 0) continue;
      if (index_out != nullptr) *index_out = i;
      return WSOFT_PACKING_TALLY_PACK;
    }
    return WSOFT_PACKING_TALLY_NONE;
  }
  if (stamp.state == WSOFT_HILO_LOW) return WSOFT_PACKING_TALLY_MISS_LOW;
  if (stamp.state == WSOFT_HILO_HIGH) return WSOFT_PACKING_TALLY_MISS_HIGH;
  return WSOFT_PACKING_TALLY_NONE;
}
