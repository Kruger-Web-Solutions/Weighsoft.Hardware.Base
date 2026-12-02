#include "wsoft_log.h"
#include "weighings.h"
#include "approval.h"
#include "packers.h"
#include "packing.h"
#include "scale.h"

#include <LittleFS.h>
#include <Preferences.h>
#include <new>
#include <time.h>

static Preferences prefs;
static portMUX_TYPE lock = portMUX_INITIALIZER_UNLOCKED;

// Shared between tasks: read and written under the lock.
static TradeQueue queue;
static bool for_trade_by_seq[TradeQueue::CAPACITY];  // seq % CAPACITY; seqs in the queue are consecutive
static int32_t tare_by_seq[TradeQueue::CAPACITY];   // same index; 0 = no tare
static WsoftHiloStamp hilo_by_seq[TradeQueue::CAPACITY];  // same index; on = false when no product
static bool alarm_override_by_seq[TradeQueue::CAPACITY];    // same index; saved through an alarm (test switch)
static char packer_code_by_seq[TradeQueue::CAPACITY][WSOFT_PACKER_CODE_MAX + 1];
static char packer_name_by_seq[TradeQueue::CAPACITY][WSOFT_PACKER_NAME_MAX + 1];
static char bag_batch_by_seq[TradeQueue::CAPACITY][WSOFT_PACKER_BATCH_ID_MAX + 1];
// The alarm test switch (WSoftSettingsData.alarm_test_save), set by the settings service.
static volatile bool alarm_test = false;
// Pack-Size Auto-Save config (WSoftSettingsData.pack_set), set by the settings service under lock.
static WsoftPackSet pack_set;
static uint32_t delivered_seq = 0;
static bool auto_save = false;
static uint32_t save_requests = 0;   // bumped by a tap
static uint32_t save_answered = 0;   // last request the screen task answered
static WsoftSaveResult last_result = WSOFT_SAVE_NONE;
static uint32_t last_result_ms = 0;
static TradeWeight last_saved;
static WsoftSaveResult waiting = WSOFT_SAVE_NONE;  // under lock
static int countdown = 0;                          // under lock
static bool lift_off = false;                      // under lock: the saver's lift_off(), false on a Writer
static uint32_t result_count = 0;                   // under lock: Save results since boot
static void (*remote_save)() = nullptr;             // Writer role: Save taps go to the weigh board
static WsoftSaveResult remote_waiting = WSOFT_SAVE_NO_SIGNAL;  // under lock

// Screen task only.
static WsoftWeighingSaver saver;
static uint32_t applied_delivered_seq = 0;

// What a weighing carries besides its weight: the Hi-Lo stamp, the tare, the trade flag, the alarm
// override and the packer, taken from the reading that saves it.
struct SaveContext {
  WsoftHiloStamp hilo;  // on = false when no product
  int32_t tare_value = 0;
  bool for_trade = false;
  bool alarm_override = false;
  bool tracked = false;  // bag tracking was on at the save guard: the bag comes off this batch
  char packer_code[WSOFT_PACKER_CODE_MAX + 1] = "";
  char packer_name[WSOFT_PACKER_NAME_MAX + 1] = "";
  char bag_batch_id[WSOFT_PACKER_BATCH_ID_MAX + 1] = "";
};

// Auto pack mode saves a bag as it comes off (Hub ADR 0013), with what it carried on the reading on
// which it counted: the scale at 0 picks the nearest size (LOW), and the packer, the roster or the
// tare may change in between. Screen task only. On the heap (static DRAM is full on the yellow
// board), made once by weighings_begin(), never freed; without it, auto pack mode saves at the
// steady moment as before.
struct LiftSnapshot {
  uint32_t gen = 0;  // the saver's pending_gen() it belongs to
  SaveContext ctx;
};
static LiftSnapshot *lift_p = nullptr;

// Saved before the tare was added. Still read, so queued weighings survive the update.
struct StoredWeighingV1 {
  uint32_t seq;
  int32_t value;
  int32_t decimals;
  int32_t unit;
  int64_t at;
  int32_t for_trade;
};

// Saved before Hi-Lo was added. Still read, like V1.
struct StoredWeighingV2 {
  uint32_t seq;
  int32_t value;
  int32_t decimals;
  int32_t unit;
  int64_t at;
  int32_t for_trade;
  int32_t tare;    // in the weighing's decimals and unit, 0 = none
  int32_t spare;   // keeps this size apart from StoredWeighingV1's
  int32_t spare2;
};

// Saved before packer-bag tracking was added. Still read, like V1/V2.
struct StoredWeighingV3 {
  uint32_t seq;
  int32_t value;
  int32_t decimals;
  int32_t unit;
  int64_t at;
  int32_t for_trade;
  int32_t tare;
  int32_t hilo_on;     // 1 = a product was picked
  int32_t hilo_state;  // WsoftHiloState
  int32_t hilo_auto;   // 1 = auto save
  int32_t target_g;
  int32_t low_g;
  int32_t high_g;
  char code[WSOFT_HILO_CODE_MAX + 1];
  char overridden;  // 1 = outside the limits, saved by the operator's second tap (was spare: 0)
  char alarm_override;  // 1 = saved through a junction box alarm with the test switch on (was spare: 0)
  char spare[5];
};

// Now: V3 plus optional packer-bag metadata (Hub ADR 0011).
struct StoredWeighing {
  uint32_t seq;
  int32_t value;
  int32_t decimals;
  int32_t unit;
  int64_t at;
  int32_t for_trade;
  int32_t tare;
  int32_t hilo_on;
  int32_t hilo_state;
  int32_t hilo_auto;
  int32_t target_g;
  int32_t low_g;
  int32_t high_g;
  char code[WSOFT_HILO_CODE_MAX + 1];
  char overridden;
  char alarm_override;
  // 1 = saved in auto pack mode (Hub ADR 0012: tolerance.source "hub-packing-v1"). It was
  // spare[0], always 0, so the size and every offset stay and an older record reads "not packing".
  uint8_t packing;
  uint8_t spare[4];
  char packer_code[WSOFT_PACKER_CODE_MAX + 1];
  char packer_name[WSOFT_PACKER_NAME_MAX + 1];
  char bag_batch_id[WSOFT_PACKER_BATCH_ID_MAX + 1];
};
static_assert(sizeof(StoredWeighing) != sizeof(StoredWeighingV1) && sizeof(StoredWeighing) != sizeof(StoredWeighingV2) &&
                  sizeof(StoredWeighing) != sizeof(StoredWeighingV3) &&
                  sizeof(StoredWeighingV1) != sizeof(StoredWeighingV2) &&
                  sizeof(StoredWeighingV1) != sizeof(StoredWeighingV3) &&
                  sizeof(StoredWeighingV2) != sizeof(StoredWeighingV3),
              "the layouts must differ in size");

static WsoftHiloStamp stamp_of(const StoredWeighing &s) {
  WsoftHiloStamp h;
  h.on = s.hilo_on == 1 && s.hilo_state >= WSOFT_HILO_LOW && s.hilo_state <= WSOFT_HILO_HIGH;
  if (!h.on) return h;
  memcpy(h.code, s.code, sizeof h.code);
  h.code[WSOFT_HILO_CODE_MAX] = 0;
  h.target_g = s.target_g;
  h.low_g = s.low_g;
  h.high_g = s.high_g;
  h.state = (WsoftHiloState)s.hilo_state;
  h.auto_saved = s.hilo_auto == 1;
  h.overridden = s.overridden == 1;
  // A weighing resent after a restart keeps its source (packing.h), so its JSON is the same.
  h.packing = s.packing == 1;
  return h;
}

static void slot_key(uint32_t index, char *key, size_t size) {
  snprintf(key, size, "w%lu", (unsigned long)(index % TradeQueue::CAPACITY));
}

static bool source_rs232 = false;
static const char *source_name = nullptr;

const char *weighings_source() {
  if (source_name != nullptr) return source_name;
  return source_rs232 ? "rs232" : "rs485";
}

void weighings_set_source(const char *name) {
  source_name = name;
}

// Auto save used to live in the W-Soft settings file. Read it raw, once, at the first boot
// after the update (the settings no longer have the field). The framework mounts the file
// system before the screen task starts; if it is not there, Auto save starts off.
static bool old_settings_auto_save() {
  File file = LittleFS.open("/config/wsoftSettings.json", "r");
  if (!file) return false;
  String text = file.readString();
  file.close();
  text.replace(" ", "");
  return text.indexOf("\"auto_save\":true") >= 0;
}

void weighings_begin(bool rs232) {
  source_rs232 = rs232;
  prefs.begin("weigh", true);
  uint32_t next_seq = prefs.getUInt("seq", 1);
  // putBool stores one byte: 2 here means the key is not there yet.
  uint8_t stored_auto = prefs.getUChar("auto", 2);
  bool automatic = stored_auto == 1;
  uint32_t head = prefs.getUInt("qhead", 0);
  size_t count = prefs.getUInt("qcount", 0);
  static TradeWeight slots[TradeQueue::CAPACITY];
  for (size_t i = 0; i < count && i < TradeQueue::CAPACITY; i++) {
    char key[8];
    slot_key(head + i, key, sizeof key);
    StoredWeighing s = {};
    size_t length = prefs.getBytesLength(key);
    if (length == sizeof(StoredWeighingV1)) {
      StoredWeighingV1 old;
      if (prefs.getBytes(key, &old, sizeof old) != sizeof old) continue;
      s.seq = old.seq;
      s.value = old.value;
      s.decimals = old.decimals;
      s.unit = old.unit;
      s.at = old.at;
      s.for_trade = old.for_trade;
    } else if (length == sizeof(StoredWeighingV2)) {
      StoredWeighingV2 old;
      if (prefs.getBytes(key, &old, sizeof old) != sizeof old) continue;
      s.seq = old.seq;
      s.value = old.value;
      s.decimals = old.decimals;
      s.unit = old.unit;
      s.at = old.at;
      s.for_trade = old.for_trade;
      s.tare = old.tare;
    } else if (length == sizeof(StoredWeighingV3)) {
      StoredWeighingV3 old;
      if (prefs.getBytes(key, &old, sizeof old) != sizeof old) continue;
      memcpy(&s, &old, sizeof old);
    } else if (length != sizeof s || prefs.getBytes(key, &s, sizeof s) != sizeof s) {
      continue;
    }
    TradeWeight &w = slots[(head + i) % TradeQueue::CAPACITY];
    w.valid = true;
    w.seq = s.seq;
    w.value = s.value;
    w.decimals = s.decimals;
    w.unit = s.unit;
    w.at = s.at;
    size_t idx = s.seq % TradeQueue::CAPACITY;
    for_trade_by_seq[idx] = s.for_trade != 0;
    tare_by_seq[idx] = s.tare;
    hilo_by_seq[idx] = stamp_of(s);
    alarm_override_by_seq[idx] = s.alarm_override == 1;
    strlcpy(packer_code_by_seq[idx], s.packer_code, sizeof packer_code_by_seq[idx]);
    strlcpy(packer_name_by_seq[idx], s.packer_name, sizeof packer_name_by_seq[idx]);
    strlcpy(bag_batch_by_seq[idx], s.bag_batch_id, sizeof bag_batch_by_seq[idx]);
  }
  prefs.end();
  if (stored_auto == 2) {
    automatic = old_settings_auto_save();
    prefs.begin("weigh", false);
    prefs.putBool("auto", automatic);  // from now on NVS holds it
    prefs.end();
    WSOFT_LOG.printf("WEIGH auto_save carried over from the old settings: %s\n", automatic ? "on" : "off");
  }
  saver = WsoftWeighingSaver(next_seq);
  if (lift_p == nullptr) lift_p = new (std::nothrow) LiftSnapshot();
  if (lift_p == nullptr) WSOFT_LOG.println("WEIGH no memory for lift-off saves: auto pack mode saves at the steady time");
  portENTER_CRITICAL(&lock);
  queue.restore(head, count, slots);
  auto_save = automatic;
  portEXIT_CRITICAL(&lock);
  WSOFT_LOG.printf("WEIGH next_seq=%lu queued=%u auto_save=%s\n", (unsigned long)next_seq, (unsigned)queue.size(),
                 automatic ? "on" : "off");
}

// Removes what the Hub accepted from flash, then from memory.
static void apply_delivered() {
  portENTER_CRITICAL(&lock);
  uint32_t acked = delivered_seq;
  portEXIT_CRITICAL(&lock);
  if (acked == applied_delivered_seq) return;
  applied_delivered_seq = acked;

  portENTER_CRITICAL(&lock);
  queue.ack_through(acked);
  uint32_t head = queue.head();
  size_t count = queue.size();
  portEXIT_CRITICAL(&lock);
  prefs.begin("weigh", false);
  prefs.putUInt("qhead", head);
  prefs.putUInt("qcount", count);
  prefs.end();
}

// The entry goes to flash before the counters that make it visible.
static void store_saved(const TradeWeight &w, bool for_trade, int32_t tare_value, const WsoftHiloStamp &hilo,
                        bool alarm_override, const char *packer_code, const char *packer_name,
                        const char *bag_batch_id) {
  portENTER_CRITICAL(&lock);
  queue.push(w);
  size_t idx = w.seq % TradeQueue::CAPACITY;
  alarm_override_by_seq[idx] = alarm_override;
  for_trade_by_seq[idx] = for_trade;
  tare_by_seq[idx] = tare_value;
  hilo_by_seq[idx] = hilo;
  strlcpy(packer_code_by_seq[idx], packer_code ? packer_code : "", sizeof packer_code_by_seq[idx]);
  strlcpy(packer_name_by_seq[idx], packer_name ? packer_name : "", sizeof packer_name_by_seq[idx]);
  strlcpy(bag_batch_by_seq[idx], bag_batch_id ? bag_batch_id : "", sizeof bag_batch_by_seq[idx]);
  uint32_t head = queue.head();
  size_t count = queue.size();
  portEXIT_CRITICAL(&lock);

  StoredWeighing s;
  memset(&s, 0, sizeof s);
  s.seq = w.seq;
  s.value = w.value;
  s.decimals = w.decimals;
  s.unit = w.unit;
  s.at = w.at;
  s.for_trade = for_trade ? 1 : 0;
  s.tare = tare_value;
  s.alarm_override = alarm_override ? 1 : 0;
  if (hilo.on) {
    s.hilo_on = 1;
    s.hilo_state = hilo.state;
    s.hilo_auto = hilo.auto_saved ? 1 : 0;
    s.target_g = hilo.target_g;
    s.low_g = hilo.low_g;
    s.high_g = hilo.high_g;
    strlcpy(s.code, hilo.code, sizeof s.code);
    s.overridden = hilo.overridden ? 1 : 0;
    s.packing = hilo.packing ? 1 : 0;
  }
  if (packer_code) strlcpy(s.packer_code, packer_code, sizeof s.packer_code);
  if (packer_name) strlcpy(s.packer_name, packer_name, sizeof s.packer_name);
  if (bag_batch_id) strlcpy(s.bag_batch_id, bag_batch_id, sizeof s.bag_batch_id);
  char key[8];
  slot_key(head + count - 1, key, sizeof key);
  prefs.begin("weigh", false);
  prefs.putBytes(key, &s, sizeof s);
  prefs.putUInt("qcount", count);
  prefs.putUInt("qhead", head);
  prefs.putUInt("seq", saver.next_seq());
  prefs.end();
}

// The stamp of a weighing saved with this product (the pick's size in auto pack mode); on = false
// when there is none.
static WsoftHiloStamp stamp_for(const WsoftHiloProduct *product, WsoftHiloState state, bool overridden,
                                bool auto_saved, bool packing) {
  WsoftHiloStamp hilo;
  if (product == nullptr) return hilo;
  hilo.state = state;
  hilo.on = hilo.state != WSOFT_HILO_NONE;
  hilo.overridden = overridden;
  strlcpy(hilo.code, product->code, sizeof hilo.code);
  hilo.target_g = product->target_g;
  hilo.low_g = product->low_g;
  hilo.high_g = product->high_g;
  hilo.auto_saved = auto_saved;
  hilo.packing = packing;  // tolerance.source "hub-packing-v1" instead of "hub-hilo-v1"
  return hilo;
}

// The packer a weighing saved from this reading carries.
static void packer_for(const PackersSaveMeta &judged, SaveContext *c) {
  c->tracked = judged.tracked;
  if (judged.tracked) {
    // Bag tracking was on at the guard: the packer it judged (the strip's active packer, else
    // the one the Hub set for this scale, packers.cpp) and their batch, as they stood then, even if
    // a pull switched bag tracking off since. The bag comes off that batch, and no other.
    strlcpy(c->packer_code, judged.code, sizeof c->packer_code);
    strlcpy(c->packer_name, judged.name, sizeof c->packer_name);
    strlcpy(c->bag_batch_id, judged.batch_id, sizeof c->bag_batch_id);
  } else {
    // No bag tracking at the guard (also when a pull switched it on since: no bag was checked for
    // this save): the packer the Hub set for this scale (Hub ADR 0012), code and name, no batch.
    // Nobody set: no packer, as before.
    packing_assigned_packer(c->packer_code, sizeof c->packer_code, c->packer_name, sizeof c->packer_name);
    c->bag_batch_id[0] = 0;
  }
}

// Auto pack mode (Hub ADR 0013): the bag that waited to come off was dropped, not saved. The saver
// drops it when lift-off goes off, with no room at the lift (a guard only: a bag waits only while
// there is room), or when a newer steady weight stood still but cannot be saved (its notice says
// why). Screen task only.
static void log_dropped_bag(WsoftSaveResult result, WsoftSaveResult hold) {
  char why[64];
  if (!saver.lift_off()) {
    snprintf(why, sizeof why, "auto pack mode is off or has no size for this weight");
  } else if (hold == WSOFT_SAVE_WRITER) {
    // A guard only: a board is a Writer from boot (a role change restarts it), and the saver never
    // keeps a bag waiting on a Writer.
    snprintf(why, sizeof why, "Writer mode");
  } else if (result == WSOFT_SAVE_FULL) {
    snprintf(why, sizeof why, "memory full");
  } else {
    snprintf(why, sizeof why, "the newer weight cannot be saved: %s", wsoft_save_result_text(saver.waiting()));
  }
  WSOFT_LOG.printf("WEIGH lift-off: the bag that waited was dropped, not saved (%s)\n", why);
}

WsoftSaveResult weighings_update(bool linked, bool fresh, bool alarm, int32_t value, int decimals, int unit,
                                 bool for_trade, int32_t tare_value, WsoftSaveResult hold,
                                 const WsoftHiloProduct *product, bool packing, uint32_t steady_ms) {
  apply_delivered();
  // Auto pack mode (Hub ADR 0012) only with the size it picked: with no product the state would be
  // NONE, and auto save would keep any settled load.
  bool pack = packing && product != nullptr;

  portENTER_CRITICAL(&lock);
  bool full = queue.full();
  // Auto pack mode saves by itself, as if Auto save were on (the switch itself is not changed).
  bool automatic = auto_save || pack;
  uint32_t requests = save_requests;
  bool tapped = requests != save_answered;
  portEXIT_CRITICAL(&lock);

  // The packer the save guard judged, with their name and batch as the guard saw them, is what is
  // stamped on the weighing below, even if the Hub or the strip changes the packer or the roster in
  // between (the Hub task and the web task run apart from this one). Bag tracking on or off is read
  // in the same step (judged.tracked), and the save follows that one reading (round 7).
  PackersSaveMeta judged;
  if (hold != WSOFT_SAVE_WRITER && hold != WSOFT_SAVE_BLANK && packers_required()) {
    WsoftSaveResult pack_hold = packers_save_hold(nullptr, 0, &judged);
    if (pack_hold != WSOFT_SAVE_NONE) hold = pack_hold;
  }

  // The alarm test switch lets a save through a blocking alarm, only with Approval OFF.
  WsoftAlarmGate gate = wsoft_alarm_test_gate(alarm, alarm_test, approval_on());
  TradeReading r = {true, linked, fresh, gate.alarm, value, decimals, unit, millis(), (int64_t)time(nullptr)};
  // RS485 card: the same stable range and time as the approval engine (0 / 0 on other sources).
  scale_stability(&r.stable_range, &r.stable_ms);
  // Hi-Lo is judged on the net weight (gross - tare), in the reading's own decimals and unit.
  // Outside the limits auto save waits and a tap needs a second tap (WSOFT_SAVE_OUT_OF_LIMITS).
  // When no Hi-Lo product is selected and Pack-Size Auto-Save is enabled, match against pack_set.
  // Auto pack mode always hands its size in as the product, so it wins over pack_set.
  WsoftHiloState state = WSOFT_HILO_NONE;
  if (product != nullptr && linked) {
    state = wsoft_hilo_check(*product, value - tare_value, decimals, unit);
  } else if (product == nullptr && linked && fresh) {
    WsoftPackSet cfg;
    portENTER_CRITICAL(&lock);
    cfg = pack_set;
    portEXIT_CRITICAL(&lock);
    if (cfg.enabled) {
      state = wsoft_pack_set_check(cfg, value - tare_value, decimals, unit);
    }
  }
  TradeWeight saved;
  // Auto pack mode: the weight must stand still for the Hub's steady time. Otherwise the board's
  // own wait (WSOFT_AUTO_SAVE_MS), exactly as before.
  saver.set_auto_save_ms(wsoft_auto_save_wait_ms(pack, steady_ms));
  // Auto pack mode saves a bag as it comes off (Hub ADR 0013; needs the snapshot). A load nearer to
  // empty than to the size the pick chose (an empty bag, a scoop, a hand) is not a bag. had_pending
  // is read first: turning lift-off off drops the bag that waits, and that drop is logged too.
  bool had_pending = saver.has_pending();
  saver.set_lift_off(pack && lift_p != nullptr);
  bool bag = !(pack && state != WSOFT_HILO_PASS &&
               wsoft_packing_nearer_empty(*product, value - tare_value, decimals, unit));
  WsoftSaveResult result = saver.update(r, automatic, tapped, full, &saved, hold, state, bag);
  // A bag that just counted: keep what its save needs from this reading (see LiftSnapshot).
  if (lift_p != nullptr && saver.has_pending() && saver.pending_gen() != lift_p->gen) {
    lift_p->gen = saver.pending_gen();
    SaveContext &c = lift_p->ctx;
    c.hilo = stamp_for(product, state, false, true, pack);
    c.tare_value = tare_value;
    c.for_trade = for_trade;
    c.alarm_override = gate.overridden;
    packer_for(judged, &c);
  }
  // Saved as it came off: everything but the weight comes from the snapshot, never from this
  // reading of 0.
  bool lifted = result == WSOFT_SAVE_SAVED && saver.last_lift_off() && lift_p != nullptr;
  if (lifted && lift_p->gen != saver.pending_gen()) {  // never: the lift saves before a newer bag counts
    WSOFT_LOG.printf("WEIGH lift-off seq=%lu: snapshot %lu is not the pending load %lu\n", (unsigned long)saved.seq,
                     (unsigned long)lift_p->gen, (unsigned long)saver.pending_gen());
  }
  if (had_pending && !saver.has_pending() && result != WSOFT_SAVE_SAVED) log_dropped_bag(result, hold);
  SaveContext now;
  const SaveContext &ctx = lifted ? lift_p->ctx : now;
  if (result == WSOFT_SAVE_SAVED && !lifted) {
    now.hilo = stamp_for(product, state, saver.last_overridden(), !tapped, pack);
    now.tare_value = tare_value;
    now.for_trade = for_trade;
    now.alarm_override = gate.overridden;
    packer_for(judged, &now);
  }
  const WsoftHiloStamp &hilo = ctx.hilo;
  if (result == WSOFT_SAVE_SAVED) {
    store_saved(saved, ctx.for_trade, ctx.tare_value, hilo, ctx.alarm_override, ctx.packer_code, ctx.packer_name,
                ctx.bag_batch_id);
    // The bag comes off only now that the weighing is queued: a packers pull from here on finds it
    // among the weighings not sent yet (weighings_unsent_bags) and keeps its bag off (round 7). A
    // miss uses no bag (wsoft_packer_counts_save).
    if (ctx.tracked) packers_on_saved(ctx.packer_code, &hilo, ctx.bag_batch_id);
    // Packs per size and misses since the board started, for its web page.
    if (hilo.on && hilo.packing) packing_on_saved(hilo);
  }

  portENTER_CRITICAL(&lock);
  waiting = remote_save != nullptr ? remote_waiting : saver.waiting();
  countdown = remote_save != nullptr ? 0 : saver.countdown();
  lift_off = remote_save == nullptr && saver.lift_off();
  if (tapped) save_answered = requests;
  if (result != WSOFT_SAVE_NONE) {
    result_count++;
    last_result = result;
    last_result_ms = millis();
  }
  if (result == WSOFT_SAVE_SAVED) last_saved = saved;
  portEXIT_CRITICAL(&lock);

  if (result == WSOFT_SAVE_SAVED) {
    char weight[16];
    format_weight(saved.value, saved.decimals, weight, sizeof weight);
    char tare_text[16];
    format_weight(ctx.tare_value, saved.decimals, tare_text, sizeof tare_text);
    const char *kind = !hilo.packing                    ? ""
                       : !lifted                         ? " PACK"
                       : hilo.state == WSOFT_HILO_PASS   ? " LIFT-OFF PACK"
                       : hilo.state == WSOFT_HILO_LOW    ? " LIFT-OFF MISS LOW"
                                                         : " LIFT-OFF MISS HIGH";
    WSOFT_LOG.printf("WEIGH saved seq=%lu weight=%s %s tare=%s %s for_trade=%d hilo=%s %s%s%s\n",
                   (unsigned long)saved.seq, weight, weight_unit_text(saved.unit), tare_text,
                   tapped && !lifted ? "tap" : "auto", ctx.for_trade ? 1 : 0,
                   hilo.on ? hilo.code : "-", hilo.on ? wsoft_hilo_state_wire(hilo.state) : "",
                   hilo.overridden ? " OVERRIDE" : "", kind);
    if (ctx.alarm_override) WSOFT_LOG.printf("WEIGH seq=%lu saved THROUGH A JUNCTION BOX ALARM (alarm test switch on)\n",
                                             (unsigned long)saved.seq);
  } else if (tapped) {
    WSOFT_LOG.printf("WEIGH save refused: %s\n", wsoft_save_result_text(result));
  }
  return result;
}

void weighings_request_save() {
  if (remote_save != nullptr) {
    remote_save();
    return;
  }
  portENTER_CRITICAL(&lock);
  save_requests++;
  portEXIT_CRITICAL(&lock);
}

void weighings_set_remote_save(void (*fn)()) { remote_save = fn; }

void weighings_remote_status(WsoftSaveResult status) {
  portENTER_CRITICAL(&lock);
  remote_waiting = status;
  portEXIT_CRITICAL(&lock);
}

void weighings_remote_result(WsoftSaveResult result) {
  if (result == WSOFT_SAVE_NONE) return;
  portENTER_CRITICAL(&lock);
  last_result = result;
  last_result_ms = millis();
  portEXIT_CRITICAL(&lock);
  WSOFT_LOG.printf("WEIGH weigh board answered the Save: %s\n", wsoft_save_result_text(result));
}

uint32_t weighings_result_count() {
  portENTER_CRITICAL(&lock);
  uint32_t n = result_count;
  portEXIT_CRITICAL(&lock);
  return n;
}

WsoftSaveResult weighings_save(uint32_t timeout_ms, TradeWeight *saved) {
  portENTER_CRITICAL(&lock);
  uint32_t mine = ++save_requests;
  portEXIT_CRITICAL(&lock);
  uint32_t start = millis();
  for (;;) {
    portENTER_CRITICAL(&lock);
    bool answered = (int32_t)(save_answered - mine) >= 0;
    WsoftSaveResult result = last_result;
    TradeWeight w = last_saved;
    portEXIT_CRITICAL(&lock);
    if (answered) {
      if (saved) *saved = w;
      return result;
    }
    if (millis() - start >= timeout_ms) return WSOFT_SAVE_NO_SIGNAL;  // the screen task did not answer
    delay(20);
  }
}

void weighings_set_auto_save(bool on) {
  prefs.begin("weigh", false);
  prefs.putBool("auto", on);
  prefs.end();
  portENTER_CRITICAL(&lock);
  auto_save = on;
  portEXIT_CRITICAL(&lock);
}

void weighings_info(WeighingsInfo *out) {
  portENTER_CRITICAL(&lock);
  out->auto_save = auto_save;
  out->pending = queue.size();
  out->last = last_saved;
  out->last_result = last_result;
  out->last_result_ms = last_result_ms;
  out->waiting = waiting;
  out->countdown = countdown;
  out->lift_off = lift_off;
  portEXIT_CRITICAL(&lock);
}

bool weighings_oldest(TradeWeight *w, bool *for_trade, int32_t *tare_value, WsoftHiloStamp *hilo,
                      bool *alarm_override, char *packer_code, size_t packer_code_size, char *packer_name,
                      size_t packer_name_size, char *bag_batch_id, size_t bag_batch_id_size) {
  portENTER_CRITICAL(&lock);
  // Skip what was acked but not yet removed by the screen task.
  bool found = false;
  for (size_t i = 0; i < queue.size(); i++) {
    const TradeWeight &item = queue.at(i);
    if (item.seq > delivered_seq) {
      size_t idx = item.seq % TradeQueue::CAPACITY;
      *w = item;
      *for_trade = for_trade_by_seq[idx];
      *tare_value = tare_by_seq[idx];
      if (hilo) *hilo = hilo_by_seq[idx];
      if (alarm_override) *alarm_override = alarm_override_by_seq[idx];
      if (packer_code && packer_code_size > 0) strlcpy(packer_code, packer_code_by_seq[idx], packer_code_size);
      if (packer_name && packer_name_size > 0) strlcpy(packer_name, packer_name_by_seq[idx], packer_name_size);
      if (bag_batch_id && bag_batch_id_size > 0) strlcpy(bag_batch_id, bag_batch_by_seq[idx], bag_batch_id_size);
      found = true;
      break;
    }
  }
  portEXIT_CRITICAL(&lock);
  return found;
}

void weighings_set_alarm_test(bool on) {
  if (on != alarm_test) WSOFT_LOG.printf("WEIGH alarm test switch %s\n", on ? "ON (saves go through a junction box alarm while Approval is OFF)" : "off");
  alarm_test = on;
}

bool weighings_alarm_test() { return alarm_test; }

void weighings_set_pack_set(const WsoftPackSet &cfg) {
  WsoftPackSet next;
  if (wsoft_pack_set_valid(cfg)) next = cfg;
  else wsoft_pack_set_defaults(&next);
  bool changed = false;
  portENTER_CRITICAL(&lock);
  changed = !wsoft_pack_set_same(pack_set, next);
  pack_set = next;
  portEXIT_CRITICAL(&lock);
  if (changed) {
    WSOFT_LOG.printf("WEIGH pack-set auto-save %s (%u targets, +/- %ld g)\n", next.enabled ? "ON" : "off",
                     (unsigned)next.count, (long)next.tolerance_g);
  }
}

void weighings_pack_set(WsoftPackSet *out) {
  if (out == nullptr) return;
  portENTER_CRITICAL(&lock);
  *out = pack_set;
  portEXIT_CRITICAL(&lock);
}

void weighings_delivered(uint32_t seq) {
  portENTER_CRITICAL(&lock);
  if (seq > delivered_seq) delivered_seq = seq;
  portEXIT_CRITICAL(&lock);
}

size_t weighings_unsent_bags(const char *batch_id) {
  if (batch_id == nullptr || batch_id[0] == 0) return 0;
  size_t count = 0;
  portENTER_CRITICAL(&lock);
  // As weighings_oldest: what was acked but not yet removed by the screen task is sent already.
  for (size_t i = 0; i < queue.size(); i++) {
    const TradeWeight &item = queue.at(i);
    if (item.seq <= delivered_seq) continue;
    size_t idx = item.seq % TradeQueue::CAPACITY;
    if (strcmp(bag_batch_by_seq[idx], batch_id) == 0 && wsoft_packer_counts_save(&hilo_by_seq[idx])) count++;
  }
  portEXIT_CRITICAL(&lock);
  return count;
}
