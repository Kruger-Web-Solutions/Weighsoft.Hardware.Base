# Plan: Auto pack sizes on W-Soft scales (Hub ADR 0012)

Date: 1 Dec 2026 (SAST). Author: Claude (build team, branch `claude/project-thread-mmxu2d` in both repos).
Status: IN-FLIGHT. Jurien said "ok build it" (1 Dec 2026) on the plan in project file
`plans/2026-12-01-auto-pack-sizes/plan.md`. Nothing flashed.

The ask: a scale with a W-Soft ESP but no screen cannot pick a product. The Hub sets each scale's pack
sizes (for example 1 kg, 3 kg and 5 kg, each with its own limits). When a steady weight lands inside
one size's range, the scale counts it as that size, for the packer working there. Every W-Soft board.
W-Soft and the Hub only, not Edge.

## Rules read before planning

| Rule source | What it means here |
|---|---|
| Base `AGENTS.md` rules 1 to 5 | Build on the code we have (Hi-Lo pull, packers, the saver), no parallel system. Never invent a protocol: the new pull is written down in Hub ADR 0012 and frozen in a shared test vector. No secrets (public repo): the vector holds a fixture secret only; gitleaks before any push. Task branch, PR back. No new Python. |
| Base `.cursor/rules/software-versioning.mdc` | A new endpoint or page is a MINOR bump. Not bumped in this job (see Open points). |
| Hub `CLAUDE.md` rules 2, 4, 6 and 10 | Weighings are an immutable mirror: the size and the packer come only from what the board stamps. The signing contract is byte-exact: a new response prefix and a golden vector, the codec untouched. Session routes need `X-Requested-With: hub`. Intel packet and ADR first (Hub commit `43287ef`). |
| Hub ADR 0008 (board Hi-Lo) | Every board reads Hub answers strictly: an unknown key refuses the whole answer. So no key is added to the Hi-Lo, packers or commands answers; pack sizes travel on a new pull only. |
| Hub ADR 0011 (packers and bags) | Bag tracking keeps its stops (no packer, no bags left). The Hub's packer is used only while nobody is signed in on this scale (screen or USB, also a sign-in the board checked itself with the Hub away); with packers signed in here, one must be selected, as before. |
| Project rules (Rhyno) | Off by default. Old board + new Hub and new board + old Hub keep working. Flashing only with Rhyno's go. Real SHAs only. |

## Code we already have

| Where | What | Use it? |
|---|---|---|
| Hub `server/src/hilo/*` (ADR 0008) | Products with their own limits (the `NONE` container) and a signed board pull | YES: a pack size is such a product, and the new pull copies the Hi-Lo pull. |
| Base `lib/wsoft_core/src/wsoft_hilo.*`, `lib/wsoft_esp/src/hilo.cpp` | Strict answer parser, exact LOW / PASS / HIGH, the `hi_lo` stamp, the list kept in NVS | YES: the product rules, the exact check and the stamp. |
| Base `lib/wsoft_core/src/wsoft_pack_set.*` (PR #84) | Board-only Pack-Size Auto-Save: up to 8 targets, one shared tolerance, no product stamped | KEPT as it is, for a scale with no Hub. Auto pack mode wins over it while it is on. |
| Base `lib/wsoft_core/src/wsoft_weighing.*`, `lib/wsoft_esp/src/weighings.cpp` | The saver: steady, 0 between loads, auto save after 3 s, the queue | YES: the steady time becomes a value the Hub sets (3 s stays the default). |
| Base `lib/wsoft_core/src/wsoft_packers.*`, `lib/wsoft_esp/src/packers.cpp` (ADR 0011) | Packer on the screen, bag counts, the "no packer" and "no bags" holds | YES: the Hub's packer fills in when no packer is active on the screen. |
| Base `lib/wsoft_esp/src/hub.cpp` | Signed pulls with back-off | YES: one more pull, next to Hi-Lo. |

## The contract (P1)

- `POST /api/v1/ingest/packing`, signed like every board request, body exactly `{}`.
- The answer is signed under `scale-models-hub-packing-v1`, keys in this order:
  `{"auto":…,"steady_s":…,"sizes":[{"code","name","target_g","low_g","high_g"}, …],"packer":{"code","name"}|null}`.
- Golden vector: Hub `server/test/fixtures/hub-packing-v1-fixtures.json` = Base
  `test/test_wsoft_packing/hub-packing-v1-fixtures.json` (byte-identical, never regenerated).
- The weighing keeps its shape: the size rides in `hi_lo` (`tolerance.source` `"hub-packing-v1"`), the
  packer in `packer_id` / `packer_name`. Hub ingest does not change.
- Full detail: `docs/API-REFERENCE.md`, section "W-Soft: pack sizes from the Hub".

## What gets built

Hub (`Weighsoft.Indicator.Hub`):

1. Schema, ungated (version stays 12): table `device_pack_size` (0 to 8 ordered sizes per scale) and
   `device` columns `pack_auto`, `pack_steady_s`, `pack_set_at`, `pack_set_by`, `pack_packer_id`,
   `pack_pulled_at`.
2. `server/src/packing/*`: `PUT /api/v1/devices/{id}/packing` (managers and owners; refuses a size
   without limits, two ranges that share a gram, and a packer a board cannot take) and the signed pull,
   which checks the sizes again at every pull.
3. A `packing` block in device detail and a "Pack sizes" card on the scale's page; packs per size per
   packer in the packers report (`bySize`, CSV `by_size`); ingest log kind `packing`.

Board (`Weighsoft.Hardware.Base`):

4. `lib/wsoft_core/src/wsoft_packing.*` (plain C++11, host-tested): the strict answer parser and the pick
   (the first size whose range holds the net weight; else the nearest target, which is LOW or HIGH).
5. Core changes: the saver's wait becomes a value (1 to 9 s, default 3 s); the `hi_lo` stamp can say
   `"hub-packing-v1"`; the packer hold can use the Hub's packer.
6. `lib/wsoft_esp/src/packing.*` and `hub.cpp`: the pull (60 s; 15 s after a failure; 10 minutes after
   401, 403 or 404, and an old Hub answers 403), kept in NVS `packing` (cleared by a pairing change or
   `HUB CLEAR`), packs counted per size since the start.
7. `wsoft_screen.cpp`, `weighings.cpp`, `packers.cpp`: one pick per reading feeds the saver, the stamp, the
   relays and the light, the screen and the Control Room. In auto pack mode a steady weight inside a size
   saves by itself after the steady time.
8. Web page: `GET /rest/wsoftPacking` and a read-only Pack sizes card on the Live tab; one help line under
   the board's own Pack-Size Auto-Save box; the endpoint on the Information tab.
9. Docs: `CHANGELOG.md`, `docs/API-REFERENCE.md`, this file.

## Safety (best practice)

- Off on every scale until an admin switches it on at the Hub. With it off, saves, Auto save, the light and
  the Pack-Size Auto-Save work as before, with one exception: a packer set in "Who packs here" is stamped
  on every save. With bag tracking on, packers signed in on this scale come first (the one selected gets
  the packs; none selected: "Tap packer name", as before), also after a 5-minute break or a restart, and
  also for a sign-in the board checked itself while the Hub was away: the board remembers its own
  sign-ins in flash until a sign-out here or a pull that shows the packer signed in elsewhere. The Hub's
  packer stands in only while nobody is signed in there, so on a screenless scale saves no longer stop for
  "Tap packer name".
- No key is added to any existing exchange, so old boards and old Hubs keep working. A Hub without the
  route answers 403 and is asked again after 10 minutes, not every 15 s.
- The board checks the signature, then reads the answer strictly. A bad answer changes nothing; the last
  good one stays in use, also after a restart. A pairing change clears the sizes and the Hub's packer:
  Connect or Disconnect on the board's Hub page, `HUB SAVE` with a pairing code over USB, or `HUB CLEAR`.
- Two sizes may not share a gram: refused at the Hub when the sizes are set, left out at every pull if
  the limits were changed in Setup later, and refused again by the board. One weight belongs to one size
  at most.
- The scale must read 0 between bags (the rule we already have). That does not make one bag count once:
  a counted bag lifted off until the scale reads 0 and put back counts again. With bag tracking on, each
  count uses one of the packer's issued bags, so a bag counted twice makes the scale stop one bag early (NO
  BAGS LEFT) while the packer still holds an empty bag; the Hub's report does not flag it.
- Auto save takes only a weight inside a size. Outside every size the light shows orange or red and auto
  save waits. A second Save tap within 5 s on the same weight (on the screen, the web page or a Writer)
  still saves it as an operator override, stamped with the nearest size's code. The Hub counts it under
  that size, marked as an override.
- The 1 kg trap: a 3 kg bag passes through 1 kg while it fills. A pause there for the whole steady time
  counts a 1 kg bag. The steady time is the guard; a longer one is the remedy (owner question 2).
- Bag tracking keeps its stops: no packer or no bags left means no save.
- The light and the relays show the weight zone only, not a stopped save. When a save is stopped, a pack
  inside a size still shows green and is not counted. A save is stopped by: no packer or no bags left
  (bag tracking on), 32 packs waiting to be sent (Wi-Fi or Hub down), no clock (a restart with no
  internet time and no Hub), or the scale has not read 0 since the last save. A board with no screen
  shows this only on its web page (Live tab), on the Hub's Control room while it reaches the Hub, and as
  the Hub's IDLE warning after 10 minutes with no weighing, once it has saved one (OFFLINE when it cannot
  reach the Hub) (owner question 7).
- A Writer follows the weigh board's Hi-Lo pick, not the pack size; only its notice band follows the weigh
  board's save messages, which come from the pack sizes. Do not use a Writer as the packer's light.
- Every other save rule stays (steady, alarm, clock, a full queue, blanking, Writer mode). Approval is not
  changed by this job (owner question 6).
- The yellow board is short of memory: the new lists go on the heap once, no new large statics, and the hub
  task's 8 KB stack is kept in mind.

## Branch and gate

- Base: `claude/project-thread-mmxu2d` off `master` @ `26dd26c`. Hub: `claude/project-thread-mmxu2d` off
  `main` @ `9a97758`, with the intel packet and ADR 0012 committed first (`43287ef`). The lead commits.
- Base gate by hand (no kit scripts here): host tests `run.sh all` and again with
  `-fsanitize=address,undefined` (25 suites, 347 tests before this job), each new test seen red first;
  `cd interface && CI=true npm test -- --watchAll=false && CI=true npm run build` (56 tests before);
  CI job `wsoft_cyd28` compiles the ESP glue (PlatformIO cannot be reached from the build container);
  gitleaks before any push; a diff review.
- Hub gate: `cd server && npm test && npm run typecheck && npm run build`;
  `cd web && npm test && npm run lint && npm run build`; then `.claude/scripts/weighsoft-pr-gate.sh`
  `verify`, `intel`, `review` before the PR.
- Flash = Rhyno's go only.

## Not in this job

- A flash and bench run on a real headless board, then the yellow board and the Waveshare: needs
  Rhyno's go.
- A bigger tower light on the relays (owner question 5).
- A light that shows when a pack will not count (owner question 7).
- Pack sizes per packer instead of per scale (owner question 1).
- Recording a bag that fits no size as a "miss" (owner question 3).
- Packer sign-in by phone (plan option B) or with a card reader or button (option C: needs pins from
  the owner, never guessed).
- A firmware version bump.

## Open points

The owner questions from the plan (section 9), with what this build does until Jurien answers
(ADR 0012, Status: the plan's recommended answers):

1. Who sets the sizes: per scale or per packer? **Built: per scale.**
2. How do packers fill: bit by bit on the scale (the 1 kg trap), or fill first and then put the bag on?
   **Built: the steady time (1 to 9 s, 3 s to start) is the only guard.**
3. A bag that fits no size: ignore it, or record it as a "miss"? **Built: not recorded.** Auto save does
   not save it; the light shows orange or red. A second Save tap within 5 s still saves it as an
   override, stamped with the nearest size.
4. Who is packing: start with option A, one packer per scale? **Built: option A**, set on the Hub's page
   for the scale.
5. Is the small light on the board easy enough to see, or do sites need a tower light on the relays?
   **Built: the light and relays we have follow the pick.** No tower light. They show the weight zone
   only (question 7).
6. Is this for trade (Approval ON), or only for packing counts? **Open.** Approval rules are unchanged and
   auto pack mode has not been tried with Approval ON.
7. (New, from the review, 2 Dec 2026.) Should the light blink when a pack will not count? Today the light
   shows the weight zone only. A pack inside a size shows green even when its save is stopped (no packer,
   no bags left, 32 packs waiting to be sent, no clock, or no 0 since the last save), so the packer does
   not know it was not counted. **Open. Built: no change.**

Also open: the version stays 0.7.0 (`src/version.h`, `interface/package.json`), like the features since
0.7.0. Decide the bump at release.

## Ledger (1 Dec 2026, SAST)

- Jurien: "ok build it" on the plan. Hub ADR 0012 accepted; intel packet and ADR committed (Hub `43287ef`).
- Build and two review rounds (1-2 Dec 2026): host tests 347 -> 387 (26 suites, also clean under ASan +
  UBSan); interface 56 -> 80 tests (12 suites). Each new test was seen red on the code before its fix. The
  ESP glue (`packing.cpp`, `packers.cpp`) ran in scratch harnesses with stub headers: 111 + 63 checks, clean
  under ASan + UBSan.
- CI (round 1, against `master`): `wsoft_cyd28` RAM 116,924 bytes (master 116,844), flash 2,505,724 (master
  2,494,816); `node32s` RAM 65,512 (same as master), flash 2,696,245 (master 2,695,189). The round-2 numbers
  are in PR #97's checks.
- Review fixes: CodeRabbit's 7 comments on #97 (UTF-8 cut, one packer per save, flash retry, nothrow JSON,
  one request at a time on the card, the wait helper); round 2: signed-in packers come first again, pack
  sizes bound to the pairing key id (`kid`), the bag double-count text corrected; round 3 (2 Dec): a
  packer the Hub still has signed in here keeps their packs when the strip drops them after 5 minutes
  (the save waits for a tap, as before), a sign-out on this scale counts at once, the version is written
  last (a write cut short is never used), an emptied namespace is nothing stored, and the boot choice is a
  core function (`wsoft_packing_boot`). Host tests 387 -> 391 (26 suites, plain and ASan + UBSan); the
  glue harnesses 111 + 78 checks. Each new test was red on `cf5dc7a` first.
- Round 4 (2 Dec): the board remembers every sign-in on this scale in flash (NVS `packers`, key `local`),
  also one it checked offline, so a break or a restart never hands those packs to the Hub's packer; with a
  packer set in "Who packs here", the strip gets them back at each pull and `PACKER USE` puts one back. A
  sign-out here is queued for the Hub even while it is away (before, an offline sign-out never reached the
  Hub, an ADR 0011 gap), and until a pull shows the Hub heard it, the Hub's "signed in here" is not
  believed; after a restart the board asks again. Pack sizes are one NVS value (version, sizes, key id),
  so a cut write keeps the last whole copy (round 3 dropped it; a failed one usually does too, not always:
  see round 6). The Hub's sign-out answer is no
  longer applied (no caller ever passed one). Host tests 391 -> 396 (26 suites, plain and ASan + UBSan; 15
  of 15 mutants of the new rules caught). Glue harnesses: 111 + 79 checks, plus 12 + 24 restart and Hub-away
  checks on the real `packers.cpp` (the first harness red on `d97a33d`: 4 of its 12 checks fail there) and 50 flash checks on the real
  `packing.cpp` with a fake NVS (the failed-write case red first).
- Round 5 (2 Dec, CodeRabbit on `0559ae6`, 7 findings, each reproduced red first): a packer the Hub makes a
  floor manager leaves the strip at the next pull; a sign-in the strip takes is always remembered (with 8
  remembered, the oldest one not on the strip makes room); the sign-outs the Hub has not heard have room for
  the whole roster (none dropped); a failed write of `local` is tried again (at once, then 10 s doubling to
  10 minutes, so a full flash is not worn) and its result is checked; `local` carries the pairing key id
  (`packers_bind_pairing` at boot, before `packing_bind_pairing`: a copy from another pairing is dropped, also
  after a failed wipe, and nothing goes back on the strip before that check); the packer, name and batch are
  taken under the save guard's lock (`PackersSaveMeta`), and the bag comes off the stamped batch only
  (`wsoft_packer_record_save` batch check). Host tests 396 -> 400 (26 suites, plain and ASan + UBSan; the 4
  new core tests and the changed bounds test fail with `0559ae6`'s rules). Glue: 24 + 9 restart and pairing
  checks on the real `packers.cpp` (D, E, F and G red on `0559ae6`), 10 backoff checks (red on a fixed 10 s
  retry, which also never fired once `millis()` passed 2^31), and the older harnesses (111 + 79, 11 + 15
  checks) pass.
- Round 6 (2 Dec, CodeRabbit on `501230d`, 4 follow-ups, and a fresh-eyes check; each reproduced red on
  `501230d` first): a write of `local` that worked no longer clears "not saved" for a change counted while it
  was being written (`local_gen`); every sign-in on this scale is remembered, room for the whole packer list,
  nobody forgotten to make room (one on a break may not have signed out), and the pull names every packer
  signed in here (request built on the heap); `local` is kept in a short form ("WL", version 2, the two
  counts, a flags byte, the pairing, the codes: a few dozen bytes; the whole struct took 1,386 B on the S3);
  the packer list in flash carries its pairing (`StoredRoster`), so another pairing's "signed in here" marks
  are not used, and the remembered sign-outs and the strip are applied only once `packers_bind_pairing`
  has checked the pairing (a list from older firmware is taken as this pairing's); the resend test checks
  exactly which codes are asked again. Fresh-eyes check: a sign-in checked offline is never heard by the Hub,
  so a pull evicts it when the Hub still has an older session of that packer on another scale, and with a
  packer set in "Who packs here" those packs went to the Hub's packer without anyone seeing it (`master`
  holds "Tap packer name" there). Now only a sign-out on this scale hands it to the Hub's packer: a pull that
  takes the last packer signed in here away starts a hold (`WsoftPackerLocal::hold`, in flash with the lists)
  until a packer signs in or is chosen here. A new packer set by the Hub, and the boot, only add to the strip
  (`refill`), so a packer evicted at the last pull who signed in here again stays selected. A failed pack
  sizes write is tried again 1, 2, 4 ... pulls apart (at most 64), not every minute (on a full flash each try
  erases a sector); failed writes of the packer list and the bag outbox are logged once; the docs no longer
  promise that a failed write keeps the old copy (ESP-IDF's clean-up after a failed write can take it: the
  board then starts with no pack sizes, never wrong ones). The web help names `PACKER USE` for a screenless
  board. Host tests 400 -> 403 (26 suites, plain and ASan + UBSan). Glue probes on the real `packers.cpp`
  and `packing.cpp`: the race (D), the full strip and restart (B), two pairing cases (E) and the eviction
  hold, each red on `501230d` and green now; the backoff (11 checks) and the older harness (79 checks) pass.
- Round 7 (2 Dec, CodeRabbit on `7797d73`, 5 notes; each code one reproduced red on `7797d73` first): a pull no
  longer gives back a bag a save here used. The Hub's bags left leave out the weighings it has not got, so
  `packers_take` takes the bags of the board's unsent saves off again first (`wsoft_packer_less_unsent`, fed by
  `weighings_unsent_bags`), and a save queues its weighing before its bag comes off; at worst a bag too few
  until the next pull after that weighing is sent, never one too many. At a start the strip is not refilled
  before `packers_bind_pairing` (another pairing's "signed in here" marks put a packer on the strip whom the
  operator could select). Bag tracking on or off is read with the save guard (`PackersSaveMeta::tracked`) and
  the save follows that one reading, both ways. A sign-in the board checks itself (USB `PACKER IN`, the PIN pad
  with the Hub away) drops that packer's sign-out still waiting for the Hub (`hub_cancel_sign_out`; one already
  on its way cannot be called back). The API reference now says what happens to a swapped batch (the weighing
  is stored; this board counts it off neither batch; the Hub counts it on the stamped one). Host tests 403 ->
  404 (26 suites, plain and ASan + UBSan). Glue probes on the real `weighings.cpp`, `packers.cpp`, `packing.cpp`
  and `hub.cpp` (scratch stubs): a pull after the save and in the middle of it, a start under another pairing,
  bag tracking switched off and on between the guard and the stamp, and the superseded sign-out: red on
  `7797d73`, green now; the control cases (a sent weighing, the same pairing) pass on both.
- Not done: no flash or bench run on a real headless board (needs Rhyno's go). Owner question 7 (should the
  light show a held save?) is open. Known limit: the 1 kg trap.
- NVS room (corrected in round 6; owner decision needed before bag tracking goes on, older than this work):
  the S3 and CYD tables have a 20 KB NVS: 5 pages of 126 entries of 32 B, one page kept empty, so 504
  entries. A value costs one entry per 32 B plus a header per chunk and an index entry, and a rewrite needs
  room for the new copy before the old one goes. With bag tracking on, the tenants are already more than that:
  the weighing ring (32 slots of 248 B, about 320 entries, never removed), the Hi-Lo list (3,672 B, about
  117), the packer list (9,916 B on the S3, about 314; 4,972 B on the CYD, about 159) and the bag outbox
  (8,324 B on the S3, about 265; 4,164 B on the CYD, about 133). This work adds `local` (now a few entries)
  and the pack sizes (732 B, about 25). The boot log's `NVS ... free=` also counts the page NVS keeps empty,
  so `free=126` already means nothing more fits. Options: a bigger NVS partition (a USB flash of the
  partition table on every board), the big values in a short form, or the big values in LittleFS.
