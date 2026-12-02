#pragma once

// Board side of the Hub pack sizes per scale (Hub ADR 0012, contract P1). Pure C++ for host
// tests (test/test_wsoft_packing).
//
// A W-Soft scale with no screen cannot pick a product, so the Hub gives each scale up to 8 pack
// sizes (ordinary products with their own Hi-Lo limits), an auto switch, a steady time and the
// packer who works there. About once a minute the board posts {} to POST /api/v1/ingest/packing,
// signed like every ingest request. The Hub answers, signed under its own prefix with the
// request's key id and nonce, keys in this order (the parser takes any order):
//   {"auto":true,"steady_s":3,
//    "sizes":[{"code":"BAG1KG","name":"1 kg bag","target_g":1000,"low_g":980,"high_g":1050}],
//    "packer":{"code":"P001","name":"Thandi"}}
// Auto pack mode = auto on and at least one size. Then each load is judged against the sizes:
// the size whose limits hold the net weight is the product for that load (wsoft_packing_pick),
// else the nearest one (LOW or HIGH), stamped with tolerance.source "hub-packing-v1". A load still
// for the steady time is saved when the bag comes off the scale (Hub ADR 0013, the board's saver):
// inside a size as a pack, outside every size as a miss (LOW or HIGH, no operator override).
// Off by default: a cleared config is not active, and nothing changes until the Hub sends one.

#include <stddef.h>
#include <stdint.h>

#include "wsoft_hilo.h"
#include "wsoft_packers.h"

#define WSOFT_HUB_PACKING_PREFIX "scale-models-hub-packing-v1"
static const size_t WSOFT_PACKING_MAX = 8;
static const uint8_t WSOFT_PACKING_STEADY_MIN_S = 1, WSOFT_PACKING_STEADY_MAX_S = 9, WSOFT_PACKING_STEADY_DEFAULT_S = 3;
// The most a size's high_g may be: wsoft_weight_kg_text sends at most 99999 kg in a weighing.
static const int32_t WSOFT_PACKING_GRAMS_MAX = 99999999;
static const size_t WSOFT_PACKING_REQUEST_MAX = 8;  // "{}" + NUL fits

// The last good answer. Plain data with no pointers: the board keeps it in flash as raw bytes
// (check a stored copy with wsoft_packing_valid before using it). A default-constructed config is
// the cleared one (wsoft_packing_clear).
struct WsoftPackingConfig {
  bool auto_on = false;                                      // the Hub's "auto"
  uint8_t steady_s = WSOFT_PACKING_STEADY_DEFAULT_S;         // 1..9
  uint8_t count = 0;                                         // 0..8
  WsoftHiloProduct sizes[WSOFT_PACKING_MAX];                 // in the Hub's order
  bool has_packer = false;
  char packer_code[WSOFT_PACKER_CODE_MAX + 1] = "";
  // Safe to put in a weighing as is: a ", \ or control character from the Hub is replaced (', /
  // and a space), because wsoft_weighing_json refuses them and a weighing it refuses is lost.
  char packer_name[WSOFT_PACKER_NAME_MAX + 1] = "";
};

// Auto off, steady 3, no sizes, no packer.
void wsoft_packing_clear(WsoftPackingConfig *cfg);

// The P1 request body: "{}". False when out is null or smaller than 3.
bool wsoft_packing_request(char *out, size_t size);

// The P1 answer, strictly: exactly auto (bool), steady_s (whole 1..9), sizes and packer, in any
// order, none twice, nothing after. sizes: at most 8 products read with the Hi-Lo product rules
// (wsoft_hilo_read_product) plus 1 <= low_g and high_g <= 99999999; no code twice (in any case);
// no two ranges overlapping or touching (low..high, limits included). packer: null, or exactly a
// code ([A-Za-z0-9_.-]{1,32}, wsoft_packer_code_ok) and a name of 1+ characters (a long name is
// cut, never refused). False for anything else; then *out is not touched (it parses into a copy
// on the stack, about 0.7 KB).
bool wsoft_packing_parse(const char *body, size_t length, WsoftPackingConfig *out);

// Same settings field by field (bytes after a string's end, padding, sizes past count and the
// packer fields while there is no packer do not count).
bool wsoft_packing_same(const WsoftPackingConfig &a, const WsoftPackingConfig &b);

// True when cfg could have come from wsoft_packing_parse: bool bytes 0 or 1, steady 1..9, count
// 0..8, every string ends inside its buffer, and the sizes and packer follow the parse rules.
// For a copy read back from flash.
bool wsoft_packing_valid(const WsoftPackingConfig &cfg);

// Auto pack mode: auto_on && count > 0.
bool wsoft_packing_active(const WsoftPackingConfig &cfg);

// Pack sizes kept in flash belong to the pairing that fetched them: the board stores that
// pairing's key id with them, and at boot uses them only when it is the key id the board is
// paired with now. True only when both are set and equal: nothing stored (an older copy) or no
// pairing is never a match.
bool wsoft_packing_same_pairing(const char *stored_key_id, const char *key_id);

// What a boot does with the pack sizes in flash (the W-Soft glue keeps one copy in NVS "packing",
// key "cfg": the version, the sizes and the key id together, so NVS replaces all three at once; a
// write cut short keeps the last copy, and a failed one usually does, but ESP-IDF's clean-up after
// a failed write on a full flash can take the old copy with it: then NOTHING, never wrong sizes):
//   NOTHING  no copy in flash: never written, or cleared. Nothing is set.
//   USE      a whole copy (copy_ok: this build's version and size, read back whole and valid)
//            saved for this boot's pairing: its sizes and packer stand until the first pull.
//   CLEAR    anything else (another pairing, not paired now, a copy that is not whole or not this
//            build's): never used, and flash is emptied.
enum WsoftPackingBoot : uint8_t {
  WSOFT_PACKING_BOOT_NOTHING = 0,
  WSOFT_PACKING_BOOT_USE = 1,
  WSOFT_PACKING_BOOT_CLEAR = 2,
};
WsoftPackingBoot wsoft_packing_boot(bool has_copy, bool copy_ok, const char *stored_key_id,
                                    const char *key_id);

// The steady time as the auto-save wait: steady_s clamped to 1..9, times 1000.
uint32_t wsoft_packing_steady_ms(const WsoftPackingConfig &cfg);

// The size for one reading. net_value is the net weight in the reading's decimals and unit (1 kg,
// 2 t, 3 g), as wsoft_hilo_check takes it. When active: the index of the FIRST size whose
// low..high holds the net (exactly wsoft_hilo_check == PASS, limits included); otherwise the size
// with the nearest target (exact integer distance, a tie goes to the earlier size), whose state
// is then LOW or HIGH (an empty scale is LOW, as with Hi-Lo). Returns false (state NONE, index
// left alone) when not active, or the unit or decimals are not supported. Either out pointer
// may be null. Reads at most WSOFT_PACKING_MAX sizes, whatever count says.
bool wsoft_packing_pick(const WsoftPackingConfig &cfg, int32_t net_value, int decimals, int unit,
                        size_t *index_out, WsoftHiloState *state_out);

// Not a bag (Hub ADR 0013): true when net_value is not inside size (low_g..high_g, limits included)
// and twice the net is lighter than the size's target, exactly (the same integer maths as the pick).
// A net of 0 or less, or a unit or decimals the pick does not take, is true too. The board asks it
// with the size the pick chose (the nearest target), so true = nearer to empty than to every size:
// an empty bag, a scoop, a hand. Such a load never waits to be saved as it comes off.
bool wsoft_packing_nearer_empty(const WsoftHiloProduct &size, int32_t net_value, int decimals, int unit);

// What a saved weighing adds to the board's counts in auto pack mode (Hub ADR 0013), from its Hi-Lo
// stamp: the glue's packing_on_saved counts with it. NONE when the stamp is not on or has no code.
// A pack (PASS, or saved by the operator's second tap): PACK, with *index_out = the FIRST size
// whose code is exactly stamp.code (strcmp; reads at most WSOFT_PACKING_MAX sizes, whatever count
// says), or NONE when no size has that code (the Hub changed the sizes). Else LOW is MISS_LOW (too
// light) and HIGH is MISS_HIGH (too heavy); any other state is NONE. index_out may be null; it is
// set only for PACK.
enum WsoftPackingTally : uint8_t {
  WSOFT_PACKING_TALLY_NONE = 0,
  WSOFT_PACKING_TALLY_PACK = 1,
  WSOFT_PACKING_TALLY_MISS_LOW = 2,
  WSOFT_PACKING_TALLY_MISS_HIGH = 3,
};
WsoftPackingTally wsoft_packing_tally(const WsoftPackingConfig &cfg, const WsoftHiloStamp &stamp, size_t *index_out);
