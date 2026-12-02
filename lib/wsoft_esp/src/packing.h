#pragma once

// Hardware.Base only (WSOFT_ON_BASE): pack sizes per scale from the Hub (Hub ADR 0012, contract
// P1). The rules live in wsoft_core (wsoft_packing), host-tested.
//
// A scale with no screen cannot pick a product, so the Hub gives each scale up to 8 pack sizes
// (products with their own limits), an auto switch, a steady time and the packer who works there.
// The Hub task pulls them (POST /api/v1/ingest/packing, body {}, answer signed under
// scale-models-hub-packing-v1) and hands a good answer over with packing_take(). The last good
// answer is kept in flash (NVS namespace "packing"), so the pack sizes stay in use while the Hub
// is away, and after a restart. Saving still has its limits then: the board holds at most 32
// unsent weighings (TradeQueue::CAPACITY; then FULL, and nothing saves until the Hub takes some),
// and after a restart nothing saves until the clock is set again (NO_CLOCK): by internet time
// (NTP), by the Hub's Date header, or by hand on the board's web page (only with NTP off). So a
// restart while both the Hub and the internet are away stops saving.
// A pairing change or USB HUB CLEAR forgets the pack sizes and the packer (packing_forget). Flash
// keeps them with the key id of the pairing that fetched them, and a boot with another pairing (or
// none) does not use them (packing_bind_pairing), also when that clear failed.
//
// Auto pack mode = auto on and at least one size. Then, for each reading, the screen task asks
// packing_pick() for the size whose limits hold the net weight (else the nearest one, LOW or HIGH),
// and that size replaces the Hi-Lo product for the save, the stamp, the relays, the light and the
// screen. A load that stood still for the Hub's steady time is saved by itself when the bag comes
// off the scale (Hub ADR 0013, weighings.cpp): inside a size as a pack, counted per size; outside
// every size as a miss (LOW or HIGH), counted as too light or too heavy (wsoft_packing_tally). Off
// by default: nothing changes until the Hub sends auto on with a size. The packer the Hub sets is
// stamped on saved weighings (weighings.cpp, packers.cpp) whether auto is on or not.

#include <Arduino.h>

#include <wsoft_hilo.h>
#include <wsoft_packing.h>

// Once, before the Hub and screen tasks start (after packers_begin: the stored packer is handed
// to packers.cpp). Makes the live state on the heap (once); packing_begin() calls it too.
void packing_alloc();
void packing_begin();
// Once, at boot, right after the pairing is read and before the Hub task starts (hub_begin): the
// key id of the pairing the board runs with ("" or null = not paired). Pack sizes in flash from
// another pairing, or with no key id, are cleared from RAM and flash (a failed flash clear is
// tried again at the next boot); the packer goes too. Each write stores the key id the Hub's
// answer was signed for (packing_take).
void packing_bind_pairing(const char *key_id);

// Hub task: time for a pull. Due at boot (once the Hub is online), 60 s after a good pull, 15 s
// after a failed one, and 10 min after a 401, 403 or 404 (a Hub without pack sizes: an older Hub
// answers 403 MISSING_REQUEST_HEADER through its session catch-all).
bool packing_pull_due();
// Hub task: the P1 request body for this pull ("{}").
bool packing_request(char *out, size_t size);
// Hub task: a pull answered and checked out. Keeps it (flash only when it changed, or when the
// last write failed), keeps the per-size counts of sizes that stay, and hands the packer to
// packers.cpp. key_id: the pairing key id the answer was signed for, stored with the sizes (USB
// HUB PAIR switches the pairing before HUB SAVE and the restart, so it is not always the boot one).
void packing_take(const WsoftPackingConfig &fresh, const char *key_id);
// Hub task: a pull failed. status = the HTTP status of the answer (<= 0: no answer; 200: an
// answer that did not check out). 401, 403 and 404 wait 10 min and are logged once each time.
void packing_failed(int status);
// Web or USB task (hub.cpp), when the pairing changes or is cleared: web save or Forget, USB HUB
// SAVE with a code, USB HUB CLEAR. The board restarts right after. The old Hub's pack sizes, the
// counts and the packer go, from RAM and from flash, so a board moved to another Hub, or run with
// none, never stays in auto pack mode. A pull answered after this is not kept, until the restart.
// Takes the flash lock: never call it inside a critical section.
void packing_forget();

// Screen task, once per reading. net is the net weight in the reading's decimals and unit
// (1 kg, 2 t, 3 g). In auto pack mode: the size for this weight goes to *product_out and the
// steady time (ms) to *steady_ms_out, and it is remembered for packing_current(); true.
// False otherwise (and both outs untouched): the Hi-Lo product stays in use.
bool packing_pick(int32_t net, int decimals, int unit, WsoftHiloProduct *product_out, uint32_t *steady_ms_out);
// Any task: the size the last packing_pick() chose, while auto pack mode is on. False (and *out
// untouched) when no pack size is in use: then the Hi-Lo product is.
bool packing_current(WsoftHiloProduct *out);
// Any task: the packer the Hub set for this scale ("Who packs here"), its name safe to put in a
// weighing. False (and "" in both) when none is set.
bool packing_assigned_packer(char *code, size_t code_size, char *name, size_t name_size);
// Screen task: a weighing was saved in auto pack mode with this stamp. A pack (PASS, or outside the
// limits by the operator's second tap) counts in its size; a miss (LOW or HIGH without an override,
// Hub ADR 0013) counts as too light or too heavy (the rule: wsoft_packing_tally, host-tested). Since
// the board started (RAM only).
void packing_on_saved(const WsoftHiloStamp &stamp);

// Web page (GET /rest/wsoftPacking). Filled through a pointer: about 0.7 KB, so the caller keeps
// it on the heap, never on a task's stack.
struct PackingInfo {
  WsoftPackingConfig cfg;                   // the last good answer (cleared: nothing set)
  uint32_t counts[WSOFT_PACKING_MAX] = {};  // packs saved per size since the board started, as cfg.sizes
  uint32_t misses_low = 0;                  // misses saved since then (Hub ADR 0013): too light ...
  uint32_t misses_high = 0;                 // ... and too heavy
  bool active = false;                      // auto pack mode: auto on and at least one size
  bool has_current = false;                 // a pack size is in use for the weight now
  char current[WSOFT_HILO_CODE_MAX + 1] = "";
  bool has_ok = false;                      // a good pull since the board started
  uint32_t last_ok_s = 0;                   // seconds since that pull
  bool hub_has_packing = true;              // false after a 401, 403 or 404 (a Hub without pack sizes)
};
void packing_info(PackingInfo *out);
