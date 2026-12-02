#pragma once

// Hardware.Base only (WSOFT_ON_BASE): weighings saved on the board (Save tap or Auto save)
// and kept in flash (NVS namespace "weigh") until the Hub accepts them. The Auto save switch
// is kept there too (key "auto") and is changed only through switches.h.
// The rules live in wsoft_core (WsoftWeighingSaver, wsoft_weighing_json), host-tested.
//
// Tasks: the screen task calls weighings_update() and is the only writer of flash.
// The web server asks for a save with weighings_save(); the Hub task sends and acks.

#include <Arduino.h>

#include <wsoft_hilo.h>
#include <wsoft_pack_set.h>
#include <wsoft_weighing.h>

// rs232 = the weight comes from an RS232 scale line (else the DJB over RS485).
void weighings_begin(bool rs232);
// "rs232", "rs485" or the name set below, for the weighing payload.
const char *weighings_source();
// A source that is neither (the load cell: "loadcell"). name must stay valid (a literal).
// Call after weighings_begin(true): the rules stay those of a scale with no card setup.
void weighings_set_source(const char *name);

// Screen task, once per reading. for_trade = trade checks are on right now. tare_value is
// the tare in the reading's decimals and unit (0 = none). hold = why the RS485 setup holds
// this reading back (WsoftWeighingSaver::update). product = the Hi-Lo product in use, or
// nullptr: a saved weighing keeps its Hi-Lo result (judged on the net weight) for the Hub.
// packing = product is the pack size auto pack mode picked for this reading (Hub ADR 0012,
// packing.h): the load saves by itself even with the Auto save switch off, and its stamp says
// tolerance.source "hub-packing-v1". It counts once it stood still for steady_ms (the Hub's
// steady time) and is saved when it comes off (Hub ADR 0013: a live reading of 0), with the
// weight, time, size, tare and packer of the moment it counted; outside every size it is saved as
// a miss (LOW or HIGH). A load nearer to empty than to every size is never saved by itself. A tap
// saves the load on the scale at once, as before. Every other save rule stays. packing false (the
// default): exactly as before.
// Returns the result of this pass (WSOFT_SAVE_NONE most of the time).
WsoftSaveResult weighings_update(bool linked, bool fresh, bool alarm, int32_t value, int decimals, int unit,
                                 bool for_trade, int32_t tare_value, WsoftSaveResult hold,
                                 const WsoftHiloProduct *product, bool packing = false, uint32_t steady_ms = 0);

// Any task: a person tapped Save. Waits up to timeout_ms for the screen task's answer.
// On WSOFT_SAVE_SAVED, *saved holds the weighing.
WsoftSaveResult weighings_save(uint32_t timeout_ms, TradeWeight *saved);
// Screen task: a tap on the board's own screen (no waiting, the next pass handles it).
void weighings_request_save();

// Writer role (Rhyno, 14 Nov 2026): a Save tap on this board goes to the weigh board, which
// saves it, so each load is still counted once. fn runs in the tapping task and must only set
// a flag. nullptr (the default) = this board saves its own weighings.
void weighings_set_remote_save(void (*fn)());
// Writer role: the weigh board's "what stops a save" and each of its Save results, from its
// feed, shown on this board's screen like its own.
void weighings_remote_status(WsoftSaveResult waiting);
void weighings_remote_result(WsoftSaveResult result);
// Weigh board: Save results (tap or auto) since boot, for the feed; 0 = none yet.
uint32_t weighings_result_count();

// Screen task only (it writes flash, NVS "weigh" key "auto"), through switches.cpp.
void weighings_set_auto_save(bool on);

struct WeighingsInfo {
  bool auto_save;
  size_t pending;              // saved, not yet accepted by the Hub
  TradeWeight last;            // last weighing saved since boot (valid = false when none)
  WsoftSaveResult last_result; // last Save tap or auto save result
  uint32_t last_result_ms;     // millis() of last_result, 0 when none
  WsoftSaveResult waiting;     // what stops a save right now (WsoftWeighingSaver::waiting)
  int countdown;               // seconds until auto save saves (WsoftWeighingSaver::countdown), 0 = none
  // Auto pack mode saves a bag as it comes off (WsoftWeighingSaver::lift_off, Hub ADR 0013), as of
  // the last reading; false on a Writer. Feeds the status JSON notice words (/rest/wsoftStatus,
  // /ws/wsoftStatus, MQTT). The screen and the web page's Live tab use packing_current().
  bool lift_off;
};
void weighings_info(WeighingsInfo *out);

// Hub task: the oldest unsent weighing, its tare (0 = none) and its Hi-Lo result (hilo may be
// nullptr). False when none wait.
// alarm_override (may be nullptr): saved through a junction box alarm with the test switch on.
// packer_code / packer_name / bag_batch_id (may be nullptr): populated when packer-bag tracking
// was active at the time of save, or (code and name only) when the Hub set a packer for this
// scale (Hub ADR 0012).
bool weighings_oldest(TradeWeight *w, bool *for_trade, int32_t *tare_value, WsoftHiloStamp *hilo,
                      bool *alarm_override = nullptr, char *packer_code = nullptr, size_t packer_code_size = 0,
                      char *packer_name = nullptr, size_t packer_name_size = 0, char *bag_batch_id = nullptr,
                      size_t bag_batch_id_size = 0);

// The alarm test switch (WSoftSettingsData.alarm_test_save, OFF by default; any task). While ON
// and Approval is OFF, a blocking junction box alarm no longer stops a save; each such weighing
// is marked "alarm_test_override" for the Hub (wsoft_alarm_test_gate).
void weighings_set_alarm_test(bool on);
bool weighings_alarm_test();
// Pack-Size Auto-Save (WSoftSettingsData.pack_set, OFF by default; any task). When enabled
// and no Hi-Lo product override is active, Auto save only saves settled net weights within
// tolerance_g of one of the configured targets_g.
void weighings_set_pack_set(const WsoftPackSet &cfg);
void weighings_pack_set(WsoftPackSet *out);
// Hub task: the Hub accepted (or permanently refused) everything up to seq.
void weighings_delivered(uint32_t seq);
// How many weighings saved here and not sent yet took a bag of this batch: stamped with it and
// counted against it (wsoft_packer_counts_save). 0 for an empty batch id. For packers_take: the
// Hub's bags left do not count them yet. Takes the weighings lock only (any task).
size_t weighings_unsent_bags(const char *batch_id);
