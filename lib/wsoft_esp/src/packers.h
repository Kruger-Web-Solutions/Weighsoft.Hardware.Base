#pragma once

// Hardware.Base only (WSOFT_ON_BASE): cached packer roster, shared-scale signed-in strip,
// offline 3-4 digit PIN guard (45 s lock), bag-event outbox, and signed Hub sync.
// Rules live in wsoft_packers (wsoft_core, host-tested).
//
// require_packer_bags defaults to false (OFF) so existing bench boards and Control Room
// golden CRCs are unchanged until enabled on the Hub.

#include <Arduino.h>

#include <wsoft_hilo.h>
#include <wsoft_packers.h>
#include <wsoft_ui_paint.h>
#include <wsoft_weighing.h>

// Makes the roster, the outbox and the remembered sign-ins on the heap (once). packers_begin() calls
// it; nothing reads them earlier.
void packers_alloc();
void packers_begin();

// True when the Hub has switched require_packer_bags ON for this board (false by default).
bool packers_required();

// The packer the Hub set for this scale (Hub ADR 0012, "Who packs here"; "" or null = nobody),
// from packing.cpp. While bag tracking is on and nobody is signed in on this scale, it is the
// active packer for the save guard, the stamp and the bag count below. A packer signed in here
// always wins, also one the strip dropped after a break or a restart, and one checked offline
// (the board remembers its own sign-ins: WsoftPackerLocal, kept in flash); while such a packer is
// signed in but none is selected, the save waits (NEED_PACKER). With a packer set, the strip also
// shows the remembered ones again (at a pull, and when the packer is set), and PACKER USE puts one
// the strip dropped back. Only a sign-out on this scale hands it to the Hub's packer: when a pull
// takes the last packer signed in here away (signed in on another scale: the Hub may not know they
// came here), the save waits too until a packer signs in or is chosen here (WsoftPackerLocal::hold,
// kept in flash; a new packer set here does not end it). Nobody set: everything here works exactly
// as before.
void packers_set_assigned(const char *code);

// The packer a save is stamped with: code, name (safe for a weighing, as packers_active_meta) and
// open batch. All "" for nobody.
struct PackersSaveMeta {
  // Bag tracking was on when the guard judged (read with the rest): the save follows this reading.
  bool tracked = false;
  char code[WSOFT_PACKER_CODE_MAX + 1] = "";
  char name[WSOFT_PACKER_NAME_MAX + 1] = "";
  char batch_id[WSOFT_PACKER_BATCH_ID_MAX + 1] = "";
};

// Save guard for weighings_update(): returns WSOFT_SAVE_NONE whenever !packers_required()
// or the active packer has remaining > 0; otherwise WSOFT_SAVE_NEED_PACKER / WSOFT_SAVE_NO_BAGS.
// packer_out (may be null) gets the packer it judged ("" for nobody), read under the same lock.
// meta (may be null) gets that packer's code, name and batch under the same lock too (bag
// tracking on and the packer in the roster; else all ""): the weighing carries exactly the packer
// and batch the guard let through, even if a pull changes the roster before the save is stored.
// meta->tracked: bag tracking was on, read in the same step; the save follows it (round 7).
WsoftSaveResult packers_save_hold(char *packer_out = nullptr, size_t packer_size = 0, PackersSaveMeta *meta = nullptr);

// Copies a packer's code, name, and open batch_id when packers_required() and that packer is in
// the roster. packer: the one packers_save_hold() judged; null = the active packer now (the one
// selected on the strip, else the Hub-assigned packer).
// The name comes out safe to put in a weighing (wsoft_make_weighing_safe: ", \ and control
// characters become ', / and a space), so a name with them never makes a weighing unsendable.
bool packers_active_meta(const char *packer, char *code, size_t code_size, char *name, size_t name_size,
                         char *batch_id, size_t batch_size);

// Updates remaining count after a saved weighing or void, and refreshes strip activity.
// batch_id (not null): the batch stamped on the weighing; the bag comes off that batch only
// (a pull that changed the packer's batch in between does not count the save on the new one).
void packers_on_saved(const char *packer_code, const WsoftHiloStamp *hilo, const char *batch_id = nullptr);
void packers_on_void(const char *packer_code, const char *batch_id = nullptr);

// Shared-scale strip & offline/online auth.
WsoftPackerPinResult packers_sign_in_offline(const char *code, const char *pin, WsoftPackerEntry *out_entry = nullptr);
WsoftPackerPinResult packers_sign_in_offline(const char *code, const char *pin, uint32_t now_ms,
                                             uint32_t *locked_s_out, WsoftPackerEntry *out_entry = nullptr);
WsoftPackerPinResult packers_verify_manager_pin(const char *pin, uint32_t now_ms, uint32_t *locked_s_out,
                                                char *actor_code, size_t actor_code_size, char *actor_name,
                                                size_t actor_name_size);
bool packers_single_manager_code(char *code_out, size_t code_size);
void packers_apply_auth(const WsoftPackerAuthReply &reply);
// Selects a packer on the strip. With a packer set by the Hub for this scale, also one the strip
// dropped who is still signed in here (wsoft_packer_signed_in_here): put back and selected.
bool packers_select(const char *code);
bool packers_select(const char *code, uint32_t now_ms);
// Signs a packer out on this scale (strip SIGN OUT, USB PACKER OUT): off the strip, no longer
// signed in here, and remembered as signed out until a pull shows the Hub agrees (the caller
// also queues the sign-out for the Hub, which sends it once the Hub can be reached).
bool packers_sign_out(const char *code);
// True when code is a packer still signed in on this scale (wsoft_packer_signed_in_here, under the
// lock): signed in here again after a sign-out here. The Hub task asks it right before it sends a
// queued sign-out (hub.cpp) and drops that sign-out when it is true.
bool packers_signed_in_here(const char *code);
void packers_tick(uint32_t now_ms);

// Lightweight getters & UI snapshots into caller-provided buffers (never return large structs by value).
void packers_pack_unit(char *out, size_t size);
void packers_active_code(char *out, size_t size);
uint32_t packers_guard_locked_s(uint32_t now_ms);
int packers_guard_tries_left();
void packers_ui_snapshot(bool *required_out, char *unit_out, size_t unit_size, WsoftUiStripEntry *strip_out,
                         uint8_t *strip_count_out, uint8_t picker_page, uint8_t *picker_page_out,
                         uint8_t *picker_pages_out, WsoftUiPickerEntry *picker_out, uint8_t *picker_count_out);
bool packers_floor_target(uint8_t index, uint8_t *index_out, uint8_t *total_out, char *code_out, size_t code_size,
                          char *name_out, size_t name_size, int32_t *issued_out, int32_t *remaining_out,
                          bool *has_batch_out);
void packers_print_list(Stream &port);

// Floor Manager ISSUE / HANDIN queued locally and synced via /api/v1/ingest/bag-events.
WsoftBagEventError packers_floor_issue(const char *event_id, const char *actor_code, const char *packer_code,
                                       int32_t quantity, const char *reason_note = nullptr,
                                       const char *occurred_at = nullptr);
WsoftBagEventError packers_floor_handin(const char *event_id, const char *actor_code, const char *packer_code,
                                        int32_t lost_qty, int32_t returned_qty, const char *reason_code,
                                        const char *reason_note = nullptr, bool close_batch = true,
                                        const char *occurred_at = nullptr);

// Hub task sync hooks.
bool packers_pull_due();
bool packers_request(char *out, size_t size);
// A good pull. fresh is changed first: a packer signed out here whom the Hub still has signed in
// here loses that mark (wsoft_packer_local_take), and their code is copied to resend (up to
// resend_max, may be null). Returns how many: the caller asks the Hub to sign them out again.
// A pull that takes the last packer signed in here away starts a hold (packers_set_assigned).
// unsent (may be null; W-Soft: weighings_unsent_bags): the bags of saves here the Hub has not got
// yet, by batch, taken off fresh first (wsoft_packer_less_unsent), so a pull never gives back a bag a
// save took. It runs with the packers lock held: it may take only a lock never held while calling
// into packers (the weighings lock), so a save's bag comes off either before (and its weighing is
// counted) or after the pull is taken.
size_t packers_take(WsoftPackerRoster &fresh, char (*resend)[WSOFT_PACKER_CODE_MAX + 1] = nullptr,
                    size_t resend_max = 0, size_t (*unsent)(const char *batch_id) = nullptr);
// The pairing changed (packing_forget): the remembered sign-ins and sign-outs belong to the old
// Hub, so they go (RAM and flash).
void packers_forget_local();
// At boot, before packing_bind_pairing (hub_begin): key_id = the pairing in use ("" = not
// paired). The flash copies of the remembered sign-ins and of the roster carry the pairing they
// were written under: remembered sign-ins from another pairing are dropped (also when
// packers_forget_local's write failed or was cut), and so are another pairing's "signed in here"
// marks in the roster. Only then are the remembered sign-outs applied and the packers signed in
// here put back on the strip (packers_begin leaves it empty). A roster from firmware before round
// 6 has no pairing with it: it is taken as this pairing's.
void packers_bind_pairing(const char *key_id);
void packers_failed();

bool packers_bag_events_due();
bool packers_bag_events_request(char *out, size_t size, size_t *count);
void packers_bag_events_take(const WsoftBagEventResult *results, size_t count);
void packers_bag_events_failed();

struct PackersInfo {
  bool required;
  char pack_unit_label[WSOFT_PACKER_UNIT_MAX + 1];
  size_t roster_count;
  size_t strip_count;
  char active_code[WSOFT_PACKER_CODE_MAX + 1];
  int32_t active_remaining;
  size_t outbox_pending;
  uint32_t last_ok_ms;
};
void packers_info(PackersInfo *out);
