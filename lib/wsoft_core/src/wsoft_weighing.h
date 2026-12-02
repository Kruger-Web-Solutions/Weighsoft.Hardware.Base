#pragma once

// Turns one settled load into the JSON body the Hub takes at POST /api/v1/ingest/weighings
// (server/src/ingest/weighings.ts in Weighsoft.Indicator.Hub). Pure C++ for host tests.
//
// A weighing is saved when a person taps Save, or by itself when Auto save is on, and only
// once the weight has settled above zero for TRADE_STABLE_MS (same "stable" as the trade
// checks). One weighing per load: after a save (and after boot) the scale must show 0 (a live
// reading of 0 or less) before the next weighing, by tap or by auto save (Rhyno, 8 Nov 2026).
// Weighings are saved whether trade checks are on or not; the payload says which.
// With a tare on (RS485 setup), gross, tare and net go out with basis NT; else GS.
// Auto pack mode (Hub ADR 0013, set_lift_off): a load still for the steady time is not saved then.
// It waits in RAM as the pending load and is saved when it comes off (the scale shows 0), with its
// own weight and time; a load that moves and stands still again replaces it (the last steady
// weight wins). Off by default: every other board saves as above.

#include <stddef.h>
#include <stdint.h>

#include "trade_logic.h"
#include "wsoft_hilo.h"

// "1520", "1.52", "0.0152": the weight in kg as a JSON number the Hub accepts
// (at most 5 digits each side of the point). Units: 1 kg, 2 t, 3 g.
// False for an unknown unit or a value outside the Hub's range.
bool wsoft_weight_kg_text(int32_t value, int decimals, int unit, char *out, size_t size);

struct WsoftWeighingMeta {
  const char *device_tag;     // e.g. the MAC without colons; part of weighing_id
  const char *source;         // "rs232" or "rs485"
  const char *station_model;  // e.g. "wsoft-cyd28"
  bool for_trade;             // trade checks were on when this load settled
  // A tare (button or preset) was on: tare_value is in the weighing's decimals and unit and
  // must be above 0. Then gross, tare and net (gross - tare) go out with basis "NT".
  bool tared;
  int32_t tare_value;
  // The Hi-Lo result for this load (Hub ADR 0008), or nullptr. When on, the weighing gets a
  // top-level "hi_lo" block judged on the net weight.
  const WsoftHiloStamp *hilo;
  // Saved through a junction box alarm with the alarm test switch on (wsoft_alarm_test_gate).
  // Adds "alarm_test_override": true to the payload; the payload is unchanged when false.
  bool alarm_test_override;
  // Optional packer & batch fields (Hub ADR 0011). Left null/empty unless packer-bag tracking
  // is active; emitted at top level only when non-null and non-empty so existing payloads stay
  // byte-identical.
  const char *packer_id;
  const char *packer_name;
  const char *bag_batch_id;
};

// weighing_id = "<device_tag>-<unix time>-<seq>", unique even if the counter is reset.
// False when the weight cannot be sent (see wsoft_weight_kg_text), the time is unset, or
// out is too small.
bool wsoft_weighing_json(const TradeWeight &w, const WsoftWeighingMeta &meta, char *out, size_t size);

// wsoft_weighing_json refuses a text with a double quote, a backslash or a byte below 0x20, and a
// weighing it refuses is lost (lib/wsoft_esp hub.cpp drops it). A name from a person (a packer's
// name on the Hub may hold any character) goes through this first: " becomes ', \ becomes / and a
// byte below 0x20 a space. In place. A text that is already safe stays byte for byte; null is left.
void wsoft_make_weighing_safe(char *text);

// The alarm test switch (WSoftSettingsData.alarm_test_save, OFF by default). alarm = the
// junction box reports a blocking alarm (allowed alarms are already left out). The switch lets
// a save through that alarm only while Approval is OFF; with Approval ON it does nothing.
struct WsoftAlarmGate {
  bool alarm;       // pass this to the saver as the reading's alarm
  bool overridden;  // the alarm is set and the test switch lets saves through it
};
WsoftAlarmGate wsoft_alarm_test_gate(bool alarm, bool test_on, bool approval_on);

// How long a first Save tap outside the Hi-Lo limits waits for the second (override) tap.
static const uint32_t WSOFT_OVERRIDE_MS = 5000;
// Auto save counts down before it saves (Rhyno, 22 Nov 2026): the weight must stand still this
// long, and the screen shows 3, 2, 1. A tap on SAVE does not wait for it.
static const uint32_t WSOFT_AUTO_SAVE_MS = 3000;
// The range a saver's auto-save wait can be set to (Hub ADR 0012: the Hub's steady time for auto
// pack sizes, 1 to 9 s; the screen's countdown shows at most 9).
static const uint32_t WSOFT_AUTO_SAVE_MIN_MS = 1000;
static const uint32_t WSOFT_AUTO_SAVE_MAX_MS = 9000;
// The auto-save wait the board sets for each reading (weighings_update): the Hub's steady time in
// auto pack mode, else WSOFT_AUTO_SAVE_MS, so every board that never uses pack sizes is unchanged.
// pack = auto pack mode with a size picked for this reading.
uint32_t wsoft_auto_save_wait_ms(bool pack, uint32_t steady_ms);
// A moving weight is normal while a load goes on. Only after this long does the big notice
// say "weight is moving" (Rhyno, 9 Nov 2026: the real reason must be big and obvious).
static const uint32_t WSOFT_MOVING_NOTICE_MS = 3000;

enum WsoftSaveResult {
  WSOFT_SAVE_NONE,        // nothing asked for, or auto save waiting for a settled new load
  WSOFT_SAVE_SAVED,       // *issued holds the new weighing
  WSOFT_SAVE_ALREADY,     // Save tapped, but this load is already saved
  WSOFT_SAVE_NEED_ZERO,   // Save tapped, but the scale has not shown 0 since the last save or boot
  WSOFT_SAVE_NOT_STABLE,  // Save tapped while the weight is moving
  WSOFT_SAVE_EMPTY,       // Save tapped with nothing on the scale
  WSOFT_SAVE_NO_SIGNAL,   // Save tapped with no live reading
  WSOFT_SAVE_NO_CLOCK,    // Save tapped before the clock was set (the Hub needs a time)
  WSOFT_SAVE_FULL,        // the board already holds the maximum unsent weighings
  WSOFT_SAVE_BLANK,       // the scale shows ---- (outside the RS485 setup's blanking points)
  WSOFT_SAVE_BELOW_MIN,   // below the RS485 setup's Min while Approval is ON
  // Save tapped while a Hi-Lo product is picked and the net weight is outside its limits. The
  // tap arms an override: a second tap within WSOFT_OVERRIDE_MS on the same weight saves it,
  // marked as an operator override (Rhyno, 8 Nov 2026). Auto save never saves such a weight.
  WSOFT_SAVE_OUT_OF_LIMITS,
  // Writer mode (Rhyno, 12 Nov 2026): the board shows the weigh board's weight and sends it out
  // of its port, but never saves: the weigh board saves, so the Hub counts each weighing once.
  // Passed as hold; nothing else is checked.
  WSOFT_SAVE_WRITER,
  // The junction box reports a blocking alarm (Rhyno, 14 Nov 2026: it used to say NOT_STABLE,
  // so a dead still load read "WEIGHT IS MOVING"). Nothing saves until the alarm clears.
  WSOFT_SAVE_ALARM,
  // Packer-bag tracking (Hub ADR 0011, only when require_packer_bags is ON).
  WSOFT_SAVE_NEED_PACKER,  // no active packer selected on the shared-scale strip
  WSOFT_SAVE_NO_BAGS,      // selected packer has 0 bags remaining in the open batch
  // Lift-off mode (Hub ADR 0013), waiting() only: the load on the scale is inside a pack size and
  // stood still for the steady time; it is saved when it comes off. Last on purpose: the Writer
  // feed sends these values as numbers, and an older Writer shows nothing for one it does not know.
  WSOFT_SAVE_LIFT,
};

class WsoftWeighingSaver {
 public:
  explicit WsoftWeighingSaver(uint32_t next_seq = 1) : next_seq_(next_seq) {}

  // Call once per reading. r.on is ignored. save_requested = a person tapped Save since the
  // last call. When the result is SAVED, *issued holds the weighing and next_seq() moved on.
  // hold = why the RS485 scale setup holds this reading back (BLANK, BELOW_MIN or NOT_STABLE),
  // or NONE. BLANK wins over everything but NO_SIGNAL; the others only when nothing else blocks.
  // hilo = the Hi-Lo check of this reading's net weight (NONE when no product is picked).
  // LOW or HIGH: auto save waits (the load may still be topped up or taken off), and a tap gives
  // OUT_OF_LIMITS the first time and saves on a second tap (see WSOFT_SAVE_OUT_OF_LIMITS).
  // bag (lift-off mode only; every other board ignores it): false = this load is not a bag (an
  // empty bag, an empty scoop, a hand: nearer to empty than to every pack size). It never becomes
  // the pending load, and it does not drop one either: a scoop left on after the bag came off does
  // not lose the bag. While a load waits, such a load on the scale gives NEED_ZERO, and a tap on it
  // is refused with NEED_ZERO (never saved in the bag's place); the bag is saved at the 0. bag is
  // judged on the whole load on the scale: a scoop set down WITH the waiting bag is a new load.
  WsoftSaveResult update(const TradeReading &r, bool auto_save, bool save_requested, bool queue_full,
                         TradeWeight *issued, WsoftSaveResult hold = WSOFT_SAVE_NONE,
                         WsoftHiloState hilo = WSOFT_HILO_NONE, bool bag = true);

  bool stable() const { return stable_; }
  // What stops a save right now, worked out on every update even when nobody tapped Save,
  // so the screen and the web page can show it big over the weight. NONE when a save (tap or
  // Auto save) would go through, or the scale is simply empty (in lift-off mode also for a light
  // load outside every size that is not a bag: Auto save never saves it, a tap still needs the
  // second tap). Priority, first wins:
  // NO_SIGNAL, BLANK, ALARM, NO_CLOCK, then a load still on since the last save or boot (ALREADY
  // when it is the saved load, else NEED_ZERO; in lift-off mode also NEED_ZERO for a load that is
  // not a bag while a bag waits: the bag came off, a scoop stayed on), NEED_PACKER / NO_BAGS, FULL,
  // BELOW_MIN, LIFT (lift-off mode: the pending load is inside a size and is the load on the scale
  // now), OUT_OF_LIMITS (in lift-off mode only for a bag: a load that is not a bag never counts by
  // itself, so it gets no OUT_OF_LIMITS notice), and NOT_STABLE only after WSOFT_MOVING_NOTICE_MS of movement with a load
  // on. WRITER whenever the board is a Writer.
  WsoftSaveResult waiting() const { return waiting_; }
  // Seconds until auto save saves the load on the scale, rounded up (3, 2, 1 with the default
  // wait). 0 when auto save is off, nothing is to be saved, or something stops the save.
  // Lift-off mode: seconds until the load becomes the pending load (LOW and HIGH too); 0 for a load
  // that is not a bag, and once it is the pending load.
  int countdown() const { return countdown_; }
  // How long a new load must stand still before auto save saves it (the countdown counts it
  // down). WSOFT_AUTO_SAVE_MS until set, so a board that never sets it is unchanged; clamped to
  // WSOFT_AUTO_SAVE_MIN_MS..WSOFT_AUTO_SAVE_MAX_MS. Read on every update, so a new value counts
  // from the next reading. Auto pack mode sets the Hub's steady time (Hub ADR 0012) and sets
  // WSOFT_AUTO_SAVE_MS back when it is off. A tap never waits for it.
  void set_auto_save_ms(uint32_t ms);
  uint32_t auto_save_ms() const { return auto_save_ms_; }
  uint32_t next_seq() const { return next_seq_; }
  const TradeWeight &last() const { return last_; }
  // The last SAVED weighing was outside the Hi-Lo limits and saved by the operator's second tap.
  bool last_overridden() const { return last_overridden_; }

  // Lift-off mode (Hub ADR 0013: auto pack mode on a W-Soft board). Off by default, so a board that
  // never turns it on is unchanged. On, a load that auto save would save (a new load, a bag, a
  // Hi-Lo state, still for auto_save_ms(), nothing blocking a save, room in the queue) is not
  // saved: it becomes the pending load, LOW and HIGH too (a miss). update() saves it on the next
  // live, fresh reading of 0 or less (the load came off): its own value, decimals, unit and the
  // unix time it qualified, whatever holds the scale then (all that was checked when it qualified).
  // One qualification per still period; a load that moves and stands still again replaces it (the
  // last steady weight wins). Inside one still period a pending PASS stays the pack (as today's auto
  // save saved it then), and a pending LOW or HIGH is judged again when the Hi-Lo state passed in
  // changes (a top-up inside the RS485 stable range, new Hub limits): the reading then replaces it at
  // once, as today's auto save saved the moment a load turned PASS. A still period that restarts
  // where the pending weight was (its first reading within the stable range of the pending weight (a lost poll, a signal
  // gap) is still the pending load's: same weight, time and stamp. (Measured from the still
  // period's first reading, so one noisy reading near the pending weight never ties a load that
  // moved and settled elsewhere to it.) In the pending load's own still period, no hold or alarm drops it, not even one that stops a new verdict from replacing it: it is
  // saved as it counted. A newer still weight (outside that range) that cannot be saved (anything
  // but "not steady yet" blocks it, or the queue is full) drops it: no older weight stands in for
  // it. Also dropped: lift-off turned off, a Writer, and a tap that saves (taps save as before; a
  // tap on a load that is not a bag while a load waits is refused, NEED_ZERO). A full queue at
  // lift-off loses it (FULL); that is a guard only: a load waits only while the queue has room, and
  // only a save adds to the queue.
  void set_lift_off(bool on);
  bool lift_off() const { return lift_off_; }
  // A load waits to come off.
  bool has_pending() const { return has_pending_; }
  // Moves on each time a load becomes the pending load: the caller keeps what the save needs from
  // that reading (its stamp, tare, packer) and uses it when update() saves that load.
  uint32_t pending_gen() const { return pending_gen_; }
  // The last SAVED weighing was the pending load, saved as it came off.
  bool last_lift_off() const { return last_lift_off_; }

 private:
  uint32_t next_seq_;
  bool started_ = false;
  bool after_stale_ = false;
  int32_t motion_value_ = 0;
  uint32_t unchanged_since_ = 0;
  bool stable_ = false;
  bool seen_empty_ = false;  // a live 0 seen since the last save; false at boot
  WsoftSaveResult waiting_ = WSOFT_SAVE_NONE;
  int countdown_ = 0;
  bool moving_ = false;          // NOT_STABLE blocks with a load on ...
  uint32_t moving_since_ = 0;    // ... since this millis()
  bool armed_ = false;        // a first tap outside the limits is waiting for the second
  uint32_t armed_ms_ = 0;
  int32_t armed_value_ = 0;
  bool last_overridden_ = false;
  uint32_t auto_save_ms_ = WSOFT_AUTO_SAVE_MS;
  TradeWeight last_;
  // Lift-off mode (Hub ADR 0013).
  bool lift_off_ = false;
  bool has_pending_ = false;    // a load waits to come off ...
  TradeWeight pending_;         // ... with this value, decimals, unit and time (seq given at the save)
  WsoftHiloState pending_state_ = WSOFT_HILO_NONE;
  uint32_t pending_since_ = 0;  // the still period it qualified in (unchanged_since_ then)
  uint32_t pending_gen_ = 0;
  bool last_lift_off_ = false;
};

// Short words for the screen and the web page (at most 16 chars: they fit the SAVE button).
const char *wsoft_save_result_text(WsoftSaveResult result);

// The big notice over the weight (screen and web page) for WsoftWeighingSaver::waiting().
// title: what to do, in capitals (at most 20 chars, fits the yellow board's banner).
// detail: why, one short sentence (at most 32 chars). Same wording as the Edge.
enum WsoftNoticeLevel {
  WSOFT_NOTICE_STOP,  // red: nothing saves until the person acts
  WSOFT_NOTICE_WAIT,  // yellow: it may sort itself out, or a second tap saves
  WSOFT_NOTICE_INFO,  // blue: all is well, this is what happens next
};
struct WsoftSaveNotice {
  const char *code = "";    // stable code for the web page, e.g. "NEED_ZERO"
  const char *title = "";
  const char *detail = "";
  WsoftNoticeLevel level = WSOFT_NOTICE_INFO;
  char title_buf[24] = "";  // backing buffer when title is formatted with a dynamic pack unit

  WsoftSaveNotice() = default;
  WsoftSaveNotice(const WsoftSaveNotice &other) { *this = other; }
  WsoftSaveNotice &operator=(const WsoftSaveNotice &other) {
    if (this == &other) return *this;
    code = other.code;
    detail = other.detail;
    level = other.level;
    for (size_t i = 0; i < sizeof title_buf; i++) title_buf[i] = other.title_buf[i];
    title = (other.title == other.title_buf) ? title_buf : other.title;
    return *this;
  }
};
// False (and *out untouched) for NONE, SAVED and EMPTY: nothing to show.
bool wsoft_save_notice(WsoftSaveResult result, WsoftSaveNotice *out);
// Same as wsoft_save_notice, formatting WSOFT_SAVE_NO_BAGS as "NO <UNIT> LEFT" uppercased
// (defaulting to "BAGS" when unit_label is null or empty).
bool wsoft_save_notice_unit(WsoftSaveResult result, const char *unit_label, WsoftSaveNotice *out);
// Same as wsoft_save_notice_unit, for a board that may be in lift-off mode (Hub ADR 0013: auto pack
// mode). With lift_off true, OUT_OF_LIMITS says "Fix it or it counts as a miss" instead of the
// second-tap hint: there a bag outside every size is saved as a miss when it comes off, and two taps
// would save it as a pack. Every other notice, and lift_off false, is exactly wsoft_save_notice_unit.
bool wsoft_save_notice_lift(WsoftSaveResult result, const char *unit_label, bool lift_off, WsoftSaveNotice *out);
