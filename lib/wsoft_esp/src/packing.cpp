#include "wsoft_log.h"
#include "packing.h"

#include <memory>
#include <new>

#include "packers.h"

#include <Preferences.h>
#include <freertos/semphr.h>
#include <string.h>
#include <wsoft_hub_code.h>

static const uint32_t PULL_MS = 60000;
static const uint32_t RETRY_MS = 15000;
// An older Hub without this route answers 403 MISSING_REQUEST_HEADER (its session catch-all wants
// a header the board does not send). 401 and 404 are treated the same, for other Hub shapes.
// Asking every 15 s would fill the log and use the Hub's shared ingest budget: ask again much
// later, like the Control room push after a 404 (WSOFT_SCREEN_OLD_HUB_MS).
static const uint32_t OLD_HUB_MS = 600000;
static const uint32_t STORED_VERSION = 1;

// The copy in flash (NVS "packing", one key: "cfg"): the version, the sizes and the key id they were
// signed for, together, so a version, sizes and key id from two different writes are never mixed.
// NVS writes the new value before the old one goes, so a write cut short (power) keeps the last
// copy. A write that fails on a full flash usually does too, but ESP-IDF's clean-up after it can
// take the old copy with it (fresh-eyes check, round 6): the board then starts with no pack sizes
// (never wrong ones) until the next pull.
struct StoredPacking {
  uint32_t version = STORED_VERSION;
  WsoftPackingConfig cfg;
  char kid[WSOFT_HUB_ID_MAX] = "";
};

// Shared between tasks: read and written under the lock.
static portMUX_TYPE lock = portMUX_INITIALIZER_UNLOCKED;

// The live state, on the heap (static DRAM is full on the yellow board): made once by
// packing_alloc() from packing_begin() in setup, never freed. See packers.cpp for why not a
// global or function-local static.
struct PackingLive {
  WsoftPackingConfig cfg;                   // the last good answer; cleared = nothing set (off)
  uint32_t counts[WSOFT_PACKING_MAX] = {};  // packs saved per size since boot, as cfg.sizes
  uint32_t misses_low = 0;                  // misses saved since boot (Hub ADR 0013): too light ...
  uint32_t misses_high = 0;                 // ... and too heavy
  bool has_pick = false;                    // the last packing_pick() chose a size
  WsoftHiloProduct pick;                    // that size
  // Boot only (setup, before the Hub task starts), for packing_bind_pairing() (wsoft_packing_boot):
  // flash has a copy, it read back whole and valid, and the key id stored in it.
  bool has_copy = false;
  bool copy_ok = false;
  char stored_kid[WSOFT_HUB_ID_MAX] = "";
};
static PackingLive *live_p = nullptr;

static uint32_t next_pull_ms = 0;  // 0: due at boot
static uint32_t last_ok_ms = 0;
static bool has_ok = false;
static bool hub_has_packing = true;
// Set by packing_forget(): the pairing changed, and the board restarts next. A pull that was
// still out then is the old Hub's answer: it is never kept or written back to flash.
static bool forgotten = false;

// Flash writes take turns (only the Hub task writes today).
static SemaphoreHandle_t flash_mutex = nullptr;
// The last write failed: said once, until a write works again. Hub task only.
static bool flash_failed = false;
// Tried again after 1, 2, 4 ... pulls (at most 64: about an hour apart), not at every pull: on a
// full flash each try costs a sector erase (garbage collection) and frees nothing (round 6).
// Hub task only.
static const uint32_t FLASH_RETRY_MAX_PULLS = 64;
static uint32_t flash_retry_wait = 0;
static uint32_t flash_retry_in = 0;

void packing_alloc() {
  if (live_p == nullptr) live_p = new PackingLive();
}

// cfg is the Hub task's own copy (what it just handed over): the flash write is slow and never
// holds the spinlock.
static void save(const WsoftPackingConfig &cfg, const char *key_id) {
  if (flash_mutex == nullptr) return;
  // With the key id the answer was signed for: a boot with another pairing (or none) never uses
  // them (packing_bind_pairing), even if a later clear fails. On the heap: the Hub task's stack
  // is small.
  std::unique_ptr<StoredPacking> copy(new (std::nothrow) StoredPacking());
  if (copy) {
    copy->cfg = cfg;
    strlcpy(copy->kid, key_id != nullptr ? key_id : "", sizeof copy->kid);
  }
  xSemaphoreTake(flash_mutex, portMAX_DELAY);
  // packing_forget() sets forgotten before it takes the flash lock: whichever of the two goes
  // first, flash ends up without the old Hub's sizes.
  portENTER_CRITICAL(&lock);
  bool gone = forgotten;
  portEXIT_CRITICAL(&lock);
  if (gone) {
    xSemaphoreGive(flash_mutex);
    return;
  }
  Preferences store;
  bool ok = copy != nullptr && store.begin("packing", false);
  if (ok) {
    // One key, written whole or not at all (StoredPacking).
    ok = store.putBytes("cfg", copy.get(), sizeof *copy) == sizeof *copy;
    store.end();
  }
  xSemaphoreGive(flash_mutex);
  // The new pack sizes are used from RAM either way; a restart before a good write goes back to
  // the copy in flash. packing_take() tries again, further apart each time, until a write works.
  if (!ok && !flash_failed) WSOFT_LOG.println("PACKING flash write failed: the new pack sizes are used from RAM");
  if (ok && flash_failed) WSOFT_LOG.println("PACKING flash write worked again");
  flash_failed = !ok;
  if (ok) {
    flash_retry_wait = 0;
  } else {
    flash_retry_wait = flash_retry_wait == 0 ? 1 : flash_retry_wait * 2;
    if (flash_retry_wait > FLASH_RETRY_MAX_PULLS) flash_retry_wait = FLASH_RETRY_MAX_PULLS;
  }
  flash_retry_in = flash_retry_wait;
}

// RAM back to nothing set: no sizes, auto off, no packer, counts, misses and the pick gone. Under the
// lock.
static void clear_live() {
  wsoft_packing_clear(&live_p->cfg);
  memset(live_p->counts, 0, sizeof live_p->counts);
  live_p->misses_low = 0;
  live_p->misses_high = 0;
  live_p->has_pick = false;
}

// The "packing" namespace emptied, under the same lock as save(), never inside the spinlock. A
// read-only look first: on a board that never had pack sizes there is nothing to clear (and no
// empty namespace is made). clear() removes every key, so the next boot finds no copy and starts
// with nothing set. False when the clear failed.
static bool clear_flash() {
  if (flash_mutex != nullptr) xSemaphoreTake(flash_mutex, portMAX_DELAY);
  bool ok = true;
  Preferences store;
  if (store.begin("packing", true)) {
    store.end();
    ok = store.begin("packing", false) && store.clear();
    store.end();
  }
  if (flash_mutex != nullptr) xSemaphoreGive(flash_mutex);
  return ok;
}

void packing_begin() {
  packing_alloc();  // setup, heap whole, before the Hub task starts (hub_begin comes after)
  flash_mutex = xSemaphoreCreateMutex();
  std::unique_ptr<StoredPacking> copy_p(new StoredPacking());  // boot-only, freed on return
  StoredPacking &copy = *copy_p;
  WsoftPackingConfig &stored = copy.cfg;
  live_p->has_copy = false;  // a new start: packing_bind_pairing() comes next
  live_p->copy_ok = false;
  live_p->stored_kid[0] = 0;
  Preferences store;
  // Read-only: false on a board that never had pack sizes (nothing stored, so nothing is set).
  if (store.begin("packing", true)) {
    // A cleared namespace stays (empty): no copy there is nothing stored, as on a new board.
    size_t length = store.getBytesLength("cfg");
    bool ok = length == sizeof copy && store.getBytes("cfg", &copy, sizeof copy) == sizeof copy;
    store.end();
    // Raw bytes from flash are used only while they are this build's (version, size), the key id
    // ends inside its buffer, and the sizes still follow the parse rules (count <= 8, sizes,
    // limits, no overlap, the packer): wsoft_packing_valid. Anything else: nothing set.
    if (!ok || copy.version != STORED_VERSION || memchr(copy.kid, 0, sizeof copy.kid) == nullptr ||
        stored.count > WSOFT_PACKING_MAX || !wsoft_packing_valid(stored)) {
      ok = false;
      wsoft_packing_clear(&stored);
    }
    // The pairing they came from, checked by packing_bind_pairing() before the Hub task starts.
    // None (a copy without one): never a match.
    strlcpy(live_p->stored_kid, ok ? copy.kid : "", sizeof live_p->stored_kid);
    live_p->has_copy = length > 0;
    live_p->copy_ok = ok;
  }
  portENTER_CRITICAL(&lock);
  live_p->cfg = stored;
  forgotten = false;  // a new start: nothing is forgotten yet
  portEXIT_CRITICAL(&lock);
  // The packer the Hub set, for the bag rules and the stamp (packers.cpp), until the first pull.
  packers_set_assigned(stored.has_packer ? stored.packer_code : "");
  WSOFT_LOG.printf("PACKING auto=%s sizes=%u steady=%us packer=%s\n", stored.auto_on ? "on" : "off",
                   (unsigned)stored.count, (unsigned)stored.steady_s, stored.has_packer ? stored.packer_code : "none");
}

bool packing_pull_due() {
  portENTER_CRITICAL(&lock);
  bool due = (int32_t)(millis() - next_pull_ms) >= 0;
  portEXIT_CRITICAL(&lock);
  return due;
}

bool packing_request(char *out, size_t size) {
  return wsoft_packing_request(out, size);
}

void packing_take(const WsoftPackingConfig &fresh, const char *key_id) {
  if (live_p == nullptr) return;
  portENTER_CRITICAL(&lock);
  if (forgotten) {  // answered after the pairing changed: the old Hub's, never kept
    portEXIT_CRITICAL(&lock);
    return;
  }
  bool changed = !wsoft_packing_same(live_p->cfg, fresh);
  if (changed) {
    // A size that stays (same code) keeps its count; a new one starts at 0.
    uint32_t counts[WSOFT_PACKING_MAX] = {};
    size_t old_n = live_p->cfg.count <= WSOFT_PACKING_MAX ? live_p->cfg.count : WSOFT_PACKING_MAX;
    size_t new_n = fresh.count <= WSOFT_PACKING_MAX ? fresh.count : WSOFT_PACKING_MAX;
    for (size_t i = 0; i < new_n; i++) {
      for (size_t j = 0; j < old_n; j++) {
        if (strcmp(fresh.sizes[i].code, live_p->cfg.sizes[j].code) == 0) {
          counts[i] = live_p->counts[j];
          break;
        }
      }
    }
    live_p->cfg = fresh;
    memcpy(live_p->counts, counts, sizeof counts);
    live_p->has_pick = false;  // the next reading picks from the new list
  }
  next_pull_ms = millis() + PULL_MS;
  last_ok_ms = millis();
  has_ok = true;
  hub_has_packing = true;
  portEXIT_CRITICAL(&lock);
  packers_set_assigned(fresh.has_packer ? fresh.packer_code : "");
  // packing_forget() may have run on another task since the lock above. Its "nobody" must stand,
  // and save() does not write (it looks again under the flash lock).
  portENTER_CRITICAL(&lock);
  bool gone = forgotten;
  portEXIT_CRITICAL(&lock);
  if (gone) {
    packers_set_assigned("");
    return;
  }
  if (!changed) {
    // The last write failed, so flash may still hold older pack sizes than RAM: try again until a
    // write works (after a restart, flash is what the board starts with), 1, 2, 4 ... pulls apart.
    if (flash_failed) {
      if (flash_retry_in > 0) {
        flash_retry_in--;
      } else {
        save(fresh, key_id);
      }
    }
    return;
  }
  // Flash is written only when something changed (a pull a minute must not wear it out).
  save(fresh, key_id);
  WSOFT_LOG.printf("PACKING from the Hub: auto=%s sizes=%u steady=%us packer=%s\n", fresh.auto_on ? "on" : "off",
                   (unsigned)fresh.count, (unsigned)fresh.steady_s, fresh.has_packer ? fresh.packer_code : "none");
}

void packing_failed(int status) {
  bool old_hub = status == 401 || status == 403 || status == 404;
  portENTER_CRITICAL(&lock);
  next_pull_ms = millis() + (old_hub ? OLD_HUB_MS : RETRY_MS);
  if (old_hub) hub_has_packing = false;
  portEXIT_CRITICAL(&lock);
  // Once per wait; the pack sizes the board already holds stay in use.
  if (old_hub) WSOFT_LOG.printf("HUB packing not on this Hub (status=%d), retry in 10 min\n", status);
}

void packing_forget() {
  // RAM first, under the lock. forgotten is set before the flash lock is taken (see save()).
  portENTER_CRITICAL(&lock);
  forgotten = true;
  if (live_p != nullptr) clear_live();
  has_ok = false;  // what the page shows is no longer from a pull
  portEXIT_CRITICAL(&lock);
  packers_set_assigned("");
  // Who this board remembers as signed in (or out) belongs to the old Hub too.
  packers_forget_local();
  // A failed clear leaves the old sizes in flash, stored with the old pairing's key id: the next
  // boot, with the new pairing or none, does not use them (packing_bind_pairing).
  bool ok = clear_flash();
  WSOFT_LOG.println(ok ? "PACKING pairing changed: pack sizes and packer cleared"
                       : "PACKING pairing changed: pack sizes cleared, but the flash clear failed (not used after the restart)");
}

void packing_bind_pairing(const char *key_id) {
  if (live_p == nullptr) return;
  if (wsoft_packing_boot(live_p->has_copy, live_p->copy_ok, live_p->stored_kid, key_id) !=
      WSOFT_PACKING_BOOT_CLEAR) {
    return;  // nothing stored, or a whole copy for this pairing (already set by packing_begin)
  }
  // Left by another pairing (or a copy with none), or not whole: never used.
  portENTER_CRITICAL(&lock);
  clear_live();
  portEXIT_CRITICAL(&lock);
  packers_set_assigned("");
  bool cleared = clear_flash();
  live_p->has_copy = !cleared;
  WSOFT_LOG.println(cleared ? "PACKING pack sizes in flash not for this pairing (or not whole): cleared"
                            : "PACKING pack sizes in flash not for this pairing (or not whole): not used (the flash clear failed)");
}

bool packing_pick(int32_t net, int decimals, int unit, WsoftHiloProduct *product_out, uint32_t *steady_ms_out) {
  if (live_p == nullptr) return false;
  size_t index = 0;
  portENTER_CRITICAL(&lock);
  bool picked = wsoft_packing_pick(live_p->cfg, net, decimals, unit, &index, nullptr);
  if (picked) {
    live_p->pick = live_p->cfg.sizes[index];
    if (product_out != nullptr) *product_out = live_p->pick;
    if (steady_ms_out != nullptr) *steady_ms_out = wsoft_packing_steady_ms(live_p->cfg);
  }
  live_p->has_pick = picked;
  portEXIT_CRITICAL(&lock);
  return picked;
}

bool packing_current(WsoftHiloProduct *out) {
  if (live_p == nullptr || out == nullptr) return false;
  portENTER_CRITICAL(&lock);
  bool on = live_p->has_pick;
  if (on) *out = live_p->pick;
  portEXIT_CRITICAL(&lock);
  return on;
}

bool packing_assigned_packer(char *code, size_t code_size, char *name, size_t name_size) {
  if (code != nullptr && code_size > 0) code[0] = 0;
  if (name != nullptr && name_size > 0) name[0] = 0;
  if (live_p == nullptr) return false;
  portENTER_CRITICAL(&lock);
  bool set = live_p->cfg.has_packer;
  if (set) {
    if (code != nullptr && code_size > 0) strlcpy(code, live_p->cfg.packer_code, code_size);
    if (name != nullptr && name_size > 0) strlcpy(name, live_p->cfg.packer_name, name_size);
  }
  portEXIT_CRITICAL(&lock);
  return set;
}

void packing_on_saved(const WsoftHiloStamp &stamp) {
  if (live_p == nullptr || !stamp.on || stamp.code[0] == 0) return;
  portENTER_CRITICAL(&lock);
  if (stamp.state == WSOFT_HILO_PASS || stamp.overridden) {
    size_t n = live_p->cfg.count <= WSOFT_PACKING_MAX ? live_p->cfg.count : WSOFT_PACKING_MAX;
    for (size_t i = 0; i < n; i++) {
      if (strcmp(live_p->cfg.sizes[i].code, stamp.code) == 0) {
        live_p->counts[i]++;
        break;
      }
    }
  } else if (stamp.state == WSOFT_HILO_LOW) {
    live_p->misses_low++;
  } else if (stamp.state == WSOFT_HILO_HIGH) {
    live_p->misses_high++;
  }
  portEXIT_CRITICAL(&lock);
}

void packing_info(PackingInfo *out) {
  if (out == nullptr || live_p == nullptr) return;
  portENTER_CRITICAL(&lock);
  out->cfg = live_p->cfg;
  memcpy(out->counts, live_p->counts, sizeof out->counts);
  out->misses_low = live_p->misses_low;
  out->misses_high = live_p->misses_high;
  out->active = wsoft_packing_active(live_p->cfg);
  out->has_current = live_p->has_pick;
  strlcpy(out->current, live_p->has_pick ? live_p->pick.code : "", sizeof out->current);
  out->has_ok = has_ok;
  out->last_ok_s = has_ok ? (millis() - last_ok_ms) / 1000 : 0;
  out->hub_has_packing = hub_has_packing;
  portEXIT_CRITICAL(&lock);
}
