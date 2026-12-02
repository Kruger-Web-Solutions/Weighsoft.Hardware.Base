#include "packers.h"

#include <memory>
#include <new>

#include "wsoft_log.h"

#include <Preferences.h>
#include <ctype.h>
#include <freertos/semphr.h>
#ifdef ESP32
#include <nvs.h>
#endif
#include <string.h>
#include <wsoft_hub_code.h>

static bool eq_ci(const char *a, const char *b) {
  if (a == nullptr || b == nullptr) return false;
  while (*a && *b) {
    if (tolower((unsigned char)*a) != tolower((unsigned char)*b)) return false;
    a++;
    b++;
  }
  return *a == *b;
}

static const uint32_t PULL_MS = 60000;
static const uint32_t RETRY_MS = 15000;
static const uint32_t AFTER_CHANGE_MS = 2000;
static const uint32_t STORED_VERSION = 1;

static portMUX_TYPE lock = portMUX_INITIALIZER_UNLOCKED;
static SemaphoreHandle_t flash_mutex = nullptr;
static SemaphoreHandle_t mgr_mutex = nullptr;

// The live roster and outbox live on the heap, not in static DRAM: the yellow board (ESP32, no
// PSRAM) ran out of static DRAM once packers landed (28 Nov 2026). Made once by packers_alloc()
// from packers_begin() in setup (NOT by a global constructor: the ESP32 heap is small that early, and NOT
// by a function-local static: its guard takes a lock, which hangs inside a spinlock). Never freed.
static WsoftPackerRoster *live_roster_p = nullptr;
static WsoftBagEventOutbox *live_outbox_p = nullptr;
// The sign-ins and sign-outs this board remembers (Hub ADR 0012, about 0.5 KB; heap like the others).
static WsoftPackerLocal *live_local_p = nullptr;
#define roster (*live_roster_p)  // require_packer_bags defaults to false
static WsoftPackerStrip strip;
static WsoftPackerPinGuard pin_guard;
#define outbox (*live_outbox_p)
#define local_signins (*live_local_p)

void packers_alloc() {
  if (live_roster_p == nullptr) live_roster_p = new WsoftPackerRoster();
  if (live_outbox_p == nullptr) live_outbox_p = new WsoftBagEventOutbox();
  if (live_local_p == nullptr) live_local_p = new WsoftPackerLocal();
}

// Scratch copies, each used by one function only (same rules as the statics they were).
struct MgrCandidate {
  char code[WSOFT_PACKER_CODE_MAX + 1];
  char name[WSOFT_PACKER_NAME_MAX + 1];
  uint8_t salt[WSOFT_PACKER_PIN_SALT_SIZE];
  uint8_t hash[32];
};

static uint32_t next_pull_ms = 0;
static uint32_t next_events_ms = 0;
static uint32_t last_ok_ms = 0;
// The packer the Hub set for this scale (Hub ADR 0012), "" = nobody. Under the lock.
static char assigned[WSOFT_PACKER_CODE_MAX + 1] = "";
// The pairing (key id) the remembered sign-ins belong to, written with them. Under the lock.
static char local_kid[WSOFT_HUB_ID_MAX] = "";
// Set by packers_bind_pairing() at boot: until then the lists read from flash may be another
// pairing's, so nothing is put on the strip and the remembered sign-outs are not applied.
static bool local_bound = false;
// The pairing the roster's "signed in here" marks belong to (written with the roster, round 6).
// ROSTER_KID_NONE: no roster in flash; ROSTER_KID_UNKNOWN: a roster from firmware before round 6
// (no pairing with it: adopted by the pairing in use). Under the lock.
enum RosterKidState { ROSTER_KID_NONE, ROSTER_KID_UNKNOWN, ROSTER_KID_KNOWN };
static RosterKidState roster_kid_state = ROSTER_KID_NONE;
static char roster_kid[WSOFT_HUB_ID_MAX] = "";
// The last write of the remembered sign-ins failed (or had no memory): packers_tick() tries again
// at once, then 10 s after a failed try, the wait doubling up to 10 minutes, until one works. Not
// faster: on a full flash each failed write can make NVS erase a page to find room, and a fixed
// short retry would wear the flash. Under the lock.
static bool local_unsaved = false;
static uint32_t local_retry_ms = 0;
static uint32_t local_retry_wait_ms = 0;
static const uint32_t LOCAL_RETRY_FIRST_MS = 10000;
static const uint32_t LOCAL_RETRY_MAX_MS = 600000;
// Every change of the remembered sign-ins is followed by save_state(with_local), which counts it
// here first. A write that worked clears local_unsaved only when no change was counted after its
// copy was taken, so an older copy written late never hides a newer change whose own save failed
// (round 6, CodeRabbit). Under the lock.
static uint32_t local_gen = 0;
// The last write of the packer list / the bag outbox failed (flash full): said once, until one
// works. Under the flash mutex.
static bool roster_flash_failed = false;
static bool outbox_flash_failed = false;

// Under the lock: the remembered sign-ins in flash are not the live ones. The first failure makes
// the retry due at once (now_ms: also right after millis() wraps) and starts the wait again.
static void local_mark_unsaved(uint32_t now_ms) {
  if (local_unsaved) return;
  local_unsaved = true;
  local_retry_ms = now_ms;
  local_retry_wait_ms = 0;
}

// The roster as kept in flash (key "roster"): with the pairing it was pulled under, so another
// pairing's "signed in here" marks are never believed (packers_bind_pairing). Firmware before
// round 6 wrote the roster alone (sizeof(WsoftPackerRoster)); that copy is still read, as a roster
// of unknown pairing. Older firmware ignores this longer copy (a wrong size): it pulls again.
// The remembered sign-ins are kept in a short form of their own (key "local", with their pairing:
// wsoft_packer_local_encode).
struct StoredRoster {
  WsoftPackerRoster list;  // not "roster": that name is the live roster's macro here
  char kid[WSOFT_HUB_ID_MAX] = "";
};

// The remembered sign-ins come back on the strip only while the Hub has set a packer for this
// scale: they matter only then (they keep the Hub's packer from taking their packs). With nobody
// set, the strip adds nobody from them; the remembered sign-outs still apply (a Hub's "signed in
// here" for a packer signed out on this board is not believed until a pull shows the Hub heard it).
// Not before they are bound to the pairing in use (packers_bind_pairing). Under the lock.
static const WsoftPackerLocal *refill_local() {
  return local_bound && assigned[0] != 0 ? &local_signins : nullptr;
}

static void save_state(bool with_roster, bool with_outbox, bool with_pin_fails, bool with_local = false) {
  if (flash_mutex == nullptr) return;
  if (with_local) {
    // First: the change this save is for is counted before any copy is taken (local_gen).
    portENTER_CRITICAL(&lock);
    local_gen++;
    portEXIT_CRITICAL(&lock);
  }
  // Copies for this save only (the yellow board has no RAM to keep spares). No memory: the save
  // is skipped; the live state is unchanged and the next save writes it.
  std::unique_ptr<StoredRoster> roster_p(with_roster ? new (std::nothrow) StoredRoster() : nullptr);
  std::unique_ptr<WsoftBagEventOutbox> outbox_p(with_outbox ? new (std::nothrow) WsoftBagEventOutbox() : nullptr);
  std::unique_ptr<uint8_t[]> local_p(with_local ? new (std::nothrow) uint8_t[WSOFT_PACKER_LOCAL_BLOB_MAX] : nullptr);
  if ((with_roster && !roster_p) || (with_outbox && !outbox_p) || (with_local && !local_p)) {
    WSOFT_LOG.println("PACKERS save skipped: no memory");
    if (with_local) {
      // Counted above, so no save of an older copy can clear this (packers_tick() tries again).
      uint32_t now = millis();
      portENTER_CRITICAL(&lock);
      local_mark_unsaved(now);
      portEXIT_CRITICAL(&lock);
    }
    return;
  }
  uint32_t fails_copy = 0;
  size_t local_len = 0;
  uint32_t local_copy_gen = 0;

  xSemaphoreTake(flash_mutex, portMAX_DELAY);
  portENTER_CRITICAL(&lock);
  if (with_roster) {
    roster_p->list = roster;
    strlcpy(roster_p->kid, roster_kid, sizeof roster_p->kid);
  }
  if (with_outbox) *outbox_p = outbox;
  if (with_pin_fails) fails_copy = pin_guard.fails();
  if (with_local) {
    // The short form, written straight from the live lists (a few hundred bytes at most to walk).
    local_len = wsoft_packer_local_encode(local_signins, local_kid, local_p.get(), WSOFT_PACKER_LOCAL_BLOB_MAX);
    local_copy_gen = local_gen;
  }
  portEXIT_CRITICAL(&lock);

  bool local_ok = false;
  bool roster_ok = !with_roster;
  bool outbox_ok = !with_outbox;
  Preferences store;
  if (store.begin("packers", false)) {
    store.putUInt("ver", STORED_VERSION);
    if (with_roster) roster_ok = store.putBytes("roster", roster_p.get(), sizeof *roster_p) == sizeof *roster_p;
    if (with_outbox) outbox_ok = store.putBytes("outbox", outbox_p.get(), sizeof *outbox_p) == sizeof *outbox_p;
    if (with_pin_fails) store.putUInt("fails", fails_copy);
    // A small key of its own (older firmware never reads it). Checked: a sign-out that is not in
    // flash could come back after a restart, so a failed write is tried again (packers_tick).
    if (with_local && local_len > 0) local_ok = store.putBytes("local", local_p.get(), local_len) == local_len;
    store.end();
  }
  bool was_unsaved = false;
  bool now_saved = false;
  if (with_local) {
    // Still holding the flash mutex, so copies are written in the order they were taken. A copy
    // that worked covers every change counted before it was taken; a change counted after it
    // keeps (or will set) local_unsaved itself.
    uint32_t now = millis();
    portENTER_CRITICAL(&lock);
    was_unsaved = local_unsaved;
    if (local_ok) {
      if (local_copy_gen == local_gen) local_unsaved = false;
    } else {
      local_mark_unsaved(now);
    }
    now_saved = !local_unsaved;
    portEXIT_CRITICAL(&lock);
  }
  // The list and the outbox are used from RAM either way, and their next save tries again; a
  // restart before a good write goes back to the copy in flash. Said once, until a write works.
  const char *roster_note = nullptr;
  const char *outbox_note = nullptr;
  if (with_roster && roster_ok == roster_flash_failed) {
    roster_note = roster_ok ? "PACKERS packer list saved again"
                            : "PACKERS packer list not saved (flash full?): used from RAM until a save works";
    roster_flash_failed = !roster_ok;
  }
  if (with_outbox && outbox_ok == outbox_flash_failed) {
    outbox_note = outbox_ok ? "PACKERS bag events saved again"
                            : "PACKERS bag events not saved (flash full?): kept in RAM until sent";
    outbox_flash_failed = !outbox_ok;
  }
  xSemaphoreGive(flash_mutex);
  if (roster_note != nullptr) WSOFT_LOG.println(roster_note);
  if (outbox_note != nullptr) WSOFT_LOG.println(outbox_note);
  if (with_local && !local_ok && !was_unsaved) {
    WSOFT_LOG.println(local_len == 0 ? "PACKERS remembered sign-ins not saved: lists not valid"
                                     : "PACKERS remembered sign-ins not saved (flash): trying again (10 s, then up to 10 min apart)");
  } else if (with_local && was_unsaved && now_saved) {
    WSOFT_LOG.println("PACKERS remembered sign-ins saved");
  }
}

static bool roster_equal(const WsoftPackerRoster &a, const WsoftPackerRoster &b) {
  if (a.require_packer_bags != b.require_packer_bags ||
      strcmp(a.pack_unit_label, b.pack_unit_label) != 0 ||
      a.count != b.count) {
    return false;
  }
  for (size_t i = 0; i < a.count; i++) {
    const WsoftPackerEntry &x = a.packers[i];
    const WsoftPackerEntry &y = b.packers[i];
    if (strcmp(x.packer_id, y.packer_id) != 0 ||
        strcmp(x.code, y.code) != 0 ||
        strcmp(x.name, y.name) != 0 ||
        x.floor_manager != y.floor_manager ||
        x.has_verifier != y.has_verifier ||
        memcmp(x.pin_salt, y.pin_salt, sizeof x.pin_salt) != 0 ||
        memcmp(x.pin_sha256, y.pin_sha256, sizeof x.pin_sha256) != 0 ||
        x.has_batch != y.has_batch ||
        strcmp(x.batch_id, y.batch_id) != 0 ||
        x.issued != y.issued ||
        x.remaining != y.remaining ||
        x.signed_in_here != y.signed_in_here) {
      return false;
    }
  }
  return true;
}

void packers_begin() {
  packers_alloc();  // setup, heap whole, before the Hub task starts (hub_begin comes after)
  flash_mutex = xSemaphoreCreateMutex();
  mgr_mutex = xSemaphoreCreateMutex();
  // Boot-only copies on the heap, handed back when packers_begin() returns.
  std::unique_ptr<StoredRoster> stored_roster_p(new StoredRoster());
  std::unique_ptr<WsoftBagEventOutbox> stored_outbox_p(new WsoftBagEventOutbox());
  std::unique_ptr<WsoftPackerLocal> stored_local_p(new WsoftPackerLocal());
  WsoftPackerRoster &stored_roster = stored_roster_p->list;
  WsoftBagEventOutbox &stored_outbox = *stored_outbox_p;
  WsoftPackerLocal &stored_local = *stored_local_p;
  char stored_local_kid[WSOFT_HUB_ID_MAX] = "";
  RosterKidState stored_kid_state = ROSTER_KID_NONE;
  // In place: a temporary roster (about 10 KB) overflowed the loop task's stack at boot.
  wsoft_packer_roster_reset(&stored_roster);
  stored_roster_p->kid[0] = 0;
  stored_outbox.clear();
  wsoft_packer_local_clear(&stored_local);
  uint32_t stored_fails = 0;

  Preferences store;
  if (store.begin("packers", true)) {
    if (store.getUInt("ver", 0) == STORED_VERSION) {
      // With its pairing (round 6), or alone (firmware before it: pairing unknown).
      size_t roster_len = store.getBytesLength("roster");
      if (roster_len == sizeof(StoredRoster) || roster_len == sizeof(WsoftPackerRoster)) {
        bool with_kid = roster_len == sizeof(StoredRoster);
        void *dst = with_kid ? (void *)stored_roster_p.get() : (void *)&stored_roster;
        if (store.getBytes("roster", dst, roster_len) != roster_len || stored_roster.count > WSOFT_PACKERS_MAX ||
            stored_roster.evicted_count > WSOFT_PACKERS_MAX ||
            (with_kid && memchr(stored_roster_p->kid, 0, sizeof stored_roster_p->kid) == nullptr)) {
          wsoft_packer_roster_reset(&stored_roster);
          stored_roster_p->kid[0] = 0;
        } else {
          stored_kid_state = with_kid ? ROSTER_KID_KNOWN : ROSTER_KID_UNKNOWN;
        }
      }
      if (store.getBytesLength("outbox") == sizeof stored_outbox) {
        if (store.getBytes("outbox", &stored_outbox, sizeof stored_outbox) != sizeof stored_outbox ||
            stored_outbox.size() > WSOFT_BAG_OUTBOX_MAX) {
          stored_outbox.clear();
        }
      }
      stored_fails = store.getUInt("fails", 0);
      // The short form, used only when it reads back exactly (wsoft_packer_local_decode: round 5's
      // whole-struct copy or a damaged one is not); packers_bind_pairing() checks its pairing.
      size_t local_len = store.getBytesLength("local");
      if (local_len > 0 && local_len <= WSOFT_PACKER_LOCAL_BLOB_MAX) {
        std::unique_ptr<uint8_t[]> blob(new uint8_t[local_len]);
        if (store.getBytes("local", blob.get(), local_len) != local_len ||
            !wsoft_packer_local_decode(blob.get(), local_len, &stored_local, stored_local_kid,
                                       sizeof stored_local_kid)) {
          wsoft_packer_local_clear(&stored_local);
          stored_local_kid[0] = 0;
        }
      }
    }
    store.end();
  }
  portENTER_CRITICAL(&lock);
  roster = stored_roster;
  outbox = stored_outbox;
  local_signins = stored_local;
  strlcpy(local_kid, stored_local_kid, sizeof local_kid);
  roster_kid_state = stored_kid_state;
  strlcpy(roster_kid, stored_roster_p->kid, sizeof roster_kid);
  pin_guard = WsoftPackerPinGuard(stored_fails, millis());
  // Nothing goes on the strip yet and the sign-outs remembered here are not applied: until
  // packers_bind_pairing() (hub_begin) checks the pairing, the roster's "signed in here" marks and
  // the remembered lists may be another pairing's (round 6, CodeRabbit).
  portEXIT_CRITICAL(&lock);

  WSOFT_LOG.printf("PACKERS required=%d count=%u unit=%s outbox=%u here=%u out=%u hold=%d\n",
                   stored_roster.require_packer_bags ? 1 : 0, (unsigned)stored_roster.count,
                   stored_roster.pack_unit_label, (unsigned)stored_outbox.size(),
                   (unsigned)stored_local.here_count, (unsigned)stored_local.out_count,
                   stored_local.hold ? 1 : 0);
#ifdef ESP32
  nvs_stats_t nvs_st;
  if (nvs_get_stats(nullptr, &nvs_st) == ESP_OK) {
    WSOFT_LOG.printf("NVS used=%u free=%u total=%u namespaces=%u\n",
                     (unsigned)nvs_st.used_entries, (unsigned)nvs_st.free_entries,
                     (unsigned)nvs_st.total_entries, (unsigned)nvs_st.namespace_count);
  }
#endif
}

bool packers_required() {
  portENTER_CRITICAL(&lock);
  bool req = roster.require_packer_bags;
  portEXIT_CRITICAL(&lock);
  return req;
}

void packers_set_assigned(const char *code) {
  char next[WSOFT_PACKER_CODE_MAX + 1] = "";
  if (code != nullptr) strlcpy(next, code, sizeof next);
  portENTER_CRITICAL(&lock);
  bool changed = strcmp(assigned, next) != 0;
  if (changed) strlcpy(assigned, next, sizeof assigned);
  // A packer set now: the sign-ins this board remembers show on the strip again (not selected).
  // Only added: the last pull's evicted codes are not applied again (a packer who signed in here
  // again since that pull stays, and stays selected). Not before packers_bind_pairing: at boot
  // (packing_begin) the roster read from flash may still hold another pairing's "signed in here"
  // marks and the remembered sign-outs are not applied yet; the bind refills the strip itself once
  // they are (round 7).
  if (changed && next[0] != 0 && local_bound) strip.refill(roster, millis(), refill_local());
  portEXIT_CRITICAL(&lock);
  if (changed) WSOFT_LOG.printf("PACKERS packer set by the Hub for this scale: %s\n", next[0] ? next : "nobody");
}

WsoftSaveResult packers_save_hold(char *packer_out, size_t packer_size, PackersSaveMeta *meta) {
  if (meta != nullptr) *meta = PackersSaveMeta();
  bool found = false;
  portENTER_CRITICAL(&lock);
  WsoftSaveResult hold = wsoft_packer_save_hold(roster, strip, assigned, &local_signins);
  const char *judged = wsoft_packer_effective_code(roster, strip, assigned, &local_signins);
  if (packer_out != nullptr && packer_size > 0) strlcpy(packer_out, judged, packer_size);
  // Bag tracking on or off, read with the decision (round 7): the save follows this one reading.
  if (meta != nullptr) meta->tracked = roster.require_packer_bags;
  if (meta != nullptr && roster.require_packer_bags && judged[0] != 0) {
    // The stamp, taken with the decision: a pull between this and the save cannot change it.
    const WsoftPackerEntry *p = wsoft_packer_find(roster, judged);
    if (p != nullptr) {
      strlcpy(meta->code, p->code, sizeof meta->code);
      strlcpy(meta->name, p->name, sizeof meta->name);
      strlcpy(meta->batch_id, p->batch_id, sizeof meta->batch_id);
      found = true;
    }
  }
  portEXIT_CRITICAL(&lock);
  if (found) wsoft_make_weighing_safe(meta->name);  // as packers_active_meta
  return hold;
}

bool packers_active_meta(const char *packer, char *code, size_t code_size, char *name, size_t name_size,
                         char *batch_id, size_t batch_size) {
  portENTER_CRITICAL(&lock);
  bool ok = false;
  // The packer the save guard judged. Else the strip's active packer, else the one the Hub set for
  // this scale: the guard's own choice (wsoft_packer_effective_code; with nobody set, the strip's
  // as before).
  const char *active =
      packer != nullptr ? packer : wsoft_packer_effective_code(roster, strip, assigned, &local_signins);
  if (roster.require_packer_bags && active[0] != 0) {
    const WsoftPackerEntry *p = wsoft_packer_find(roster, active);
    if (p != nullptr) {
      if (code && code_size > 0) strlcpy(code, p->code, code_size);
      if (name && name_size > 0) strlcpy(name, p->name, name_size);
      if (batch_id && batch_size > 0) strlcpy(batch_id, p->batch_id, batch_size);
      ok = true;
    }
  }
  portEXIT_CRITICAL(&lock);
  // The roster keeps a name as the Hub sent it, and the Hub allows any character in a name. The
  // weighing JSON refuses ", \ and control characters, and a weighing it refuses is lost.
  if (ok && name && name_size > 0) wsoft_make_weighing_safe(name);
  return ok;
}

void packers_on_saved(const char *packer_code, const WsoftHiloStamp *hilo, const char *batch_id) {
  bool changed = false;
  portENTER_CRITICAL(&lock);
  if (roster.require_packer_bags && packer_code != nullptr && packer_code[0] != 0) {
    changed = wsoft_packer_record_save(&roster, packer_code, hilo, batch_id);
    strip.touch_active(millis());
  }
  portEXIT_CRITICAL(&lock);
  if (changed) save_state(true, false, false);
}

void packers_on_void(const char *packer_code, const char *batch_id) {
  bool changed = false;
  portENTER_CRITICAL(&lock);
  if (roster.require_packer_bags && packer_code != nullptr && packer_code[0] != 0) {
    changed = wsoft_packer_record_void(&roster, packer_code, batch_id);
  }
  portEXIT_CRITICAL(&lock);
  if (changed) save_state(true, false, false);
}

WsoftPackerPinResult packers_sign_in_offline(const char *code, const char *pin, uint32_t now_ms,
                                             uint32_t *locked_s_out, WsoftPackerEntry *out_entry) {
  WsoftPackerPinResult result = WSOFT_PACKER_PIN_NOT_SET;
  uint32_t prev_fails = 0, next_fails = 0, locked_s = 0;

  bool found = false;
  bool has_verifier = false;
  bool locked_now = false;
  uint8_t salt[WSOFT_PACKER_PIN_SALT_SIZE] = {};
  uint8_t hash[32] = {};

  portENTER_CRITICAL(&lock);
  prev_fails = pin_guard.fails();
  locked_now = pin_guard.locked_s(now_ms) > 0;
  const WsoftPackerEntry *entry = wsoft_packer_find(roster, code);
  if (entry != nullptr) {
    found = true;
    has_verifier = entry->has_verifier;
    if (has_verifier && !locked_now) {
      memcpy(salt, entry->pin_salt, sizeof salt);
      memcpy(hash, entry->pin_sha256, sizeof hash);
    }
  }
  portEXIT_CRITICAL(&lock);

  bool pin_ok = (found && has_verifier && !locked_now) && wsoft_packer_pin_matches(salt, hash, pin);
  bool local_changed = false;

  portENTER_CRITICAL(&lock);
  if (!found || !has_verifier) {
    result = WSOFT_PACKER_PIN_NOT_SET;
  } else if (pin_guard.locked_s(now_ms) > 0) {
    result = WSOFT_PACKER_PIN_LOCKED;
  } else if (pin_ok) {
    const WsoftPackerEntry *fresh = wsoft_packer_find(roster, code);
    if (fresh != nullptr && fresh->has_verifier && memcmp(fresh->pin_salt, salt, sizeof salt) == 0 &&
        memcmp(fresh->pin_sha256, hash, sizeof hash) == 0) {
      pin_guard.right();
      if (!fresh->floor_manager) {
        // The Hub never hears this one: the board remembers it (a break or a restart keeps it),
        // also when the strip is full and does not show them (round 6: never PIN OK unremembered).
        strip.sign_in(fresh->code, now_ms);
        local_changed = wsoft_packer_local_signed_in(&local_signins, fresh->code);
      }
      if (out_entry) *out_entry = *fresh;
      next_pull_ms = now_ms + AFTER_CHANGE_MS;
      result = WSOFT_PACKER_PIN_OK;
    } else {
      result = WSOFT_PACKER_PIN_NOT_SET;
    }
  } else {
    pin_guard.wrong(now_ms);
    result = pin_guard.locked_s(now_ms) > 0 ? WSOFT_PACKER_PIN_LOCKED : WSOFT_PACKER_PIN_WRONG;
  }
  next_fails = pin_guard.fails();
  locked_s = pin_guard.locked_s(now_ms);
  portEXIT_CRITICAL(&lock);

  memset(salt, 0, sizeof salt);
  memset(hash, 0, sizeof hash);

  if (locked_s_out) *locked_s_out = locked_s;
  bool fails_changed = next_fails != prev_fails;
  if (fails_changed || local_changed) save_state(false, false, fails_changed, local_changed);
  return result;
}

WsoftPackerPinResult packers_sign_in_offline(const char *code, const char *pin, WsoftPackerEntry *out_entry) {
  return packers_sign_in_offline(code, pin, millis(), nullptr, out_entry);
}

WsoftPackerPinResult packers_verify_manager_pin(const char *pin, uint32_t now_ms, uint32_t *locked_s_out,
                                                char *actor_code, size_t actor_code_size, char *actor_name,
                                                size_t actor_name_size) {
  if (actor_code && actor_code_size > 0) actor_code[0] = 0;
  if (actor_name && actor_name_size > 0) actor_name[0] = 0;

  // For this check only. No memory: nobody is let in (the PIN is not checked).
  std::unique_ptr<MgrCandidate[]> candidates_p(new (std::nothrow) MgrCandidate[WSOFT_PACKERS_MAX]);
  if (!candidates_p) {
    WSOFT_LOG.println("PACKERS manager PIN: no memory");
    return WSOFT_PACKER_PIN_NOT_SET;
  }
  MgrCandidate *candidates = candidates_p.get();
  if (mgr_mutex == nullptr) return WSOFT_PACKER_PIN_NOT_SET;

  WsoftPackerPinResult result = WSOFT_PACKER_PIN_NOT_SET;
  uint32_t prev_fails = 0, next_fails = 0, locked_s = 0;
  bool locked_now = false;
  size_t count = 0;

  xSemaphoreTake(mgr_mutex, portMAX_DELAY);
  portENTER_CRITICAL(&lock);
  prev_fails = pin_guard.fails();
  locked_now = pin_guard.locked_s(now_ms) > 0;
  if (!locked_now) {
    for (size_t i = 0; i < roster.count && i < WSOFT_PACKERS_MAX; i++) {
      const WsoftPackerEntry &p = roster.packers[i];
      if (!p.floor_manager || !p.has_verifier) continue;
      MgrCandidate &c = candidates[count++];
      strlcpy(c.code, p.code, sizeof c.code);
      strlcpy(c.name, p.name[0] ? p.name : p.code, sizeof c.name);
      memcpy(c.salt, p.pin_salt, sizeof c.salt);
      memcpy(c.hash, p.pin_sha256, sizeof c.hash);
    }
  }
  portEXIT_CRITICAL(&lock);

  int matched_idx = -1;
  if (!locked_now) {
    for (size_t i = 0; i < count; i++) {
      if (wsoft_packer_pin_matches(candidates[i].salt, candidates[i].hash, pin)) {
        matched_idx = (int)i;
        break;
      }
    }
  }

  portENTER_CRITICAL(&lock);
  if (pin_guard.locked_s(now_ms) > 0) {
    result = WSOFT_PACKER_PIN_LOCKED;
  } else if (matched_idx >= 0) {
    const MgrCandidate &cand = candidates[matched_idx];
    const WsoftPackerEntry *cur = wsoft_packer_find(roster, cand.code);
    if (cur != nullptr && cur->floor_manager && cur->has_verifier &&
        memcmp(cur->pin_salt, cand.salt, sizeof cand.salt) == 0 &&
        memcmp(cur->pin_sha256, cand.hash, sizeof cand.hash) == 0) {
      pin_guard.right();
      if (actor_code && actor_code_size > 0) strlcpy(actor_code, cur->code, actor_code_size);
      if (actor_name && actor_name_size > 0) strlcpy(actor_name, cur->name[0] ? cur->name : cur->code, actor_name_size);
      result = WSOFT_PACKER_PIN_OK;
    } else {
      result = WSOFT_PACKER_PIN_WRONG;
    }
  } else if (count == 0) {
    result = WSOFT_PACKER_PIN_NOT_SET;
  } else {
    pin_guard.wrong(now_ms);
    result = pin_guard.locked_s(now_ms) > 0 ? WSOFT_PACKER_PIN_LOCKED : WSOFT_PACKER_PIN_WRONG;
  }
  next_fails = pin_guard.fails();
  locked_s = pin_guard.locked_s(now_ms);
  portEXIT_CRITICAL(&lock);

  memset(candidates, 0, sizeof candidates[0] * count);
  xSemaphoreGive(mgr_mutex);

  if (locked_s_out) *locked_s_out = locked_s;
  if (next_fails != prev_fails) save_state(false, false, true);
  return result;
}

bool packers_single_manager_code(char *code_out, size_t code_size) {
  if (code_out && code_size > 0) code_out[0] = 0;
  size_t mgr_count = 0;
  char found[WSOFT_PACKER_CODE_MAX + 1] = "";
  portENTER_CRITICAL(&lock);
  for (size_t i = 0; i < roster.count && i < WSOFT_PACKERS_MAX; i++) {
    if (!roster.packers[i].floor_manager) continue;
    mgr_count++;
    if (mgr_count == 1) strlcpy(found, roster.packers[i].code, sizeof found);
  }
  portEXIT_CRITICAL(&lock);
  if (mgr_count != 1) return false;
  if (code_out && code_size > 0) strlcpy(code_out, found, code_size);
  return true;
}

// A sign-in answer from the Hub (the screen, USB PACKER IN). Sign-outs are queued and sent by
// hub.cpp, their answers not applied: packers_sign_out() already did everything on this board.
void packers_apply_auth(const WsoftPackerAuthReply &reply) {
  uint32_t now = millis();
  bool roster_changed = false;
  bool local_changed = false;
  portENTER_CRITICAL(&lock);
  if (reply.ok) {
    if (strcmp(reply.action, "sign_in") == 0) {
      WsoftPackerEntry *entry = wsoft_packer_find_mut(&roster, reply.code);
      if (entry != nullptr) {
        strlcpy(entry->packer_id, reply.packer_id, sizeof entry->packer_id);
        strlcpy(entry->name, reply.name, sizeof entry->name);
        entry->floor_manager = reply.floor_manager;
        entry->has_batch = reply.has_batch;
        strlcpy(entry->batch_id, reply.batch_id, sizeof entry->batch_id);
        entry->issued = reply.issued;
        entry->remaining = reply.remaining;
        entry->signed_in_here = !reply.floor_manager;
        roster_changed = true;
      }
      if (!reply.floor_manager) {
        strip.sign_in(reply.code, now);  // a full strip does not show them; still signed in here
        local_changed = wsoft_packer_local_signed_in(&local_signins, reply.code);
      }
      next_pull_ms = now + AFTER_CHANGE_MS;
    }
  }
  portEXIT_CRITICAL(&lock);
  if (roster_changed || local_changed) save_state(roster_changed, false, false, local_changed);
}

bool packers_select(const char *code, uint32_t now_ms) {
  bool local_changed = false;
  portENTER_CRITICAL(&lock);
  bool ok = strip.select_code(code, now_ms);
  // Dropped by the strip (a break) but still signed in here: put back and selected, as the next
  // pull or a restart would put them back. Only while the Hub has set a packer for this scale.
  if (!ok && assigned[0] != 0 && wsoft_packer_signed_in_here(roster, &local_signins, code)) {
    const WsoftPackerEntry *p = wsoft_packer_find(roster, code);
    ok = p != nullptr && strip.sign_in(p->code, now_ms);
  }
  if (ok && local_signins.hold) {
    local_signins.hold = false;  // a packer is chosen here: a later sign-out here hands back to the Hub's packer
    local_changed = true;
  }
  portEXIT_CRITICAL(&lock);
  if (local_changed) save_state(false, false, false, true);
  return ok;
}

bool packers_select(const char *code) {
  return packers_select(code, millis());
}

bool packers_sign_out(const char *code) {
  portENTER_CRITICAL(&lock);
  bool ok = strip.sign_out(code);
  // Signed out here (strip or USB PACKER OUT): not signed in here any more, at once, also while
  // the Hub cannot be reached. The caller queues the sign-out for the Hub (sent once it can be
  // reached); until a pull shows the Hub heard it, its old "signed in here" is not believed
  // (local out), so neither the Hub coming back nor a restart puts the packer back.
  bool roster_changed = wsoft_packer_mark_signed_out(&roster, code);
  bool local_changed = wsoft_packer_local_signed_out(&local_signins, roster, code);
  if (ok || roster_changed || local_changed) next_pull_ms = millis() + AFTER_CHANGE_MS;
  portEXIT_CRITICAL(&lock);
  if (roster_changed || local_changed) save_state(roster_changed, false, false, local_changed);
  return ok;
}

bool packers_signed_in_here(const char *code) {
  if (code == nullptr || code[0] == 0 || live_roster_p == nullptr || live_local_p == nullptr) return false;
  portENTER_CRITICAL(&lock);
  bool here = wsoft_packer_signed_in_here(roster, &local_signins, code);
  portEXIT_CRITICAL(&lock);
  return here;
}

void packers_tick(uint32_t now_ms) {
  bool retry = false;
  portENTER_CRITICAL(&lock);
  if (roster.require_packer_bags) {
    strip.expire_idle(now_ms, WSOFT_PACKER_IDLE_DEFAULT_MS);
  }
  if (local_unsaved && (int32_t)(now_ms - local_retry_ms) >= 0) {
    // If this try fails too, the next one waits 10 s, then 20 s, 40 s ... at most 10 minutes.
    if (local_retry_wait_ms == 0) {
      local_retry_wait_ms = LOCAL_RETRY_FIRST_MS;
    } else if (local_retry_wait_ms < LOCAL_RETRY_MAX_MS / 2) {
      local_retry_wait_ms *= 2;
    } else {
      local_retry_wait_ms = LOCAL_RETRY_MAX_MS;
    }
    local_retry_ms = now_ms + local_retry_wait_ms;
    retry = true;
  }
  portEXIT_CRITICAL(&lock);
  if (retry) save_state(false, false, false, true);
}

WsoftBagEventError packers_floor_issue(const char *event_id, const char *actor_code, const char *packer_code,
                                       int32_t quantity, const char *reason_note, const char *occurred_at) {
  portENTER_CRITICAL(&lock);
  WsoftBagEventError err =
      wsoft_packer_floor_issue(&roster, &outbox, event_id, actor_code, packer_code, quantity, reason_note, occurred_at);
  if (err == WSOFT_BAG_OK) next_events_ms = millis();
  portEXIT_CRITICAL(&lock);
  if (err == WSOFT_BAG_OK) save_state(true, true, false);
  return err;
}

WsoftBagEventError packers_floor_handin(const char *event_id, const char *actor_code, const char *packer_code,
                                        int32_t lost_qty, int32_t returned_qty, const char *reason_code,
                                        const char *reason_note, bool close_batch, const char *occurred_at) {
  portENTER_CRITICAL(&lock);
  WsoftBagEventError err = wsoft_packer_floor_handin(&roster, &outbox, event_id, actor_code, packer_code, lost_qty,
                                                     returned_qty, reason_code, reason_note, close_batch, occurred_at);
  if (err == WSOFT_BAG_OK) next_events_ms = millis();
  portEXIT_CRITICAL(&lock);
  if (err == WSOFT_BAG_OK) save_state(true, true, false);
  return err;
}

bool packers_pull_due() {
  portENTER_CRITICAL(&lock);
  bool due = (int32_t)(millis() - next_pull_ms) >= 0;
  portEXIT_CRITICAL(&lock);
  return due;
}

bool packers_request(char *out, size_t size) {
  portENTER_CRITICAL(&lock);
  bool ok = wsoft_packers_request(strip, out, size, &local_signins);
  portEXIT_CRITICAL(&lock);
  return ok;
}

size_t packers_take(WsoftPackerRoster &fresh, char (*resend)[WSOFT_PACKER_CODE_MAX + 1], size_t resend_max,
                    size_t (*unsent)(const char *batch_id)) {
  uint32_t now = millis();
  bool changed = false;
  size_t resend_count = 0;
  portENTER_CRITICAL(&lock);
  // The Hub counted only the weighings it has: the bags of saves here it has not got yet come off
  // again (round 7). Under this lock: a save's weighing is queued before its bag comes off
  // (packers_on_saved), so that bag is never given back. At worst a save landing during this pull
  // counts twice until the next pull after its weighing is sent: one bag too few, never one too many.
  wsoft_packer_less_unsent(&fresh, unsent);
  bool anyone_before = wsoft_packer_anyone_here(roster, strip, &local_signins);
  // First the remembered sign-ins and sign-outs. fresh changes too, before it is compared: a mark
  // the board does not believe must not rewrite the roster in flash at every pull.
  bool local_changed = wsoft_packer_local_take(&local_signins, &fresh, resend, resend_max, &resend_count);
  changed = !roster_equal(roster, fresh);
  roster = fresh;
  strip.sync_roster(roster, now, refill_local());
  // The pull took the last packer signed in here away (signed in on another scale: the Hub may not
  // know they came here): the Hub's packer waits until a packer signs in here (round 6).
  bool held = wsoft_packer_local_after_pull(&local_signins, anyone_before, roster, strip, assigned);
  local_changed = local_changed || held;
  next_pull_ms = now + PULL_MS;
  last_ok_ms = now;
  portEXIT_CRITICAL(&lock);
  if (changed || local_changed) save_state(changed, false, false, local_changed);
  if (held) WSOFT_LOG.println("PACKERS the Hub took the last packer signed in here away: saves wait for a packer to sign in here");
  if (changed) {
    WSOFT_LOG.printf("PACKERS synced required=%d count=%u unit=%s\n",
                     fresh.require_packer_bags ? 1 : 0, (unsigned)fresh.count, fresh.pack_unit_label);
  }
  return resend_count;
}

void packers_forget_local() {
  if (live_local_p == nullptr) return;
  portENTER_CRITICAL(&lock);
  bool had = local_signins.here_count > 0 || local_signins.out_count > 0 || local_signins.hold;
  wsoft_packer_local_clear(&local_signins);
  portEXIT_CRITICAL(&lock);
  if (had) save_state(false, false, false, true);
}

void packers_bind_pairing(const char *key_id) {
  if (live_local_p == nullptr) return;
  char kid[WSOFT_HUB_ID_MAX];
  strlcpy(kid, key_id != nullptr ? key_id : "", sizeof kid);
  bool dropped = false;
  bool marks_dropped = false;
  bool roster_save = false;
  portENTER_CRITICAL(&lock);
  if (strcmp(local_kid, kid) != 0) {
    // Written under another pairing (or none): another Hub's packers. An empty copy needs no write.
    dropped = local_signins.here_count > 0 || local_signins.out_count > 0 || local_signins.hold;
    wsoft_packer_local_clear(&local_signins);
    strlcpy(local_kid, kid, sizeof local_kid);
  }
  if (roster_kid_state == ROSTER_KID_KNOWN && strcmp(roster_kid, kid) != 0) {
    // The roster in flash came from another pairing: its "signed in here" marks are that Hub's
    // sessions, not this one's. Nobody comes back on the strip from them (the list itself stays
    // until the first pull replaces it, as before; the outbox is not touched).
    for (size_t i = 0; i < roster.count && i < WSOFT_PACKERS_MAX; i++) {
      if (roster.packers[i].signed_in_here) {
        roster.packers[i].signed_in_here = false;
        marks_dropped = true;
      }
    }
    roster_save = true;
  } else if (roster_kid_state == ROSTER_KID_UNKNOWN) {
    roster_save = true;  // from firmware before round 6: adopted, and from now on kept with its pairing
  }
  strlcpy(roster_kid, kid, sizeof roster_kid);  // every later roster save is written with it
  if (roster_kid_state != ROSTER_KID_NONE) roster_kid_state = ROSTER_KID_KNOWN;
  // A packer signed out here is not signed in here, whatever the last pull said (a roster save
  // can fail where the small "local" one worked). Only a pull can tell the Hub heard it. Only now:
  // the remembered sign-outs are known to be this pairing's (cleared above if not).
  wsoft_packer_local_mask(local_signins, &roster);
  local_bound = true;
  // The strip was left empty at boot: the packers signed in here under this pairing come back,
  // not selected; the remembered ones too once a packer is set (packing_bind_pairing, next).
  strip.refill(roster, millis(), refill_local());
  portEXIT_CRITICAL(&lock);
  if (dropped) WSOFT_LOG.println("PACKERS remembered sign-ins were from another pairing: forgotten");
  if (marks_dropped) WSOFT_LOG.println("PACKERS packer list in flash was from another pairing: its sign-ins not used");
  if (dropped || roster_save) save_state(roster_save, false, false, dropped);
}

void packers_failed() {
  portENTER_CRITICAL(&lock);
  next_pull_ms = millis() + RETRY_MS;
  portEXIT_CRITICAL(&lock);
}

bool packers_bag_events_due() {
  portENTER_CRITICAL(&lock);
  bool due = outbox.size() > 0 && (int32_t)(millis() - next_events_ms) >= 0;
  portEXIT_CRITICAL(&lock);
  return due;
}

bool packers_bag_events_request(char *out, size_t size, size_t *count) {
  // For this request only. No memory: nothing is sent now; the outbox keeps its events.
  std::unique_ptr<WsoftBagEvent[]> copy_p(new (std::nothrow) WsoftBagEvent[WSOFT_BAG_OUTBOX_MAX]);
  if (!copy_p) {
    if (count) *count = 0;
    return false;
  }
  WsoftBagEvent *copy = copy_p.get();
  size_t n = 0;
  portENTER_CRITICAL(&lock);
  n = outbox.size();
  for (size_t i = 0; i < n; i++) copy[i] = outbox.at(i);
  portEXIT_CRITICAL(&lock);
  if (count) *count = n;
  if (n == 0) return false;
  return wsoft_bag_events_request(copy, n, out, size);
}

void packers_bag_events_take(const WsoftBagEventResult *results, size_t count) {
  size_t handled = 0;
  portENTER_CRITICAL(&lock);
  handled = outbox.apply_results(results, count, &roster);
  next_events_ms = millis() + (outbox.size() > 0 ? RETRY_MS : PULL_MS);
  if (handled > 0) next_pull_ms = millis() + AFTER_CHANGE_MS;
  portEXIT_CRITICAL(&lock);
  if (handled > 0) save_state(true, true, false);
}

void packers_bag_events_failed() {
  portENTER_CRITICAL(&lock);
  next_events_ms = millis() + RETRY_MS;
  portEXIT_CRITICAL(&lock);
}

void packers_info(PackersInfo *out) {
  if (out == nullptr) return;
  portENTER_CRITICAL(&lock);
  out->required = roster.require_packer_bags;
  strlcpy(out->pack_unit_label, roster.pack_unit_label, sizeof out->pack_unit_label);
  out->roster_count = roster.count;
  out->strip_count = strip.count();
  strlcpy(out->active_code, strip.active(), sizeof out->active_code);
  const WsoftPackerEntry *p = wsoft_packer_find(roster, strip.active());
  out->active_remaining = p != nullptr ? p->remaining : 0;
  out->outbox_pending = outbox.size();
  out->last_ok_ms = last_ok_ms;
  portEXIT_CRITICAL(&lock);
}

void packers_pack_unit(char *out, size_t size) {
  if (out == nullptr || size == 0) return;
  portENTER_CRITICAL(&lock);
  strlcpy(out, roster.pack_unit_label, size);
  portEXIT_CRITICAL(&lock);
}

void packers_active_code(char *out, size_t size) {
  if (out == nullptr || size == 0) return;
  portENTER_CRITICAL(&lock);
  strlcpy(out, strip.active(), size);
  portEXIT_CRITICAL(&lock);
}

uint32_t packers_guard_locked_s(uint32_t now_ms) {
  portENTER_CRITICAL(&lock);
  uint32_t s = pin_guard.locked_s(now_ms);
  portEXIT_CRITICAL(&lock);
  return s;
}

int packers_guard_tries_left() {
  portENTER_CRITICAL(&lock);
  int left = pin_guard.tries_left();
  portEXIT_CRITICAL(&lock);
  return left;
}

void packers_ui_snapshot(bool *required_out, char *unit_out, size_t unit_size, WsoftUiStripEntry *strip_out,
                         uint8_t *strip_count_out, uint8_t picker_page, uint8_t *picker_page_out,
                         uint8_t *picker_pages_out, WsoftUiPickerEntry *picker_out, uint8_t *picker_count_out) {
  portENTER_CRITICAL(&lock);
  if (required_out) *required_out = roster.require_packer_bags;
  if (unit_out && unit_size > 0) strlcpy(unit_out, roster.pack_unit_label, unit_size);

  uint8_t sc = (uint8_t)(strip.count() > WSOFT_UI_STRIP_MAX ? WSOFT_UI_STRIP_MAX : strip.count());
  if (strip_count_out) *strip_count_out = sc;
  // The strip marks only its own active packer: that mark is what offers SIGN OUT (the model's
  // has_active_packer), and SIGN OUT acts on the strip's packer only.
  const char *strip_active = strip.active();
  // The picker marks the packer saves count for: the strip's selected one, else (nobody signed in
  // on this scale) the one the Hub set for this scale; the same choice as the save guard and the
  // stamp. So "NO BAGS LEFT" -> picker marks whose bags ran out (on its page: 6 a page). Only what
  // is shown changes: a tap still signs in exactly as before.
  const char *counts_for = wsoft_packer_effective_code(roster, strip, assigned, &local_signins);
  if (strip_out != nullptr) {
    for (uint8_t i = 0; i < sc; i++) {
      const char *code = strip.slot_code(i);
      const WsoftPackerEntry *p = wsoft_packer_find(roster, code);
      strlcpy(strip_out[i].code, code, sizeof strip_out[i].code);
      strlcpy(strip_out[i].name, (p && p->name[0]) ? p->name : code, sizeof strip_out[i].name);
      strip_out[i].remaining = p ? p->remaining : 0;
      strip_out[i].active = (strip_active[0] != 0 && eq_ci(strip_active, code));
    }
  }

  uint8_t total_packers = 0;
  for (size_t i = 0; i < roster.count && i < WSOFT_PACKERS_MAX; i++) {
    if (!roster.packers[i].floor_manager) total_packers++;
  }
  uint8_t pages = total_packers == 0
                      ? 0
                      : (uint8_t)((total_packers + WSOFT_UI_PICKER_MAX - 1) / WSOFT_UI_PICKER_MAX);
  uint8_t pg = (pages > 0 && picker_page < pages) ? picker_page : (pages > 0 ? (uint8_t)(pages - 1) : 0);
  if (picker_pages_out) *picker_pages_out = pages;
  if (picker_page_out) *picker_page_out = pg;

  uint8_t pk = 0;
  if (picker_out != nullptr && pages > 0) {
    uint8_t skip = (uint8_t)(pg * WSOFT_UI_PICKER_MAX);
    uint8_t seen = 0;
    for (size_t i = 0; i < roster.count && i < WSOFT_PACKERS_MAX && pk < WSOFT_UI_PICKER_MAX; i++) {
      const WsoftPackerEntry &p = roster.packers[i];
      if (p.floor_manager) continue;
      if (seen++ < skip) continue;
      strlcpy(picker_out[pk].code, p.code, sizeof picker_out[pk].code);
      strlcpy(picker_out[pk].name, p.name[0] ? p.name : p.code, sizeof picker_out[pk].name);
      picker_out[pk].remaining = p.remaining;
      picker_out[pk].signed_in = strip.contains(p.code);
      picker_out[pk].active = (counts_for[0] != 0 && eq_ci(counts_for, p.code));
      picker_out[pk].has_batch = p.has_batch;
      pk++;
    }
  }
  if (picker_count_out) *picker_count_out = pk;
  portEXIT_CRITICAL(&lock);
}

bool packers_floor_target(uint8_t index, uint8_t *index_out, uint8_t *total_out, char *code_out, size_t code_size,
                          char *name_out, size_t name_size, int32_t *issued_out, int32_t *remaining_out,
                          bool *has_batch_out) {
  if (code_out && code_size > 0) code_out[0] = 0;
  if (name_out && name_size > 0) name_out[0] = 0;
  if (issued_out) *issued_out = 0;
  if (remaining_out) *remaining_out = 0;
  if (has_batch_out) *has_batch_out = false;
  if (index_out) *index_out = 0;
  if (total_out) *total_out = 0;

  portENTER_CRITICAL(&lock);
  uint8_t total = 0;
  for (size_t i = 0; i < roster.count && i < WSOFT_PACKERS_MAX; i++) {
    if (!roster.packers[i].floor_manager) total++;
  }
  if (total_out) *total_out = total;
  if (total == 0) {
    portEXIT_CRITICAL(&lock);
    return false;
  }
  uint8_t target_idx = index % total;
  if (index_out) *index_out = target_idx;
  uint8_t seen = 0;
  for (size_t i = 0; i < roster.count && i < WSOFT_PACKERS_MAX; i++) {
    const WsoftPackerEntry &p = roster.packers[i];
    if (p.floor_manager) continue;
    if (seen++ == target_idx) {
      if (code_out && code_size > 0) strlcpy(code_out, p.code, code_size);
      if (name_out && name_size > 0) strlcpy(name_out, p.name[0] ? p.name : p.code, name_size);
      if (issued_out) *issued_out = p.issued;
      if (remaining_out) *remaining_out = p.remaining;
      if (has_batch_out) *has_batch_out = p.has_batch;
      break;
    }
  }
  portEXIT_CRITICAL(&lock);
  return true;
}

void packers_print_list(Stream &port) {
  // A USB command, rare: the copy is made for this call only. No memory = say so, no crash.
  std::unique_ptr<WsoftPackerRoster> copy_p(new (std::nothrow) WsoftPackerRoster());
  if (!copy_p) {
    port.println("PACKERS no memory for the list");
    return;
  }
  WsoftPackerRoster &copy = *copy_p;
  char active[WSOFT_PACKER_CODE_MAX + 1] = "";
  portENTER_CRITICAL(&lock);
  copy = roster;
  strlcpy(active, strip.active(), sizeof active);
  portEXIT_CRITICAL(&lock);

  port.printf("PACKERS required=%d unit=%s count=%u active=%s\n",
              copy.require_packer_bags ? 1 : 0, copy.pack_unit_label, (unsigned)copy.count,
              active[0] ? active : "-");
  for (size_t i = 0; i < copy.count && i < WSOFT_PACKERS_MAX; i++) {
    const WsoftPackerEntry &p = copy.packers[i];
    port.printf("PACKER code=%s name=%s floor_manager=%d remaining=%ld\n",
                p.code, p.name, p.floor_manager ? 1 : 0, (long)p.remaining);
  }
}
