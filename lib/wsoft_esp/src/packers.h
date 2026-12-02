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

// Makes the roster and outbox on the heap (once). packers_begin() calls it; nothing reads them earlier.
void packers_alloc();
void packers_begin();

// True when the Hub has switched require_packer_bags ON for this board (false by default).
bool packers_required();

// The packer the Hub set for this scale (Hub ADR 0012, "Who packs here"; "" or null = nobody),
// from packing.cpp. While bag tracking is on and nobody is active on the strip, it is the active
// packer for the save guard, the stamp and the bag count below (a strip packer always wins).
// Nobody set: everything here works exactly as before.
void packers_set_assigned(const char *code);

// Save guard for weighings_update(): returns WSOFT_SAVE_NONE whenever !packers_required()
// or the active packer has remaining > 0; otherwise WSOFT_SAVE_NEED_PACKER / WSOFT_SAVE_NO_BAGS.
// packer_out (may be null) gets the packer it judged ("" for nobody), read under the same lock,
// for packers_active_meta(): the weighing then carries the packer the guard let through.
WsoftSaveResult packers_save_hold(char *packer_out = nullptr, size_t packer_size = 0);

// Copies a packer's code, name, and open batch_id when packers_required() and that packer is in
// the roster. packer: the one packers_save_hold() judged; null = the active packer now (the one
// selected on the strip, else the Hub-assigned packer).
// The name comes out safe to put in a weighing (wsoft_make_weighing_safe: ", \ and control
// characters become ', / and a space), so a name with them never makes a weighing unsendable.
bool packers_active_meta(const char *packer, char *code, size_t code_size, char *name, size_t name_size,
                         char *batch_id, size_t batch_size);

// Updates remaining count after a saved weighing or void, and refreshes strip activity.
void packers_on_saved(const char *packer_code, const WsoftHiloStamp *hilo);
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
bool packers_select(const char *code);
bool packers_select(const char *code, uint32_t now_ms);
bool packers_sign_out(const char *code);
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
void packers_take(const WsoftPackerRoster &fresh);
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
