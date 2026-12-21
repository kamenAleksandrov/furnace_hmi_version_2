# Project status

## WI-H07 · Constrained fault refresh and Stop · 2026-12-21

### Execution plan

SIMULATION ONLY. TEST-003, TEST-006, REQ-NFR-002, REQ-FUN-027, ADR-0001 and ADR-0009. Exercise the existing Manual quality cover and repeat workflow over a paced reply path. Lose snapshot endings, require stale data and retry, check a matching Stop result and cooling before restoring delivery, then require a fresh list. Test harness only. No UI, codec, permissions or production timing changes. Revert the relay and test together to remove this fixture.

### Outcome and reproduction

test/h07-link above #59, firmware c7bdd8c (#131). The new test first failed on the unsupported pace command with the other 11 workflows passing. tools/controller_workflow_check.py now paces replies in chunks up to 120 bytes at least 10 ms apart. This synthetic ceiling leaves the HMI command direction unpaced. The host uses controller_link_demo.FrameTap to suppress complete CRC-valid 0.20 SNAPSHOT_END packets. Pacing continues during recovery. No production code, protocol or screens changed.

- tests/zephyr/operator_workflows/src/main.c shares the three LAG clear and recurrence checks with test_4b. test_4c_stop_during_fault_refresh_loss checks the retained active entry while outdated, a new snapshot request, fresh local Stop feedback, matching acceptance and stopped cooling with heating request clear. Only then allow endings again and require a subsequent completed list with no active LAG. See docs/06-testing/TRACEABILITY.md.
- Run python3 -m unittest tools.tests.test_controller_workflow_check under WSL. All three tests passed, including every split point through a mixed stream, pacing without catch-up and bounded input.
- Build controller tests/sim/link_pty and HMI tests/zephyr/operator_workflows for native_sim with the pinned LVGL module. Run python3 tools/controller_workflow_check.py --suite operator --controller <controller>/zephyr/zephyr.exe --workflows <operator>/zephyr/zephyr.exe. Results are GUI observations under a host schedule. Physical UART timing, independent protection and qualified Stop review remain open.

### Results

Three fresh paired processes each passed 12/12 operator workflows. Each dropped two endings, observed matching Stop acceptance at 60 ms and cooling by 400 ms, and recovered on snapshot request 109 after incomplete 105 and 106. Client suite 14/14, no skips. Both sync_controller_wire.py checks passed. WSL unittest discovery passed 59/62 with three Windows launcher failures. Windows discovery passed 58 with four skips. The three relay tests ran on WSL. git diff --check passed. No target timing claim, new board blocker or qualified review. Keep other priority traffic and physical validation open.

## WI-H14 · Independent drafts from history · 2026-12-21

### Execution plan

REQ-FUN-012, D06. Check exact source identity and revision at display and tap, open a separate new-program draft, and exercise Cancel and Save. Check unavailable and Manual runs in LVGL and the browser. Reuse normal library validation and controller save authority. No trace reconstruction, storage, wire or Start changes. Reverting the paired presentation changes removes the action.

### Implementation and evidence

feat/h14-drafts on #58, paired with firmware docs/h14-drafts on #129. SIMULATION ONLY.

- app/hmi/presentation/operator/{include/furnace_hmi/operator_screens.h,src/operator_screens.c}, simulator/ui_lab/src/operator_fixtures.c and docs/images/theme/hmi-web-demo.html resolve the selected run against a current, editable program. An ended run has an outcome even during cooling. The editor takes only authored stages and starts with its normal new name. Back discards an untouched copy. Changes use the ordinary discard prompt. Only explicit Save submits creation. No changes to permissions, warnings, execution, storage, Start or wire 0.20.
- app/hmi/presentation/strings/{catalogue/en.json,generated/ui_strings_catalogue.c,include/furnace_hmi/ui_string_ids.h} supplies the action and history-only explanations. docs/06-testing/TRACEABILITY.md maps REQ-FUN-012.
- tests/presentation/operator/src/operator_content_checks.c and tools/hmi_web_demo_p1_smoke.cjs failed first on the missing explanation and action. The 800×480 geometry check caught a clipped Closed label. Placing the action above the chart restored the facts column. tests/zephyr/operator_workflows/src/main.c first exposed the difference between ended and closed. A complete record can be read during final cooling. The paired test checks the independent ID and unchanged original after Stop.
- CMake MSVC Debug host-msvc-desktop-debug CTest 19/19, host-msvc-ui-lab-debug, host-msvc-ui-lab-800x640-debug and host-msvc-ui-lab-1024x600-debug 18/18 each. Inspected native trace and stage captures. Node tools/hmi_web_demo_p1_smoke.cjs and tools/hmi_web_demo_workflows.cjs passed, including themes, pseudo language and Cyrillic. Python tools/build_strings.py --check, build_theme.py --check, check_theme_language.py and sync_controller_wire.py --check and --against passed. Paired native_sim tools/controller_workflow_check.py --suite operator 11/11, no skips. Source ID 3 revision 1 retained, new ID 5, all four authored stages matched. No execution started by the copy.
- Outstanding review covers actual resistive touch, target memory and deployment. Archived revisions and Manual conversion remain outside D06. No new board dependency.

## WI-H15 · Isolated stall and client restart tests · 2026-12-20

Branch test/h15-recovery on #57, paired with controller test/h15-reconnect above #128. SIMULATION ONLY. Owner D06 also confirmed exact revision reuse as a new independent program. Explain changed or missing source data and keep Manual read-only. The paired editor remains WI-H14.

### Execution plan and scope

REQ-NFR-008, ARCH-INV-011, ADR-0001, ADR-0005 and ADR-0020. Verify progress independently of traffic, then test fresh initialization and continuity of the controller run. The operator test owns fault injection. There is no new view, protocol, stored data or production watchdog behavior. Remove the test-only compile definition and checkpoint together to revert the link instrumentation. The controller remains the sole authority.

- tests/zephyr/operator_workflows/{CMakeLists.txt,src/main.c} selects a native Ztest-only checkpoint in app/zephyr/src/controller_link.c after polling, command handling and publication, outside locks. The link can sleep there for injection. No product build enables the hook.
- An independent timer reads completion bits for LVGL, GUI application work and the link owner. Omit each GUI subpass separately, block their shared thread, and hold the link owner. A healthy link thread with a disconnected peer continues to make progress while the displayed data goes stale. A stale view cannot authorize a command. The sample window and sleeps are fixtures only.
- tests/client/controller_client_tests.c initializes the client again with unanswered Pause and Stop, keeping the controller session. Check new client identity, unavailable prior state, incomplete then complete snapshot, no old commands through two retry intervals. Contrast a pending live Stop retry under its original ID, which remains intentional.
- Initial paired run without link instrumentation reported completion mask 3 instead of 7. After wiring the hook, operator workflows passed 11/11. Scripted native_sim client suite passed. Reproduce via the paired instructions in docs/05-platform/DEVELOPER_RUNBOOK.md. See the draft for the clean revision pairing. Coverage recorded in docs/06-testing/{TRACEABILITY,RELEASE_COVERAGE_AUDIT}.md and D06 in docs/00-project/REQUIREMENTS.md.

The timer observes the test harness. The GUI pass and LVGL timer share one thread. Separately omitted calls test attribution, not scheduling isolation. A boot-time client reinitialization does not power-cycle the HMI. Production work still needs a supervisor independent of the monitored contexts, measured deadlines, startup and reset-loop behavior, fresh-state gating and controlled target reset evidence. Neither loss of peer traffic nor HMI watchdog recovery should issue furnace commands.

## WI-I06 D03 · host results · 15 December 2026

Branch feat/i06-support above #56. Pair with firmware 820c325 above #119.
Replace both draft peers together. [Controller evidence](https://github.com/kamenAleksandrov/furnace-firmware-v2/blob/c3fd6d6/docs/verification/WI-I06-uart-counters.md).
The 0.20 HEALTH extension is separate from LINK and diagnostic recording.
The hardware link, qualified reviews and cross-boot wear budget remain open.

SIMULATION ONLY. HMI 2e1dfb4 and LVGL 85aa60d. Controller client native_sim
passed. Paired client 14/14 and operator 10/10 passed with zero skips.
The PTY reports unavailable. Both sync_controller_wire.py checks passed.
MSVC CTest 18/18 per size including geometry, wire and client at 800×480,
800×640 and 1024×600. Browser hmi_web_demo_p1_smoke.cjs passed including
Cyrillic, themes and pseudo language. Inspected Communication captures at
all native sizes and the browser. The demo numbers are fixtures.

Changes in app/hmi client/controller_diagnostics.c, model/diagnostics_model.h,
operator_diagnostics.c, operator_screens.c, English and generated catalogues,
wire codec and manifest, tests/client, tests/conformance/wire,
tests/presentation/operator, tests/zephyr/controller_workflows, the HTML demo,
tools/hmi_web_demo_p1_smoke.cjs, protocol requirements, traceability and this record.

### Execution plan

Use Device → Health → Communication in both presentations. Keep existing
access, Back, stale and unavailable states in idle, running and cooling.
Show a neutral controller UART row with RX/TX bytes lost and line reports
since boot. No controls, operator alert or new persistent record. Existing
connection loss behavior remains. Controller owns counts and health.
REQ-FUN-029, TEST-017, PROTO-007, ADR-0009 and ADR-0020 apply. Verify
the wire pin and client, browser workflow and MSVC lab at all three sizes.
Keep physical link validation and storage budgeting separate.

## 2026-12-15 · WI-H07 D02 · draft 0.19

HMI feat/h07-list-refresh on #55. Controller pin 3d17dc2, paired firmware
32cb573 above #118. Replace both 0.18 peers together. See
[paired evidence](https://github.com/kamenAleksandrov/furnace-firmware-v2/blob/9555033/docs/verification/WI-H07-fault-list.md).
D12 workpiece sensing remains a separately costed future option.

Scripted revision refresh failed on the old client. After implementation,
native_sim controller_client and wire_conformance passed. First paired
attempt checked run count alone too early. Require a current active entry
with the same count and wait for actual clear. Committed c7e3a96 then
passed controller_workflow_check.py client 14/14 and operator 10/10 with
no skips. sync_controller_wire.py --check and --against passed. Sustained
pressure, physical timing, fault review and formal acceptance remain open.

Changes in app/hmi/client (controller_client.h and .c), ADR-0009 generated
codec and manifest in app/hmi/protocol/wire, tests/conformance/wire/wire_vectors_gen.c,
tests/client/controller_client_tests.c, tests/zephyr/{controller_workflows,operator_workflows}/src/main.c,
docs/02-protocol/PROTOCOL_REQUIREMENTS.md, docs/06-testing/{TRACEABILITY,RELEASE_COVERAGE_AUDIT}.md
and docs/09-progress/{STATUS,CONTROLLER_INTEGRATION_BACKLOG}.md.

## 2026-12-15 · WI-I01 reference and D12 direction

Documentation only on docs/i01-reference above #54. Updated
[protocol reference](../02-protocol/PROTOCOL_REQUIREMENTS.md) and this
handoff. All eight manifest hashes match the firmware sources and generated
vectors. Formal client review and controller R2/R3 remain open.

D12 owner direction for both presentations. Report the chamber program
outcome. Suggested normal summary “Program complete”. For a completed
run requiring review, show “Program complete with deviations” and make
the relevant records accessible. An unassessed material result alone
does not warrant a warning. Keep stopped and interrupted outcomes distinct
and preserve required prompts and urgent faults. Check both presentations
before claiming UI delivery. No UI, control or protocol runtime changes.

## 2026-12-15 · Owner release decisions and WI-H02 authoring

HMI `docs/hmi-release-decisions` on #53, tested code
`8ca2537d8e3bc97f3b9d0a6cc977a1b0820c2da4`. See firmware
`docs/project/owner-decisions-2026-12-15.md` for D01–D12.

- D05. Both selectors already offered Heating and Hold only. Removed
  unused native COOL actions, negative draft rate handling and unused
  cooling-rate session fields. Existing cooling displays and automatic
  cooling remain. Updated REQ-FUN-017 and PROTO-011. Native lab and
  browser tests check both selectors. No wire or stored recipe change.
- D01. Develop on host first. Custom HMI R1 design, 1024×600 resistive
  touch, pending board availability and engineering checks. D10 English UI
  with Cyrillic program names retained. D11 export deferred.
- D02 controller notification and D03 support counters need interface
  review. Keep raw errors out of routine operator warnings. D06 reuse
  (WI-H14) and D08 independent supervision (WI-H15) are requirements,
  not implemented here. Service reminders, door and light await the team.
  Keep curing acceptance separate pending process criteria.
- SIMULATION ONLY. MSVC Debug UI lab CTest 18/18 per size at 800x480,
  800x640 and 1024x600. Browser `node tools/hmi_web_demo_p1_smoke.cjs`
  passed including Cyrillic. Paired native_sim with firmware main
  `239ee46` and LVGL `85aa60d` using `west build` and
  `tools/controller_workflow_check.py`: client 14/14 and operator 10/10,
  zero skips. WSL `verify-out/owner-d05/` logs and hashes checked.

## 2026-12-14 · WI-H11 Celsius, power and release evidence

`test/h11-coverage` on HMI #52. Tested source
`91aac0379ed7e26be67bf0f5c0ea2cf299484a67`. Tests and records only.
REQ-FUN-014 and REQ-NFR-007. The Running and Manual strips show Celsius
and label kW as an estimate. Manual distinguishes demand from power.
The simulator supplies the 3.40 kW fixture. The controller dashboard
mapping leaves power unavailable when STATUS provides no such reading.

- Changed `simulator/ui_lab/src/main.c`, `tools/hmi_web_demo_p1_smoke.cjs`
  and `tests/client/controller_dashboard_tests.c`. MSVC Debug UI lab CTest
  18/18 at each of 800x480, 800x640 and 1024x600. Inspected 800x480
  `running-time-both` and `manual-running` captures. Browser smoke including
  Cyrillic, `tools/build_strings.py --check` and `tools/check_theme_language.py`
  passed. SIMULATION ONLY. No target, translation or metering claim.
- Updated `docs/02-protocol/PROTOCOL_REQUIREMENTS.md`,
  `docs/06-testing/{TRACEABILITY,RELEASE_COVERAGE_AUDIT}.md` and this file.
  HMI main `ed8a7be` and firmware main `239ee46` matched the paired record.
  Used existing paired results. No repeat pairing for test-only changes.
  The original 137-row score remains historical. Current inventory mapping,
  exclusions, scope decisions and independent release review stay open.

Next is WI-I06, host UART counter coverage against API-10.

## 2026-12-14 · WI-H07 Manual Stop during history reads

HMI `test/h07-stop-history` on #51. Tested source `8cca2bfba1e74776a3158112a2e83d1a0687552a`.
TEST-006 partial, REQ-NFR-001 through 003 and PROTO-006. Test changes only.

- `tests/client/controller_client_tests.c`, `stop_during_history`: withhold a
  multi-entry page after the extent reply. Check one Stop on the wire and
  its matching acceptance before releasing the page. History then finishes
  with entries and the accepted Stop remains intact.
- `tests/zephyr/operator_workflows/src/main.c`, `test_3_manual`: inject a
  background read at the link mailbox during Manual, wait for the GUI to
  observe reading and tap the enabled Stop. Check a fresh submission and
  disabled button on the first pass. Sample matching acceptance and the
  cooling view independently. Check history finishes with entries.

**SIMULATION ONLY** · Milliseconds from the simulated tap, measured with
Zephyr uptime at 100 ticks/s. The first pass includes the harness sleep.
These are observation times, not display scanout or heater cutoff times.

| Run | First GUI pass | Stop accepted | Reading at acceptance | Cooling shown |
|---|---:|---:|---|---:|
| 1 | 20 | 60 | Yes | 160 |
| 2 | 20 | 60 | Yes | 180 |
| 3 | 20 | 60 | Yes | 180 |

`west build -b native_sim` and `tools/controller_workflow_check.py`,
firmware `239ee46`, LVGL `85aa60d`. Client 14/14 once and operator 10/10
each run, zero skips. WSL `verify-out/stop-h07/` contains logs and
`binaries.sha256`. Linux CTest passed 14 portable cases. The two
Windows workflow suites failed their platform checks on Linux and
passed under MSVC Core Debug (16/16 total).

No Stop timing threshold added. The approximate 500 ms ordinary-operation
goal does not set a Stop deadline. Other loads, fault and state delivery
under contention, physical latency and engineering review remain open.
No change to the controller, fault response, heating or operator UI.
Next is WI-H11 wording and coverage reconciliation.

## 2026-12-14 · WI-H03 sensor warnings and degraded operation

HMI `feat/h03-sensor-status` on #50, tested code `51bc8e990e6bcdfea19be27d5f1ac36fb7734716`.
REQ-FUN-022, partial TEST-011. The dashboard maps current STATUS, the
Faults dialog uses the refreshed FAULT_LIST, and event history keeps the
reported consequence. Only fault 3 identifies a channel. Its number is
the raw wire source. Process faults 1 and 2 identify no individual probe.
Action text follows class, latch, acknowledgement and recovery state.
Stale entries cannot send fault commands, including a delayed tap. An
outdated empty list no longer claims there are no faults.

**Evidence, SIMULATION ONLY**

- Host CTest 14/14, Zephyr native_sim operator 21/21. Reproduced the missing
  mode label, stale command and stale empty list before fixing each.
- MSVC Debug UI lab CTest 18/18 per size. Checked `sensor-degraded` captures
  at 800x480, 800x640 and 1024x600. Stop stays visible with all four labels.
  `node tools/hmi_web_demo_workflows.cjs` and
  `node tools/hmi_web_demo_p1_smoke.cjs` passed. Browser W7 addresses the
  sensor row by channel even when another fault precedes it.
- `west build -b native_sim` and `tools/controller_workflow_check.py` with
  firmware main `239ee46` and LVGL `85aa60d`. Client 14/14 and operator
  10/10, zero skips. W7 checks the warning and no heat request during
  assistance, checks Pause again after sample return and requires a Resume
  tap to continue. Logs and hashes in WSL `verify-out/sensors-h03/`.

| Category | Review scope |
|---|---|
| Curing quality | The display reports the controller's measurement warning independently of mode. It makes no claim about treatment quality. |
| Equipment protection | A channel entry reports its wire source and class. A critical latch remains visible after acknowledgement. Recovery is a separate request. |
| Protective faults and operational inhibits | The controller retains all inhibits, Stop, recovery and restart checks. No change to sensor selection, interlocks or permissions. No degraded heating enabled. |

Wire 0.18 defines no restriction meanings or dedicated event action.
Unknown restrictions are flagged. The controller publishes Normal only.
Degraded mode and the critical channel example are scripted. Model policy,
qualified review, target checks and complete TEST-011 remain open.
Next is WI-H07 Stop responsiveness during history reads.

## 2026-12-14 · WI-H03 ramp and runtime readings

HMI `feat/h03-live-ramp` on #49. Tested code `a61e0e710b612e96d623bad2e9c1185f914fd09b`.
REQ-FUN-025/028, readings portion of TEST-013/016. The controller already
publishes the data in wire 0.18. Running shows the phase with the stage number,
current holdback time and signed deviation during holdback, or wait time
at target. The first row shows stage elapsed time, nominal time, delay,
process temperature and setpoint. Only CHAMBER_AIR gets the chamber label.
A second row shows run elapsed, nominal, accepted, used and hard limit.
Hold keeps its own credit and countdown. The screen does not extrapolate
timers or infer overrun from displayed seconds.

**Evidence, SIMULATION ONLY**

- Red before implementation. Missing model fields, native check 1301 and
  browser Ramping assertion. Linux host CTest 14/14 applicable, native_sim
  `tests/zephyr/operator` 21/21. The three Windows MSVC lab Debug presets
  each passed 18/18 with smoke and geometry. Checked `ramp-holdback` and
  `ramp-wait` captures and Chrome at 800x480, 800x640 and 1024x600.
- `node tools/hmi_web_demo_p1_smoke.cjs` and
  `node tools/hmi_web_demo_workflows.cjs` passed. A cooling playback tick
  could move the hot-start fixture off its scripted temperature. Freeze
  playback during that check. Lab and browser reports are scripted.
- Paired native_sim workflows with firmware main `239ee46` from the paired
  baseline, LVGL `85aa60d`. `tools/controller_workflow_check.py` passed
  client 14/14 and operator 10/10 with no skips. The second hot start
  enters a ramp (nominal and accepted 9200 s, hard limit 95600 s in this
  simulation). The workflow compares all five runtime labels with STATUS,
  then checks that elapsed time advances during Pause while runtime used
  stays fixed. WSL logs and binary hashes in `verify-out/ramp-h03/`.

**Review boundary** (firmware fault-management §8)

| Category | Scope |
|---|---|
| Curing quality | Ramp phase and delay are controller observations. Neither arrival nor run completion certifies curing. |
| Equipment protection | Fault 14 remains equipment-class. The controller flags overrun and ends the run at its boundary. The terminal view identifies that stop and omits the Start again shortcut. No override. |
| Protective faults and operational inhibits | Unchanged controller authority, Stop, acknowledgement, interlocks and recovery. No new threshold, wire value or controller timing rule. |

Qualified engineering review and physical verification remain open.
The live readings do not close every outcome, decision or fault-category
scenario in TEST-013/016. Next is degraded-mode presentation (REQ-FUN-022).

## 2026-12-14 · WI-H03 live program Hold, REQ-FUN-024 and TEST-012

HMI `feat/h03-live-hold` on #48. Tested source `4592fbd7261f61570c53495e20f43e5f7e8997fc`.
The wire already includes Hold progress. The client now carries it from each
STATUS through the dashboard to Running. Absence clears the old sample.
The five readings during a program Hold show stage time, credited time,
the phase-specific detail and the two temperatures. The detail is elapsed
qualification, remaining treatment or the controller condition. The title
keeps the stage number and identifies approach, waiting, qualification,
treatment, interruption, requalification or completion. Times use HH:MM:SS.

The controller owns treatment credit. The display never extrapolates it.
Below or above band during treatment or qualification suppresses the timer
immediately, even before a confirmed interruption (PROF-17). Pause keeps
credit visible. Only a current in-band Treating report during a running
program shows Hold left. No report means Hold unavailable. The web demo
and native lab use scripted reports for these checks. Ordinary playback
without a report does not invent these times.

**Host verification, SIMULATION ONLY**

- Red before implementation. Missing observation fields, native check 1201
  and browser approach assertion. Linux host CTest 14/14 applicable.
  `tests/zephyr/operator` on native_sim passed 21/21.
- Windows MSVC UI lab Debug and its 800x640 and 1024x600 presets passed
  18/18 each, including smoke and visual geometry. Checked captures at
  800x480, 800x640 and 1024x600. Used the main checkout's existing LVGL
  and SDL2 dependencies. `tools/build_strings.py --check`,
  `tools/build_theme.py --check` and `tools/check_theme_language.py` passed.
- `node tools/hmi_web_demo_p1_smoke.cjs` and
  `node tools/hmi_web_demo_workflows.cjs` passed. Checked reading width
  and control visibility in Chrome at the three review sizes.
- Firmware main `239ee46` from the paired baseline, LVGL `85aa60d`.
  `west build -b native_sim` and `tools/controller_workflow_check.py`
  passed client 14/14 and operator 10/10. No skips. Binary hashes and logs
  under WSL `~/work/furnace/verify-out/hold-h03/`. The paired case covers
  hot entry into Hold, Pause and Resume. At entry the controller reported
  qualifying in band, 0 s credited and 1800 s remaining. Full treatment and interruption
  transitions are scripted in component tests.

**Review boundary** (firmware fault-management §8)

| Category | Scope |
|---|---|
| Curing quality | Display only. Out-of-band credit and requalification follow the controller. Hold complete does not certify curing. |
| Equipment and protective faults | Faults and decisions retain priority. No change to sensor classification, heating authority, acknowledgement, Stop or recovery. |
| Operational inhibits | No change to Start or interlocks. A missing group cannot leave a live countdown. |

Qualified engineering review, production sensing and target integration
remain open. Next are live ramp readings (TEST-013) and runtime limits (TEST-016), followed
by degraded operation. No new threshold, timing policy or protocol decision.

## 2026-12-14 · WI-H07 Start and reconnect (TEST-011, partial)

Branch `test/h07-start-safeguards` on #47. Code `9fa48af85a3c9849a5ca05424420ca4b83c74554`.
REQ-FUN-018/019/021. A tap could cross a reconnect before dispatch and
a stale reading could leave Confirm enabled. The GUI records which connection
the operator saw. The client refuses old Start and Confirm requests and checks
the transaction, program, revision, stage and measurement before confirmation.
A lost measurement ends confirmation retries even if the next frame restores it.
An unanswered send may already have taken effect. Same-ID delivery on an
uninterrupted valid connection and Stop handling are unchanged. No wire change.

- `start_requires_current_intent` in the client tests exercises cooling, old taps,
  both restarts, reconnect, replacement and recovery with a new explicit tap.
  The dashboard tests and LVGL `start_checks` cover stale readings, unavailable
  data and a newer revision announced before its details. The web demo keeps
  the proposal disabled during link loss. Tests failed before the fixes.
- `ctest --test-dir "$o/host" -E 'tools.(desktop_ui|ui_lab_workflow)' --output-on-failure`
  passed 14/14 in WSL. The two Windows-specific suites failed on Linux and
  passed on Windows with `python -m unittest tools.tests.test_run_desktop_ui tools.tests.test_run_ui_lab`
  (16 tests). Zephyr `tests/zephyr/operator` passed 21/21 on native_sim.
  Windows `node tools/hmi_web_demo_p1_smoke.cjs` and
  `node tools/hmi_web_demo_workflows.cjs` passed.
- SIMULATION ONLY. Both workflow applications built from this code with
  `west build -b native_sim`. The first operator configure omitted LVGL.
  Adding `-DZEPHYR_EXTRA_MODULES=$HOME/work/hmi-deps/lvgl` at `85aa60d`
  resolved it. `tools/controller_workflow_check.py` against the previous
  clean firmware main `239ee46` executable passed client 14/14 and operator
  9/9 with zero skips. WSL `$o` is `~/work/furnace/verify-out/start-h07`.
  Logs and `binaries.sha256` are there. The restart tests use a scripted
  peer and the HMI restart recreates the client in memory.
- Next is live Hold under TEST-012. Full TEST-011 still needs degraded-mode
  evidence and confirmation of live proposal refresh timing. Qualified human
  review and physical link and restart checks remain open.

## 2026-12-14 · Paired host run (firmware WI-I01 and WI-H07)

**Fact.** Clean firmware main `239ee4608390d0ec2a9d6894939a876b3abddc6b`
and HMI main `ed8a7be315c7f6c3be5503855576b7eac2c4e05e` passed both host suites.
The `native_sim` client passed 14/14 in 16.970 seconds and the operator passed
9/9 in 62.540 seconds. No failures or skips. The latter includes W6b and
link loss with reconnection. The relay deliberately dropped 14,453 bytes.
The manifest check passed all eight files. Fresh builds used the same
controller executable in both runs. Hashes and clean input revisions matched
afterward. See firmware `docs/verification/WI-I01-2026-12-14-host-workflows.md`
at `b8f3cb5` for hashes and test names. Reproduction is in the developer
runbook under “Paired host workflows”.

**Correction.** The #44 and #46 reports below name firmware `2f6c9de`
(wire 0.17) for HMI clients on 0.18. That pairing would be refused at HELLO.
Preserve those results as historical reports with disputed binary identity.
Use the fresh run above for current evidence. The 0.18 codec source remains
pinned to `5c91613` under ADR-0009.

**Boundary.** SIMULATION ONLY. HMI-COVER-FAULT-LIST remains open. Next is
TEST-011 coverage of restart, reconnection and confirmation safeguards.
No runtime, UI or protocol change, physical link claim or interface freeze.

**Fact (2026-12-03, furnace WI-H07: a recurring quality fault under a Continue's cover, draft):** the operator workflows gain `test_4b_quality_recurrence_under_cover` (W6b): a LAG Continued, then three repeats released by the cover without a decision and counted in `STATUS`, the Faults dialog's cover count, and the repeat after the budget asking again (the link simulation's fixture budget of 3). It runs before the protective trip of test_7, which stays latched for the rest of the suite. Against firmware `link_pty` at main `2f6c9de`: operator 9/9. Twister native_sim 46/46.
- **Finding (HMI-COVER-FAULT-LIST, undecided):** a clear or repeat under a cover is no fault event, so the client's fault list is not refreshed: the Faults dialog shows the covered fault active after it cleared until the next event. The workflow therefore waits a fixed 8 s for the lag to clear instead of reading the fault list.
- **Web demo:** no cover budget is simulated; recorded as a parity gap in `hmi_web_demo_workflows.cjs` (as W8).
- **Not test-first:** the workflow tests behavior that already existed; it was not run red.

**Fact (2026-12-03, furnace WI-H11 coverage audit, draft):** [RELEASE_COVERAGE_AUDIT.md](../06-testing/RELEASE_COVERAGE_AUDIT.md) reviews 137 rows (requirements, protocol requirements, backlog rows, workflows) at `b24d87d`: 48 covered, 67 partial, 16 missing, 2 document only, 4 deferred. Main gaps: no live Hold presentation (REQ-FUN-024, contrary to the WI-H03 notes), live run readings and degraded mode not presented, Start safeguards untested; decisions needed on COOL in the editor, run reuse, the service period, Light and HMI health supervision. TRACEABILITY.md has stale cells (listed). An agent did the sweep; the main citations were checked by hand. No code change.

**Fact (2026-12-03, furnace WI-A06 editing helpers, slice 3, draft):** a stored program's Heating durations and graph come from the controller's check when it opens (owner 2026-12-03, HMI-A06-STORED-PREVIEW: check on opening). From `main`; no wire change.
- **Screens:** Program detail and Program stages hand the stored program shown to the check, as the editors do (`stored_program_shown`). A stored Heating stage shows the plan of the answer, "…" until it comes; the detail graph says "Checking with the controller…" (or unanswered, refused) until then. An identical draft already answered is not checked again; new limits or a new planning reference check it again. Hold durations stay the operator's.
- **Removed:** the Zephyr app's ramp-minutes math in `operator_library.c`; it now gives no Heating minutes. The labs' stored Heating minutes are no longer shown (the first Epoxy stage reads the plan's 57 min, not 50). This was the last copied duration math in the HMI.
- **Web demo (SIMULATION ONLY):** the same (`storedProgramShown`, `plannedProgram`); the answer is kept, never written into the stored program.
- **Checks:** operator content checks 1090 to 1100 (`stored_preview_checks`), written first (failed first at 1092). The Zephyr operator suite's library test now expects no derived Heating minutes. The web smoke test checks the detail page's waiting text, the graph after the answer and the planned durations; run against the unchanged demo it failed (50 min shown).
- **Results:** GCC `host-debug` 19/19; MSVC core 16/16, desktop 19/19, UI lab 18/18; web smoke passes; Twister native_sim: 46/46 test cases; end to end against firmware `link_pty` at main `2f6c9de`: client 14/14, operator 8/8.

**Fact (2026-12-03, Device log texts for the controller's robustness records, furnace WI-J12-c, draft, stacked on #42):** no wire change; the codec stays synced to firmware `5c91613`.
- **Device log (both presentations; the web demo takes the regenerated strings, its simulated log has no such records):** event 3 "<source>: <n> more changes" (sensor channel, operator display link, sensing, measurement, saving a class, a fault by its title), event 34 "Saving <class> failed" / "Saving <class> works again" (nine classes), event 35 "<n> entries of the <log> lost". Texts are the agent's default (ADR-0020).
- **Checks:** operator diagnostics checks 926 to 928, written first (failed first: did not build).
- **Results:** see the PR.

**Fact (2026-12-03, wire 0.18 amendment: seven recording streams, furnace WI-J12-b, draft, stacked on #41):** the codec is synced to firmware `5c91613` (PR #97): `DIAG_CONFIG` carries up to 8 streams and `RECORDING_CHANGE` names streams 0 to 7.
- **Model:** `FURNACE_HMI_CONTROLLER_RECORDING_STREAMS` 8; stream numbers 3 to 7 named (Sensor temperatures, Heater and fan outputs, Run progress, Link statistics, Runtime statistics).
- **Settings > Recording (both presentations):** two streams per page, the event log's row below them with the pager beside it; the tab opens on its first page. A paging choice of the agent (ADR-0020), open to the owner.
- **Labs and web demo (SIMULATION ONLY):** the simulated controller offers the seven streams (trace, temperatures and outputs adjustable; health, progress, link and runtime engineering-only, the last two off).
- **Checks:** operator recording checks 1222 and 1223 (pages, the next page's streams); the web smoke test checks the pager, the second page and the last.
- **Results:** GCC `host-debug` 19/19; MSVC core 16/16, desktop 19/19, UI lab 18/18; web smoke passes; Twister native_sim suites pass and qemu_x86 (Windows) builds; end to end against firmware `link_pty` at `5c91613`: client 14/14 (test_h now expects the seven streams), operator 8/8.

**Fact (2026-12-03, wire 0.18 health subsystems, furnace WI-J12-a, draft):** the codec is synced to firmware `8a6cee3` (PR #96): `HEALTH` carries up to 16 subsystems, and a 0.17 controller is refused at `HELLO`.
- **Model and client:** `FURNACE_HMI_CONTROLLER_HEALTH_SUBSYSTEMS` 16; a 14-subsystem report is kept whole (client test "health").
- **Health dashboard (both presentations):**
  - Sensors gains "Sensor channels" (`SENSORS` 11). The card stays the measurement unless the channels are worse; then it names them.
  - A sixth card, **Outputs**, shows "Heater outputs" (`ACTUATOR` 12) and "Fan" (`FAN` 13): commanded values, failures, contactor closes, "no feedback". The placement is the agent's default (ADR-0020), open to the owner.
  - Runtime's "Reset cause" fact becomes "Watchdog and reset" (`WATCHDOG` 14).
- **Labs and web demo (SIMULATION ONLY):** fourteen subsystems as the controller gives them, protocol 0.18. The sensor channels follow a sensor fault; outputs, fan and watchdog are UNKNOWN.
- **Checks:** operator health checks 1132 to 1137 (watchdog, Outputs card and section, sensor channels, a trip under a qualified measurement); the client tests and the web smoke test updated for 0.18. Written with the change, not run red first.
- **Results:**
  - GCC `host-debug` 19/19; MSVC core 16/16, desktop 19/19, UI lab 18/18; web smoke passes.
  - Twister native_sim: controller link, operator content, availability and wire conformance pass; the workflow suites build. qemu_x86 (Windows): four configurations build (not run, as before).
  - End to end against firmware `link_pty` at `8a6cee3`: client suite 14/14, operator suite 8/8.
  - Codebase index regenerated; `sync_controller_wire.py --against` the firmware checkout passes.

**Fact (2026-12-02, end-to-end workflows for furnace WI-E13):** the client and operator workflows follow the controller's measurement-loss pause (furnace SENS-10, WI-E13, firmware #80). Before this, the full client suite failed from test_b on and operator W5 failed against the firmware stack.
- **Client `test_b_sensor_fault_and_recovery`:**
  - A lost sensor pauses the Manual session: no heating requested, nothing latched, the assistance time counting.
  - Resume is refused (`RESUME_BLOCKED`) while the measurement is lost, and accepted once it is qualified again.
- **Operator W5 (`test_5_sensor_fault`):**
  - Manual shows the session paused with the assistance countdown.
  - After the measurement returns, the operator closes "Not accepted" and taps Resume again until it is accepted; the countdown is then hidden.
- **Not covered here:** the latch when the 5 min assistance time runs out is covered by the firmware's host tests.
- **Client `test_i_run_records` renamed `test_cd_run_records`:** Ztest runs the tests by name, and it starts a session, which test_d's protective-trip latch refuses for the rest of the controller session.
- **Results:**
  - Against firmware `link_pty` from #95 (8523867): client suite 14/14 and operator suite 8/8.
  - Twister: the operator, controller link and workflow suites build and pass.
- **Noted:** during a measurement-loss pause the controller reports `heating_inhibited` false and no inhibit fault IDs; no heating is requested.

**Fact (2026-12-02, furnace WI-A06 editing helpers, slice 2 of 2, draft):** the editors show the controller's check of the draft instead of computing it (owner decisions 2026-12-02). Stacked on slice 1 (#38).
- **Editors:** the program editor and the stage dialog hand the draft they draw to the check whenever it changes (`program_check_refresh` in `rebuild_page`). The first error, the curing estimate ("Curing estimate: 1 h 37 min.", or longer than recommended) and the Heating durations come from the newest answer. Heating durations are the plan's (`…` until one came). Hold durations stay the operator's. The field ranges from `CAPABILITIES` stay for the keypads and steppers.
- **States:** while the newest draft is not yet answered the editors say "Checking with the controller…"; unanswered and refused say so. Editing goes on and Save stays offered (HMI-A06-SAVE-WHILE-CHECKING); Save is refused only for the newest answer's error. An older draft's answer is not shown as current.
- **Rate fill:** a typed Heating duration (keypad, or +/- from the planned one) asks the controller for its rate. An exact rate is applied. Of the two nearest, the one closer to the typed duration is applied, with the note "No rate gives exactly 60 min: 1.6 °C/min gives 61 min." When both are equally close, the slower is applied (HMI-A06-FILL-TIE, recommended). No rise and no rate within the limits are said.
- **Removed:** `curing_estimate_seconds`, `stage_rules_problem`, `stage_rules_text`, `editor_estimate_seconds`, `update_heating_relationship`, the reflow of Heating durations and the stage starts it kept. The labs' save acknowledgement uses the answer's estimate and recommended flag.
- **Hosts:** the labs answer at once (`program_checker` in the content, the simulated controller; SIMULATION ONLY). The Zephyr GUI host hands the newest draft to the link and gives the screens its check, current only once the link reports that draft's number. A blank name is the editor's own error and is sent empty, so the stages are still checked (HMI-A06-NAME-CHECK).
- **Not changed:** a stored program's durations and graph (Programs detail, Start) still come from the Zephyr app's `operator_library.c` and the labs' fixture minutes (HMI-A06-STORED-PREVIEW; slice 3 once decided). The labs' first Epoxy stage now reads 57 min in the editor (the plan from 23.0 °C), while its stored card says 50.
- **Web demo (SIMULATION ONLY):** the same, from `requestProgramCheck`'s newest answer; `curingEstimateSeconds`, `stageRuleProblem`, `stageRuleText`, `reflowStages` and the rate/duration math in `changeStage` are removed.
- **Checks, test-first:** `program_check_checks` in the operator content checks failed before the change. It covers: pending, unanswered and refused; an older draft's answer; the planned duration; the closer rate; the equally close rates; and a rate set after a typed duration. The web smoke test checks the removal, the estimate, the planned duration, the fill and an older answer. Six mutants of the screens' check handling were all killed. The labs' workflows run with the simulated checker.
- **Results:**
  - GCC `host-debug` 19/19.
  - MSVC core 16/16, desktop 19/19, UI lab 18/18.
  - Web smoke and workflows W1 to W11 pass.
  - Zephyr operator, controller link and the workflow suites build and pass under Twister.
  - Against firmware `link_pty` from #95: test_k, test_f, test_aa and test_i pass alone; operator W1 (edit and save) passes.
  - The full client suite (test_b onwards) and operator W5 still fail as before (WI-E13).
- **Review (AI, read-only):** no high-severity defect. Fixed:
  - **D1:** a fill not yet answered was kept through later rate, target, kind or stage-order edits and could overwrite the operator's rate. A test reproduced it first.
  - **D2:** a late answer could write durations after a stored program's dialog was discarded.
  - **D3:** a Save with the fill unanswered kept the typed minutes as the planned ones; the duration is now unknown until planned.
  - **D4:** the fill note stayed when another stage was selected.
  - D2 to D4 have no dedicated test.
- **Noted, unchanged:** Heating to Hold keeps the shown minutes as the Hold's duration, as before.

**Fact (2026-12-02, furnace WI-A06 editing helpers, slice 1 of 2, draft):** the controller's check of an unsaved program draft reaches the HMI's client, and the labs and the web demo answer it as the controller does (owner decisions 2026-12-02, furnace prompts/53; furnace draft #95). Stacked on WI-F08 (#37). The screens do not use it yet: slice 2 moves the editor's errors, estimate, graph and the stage dialog's rate fill onto it and removes the copied rules and duration math.
- **Codec:** synced at furnace 8523867 (`PROGRAM_CHECK` 0x0055, `PROGRAM_CHECK_RESULT` 0x8055, groups `plan_point` and `rate_option`); `--against` passes.
- **Client:** `furnace_hmi_controller_client_check_program` numbers each draft; one check is in flight, as the controller holds one, and only the newest draft waits for it. The state is PENDING, ANSWERED, UNANSWERED (no answer in 3 s: sent again) or REFUSED (`NOT_CONFIGURED`, or an older controller's `UNSUPPORTED_MESSAGE`). `QUEUE_FULL` waits 0.5 s; a session refusal waits for the reopened session. An older draft's answer is kept and marked by its number, so the editor can show it as stale. A new controller session drops the answer and checks the newest draft again. The client sends the controller's stage layout: a Heating stage without a duration, a Hold without target and rate. Shared types: `furnace_hmi/program_check_model.h` (with the controller's reason and field codes).
- **Zephyr app:** the link takes the newest draft from the GUI and publishes the check with the number of the draft it belongs to.
- **Labs and web demo (SIMULATION ONLY):** `simulated_program_check.c` and the web demo's `answerProgramCheck` answer with the controller's validation order, name rules, duration assessment, plan and rate fill (furnace core/program at 8523867). `requestProgramCheck` answers after 120 ms with the check's number.
- **Checks, test-first:** seven client scenarios (answered, newest draft wins, unanswered and sent again, `QUEUE_FULL`, refused, waits for a current link, new session) failed 30 checks against a stub and pass, four more came from the review; `host.simulated_program_check` takes the firmware's own cases (fixture profile A) and failed 50 checks against a stub; the web smoke test runs the same cases; `test_k_program_check` checks plan, estimate, fill and the first error against firmware `link_pty` built from #95.
- **Review (AI, read-only), fixed test-first:** no escalation, nothing that could send anything but a read-only check. Four scenarios failed before the fixes:
  - A draft the wire refuses (a stage kind other than Heating or Hold, a name that is not strict UTF-8) was marked in flight without being sent, then UNANSWERED forever. It is now REFUSED as unsendable (`FURNACE_HMI_PROGRAM_CHECK_UNSENDABLE`) and nothing is sent.
  - A session or duplicate refusal made the client send the check again at every poll, or ended it as REFUSED. It is now a wait of 3 s. Only `MALFORMED`, `UNSUPPORTED_MESSAGE` and `NOT_CONFIGURED` refuse.
  - A controller that kept answering `QUEUE_FULL` left the check PENDING. The 3 s now count from the newest draft's first sending.
  - Added: an older draft refused while a newer one waits, and the advisory above the maximum in the simulation.
  - Not covered by a test: link loss while a check is in flight, and several drafts handed quickly through the Zephyr link.
- **Questions recorded for later** ([backlog](CONTROLLER_INTEGRATION_BACKLOG.md)): HMI-A06-CHECK-TIMING, HMI-A06-FILL-TIE (needed for slice 2), HMI-A06-STORED-PREVIEW, HMI-A06-NAME-CHECK.

**Fact (2026-12-01, furnace WI-F08 recovery rules, draft; merged only after the furnace safety review):** the controller's per-fault recovery rules (furnace FAULT-14, owner 2026-12-01) reach the screens. Stacked on WI-H13-c2 (#36). No codec change: the wire 0.17 amendment adds values only.
- **Fault entries:** `recovery` 7 (`SERVICE_REQUEST`) maps to `FURNACE_HMI_FAULT_RECOVERY_SERVICE`. Such an entry says "Recovery needs a service technician." and offers no Recover, because no client has the service path.
- **Replies:** recovery reply 9 (`SERVICE_REQUIRED`) and 10 (`OBSERVATION_PENDING`) have their own texts in the Faults dialog. 10 is a wait ("Keep the furnace idle and steady for its observation time, then try again."), not a failure.
- **Labs and web demo:** the web demo renders a service-only entry the same way. The simulated controllers never produce one: the controller gives every fault the `OPERATOR` rule until the safety review chooses others.
- **Checks:** client "fault entries" (code 7); `fault_commands` 315-319 (service note, no Recover; replies 10 and 9); web smoke (service-only entry).

**Fact (2026-12-01, furnace WI-H13-c2 health dashboard, draft):** Device > Health is now the dashboard the owner chose on 2026-12-01 (ADR-0020): sections for sensors, runtime, communication, storage and recording, and maintenance, each opening its details. Stacked on WI-H13-c1 (#35).
- **Dashboard:** the overall state and the fault counts, then one card per section.
  - Runtime, Communication and Storage & recording each show their worst part, ranked FAULT, WARNING, UNKNOWN, OK as the controller ranks its overall state, and name it ("+n more" when others share it).
  - Sensors shows the controller's `measurement_state` (QUALIFIED OK; UNQUALIFIED and STALE warning; INVALID and QUALIFICATION_FAILED fault; startup qualification and not known unknown), the measured temperature only when qualified, and the current measurement faults (1, 2 and 3), "not known" from a partial or outdated fault list.
  - Maintenance shows the service hours and the controller starts. No state: the controller reports no service interval yet.
- **Sections:** a tap opens a section's parts with their details, decoded as the controller interface defines them: skipped periods, thread liveness and stack margin, the configuration, settings and installation states, the storage flags, records lost, the link's four error counts. Back returns.
  - A subsystem the controller did not report is "Not reported" and UNKNOWN, never OK.
  - Communication shows the controller's view of the link apart from this display's own connection, protocol and link errors (not merged, ADR-0020).
  - Storage & recording shows the fault record store and the recording streams; opening it reads the recording settings if they were not read.
  - Stale health keeps its words without colours; in a section "Last reported, not current." ends the toolbar's row, so Runtime's eight rows still fit 800 x 480.
- **Review (AI, read-only), fixed test-first:** the controller's `warning_active` was not read, so Sensors could show a qualified measurement as OK while the controller's measurement warning stayed active (it outlasts qualification until recovery, also after a restart). Sensors now shows "Warning active" and is never OK under it. Also: Sensors is redrawn on each status that changes the temperature or the fault list, not only per health report; FAULT-level storage flags are named first and the flag texts are shorter, so they fit 800 px; the web demo now matches the C code for the link counters and an unknown store code.
- **Client:** STATUS's `storage`, `log_persistent` and `warning_active` reach the observation; `furnace_hmi_controller_conditions` gives the dashboard the measurement, storage and store readiness (only from a STATUS of this session), this display's link and the controller's protocol version.
- **Also fixed:**
  - A tap on a card's label row now reaches the card: LVGL makes a plain container clickable, so the row took the tap.
  - The Device toolbar's Back is 95 px, as Run history's, so its arrow and label are not clipped.
  - A `strcpy` in the WI-H13-b2 checks broke the MSVC desktop build (warnings are errors); it is `snprintf`.
- **Labs and web demo:** simulated thread and configuration details as the controller gives them, a qualified measurement (invalid after a sensor fault), storage OK, protocol 0.17.
- **Checks:**
  - The client scenarios "handshake to current" (storage, logs) and "health conditions".
  - `furnace_hmi_operator_health_check` (1100-1131) on the desktop and in Zephyr.
  - Web smoke dashboard and section assertions.
  - UI lab captures `device-health`, `device-health-<section>` and `device-health-runtime-stale` at three sizes.
  - Client workflow `test_e_device_log_and_health` checks the conditions against firmware `link_pty`.
- **Open:** per-sensor diagnostics and a service interval are not on the wire; health thresholds and the meaning of an unknown subsystem stay the controller's (DIAG-09); export (SD-25).

**Fact (2026-12-01, furnace WI-H13-c1 Device log filters, Summary and fault details, draft):** the owner chose on 2026-12-01 (ADR-0020): a Filters dialog beside the group tabs, a List/Summary toggle, and fault details that say whether the fault is current. Stacked on WI-H13-b2 (#34).
- **Client:** `furnace_hmi_controller_client_read_history_filtered` asks the controller with severity, controller start and a monotonic range (`EVENT_HISTORY_REQUEST` fields since 0.15.0). A filtered read searches the newest 480 entries of each log (provisional) and keeps the newest matches. A different filter asked during a read is read after it. A range without a start is not asked. The fault list now carries each entry's `occurrences`.
- **Screens:**
  - The Device log footer has Filters, Summary and Refresh.
  - Filters sets severity, controller start (all, this start, earlier starts read), run (the newest runs read; a run lasts until the next run of its start begins) and period (24 h, 7 days, 30 days on the controller's clock; undated entries left out and said).
  - The filters in use are named above the list with Clear.
  - The screens judge every filter on what they show, so the list matches while a read runs and in the labs.
  - Summary lists each event once (same event and subject: a run's event code, a fault's ID, source and transition) with its count. A tap gives first, last and highest severity, and Show entries lists them.
  - A fault entry's details give source, class, consequence, the recorded value and whether the fault is active, latched, listed or no longer current, with the controller's occurrence count.
  - The fault transitions 10 and 11 (WI-F03 cover) are named.
- **Labs and web demo:** the simulated history now has two controller starts and a controller fault entry for each simulated alarm.
- **Checks:**
  - Five client scenarios: filtered read, bounded span, filter change while reading, start and range, filter before the session.
  - `furnace_hmi_operator_log_filters_check` (1400-1432) on the desktop and in Zephyr.
  - Web smoke Filters, Summary and fault-detail assertions.
  - UI lab captures `device-log-filters`, `device-log-filtered` and `device-log-summary`.
  - Client workflow `test_j_filtered_history` against firmware `link_pty`.
- **Open:** the health dashboard (WI-H13-c2); export (SD-25); the filter span and the per-log window are provisional (furnace SD-22, PCB-25).

**Fact (2026-11-30, furnace WI-H13-b2 Programs > Run history, draft):** the controller's stored run records are viewed under Programs, placed there by the owner on 2026-11-30 (ADR-0020). Stacked on WI-H13-b1 (#33).
- **Screens:** Programs > Run history lists the runs, newest first, with start, name, outcome and duration. A run opens by its sequence, with two views:
  - **Trace:** the trace chart and the run's facts;
  - **Stages:** each stage's result, duration and largest deviation.

  Each state is said in words: reading, not stored, unavailable, failed, empty. The web demo and the labs match.
- **Zephyr app:** the link lists and opens records on request and publishes them in their own mailbox.
- **Checks:**
  - `furnace_hmi_operator_run_history_check`, on the desktop and in Zephyr, in both forms.
  - Web smoke Run history assertions; the web workflows W1 to W11 pass.
  - Client workflow `test_i_run_records`: a Manual session's record is listed and opened against the simulated controller.
  - UI lab captures `run-history-list`, `run-record-trace` and `run-record-stages`.
- **Open:** the record count and trace size (SD-24); the log filters and the health dashboard (WI-H13-c); export (SD-25).

**Fact (2026-11-30, furnace WI-H13-b1 Settings > Recording, draft):** the controller's recording settings have their own Settings tab, placed there by the owner on 2026-11-30 (ADR-0020). Stacked on WI-H13-a (#32).
- **Screens:** opening the tab reads the settings. Each stream shows its interval and bounds; an operator-adjustable stream has an interval keypad (whole seconds) and on/off, both sent as `RECORDING_CHANGE`, with the answer shown. An engineering-only stream is shown only, and the event log is always on. The web demo and the labs match.
- **Zephyr app:** the link thread reads the settings on request and publishes them with the diagnostics. The GUI redraws the tab only when they change.
- **Checks:**
  - `furnace_hmi_operator_recording_check`, run on the desktop and in Zephyr, covers both the controller form and the lab form.
  - The web smoke test has Recording assertions.
  - Client workflow `test_h_recording_settings` runs against the simulated controller. It marks no stream adjustable, so the change is answered `ENGINEERING_ONLY`.
  - The UI lab captures `settings-recording` with the fullest rail.
- **Open:**
  - The defaults and bounds (SD-23).
  - Run history (WI-H13-b2), then the log filters and the health dashboard.

**Fact (2026-11-30, WI-H10 Cyrillic program names, draft):** Cyrillic is drawn (Tektur fallback of
the HMI font, cap-height matched) and can be typed (Bulgarian BDS keyboard layout behind a build
configuration, off by default), by the owner's decisions of 2026-11-30 (ADR-0012 addendum, Phase
21 plan "WI-H10"). Stacked on the wire 0.17 sync.
- **Cost:** 278,880 bytes of read-only data for the 24 Tektur fonts, over the 150 KB report
  threshold: the owner decides which sizes keep a fallback (plan lists the numeric-only sizes).
- **Toggle:** `CONFIG_FURNACE_HMI_CYRILLIC_KEYBOARD` (Kconfig, CMake option, web constant); the
  developer runbook has the table.
- **Open:** the flash decision; a native Bulgarian operator's review of the layout; the Zephyr
  build with the symbol on and the panel rendering (not run here).

**Fact (2026-11-30, wire 0.17 presentation, draft):** the pause countdown (WI-E15) and the cover
counts (WI-F03), by the owner's decisions of 2026-11-30, on the codec synced to wire 0.17
(firmware PR #86). Details in the Phase 21 plan ("Wire 0.17 sync").
- **Screens:** a paused run counting a measurement-loss assistance time shows "Measurement lost -
  the run ends in m:ss unless the measurement returns" on Running and Manual; the Faults dialog
  and a finished run show what a Continue covered. Texts are catalogue strings.
- **Labs and demo:** scenarios `measurement-lost` and `covered` in the UI lab and the web demo.
- **Open:** the human reviews; the controller's rules for Resume and for the end at zero are the
  firmware's, simulated only here.

**Fact (2026-11-24, Phase 21 M21-8, draft):** the M3 operator workflows run through the HMI's own
screens against the controller (owner 2026-11-24: through the screens; the web demo runs the same
scenarios; recurrence summaries are an M3 gap). Stacked on M21-7e-2; the controller is furnace 7e-1
(draft PR #68). Details in the Phase 21 plan ("M21-8").
- **Delivered:** `tests/zephyr/operator_workflows` (W1 to W11 in 8 tests: taps on the shared
  screens, the application's GUI pass `gui_host.c`, its link, the controller's `link_pty`); the
  runner's relay for link loss; `tools/hmi_web_demo_workflows.cjs`.
- **Demo fixed to match the screens:** "Program saved" after a save, and Add stage's target.
  Seven parity gaps recorded in the plan.
- **Evidence:** the screen and client-level suites, web, host, desktop, UI lab and Twister checks,
  and mutation probes; counts in the plan and the pull request.
- **Open:** the human reviews; M3's other criteria (interface 1.0, WI-F03 after SD-04, merges).

**Fact (2026-11-24, Phase 21 M21-7e-2, draft):** the controller's clock on the HMI (owner
2026-11-20: the controller keeps the time in UTC; the HMI shows it and sets it when the operator
asks). Stacked on M21-7d-2; needs furnace 7e-1 (draft PR #68). Details in the Phase 21 plan
("M21-7e").
- **Codec** synced to furnace `fb1fb79`; **client** keeps the clock from `STATUS` and
  `CLOCK_RESULT` and sends `CLOCK_SET`; **screens**: Settings > Date & time in UTC, "Not set",
  Set date & time with the controller's answer; the labs and the web demo show UTC.
- **Evidence:** host, desktop, UI lab and web checks, Zephyr Twister, and the operator workflows
  against 7e-1's `link_pty` (with `test_g_controller_clock`). Counts in the pull request.
- **Reviews:** three AI reviews in the HMI roles, not the required human reviews; fixed test-first
  (the time on a lost link, a 49.7-day jump race, the redraw scope, an unanswered set, the
  placeholder date, zero and negative dates, the web demo's UTC).
- **Open:** a hardware clock (furnace HW-BLOCK-013); time zones (UTC by the owner's choice); the
  labs' clock is simulated and accepts every set.

**Fact (2026-11-20, Phase 21 M21-7d-2, draft):** the labs' Start and save dialogs are the
controller's. Stacked on M21-7d-1; choices and gaps in the Phase 21 plan ("M21-7d-2 done").
- **Simulated controller (UI lab and web demo, SIMULATION ONLY):** a Start is answered by the
  controller's rules: start stage at the measured temperature, estimate, advisory duration,
  maximum; a proposal or a refusal with the controller's reason; Confirm runs from the proposed
  stage; the save asks to acknowledge an estimate above the labs' 12 h advisory duration.
- **Screens:** Start, Start again, Confirm and Cancel use the controller's command path in the labs
  too; the save acknowledgement is one dialog for both; the screens' limits carry the advisory
  duration.
- **Evidence:** host GCC, MSVC core, desktop and UI lab (with the hot-start, refusal and
  acknowledgement steps and a `start-proposal` capture), Zephyr Twister, the operator workflows
  against firmware `link_pty`, the web smoke test. Counts in the pull request.
- **Reviews:** three AI reviews in the HMI roles, not the required human reviews; fixed test-first
  (a Start again bug after a refused Start, the simulator's reasons, BUSY and Confirm-time
  evaluation, the withdrawal reason and the accepted duration on both paths).
- **Open:** the labs evaluate an open proposal only at Confirm; M21-7e (the controller's clock) next,
  starting with the furnace plan (owner answers 2026-11-20 recorded in the plan).
- **Next:** M21-7e.

**Fact (2026-11-20, Phase 21 M21-7d-1, draft):** the editors, Manual and Settings take the
controller's program limits and its planning reference (owner 2026-11-20: the limits must be the
furnace's; the assumed start temperature is the operator's setting). Stacked on M21-7c; design,
choices and gaps in the Phase 21 plan ("M21-7d").
- **Client:** every `CAPABILITIES` limit kept per session (0 unconfigured); the reference from the
  snapshot's `SETTINGS`, read again when missing or after an unresolved change; `SETTING_CHANGE`
  as a command with the value in effect from its result.
- **Screens, both presentations:** targets, rates, stages, Hold and the curing estimate by the
  controller's rules and limits; ramps from the reference; nothing edited and Manual not started
  without the limits; Settings > Programs shows the assumed start temperature, its range and the
  controller's answer to a change; information dialogs close with Close; one stage reads 1 stage.
- **Evidence:** host GCC, MSVC core, desktop and UI lab, Zephyr Twister, the operator workflows
  against firmware #66's `link_pty` (9 of 9, with `test_f_limits_and_planning_reference`), the web
  smoke test, and the Zephyr GUI against the simulated controller by hand (Settings > Programs
  showed 23.0 °C and 5.0–40.0 °C; a change to 25.0 °C was applied by the controller). Counts in
  the pull request.
- **Reviews:** three AI reviews in the HMI roles, not the required human reviews; fixed test-first.
- **Open:** M21-7d-2 (the labs' Start and save dialogs); M21-7e (the controller's clock, firmware
  and HMI) waits for the owner's approval of its proposal.
- **Next:** M21-7d-2 (in draft above).

**Fact (2026-11-20, Phase 21 M21-7c, draft):** the Device log and a new Health category show the
controller's history and health (furnace WI-H12, ADR-0020). Stacked on M21-7b; design, owner
answers and questions in the Phase 21 plan ("M21-7c, the Device log and health"), where M21-7d
(the controller's limits and the planning reference, owner 2026-11-20) is added.
- **Client:** health every 5 s while current; the three logs read on request, newest 40 entries
  each, merged into one window complete in every log; BUSY, lost, stale and repeated pages,
  unanswered, failed and unavailable logs, link loss and a new session handled.
- **Screens, both presentations:** every controller event in the operator's words (an unknown one
  by number and severity); grouped by day, or by controller start without a clock; filters,
  Refresh, details, and notes for what a read lacked. Health: overall, counts, uptime, starts,
  reset cause, service hours and ten subsystems; unknown never healthy, stale drawn neutral. The
  labs map their simulated events to what a controller records; the old log renderer is removed.
- **Evidence (e4bc8a3):**
  - host GCC 18 of 18, MSVC core 15 of 15, MSVC desktop 18 of 18, UI lab 17 of 17 with all
    capture geometry checks (new captures `device-log`, `device-health`);
  - Zephyr Twister on native_sim, 30 of 30 test cases;
  - the operator workflows against firmware #66's `link_pty`, 8 of 8, including
    `test_e_device_log_and_health` (health current, 60 entries in three logs);
  - the web demo smoke test;
  - the Zephyr GUI against the simulated controller, by hand (WSLg): Health and the Device log,
    then Refresh after the controller wrote its general log;
  - 40 mutation probes in a detached worktree: 37 killed, one did not compile, one removed code,
    one survives (a defensive `scanned_to` check also bounded by the page limit).
- **Reviews:** three AI reviews in the HMI roles, not the required human reviews; fixed
  test-first (see the plan).
- **Open:** owner questions (faulted runs under Programs; UTC or local wall time; an adjusted
  clock); runs named by ID (CTRL-EVENT-NAMES); no time, run or severity filters, export or
  recording schedules.
- **Next:** M21-7d, the controller's limits and the planning reference (in draft above).

**Fact (2026-11-20, Phase 21 M21-7b, draft):** the operator screens use the controller's program
library on Zephyr: listing, saves, deletes and the program Start with the controller's proposal.
Stacked on M21-7a; design and owner answers in the Phase 21 plan ("M21-7b, the screens").
- **Library:** replaced whenever the controller's changes; loading, unavailable, too large and
  updating said as such; damaged programs listed, never opened; a program the editors cannot show
  exactly is startable, never edited; the controller's planning estimate is the duration shown.
  18 stages (nine to a stage page) in the screens, the simulator and the web demo.
- **Saves and deletes:** the editor holds the program it was made from and saves with its base
  revision; the controller's answer decides (invalid with its first error, acknowledgement of a
  long program, unresolved). Settings > Delete programs deletes the programs it named, by ID.
- **Start:** by ID and revision; a proposal panel with every skipped stage, the estimate, a
  duration to accept and the warnings, only confirmed or cancelled; a transaction without a
  proposal on this display is pointed out with Cancel and Keep (owner question 2026-11-19, as
  recommended); the HMI never cancels by itself.
- **Names:** 31 characters in up to 124 bytes throughout.
- **Link:** the receive interrupt fills a 4 KB ring; lost bytes are traced (`rx_lost`).
- **Evidence:**
  - host GCC 18 of 18, MSVC core 15 of 15, MSVC desktop 18 of 18, UI lab 17 of 17 with all
    capture geometry checks;
  - Zephyr Twister on native_sim, 28 of 28 test cases;
  - the operator workflows against firmware #66's `link_pty`, 7 of 7;
  - the web demo smoke test;
  - the Zephyr GUI against the simulated controller, by hand (WSLg): the three programs listed,
    Start, Stop, Start again, a new program saved and deleted, 0 bytes lost;
  - 41 mutation probes in a detached worktree: 38 killed; two showed redundant code (removed),
    and one (the skipped-stage buffer's size) cannot fail with the English strings.
- **Reviews:** three AI reviews in the HMI roles (embedded-reviewer, software-critic,
  error-auditor), not the required human reviews. Fixed test-first: the editor followed the live
  library (a save could overwrite another display's revision), Delete programs chose by place,
  an inexact program was editable from its stages, Confirm and Cancel did not check what was
  drawn, favourites were lost while the library was unavailable, durations came from an assumed
  25 C start, and smaller points.
- **Open:** the labs answer every Start and change at once (no proposal view); no Cyrillic glyphs
  (ADR-0012); the editors' bounds are not the controller's limits; on native_sim a write to a
  closed serial peer ends the HMI (driver behaviour; the demo's relay holds the HMI's end).
- **Next:** M21-7c, the Device log and health (done in draft, above).

**Fact (2026-11-19, Phase 21 M21-7a, draft):** the controller client mirrors the controller's
program library and sends saves, deletes and the program Start transaction. No screen changes
(M21-7b); health and history are M21-7c.
- **Library copy:**
  - The client lists the library whenever the controller's revision is newer than the copy, after
    every new controller session and after a change's result.
  - It reads every program that is not damaged, and shows only a complete listing at one revision.
  - The states are unknown, current (also empty), unavailable and too large (more than 12).
  - The Zephyr link thread publishes the copy through a mailbox of its own.
- **Commands:**
  - Save and delete are retried only after 12 s, beyond the controller's own deadline.
  - A Start's proposal is an outcome of its own, never "accepted". It is kept until the
    controller ends the transaction. `STATUS`'s start transaction is always observed.
- **Controller defect found and fixed in the controller first:** `STATUS` and `SNAPSHOT_END`
  always carried library revision 0, so no client could see a change. Furnace firmware PR #66
  (draft, stacked on #65) fixes it; the codec is unchanged.
- **Evidence:**
  - host GCC 18 of 18, MSVC core 15 of 15, MSVC desktop 18 of 18;
  - Zephyr Twister on native_sim, 14 of 14 test cases;
  - the operator workflows against firmware #66's `link_pty`, 7 of 7, including a new library and
    program Start workflow;
  - the M21-3 demonstration, 10 of 10;
  - 30 mutation probes, all killed.
- **Reviews:** three AI reviews in the HMI roles (embedded-reviewer, software-critic,
  error-auditor). Their findings were fixed test-first: an empty library never completed, a
  transaction whose answer came late was invisible, and there was no relisting after a change at
  the same revision. One stays open: the Zephyr port polls the UART, which would lose bytes of
  ~1 KB library pages on a real UART. It needs an interrupt-driven receive buffer before a board
  run (HW-BLOCK-006).
- **Next:** M21-7b, the screens. Its open choices: how to present a transaction whose proposal
  never arrived (show and Cancel), and programs with more than the screens' 8 stages.

**Fact (2026-11-19, Phase 21 M21-6, controller 20d):** the controller's Phase 20d work is in
furnace firmware PRs #56 to #60 (merged 2026-11-19) and drafts #63 to #65 (the 20d-4 owner
decisions Q-D11 and Q-D13, and 20d-5).
- **Codec resync:** `CONTROLLER_SYNC.json` now pins furnace firmware `a96d138` (draft PR #65). The
  eight copied files and the generated vector table are byte-identical to the previous pin
  `721f3cb`; `tools/sync_controller_wire.py --against` passes. Only the manifest's revision
  changed.
- **ADR-0007 reopen triggers checked:** the 20d messages brought no layout change. 0.16 was
  amended on 2026-11-12 with result values only: `PROGRAM_SAVE_RESULT` and
  `PROGRAM_DELETE_RESULT` gained `UNRESOLVED` (10), and `BUSY` also applies while a library write
  is open. That is message semantics, for M21-7 to handle, not serialization or framing, so the
  trigger is not met and ADR-0007 stays as accepted. The owner may decide otherwise.
- **The simulated controller (20d-5):** it seeds three delivered fixture programs and keeps the
  library and the event logs in its RAM store. Its storage health is reported as measured (owner
  decision Q-D5), and it is lost when the process ends. The six operator workflows
  (`tools/controller_workflow_check.py`) pass against it.
- **Next:** M21-7, the library, program Start, names and the Device log, against this controller.
  Controller-backed history workflows are accepted only after the Q-D13 fix (firmware #64) is
  reviewed.

**Fact (2026-11-19, AGENT-OPT-04; configuration/tooling/documentation only):**
delegation ceiling replaces per-invocation model choice: subagents use the same
or a weaker model than the session, at an effort no higher than the session's;
Fable is never delegated; roles pin their model/effort (Claude and Codex,
including the six HMI specialists at gpt-6.2-sol high; weaker models up to
`high` effort; four concurrent subagents); a fail-closed Claude
`PreToolUse` hook enforces it. [Policy](../agent-delegation.md) (byte-identical
to the furnace copy, with `.agents/delegation/`),
[record](../agent-client-compatibility.md). Specialist and human review gates
are unchanged; no product behavior, phase or maturity changed.

**Fact (2026-11-11, Phase 21 M21-5c):** faults and the quality decision are on the screens.
- **Faults dialog** (owner 2026-11-11): from a red "Faults (n)" button on Running and Manual and a
  banner on Home; Acknowledge and Recover are requests with the controller's answer; a protective
  trip is reset at the protection device.
- **Decision panel** (owner 2026-11-11): cannot be closed; the fault, the controller's time left,
  Continue and Stop.
- **Parity:** the UI lab and the web demo simulate the same entries and a decision scenario.
- **Evidence:** host presets, Twister, the workflow check against the real controller (6 of 6, with
  a quality decision from furnace firmware PR #55), the M21-3 demonstration and the web smoke test
  pass; 26 mutation probes, all killed but one equivalent. Two AI reviews in the HMI roles: the High
  finding (the decision panel could leave the operator without Stop after a brief link loss) and the
  Medium ones are fixed test-first.

**Fact (2026-11-11, Phase 21 M21-5b):** the operator screens send commands to the controller.
- **On Zephyr:** opening Manual asks for start readiness; Start waits for READY and asks for the
  controller's longest session (owner 2026-11-11: no length choice, REQ-FUN-005 amended); the
  Manual page follows and holds the controller's Manual session; retarget taps are merged while
  one is pending; Pause, Resume and Stop are requests. Every outcome other than accepted is shown.
- **Faulted run:** Stop and no Return Home, in the screens, the UI lab and the web demo (owner
  2026-11-11).
- **Evidence:** host presets, Twister, the workflow check against the real controller (5 of 5) and
  the M21-3 demonstration pass; 33 mutation probes, all killed but one equivalent. Two AI reviews in
  the HMI roles: the High and Medium findings, including a Pause tap that could be sent as Resume
  and a retarget that could go out after Stop, are fixed test-first.
- **Furnace firmware:** the two decisions are recorded as CFL-10 and CFL-11 (furnace PR #54, draft).

**Fact (2026-11-11, Phase 21 M21-5a):** the controller client sends operator commands.
- **Commands:** START_PREPARE, Manual Start, retarget and length, Pause, Resume, Continue,
  Stop, fault acknowledgement and recovery. Owner decisions 2026-11-11: Program Start moves to
  M21-7 (no program list before 20d), and a faulted run follows the controller everywhere.
- **Outcomes** come only from the controller's results. Unanswered commands are retried under
  the same request ID. An ordinary command ends unresolved when the link falls silent; a Stop
  is retried across a reconnect.
- **The Zephyr link thread** takes commands from the GUI context through a two-slot mailbox
  (ordinary and Stop). The screens do not send them yet (M21-5b).
- **Evidence:** 25 new client scenarios; 14 mutation probes, all killed; five workflows
  against the real controller (`tools/controller_workflow_check.py`): Manual, Stop overtaking an
  unsent Start, a sensor fault with recovery, an interlock, a protective trip. Two AI reviews in
  the HMI roles: their High and Medium findings are fixed test-first.

**Fact (2026-11-10, Phase 21 M21-2b):** the operator screens are one shared
implementation, `app/hmi/presentation/operator`, used by the UI lab, the desktop
program's checks and the Zephyr application.
- **On Zephyr** they show the controller's status through an adapter. The
  library, log, clock and catalogue are shown unavailable until the controller
  provides them, and actions that would change controller state send nothing.
- **In both presentations:**
  - no forecast from an assumed temperature;
  - navigation never ends the final cooling.
- **Evidence:** lab captures byte-identical through the move; the lab, desktop,
  web demo and Zephyr tests pass; the end-to-end demonstration passes 10 of 10.

**Fact (2026-11-10, Phase 21 M21-3):** the Zephyr HMI connects to the actual
controller program over the simulated link. The controller is the furnace
firmware's simulated `link_pty` program at `721f3cb`, the codec copy's revision;
the two run as separate processes in WSL.
- The new client (`app/hmi/client`, `app/hmi/transport`) does the 0.16
  handshake, synchronizes from CAPABILITIES and the snapshot, and tracks
  freshness from the controller's own intervals.
- It handles disconnect, reconnect, controller restart (also with a repeated
  session ID), HMI restart and corruption, and it sends no command that changes
  the controller.
- Evidence: 35 client scenarios, in CTest and in Zephyr; `tools/controller_link_demo.py`
  passes 10 of 10 end-to-end checks against controller main `721f3cb`. The protocol
  review's findings were fixed test-first.
- The operator screens were not connected yet at M21-3; M21-2b connects them, and the
  state-changing workflows come with M21-5.

**Fact (2026-11-10, Phase 21 M21-2):** the HMI runs as a Zephyr application on
`native_sim/native/64` in WSL: LVGL `85aa60d1` through Zephyr's SDL display
opens a WSLg window with the shared state-availability screen. `qemu_x86`
still builds the console probe. The availability presentation checks are one
definition in `tests/presentation/availability`, run by the desktop smoke test
and by the Zephyr test `furnace_hmi.presentation.availability` (Twister, both
native_sim variants, a headless display). The operator screens are still only
in the host UI lab; moving them into the shared presentation is the new
milestone M21-2b. The Zephyr test uses a `zephyr,dummy-dc` display without
SDL; the window path is built by Twister and run by hand under WSLg.

**Fact (2026-11-10, Phase 21 M21-1):** the controller's wire codec is copied
into `app/hmi/protocol/wire` at controller revision `721f3cb` (ADR-0009), with a
manifest of hashes and `tools/sync_controller_wire.py`. The controller's golden
vectors pass in CTest under MSVC 19.44 (`/W4 /WX /permissive-`, 14 of 14 tests)
and MSYS2 GCC (`-Werror`, 16 of 16), and in Twister on native_sim (WSL, Zephyr
4.4.0). `qemu_x86` was not run. No UI behavior changed.

**Fact (2026-11-10, Phase 21 started; documentation only):** the product owner
started Phase 21, connecting the HMI to the controller (furnace `main` at
`721f3cb`, protocol 0.16). Decided: the controller's codec as a pinned, checked
copy (ADR-0009 accepted); its wire format (ADR-0007 accepted); a simulated
serial cable between two native_sim programs until the boards arrive, the
production link still open (ADR-0006); the web demo and the LVGL application
stay the same visually and in behavior, the demo simulating the back end and
safety. Plan: [Phase 21 plan](PHASE21_CONTROLLER_CLIENT_PLAN.md). No code changed.

**Fact (2026-10-28, AGENT-OPT-03; configuration/documentation only):**
bounded assignments, explicit subscription-included model/effort choices where
supported, direct routine work before inherited delegation, revision-bound
review reuse and concise evidence handoffs. Existing specialist/human review
gates remain required. [Policy](../agent-delegation.md),
[execution record and client results](../agent-client-compatibility.md).
Branch is stacked on unmerged AGENT-OPT-02 PR 10; no product requirement, UI,
simulator, firmware, phase or work-item maturity changed. Static checks and one native explorer per
client passed with explicit choices; selected models were confirmed. Codex
actual low effort was exposed; Claude low was requested, without independent
actual-effort readback. Citation/unsupported-gap claims were corrected by the
supervisor. The canonical index-metadata gap remains; no savings are claimed.


**Fact (2026-10-27, AGENT-OPT-02; configuration only):** the product owner
granted standing authorization for autonomous native delegation, pushing
feature branches and opening pull requests (draft while blockers remain,
stacked on unmerged dependencies); merging always needs explicit owner
authorization, and delegation stays within the current subscription
entitlement with no paid usage. Recorded in the
[shared delegation policy](../agent-delegation.md) (byte-identical to the
furnace copy) and AGENTS.md; the [client evidence](../agent-client-compatibility.md)
notes that project agents are read at session start. Owner prompt: furnace
`prompts/agent-opt-02-standing-authorization.md`. Production UI/firmware/simulator
behavior and development phases are unchanged.

**Fact (2026-10-26, AGENT-OPT-01; configuration only; native delegation validated):**
Added native Claude/Codex roles and a [shared delegation policy](../agent-delegation.md),
kept the six existing domain reviewers and required review gates. See
[execution record](AGENT_OPT_01.md) and [client evidence](../agent-client-compatibility.md).
Codex native custom delegation and changed-document link checks passed.
After quota reset, Claude explorer checks passed in both repositories; the
other three role types passed read-only configuration checks. Native traces
confirm model inheritance, five completed children and no nested spawns.
The canonical generated index check remains blocked by missing build metadata
in this worktree. See the
client evidence for exact commands, changed paths and follow-up.
Production UI/firmware/simulator behavior and development phases are unchanged.


**Fact (2026-10-26, documentation only; product owner request):** recorded the
required diagnostic presentation after the furnace diagnostics audit: a
controller-backed Device log viewer with filters, paging and export where
supported, a system-health view in which unknown is never shown as healthy,
and separate controller-validated recording-schedule controls, without
accounts: REQ-FUN-029, TEST-017,
[ADR-0020](../07-decisions/0020-diagnostics-presentation.md),
CTRL-HEALTH, CTRL-RECORDING-SCHEDULES, CTRL-EVENT-LOG and the Device-log open
question. Furnace references: DIAG-06…DIAG-14, API-10, WI-H12 (Phase 21),
WI-H13 (Phase 25). No UI, simulator, firmware, font or build file changed.

**Fact (2026-10-23, documentation only; product owner request):** recorded the
approved duration, quality-decision and runtime presentation: advisory versus
maximum program duration with acknowledgement at Start, accepted duration,
overrun and runtime limit, a bounded quality decision with Continue or Stop,
fault categories, tolerated Hold excursions, the Start measurement
qualification, chamber temperature as the process measurement, completion not
shown as a verified cure, and no roles: REQ-FUN-028, TEST-016,
[ADR-0019](../07-decisions/0019-duration-decisions-and-runtime-presentation.md) (amends ADR-0018),
CTRL-DURATION-DECISIONS, the Program execution section, the command lifecycle
and the open questions. Fields follow the furnace interface specification
0.8.0 draft. No UI, simulator, firmware, font or build file changed.

**Fact (2026-10-22, documentation only; product owner request):** recorded the
controller fault manager and its presentation (fault entries, acknowledgement
and recovery as separate requests, inhibition reasons, event history), the
corrected rule that a required-sensor failure is a latched critical fault, and
the Hold setpoint approach: REQ-FUN-027, TEST-015, REQ-FUN-022 amended,
[ADR-0018](../07-decisions/0018-fault-manager-and-hold-approach-presentation.md) (amends ADR-0014 and ADR-0017),
CTRL-FAULT-MANAGER, the Program execution section and the open questions.
Fields follow the furnace interface specification 0.7.0 draft. No UI,
simulator, firmware, font or build file changed.

**Fact (2026-10-22, documentation only; product owner request):** recorded the
approved fault classes and their presentation (recoverable fault pause with
explicit Resume; latched critical fault and protective trip with Stop only;
acknowledgement never restarts heating; transition deviations reported;
control diagnostics only in a service view): REQ-FUN-026, TEST-014,
[ADR-0017](../07-decisions/0017-fault-classes-and-control-diagnostics-presentation.md),
ADR-0016 amended, CTRL-FAULT-CLASSES, the Program execution section and the open
questions. Fields follow the furnace interface specification 0.6.0 draft. No UI,
simulator, firmware, font or build file changed.

**Fact (2026-10-20, documentation only; product owner request):** recorded the
approved program execution behavior and its presentation (temperature-driven
Heating completion, ramp holdback, already reached Heating stages, recoverable
Hold interruption, operator Pause and explicit Resume, distinct outcomes, no
curing acceptance without a policy): REQ-FUN-025, TEST-013, REQ-FUN-024 and
TEST-012 amended, [ADR-0016](../07-decisions/0016-program-execution-presentation.md),
CTRL-RUN-EXECUTION and the open questions. No UI, simulator, firmware, font or
build file changed.

**Fact (2026-10-18, documentation only; product owner request):** recorded the
approved Hold timing policy (treatment timer only after qualification, no credit
before it, full duration after a hot start) and its presentation: REQ-FUN-024,
TEST-012, [ADR-0015](../07-decisions/0015-hold-qualification-and-treatment-time.md),
CTRL-HOLD-QUALIFICATION and the open questions. No UI, simulator, firmware, font
or build file changed.

**Fact (2026-10-16, Phase 05 documentation only; product owner request):**
recorded the live hot-start confirmation without a normal timeout, sensor-fault and
degraded-status presentation, and the Manual six-hour default versus the 48-hour
maximum: REQ-FUN-005 and REQ-FUN-019 amended, REQ-FUN-021 to REQ-FUN-023 added,
PROTO-012 and TEST-011 updated, [ADR-0014](../07-decisions/0014-live-hot-start-confirmation-and-sensor-faults.md).
No UI, simulator, firmware, font or build file changed.

**Fact (2026-10-16, documentation only; product owner request):** recorded the
explicit-Start and hot-start requirements coordinated with the furnace
controller: REQ-FUN-018 to REQ-FUN-020, PROTO-012, TEST-011 and
[ADR-0013](../07-decisions/0013-explicit-start-and-hot-start.md). **Start again**
is now an explicit Start evaluated by the controller. No UI, simulator, firmware or
build file changed; the labs still start at once (recorded gap).

**Fact (2026-10-06, feedback round 3; product owner request):** in both
presentations Stop on a program run now cuts the run where it stands and lets
the controller cool automatically on Running ("Stopped · automatic cooling"),
with **Start again** (the same program from the start) and **Return Home**;
Settings > System > Delete programs removes every program after one
confirmation naming them (single programs are deleted from their details).
See round 3 of the [feedback round plan](OPERATOR_FEEDBACK_2026_10_06_PLAN.md).

**Verification:** native CTest 13/13 at three sizes without build warnings;
web smoke, generator checks and lint pass. Physical panel not tested.

**Fact (2026-10-06, feedback round 2; product owner request):** in both
presentations Manual Stop (and the 48 h end) now goes into a Cooling state on
the Manual page with Exit and Start new; the Manual readings fit 800 px (label
over value); Settings > System Delete programs and Reset settings act for real
(program toggles; display or date & time format scopes); a Date format
preference (five formats) drives every date on screen. Maintenance done is
recorded as a quality-of-life aid, not warranty-based. Web page only: one
faint development note at the bottom and a Work in progress pill. See round 2
of the [feedback round plan](OPERATOR_FEEDBACK_2026_10_06_PLAN.md).

**Verification:** native CTest 13/13 at 800x480, 800x640 and 1024x600 without
build warnings; web smoke, generator checks and lint pass. Physical panel not
tested.

**Fact (2026-10-06, operator feedback round; product owner request):** in both
presentations the program library is three epoxy cure programs (**Epoxy system
1/2/3**, replacing the twelve ceramic/glass fixtures); a program created or
edited in the editor is saved for the session, opens its details, is listed,
can be started, run through automatic cooling to Complete, and deleted (Save
stays disabled with the first problem shown). The native lab now has a real
program store, and Start, Pause, Resume and Stop are controller requests that
the lab hands to the simulator, which runs any program. A Maintenance task opens
with a corner X and **Maintenance done** (a controller request; the task starts
a new interval and the record leads Service history). Device info drops the
Controller link card; Support opens the support QR code (theme tokens
`qr-plate`/`qr-ink`, generated by `tools/build_support_qr.py`). The Device log
is an event feed in the style of the Ajax Systems app: filter tabs, date
headings with their age, one month of history and this session's events, pages
that fit the screen. Web demo page only: the real Telamorph logo colours, the
logo as tab icon, a development watermark, an intro, no Door opened scenario,
and a page redraw when the screen size changes (Quick launch clipped before).
Details and decisions in the [feedback round plan](OPERATOR_FEEDBACK_2026_10_06_PLAN.md).

**Verification:** native MSVC builds without warnings and CTest 13/13 at
800x480, 800x640 and 1024x600 (`-E codebase_index`), with new smoke checks
(create/save/list/start/complete/delete, pause/resume/stop requests,
Maintenance done, Support QR, Device log history and filters) and captures;
web smoke passed with the matching checks; all generator `--check`s and the
theme/language lint pass; the support code decodes to `https://telamorph.com/`.
Physical panel and phone scanning of the on-screen code not tested.

**Fact (2026-10-05, theme and language readiness):** both presentations take
every colour from one theme source (`app/hmi/presentation/theme/themes.json`,
98 tokens, contrast-checked) and every visible text from one string catalogue
(`app/hmi/presentation/strings/catalogue/en.json`, 749 strings, checked for
printf shape, `{field}` patterns and font glyphs); generators write the C
modules and the web copies. Both switch theme and language at runtime (screen
rebuild in the GUI context); the Settings Theme and Language cards become
choices as soon as a second option exists. Number formats, date/time order,
the keypad decimal key and the keyboard rows are catalogue strings. Proposed
[ADR-0012](../07-decisions/0012-theme-and-language-catalogues.md); rules in the
[theme-and-language skill](../../.agents/skills/theme-and-language/SKILL.md);
details, small deliberate visual changes and follow-ups in the
[readiness plan](THEME_AND_LANGUAGE_READINESS_PLAN.md). The light theme itself
is the next step.

**Verification:** native MSVC builds without warnings and CTest 13/13 at
800x480, 800x640 and 1024x600 (`-E codebase_index`), including new palette,
language, generator, lint, probe-theme and pseudo-language checks; web smoke
passed with probe-theme, pseudo-language and Theme/Language choice checks;
captures of both presentations compared against a pre-work baseline (at most
4 of 255 levels apart from listed wording alignments); Zephyr qemu_x86 build
and Twister 3/3 passed. Physical panel not tested.

**Fact (2026-10-05, Settings menu clean-up; product owner request):** in both
presentations the Settings **Maintenance** tab (reset, delete programs,
restart) is renamed **System** with a new power icon, so it is no longer
confused with Device Maintenance (service tasks, wrench). **Connections** is
hidden by default and listed only when the controller reports server/Bluetooth
enabled (simulated as disabled; the disabled/unsupported/checking rows are
removed). Date & time drops the Clock source card; Time format fills the
column. The Brightness card shows only the gauge, without a percentage, with
its heading just above the bars. Dim when idle defaults to Off, including
after Reset settings. Recorded in the
[Settings proposal](../03-hmi/SETTINGS_SCREEN_PROPOSAL.md) and
[UX baseline](../03-hmi/UX_AND_DOMAIN_BASELINE.md#device-and-settings-card-pages-2026-10-01).

**Verification:** web smoke passed with new rail (no Connections, System with
power icon, Connections when enabled, fallback to Display), no-percentage and
Dim-Off checks; native MSVC builds without project warnings and
`ctest -E codebase_index` passed 9/9 at 800x480, 800x640 and 1024x600 with the
same checks; icon sprite and LVGL icon `--check` pass; captures of both
presentations compared. Physical panel not tested.

**Fact (2026-10-03, typeface and LVGL parity):** both presentations use
**Tomorrow HMI**, our modified Tomorrow (SIL OFL 1.1, no Reserved Font Name;
commercial bundling allowed, the copyright notice and licence must ship with
the product): equal-width digits, Medium for body text and SemiBold for strong
text (product decision; details in the
[fonts README](../../app/hmi/presentation/fonts/README.md)). Grey text is at
least 13 px and the grey is slightly lighter (#b9c1c5). LVGL caught up with
the web on the remaining known gaps: the Running status reads "3 / 4 - Heating"
from a new HMI-only `stage_kind` in the model (falls back to the controller's
stage name when unknown), the furnace illustration uses the web drawing and
panel share, and single-button dialogs are centred. The web Manual strip now
reads "Current °C" like the rest.

**Verification:** web smoke passed; native MSVC builds without warnings and
CTest passed at 800x480, 800x640 and 1024x600 (codebase-index excluded, known
local failure), including the new stage-kind model checks; font generator
`--check` passes; side-by-side captures of both presentations compared.
Physical panel rendering not tested.

**Follow-up:** the product must carry the font's copyright notice and OFL text
(manual or an on-device licences screen) before it ships.

**Fact (2026-10-02, simulated readings and side menu):** in both simulators a
healthy run's measured trace now tracks the plan like a controller holding a
setpoint: within 0.5 C on the web (a short lag and overshoot at stage
corners), and on the plan itself natively, whose readings are whole degrees.
It previously trailed up to 8 C (web) and 3-18 C (native) below. Fault
scenarios still depart from the plan. Demo page only: the fullscreen Controls
tab is narrower with a softer, slower two-pulse glow, and the side-menu scrim
fades instead of snapping on and off.

**Verification:** web smoke passed; worst healthy web tracking error over all
twelve library programs is 0.5 C; native MSVC CTest passed at 800x480,
800x640 and 1024x600 (codebase-index excluded, known local failure).

**Fact (2026-10-01, Device and Settings card pages):** in both presentations
the Device and Settings sub-pages are grids of rectangular cards that fill the
page; whole cards are tappable. Display & interaction is one page with a
tappable brightness gauge, dim choices (Off, 1, 2, 5, 10, 30 min) and a Running
view choice; Date & time has a large clock and a new **Set date & time**
dialog; Device Maintenance, deferred since 2026-09-23, now lists every
catalogue task as a status card (the web placeholder is gone). A SemiBold 48
Inter size was added for the clock. See the
[card pages plan](DEVICE_SETTINGS_CARDS_PLAN.md).

**Verification:** web smoke passed with new card, gauge, choice and date/time
checks; native MSVC builds without warnings and CTest passed at 800x480,
800x640 and 1024x600 except the known local `tools.codebase_index` failure;
captures of both presentations compared. Physical touch not tested.

**Follow-ups:** light theme (requested for later); the native single-button
dialog centring noted on 2026-10-01 is unchanged.

**Fact (2026-10-01, units and demo page look):** both presentations show
`°C` / `°C/min`, with the unit in the field label where there is one (Running,
Manual and Home readings, Manual stepper captions, `Max. °C`) and a suffix
elsewhere; estimated power follows the same rule (`Est. power kW`). The web
demo uses one panel order everywhere, always-listed scenarios, a frameless
floating HMI, a boxed website bar and one static blue floor glow.

**Verification:** web smoke passed; native MSVC CTest passed at 800x480,
800x640 and 1024x600 except the known local `tools.codebase_index` failure.

**Fact (2026-10-01, demo layout follow-up):** the web demo page fits one
window without scrolling (the panel scrolls inside); phones, widths below
1181 px and fullscreen use a side menu (Screen, Playback, folded Scenarios,
keyboards, Program library) with a more visible fullscreen tab. Stale Device
Components/Info no longer push the pager off the page (web and native).

**Verification:** web smoke passed with new layout, menu-order and stale-Device
checks; native MSVC CTest passed at 800x480, 800x640 and 1024x600 except the
known local `tools.codebase_index` failure.

**Fact (2026-10-01, web demo showcase and controller alerts):** The web demo
page is a Telamorph-styled showcase: one control panel (seven fast scenarios,
playback with previous/next stage, pause and 300x default speed, screen size,
fit/actual pixels, fullscreen, program library, keyboards) that becomes a side
menu in fullscreen, plus Back to website and Get a quote. Both presentations
gained a **controller alert** dialog (fault kinds, connection lost/restored)
whose Close is a local dismissal only, a Running fault state with Return Home,
and a link-lost Running state with stale readings and Pause/Stop unavailable.
The model has an HMI-only `fault_kind`. Alarm acknowledgement and latching stay
open (CTRL-ALERTS). See the [showcase plan](WEB_DEMO_SHOWCASE_PLAN.md).

**Verification:** web smoke passed; native MSVC CTest passed at 800x480,
800x640 and 1024x600 except the known local `tools.codebase_index` failure.
Website sync not run (the website copy has uncommitted local changes);
physical touch not tested.

**Fact (2026-09-30, LVGL soft-tile port, milestone 6 of 6; port complete):**
Native Home, Device, Settings, keyboards and dialogs now match the web demo:
Quick launch trimmed to fit, sentence-case door/fan wording and "1,450 rpm",
five-row Device and Settings pages with status-edged Device rows, the web
keyboard groups and numeric grid without a sign key, 430 px dialogs with equal
centred buttons, and the web Delete program wording. The unreachable native
Stage detail page is removed. A Running page rebuild when measured cooling
crossed the graph window during telemetry is fixed. Remaining known
differences are listed in the
[port plan](LVGL_SOFT_TILE_PORT_PLAN.md) (controller stage name in the Running
status, furnace illustration, device catalogue texts).

**Verification:** MSVC builds and CTest 9/9 at 800x480, 800x640 and 1024x600
without project warnings; web smoke passed; font/icon generators and codebase
index `--check` pass; Zephyr workflow 3/3. `tools.codebase_index` CTest still
fails locally (MinGW). Physical touch not tested.

**Fact (2026-09-30, LVGL soft-tile port, milestone 5 of 6):** Native Running and
Manual now match the web demo: readings above the graph, the start-of-cooling
window with Show/Hide cooling and blue dashed measured cooling, the Manual
readings strip, forecast with a "now" marker and one-piece steppers, and the web
graph caption, legend and axes on every graph. Manual Setpoint shows "--"
because the observation model has no controller setpoint (tracked as
CTRL-SETPOINT).

**Verification:** MSVC builds and CTest 9/9 at 800x480, 800x640 and 1024x600
without project warnings, including rewritten Manual geometry and new
cooling-toggle checks; Zephyr workflow 3/3. `tools.codebase_index` still fails
locally (MinGW). Physical touch not tested.

**Fact (2026-09-30, LVGL soft-tile port, milestone 4 of 6):** The native stage
editor is now the web's fixed-height dialog over the page it came from, with
delete / movable position / add, Heating and Hold on the same rows (Hold locks
Target and Rate), validation that disables Save, and Discard restoring the whole
session. The UX baseline and screen concepts record the dialog. Stage edits
remain a local draft; the Control CPU alone accepts programs.

**Verification:** MSVC builds and CTest 9/9 at 800x480, 800x640 and 1024x600
without project warnings, including new add/move/delete/discard/save/Hold
checks. `tools.codebase_index` still fails locally (MinGW). Physical touch not
tested.

**Fact (2026-09-30, LVGL soft-tile port, milestone 3 of 6):** Programs match the
web demo in both presentations. Program details start a program directly after
a confirmation dialog; the Load page is reached only from Home Quick launch.
Program stages, stage cards, library cards and the program editor toolbar use
the web layout. The UX baseline, screen concepts and program/startup model
record the new start flow; the Control CPU still decides whether a run starts.

**Verification:** MSVC builds and CTest 9/9 at 800x480, 800x640 and 1024x600
without project warnings, including new start-confirmation checks; web smoke
passed. `tools.codebase_index` still fails locally (MinGW). Physical touch not
tested.

**Fact (2026-09-30, LVGL soft-tile port, milestone 2 of 6):** Both presentations
now use the Inter typeface (Regular and SemiBold, SIL OFL), generated for LVGL
and embedded in the web demo by `tools/build_fonts.py`. The native UI lab shows
the shared icons (A8 images from `tools/build_lvgl_icons.py`) on the same
buttons as the web, bold important/selected actions, the web pager, segmented
Running view switch and Settings/Device rows. Two web layouts were widened
slightly because Inter is wider than the previous system font.

**Verification:** MSVC builds and CTest 9/9 at 800x480, 800x640 and 1024x600
without project warnings; web smoke passed; all three generators pass
`--check`. `tools.codebase_index` still fails locally (MinGW compiler cannot
compile any C file). Physical touch not tested.

**Fact (2026-09-30, LVGL soft-tile port, milestone 1 of 6):** The native UI lab
now uses the soft-tile theme of the web demo: its palette, square corners, tile
faces with hairlines and lift, the fading 2 px edge on the side facing away from
where a tile sits, amber selection glow, and the role colours (amber primary and
Cancel, yellow Edit, red destructive, steel navigation). Page layouts, Inter and
icons are still the previous native ones; see the
[port plan](LVGL_SOFT_TILE_PORT_PLAN.md) for the remaining milestones.

**Verification:** MSVC builds and CTest 9/9 at 800x480, 800x640 and 1024x600
with no project warnings; captures reviewed against the web demo. The
`tools.codebase_index` test was not passing because the local MinGW compiler
fails on any C file; the index itself was regenerated and `--check` passes.
Web demo unchanged, so its smoke was not rerun. Physical touch not tested.

**Fact (2026-09-27, editor rework, 12 px borders, operator text):** In both
presentations the light strip is a 12 px top border, so content sits 12 px from
every edge. The program editor has Back / name / + Add stage / Edit stages in one
row, tappable stage cards, no statistics and no bottom navigation, and asks before
discarding changes. Emulator and concept explanations were removed from HMI text
(web and native catalogue); the native simulation marker remains. Native overlays
now dim the full screen, and native editor Cancel/Save no longer return to the
editor after a stage was opened.

**Verification:** Browser smoke passed with new editor, dirty-prompt and border
checks. Native MSVC 10/10 CTest passed at 800x480, 800x640 and 1024x600 with new
leave-with/without-changes assertions; desktop preset 10/10 and the Zephyr
workflow passed. Captures of both presentations were inspected. Physical touch
was not tested.

**Fact (2026-09-26, touch keyboard layout):** In both presentations the text
keyboard has no empty slots (`-` completes the a-l row; Caps and Delete are
1.5 keys wide around z-m) and its rows fill the panel height. The numeric
keypad is a 460 px centred panel with full-height rows; unavailable sign/decimal
keys are dimmed. Native captures `keyboard-text` and `keyboard-numeric` were added.

**Verification:** Browser smoke passed. Native MSVC builds and 10/10 CTest passed
at 800x480, 800x640 and 1024x600 without warnings; keyboard captures of both
presentations were inspected. Physical touch was not tested.

**Fact (2026-09-26, Program details thirds and Running reading line):** In both
presentations Program details has View stages / Edit program / Load program as
three equal bottom actions, with the graph over the first two and the facts over
the third. Running shows a single reading line in every view; automatic cooling
keeps curing Elapsed and adds Cooling and Est. remaining only. The shared HMI
model gained a fail-closed run phase, cooling elapsed, estimated cooling remaining
and a per-sample planned-cooling flag; the semantic simulator gained a `cooling`
scenario (key 9), and native Running draws the planned cooling as a dashed line.

**Verification:** Browser smoke passed with new one-line curing/cooling checks.
Native MSVC UI-lab builds and 10/10 CTest passed at 800x480, 800x640 and
1024x600 with no compiler warnings, including new cooling-reading and overlay
assertions; the MSVC desktop preset passed 10/10. Captures of both presentations
were inspected. `run_foundation.py zephyr` (qemu_x86 build, 3/3 test cases and
static analysis; only the two known upstream malloc.c warnings) and `tooling`
passed. Firmware, protocol and physical touch were not run.

**Fact (2026-09-26, Program details and cooling preview):** In both
presentations the light strip is 24 pixels high. Program previews show only the
start of automatic cooling as a dashed green segment (at most a quarter of the
curing time), while Running keeps the full estimate. Native Program details
places Duration above its values. View stages is outline-only, and Edit program
is icon-only on details and stages.

**Verification:** Browser smoke passed. Native MSVC builds and 10/10 CTest passed
at 800x640 and 1024x600, and the detail/stages captures of both presentations
were inspected. 800x480 compiled but could not link while the UI-lab window was
open. No firmware, protocol, physical-touch or controller checks were run.

**Fact (2026-09-26, light strip and Manual graph):** The top accent/light
target was reduced from 48 pixels (later to 24, above) in both presentations. The browser Manual graph now renders at its own pixel size
instead of stretching a fixed 420 x 180 view box, and uses the native axis
labels. The native Manual page capture is now `manual-setup`; the scenario
capture named `manual` had been overwriting it.

**Verification:** Browser smoke passed, including a new 1:1 graph-scale check.
Native MSVC builds and all 10 CTest checks passed at 800x640 and 1024x600. The
800x480 link was blocked by an open UI-lab window and was not rerun. No
firmware, protocol, physical-touch or furnace-control verification was run.

**Fact (2026-09-26, time/keyboard/light refinement):** The Manual page title is
Manual mode. Both browser and native Running views show elapsed and remaining
together on one line, without the former time toggle. Estimated readings use
Est.; the text keyboard has one digits-plus-letters layout and numeric entry
keeps its separate keypad. The persistent top accent has a 48-pixel, full-width
click target in both presentations.

**Verification:** Browser smoke passed keyboard persistence, time-line overflow
and light-target dimensions. Native build and all 10 CTest checks pass at
800x480, 800x640 and 1024x600, including the light-target bounds, both time
values, unavailable remaining time and compact-stage geometry. No firmware,
protocol, physical-touch or furnace-control verification was run.

**Fact (2026-09-24, Manual action and scale stability):** Manual Start, Stop,
Pause and Resume now preserve the existing native LVGL page and trajectory;
only state text and action visibility change. Both Manual renderers show the
full supplied 0--180 C controller range instead of auto-zooming around the
chosen target.

**Verification:** Browser smoke passed. Native MSVC builds and all 10 configured
CTest checks passed at 800 x 640 and 1024 x 600 after the change. The default 800 x 480
rerun remains pending while its UI-lab executable is open; no firmware,
protocol, physical-touch or furnace-control verification was run.

**Fact (2026-09-24, Manual graph/input stability):** The browser Manual graph
now fills its card and its lower-band live text is larger. Browser simulation
does not redraw the route while a touch keyboard is open, so numeric entry
remains available. Native Manual target/rate adjustments retain the existing
LVGL trajectory and update its labels/points in place rather than rebuilding
the page and replaying the graph's minimum-to-final-size layout.

**Verification:** Browser smoke passed keyboard-persistence and graph-fill
checks. Native build and all 10 CTest checks passed at 800 x 640 and 1024 x
600, including the assertion that a Manual target adjustment retains the same
trajectory object. Default 800 x 480 rerun remains pending until the currently
open UI-lab executable is closed. No firmware, protocol, physical-touch or
furnace-control verification was run.

**Fact (2026-09-24, Manual lower-band alignment):** Both Manual renderers now
keep the prediction graph free of operational text. Live state and Curing
elapsed are at the top of the lower control band, with Start/Pause/Stop on the
left and target/rate adjustment controls on the right. The shared run labels
are Start, Pause, Resume and Stop; operator controls do not carry a `preview`
or demo qualifier.

**Verification:** The browser smoke passed. Native LVGL build plus all 10 CTest
checks passed at 800 x 480, 800 x 640 and 1024 x 600, including geometry
assertions for the new context and control ordering. No firmware, protocol,
physical-touch or furnace-control verification was run.

**Fact (2026-09-24, Manual layout refinement):** The browser Manual forecast
now receives roughly the upper 70 percent of a vertical split; the lower 30
percent is a compact control band. In both browser and native LVGL source, the
temperature/rate label leads a larger, dark, industrial-yellow-outlined
plus/minus control band anchored above the bottom run actions. Native Manual
also presents `Curing elapsed` from the observed dashboard state; the browser
uses its declared session-scoped simulator for the same presentation.

**Verification:** Browser smoke passed with graph-height, control-size,
label-placement and bottom-action assertions. Native MSVC builds and all 10
CTest checks passed at 800 x 480, 800 x 640 and 1024 x 600, including the
Manual elapsed/control geometry capture path. Whitespace and regenerated-index
checks passed. No firmware, protocol, physical-touch or furnace-control
verification was run.

**Fact (2026-09-24, shared UI parity refinement):** Both the native LVGL
UI-lab and canonical browser demo now remove the page/status bezel from every
page, expanding content below a persistent industrial-yellow top line. The
line is the simulated interior-light request control and glows on the observed
fixture state. Manual now has only a current-target prediction graph, direct
and +/- target/rate controls, and Pause/Stop; its 48-hour browser simulation
ends heating, returns to Manual setup and states that cooling is automatic.
Stage cards and Program details share the revised composition: type/ordinal/
duration/temperature cards, then stage count/max temperature and three Duration
fields. The native lab remains presentation-only; the browser remains a
session-scoped controller simulation.

**Verification:** Native MSVC UI-lab build and configured CTest passed 10/10,
including visual geometry and top-line-light smoke coverage. The strengthened
headless browser smoke passed. No physical touch review, firmware build,
website deployment or real Control CPU/light integration was run.

**Fact (2026-09-23, first operator-workflow implementation slice):** The native
LVGL UI-lab and canonical browser demo now include Manual mode, controller-style
demo request acceptance, 48-hour curing limits, automatic cooling estimates,
program creation/editing, read-only authored stage cards, Device log and
Maintenance routes, and the industrial-yellow accent. The browser demo keeps
session events in volatile memory so it can be demonstrated without a furnace.
Native LVGL remains a host presentation fixture; production controller/protocol
integration, furnace-side light/door behavior, and real maintenance records
remain deferred in [the controller backlog](CONTROLLER_INTEGRATION_BACKLOG.md).

**Verification:** Native MSVC UI-lab build passed; configured CTest passed 10/10
including geometry and semantic smoke; the extended headless browser smoke
passed; and `git diff --check` passed. Physical touch review, website deployment,
firmware builds, and real Control CPU integration were not run.

**Fact (2026-09-23, planning only):** [Workflow plan](OPERATOR_WORKFLOW_IMPLEMENTATION_PLAN.md)
and [screen concepts](../03-hmi/OPERATOR_WORKFLOW_SCREEN_CONCEPTS.md) cover Manual,
program creation, automatic cooling and simpler navigation. The searchable
[controller backlog](CONTROLLER_INTEGRATION_BACKLOG.md) preserves deferred tasks.
REQ-FUN-005/017 reconciliation is the first milestone. Accepted requirements and
application behavior are unchanged; layouts are not yet visually verified.

**Fact (2026-09-18, browser demo P1):** The canonical
[hmi-web-demo.html](../images/theme/hmi-web-demo.html) now has the shared
outer viewport/toolbar packet: proportional logical-size fitting, inspect mode,
portrait rotate hint, fullscreen fallback, advanced fixture disclosure and
explicit dialog geometry. The durable
[hmi_web_demo_p1_smoke.cjs](../../tools/hmi_web_demo_p1_smoke.cjs) passed in
headless Chrome for 800 x 480, 800 x 640, 1024 x 600 and emulated 390 x 800
portrait. Real phones, other browsers, visual screenshot comparison, website
sync/build/deployment and native/firmware checks were not run. P2-P7 remain
pending. No production authority, protocol or controller behavior changed.

**Fact (2026-09-18, planning only):** A [client web demo agent build plan](WEB_DEMO_CLIENT_BUILD_PLAN.md) now specifies ordered single-HTML work packets for faithful HMI presentation, simulated controller responses, authoring, scenarios and phone/fullscreen use. The confirmed scope is session-only programs with premade examples, an ordinary online webpage and English only. No demo, native code or website deployment changed in this planning pass.

## Fact (host and browser presentation)

The [running readings refinement](RUNNING_READINGS_REFINEMENT_PLAN.md) adds a
tappable elapsed/remaining total, filled readings, and a transparent outlined
time control without a trailing swap glyph. Power is presented as one reading
without a secondary Estimate caption. It also supplies live full-graph
readings.
Native builds and 10/10 tests pass at all three review sizes (67 captures each);
Chrome running layout/toggle checks pass at the same sizes. Existing keyboard,
program title, star and graph refinements are preserved. Host/browser only.

Last updated: 2026-09-16

**Fact (planning only):** A [Settings screen proposal](../03-hmi/SETTINGS_SCREEN_PROPOSAL.md),
clickable browser concept, and [implementation plan](SETTINGS_IMPLEMENTATION_PLAN.md)
have received operator approval of the UI direction and a requested Maintenance
extension (reset preferences, delete programs, display restart, and assessed
furnace restart attempts). The updated concept remains simulated;
[ADR-0010](../07-decisions/0010-maintenance-request-workflows.md) is proposed.
User preference limits remain separate from
controller configuration. Warning policy, defaults, cooling scope, clock and
connectivity integration remain proposals/open choices; runtime is unchanged.

**Fact (host-only UI-lab):** The Settings concept is now implemented in native
LVGL for the five category routes, Display subpages, local preference editing,
and simulated Maintenance confirmations. The host MSVC build, full 10/10 CTest
preset, Settings smoke interactions, and 800 x 480 native geometry captures
passed. Production controller, protocol, storage, clock, connectivity, and
hardware behavior remain unimplemented.

**Fact (Device host-only presentation):** The shared browser concept now has a
native LVGL Device implementation covering Overview, Device log, Maintenance,
Service history and Device info. The editable
[`device_service_catalogue.txt`](../../simulator/ui_lab/data/device_service_catalogue.txt)
is read before LVGL startup, validated into bounded records, and rendered by
generic device/task views; service intervals are not hardcoded in the
renderer. Native smoke and geometry checks pass at 800 x 480, 800 x 640, and
1024 x 600. The [Device proposal](../03-hmi/DEVICE_SCREEN_PROPOSAL.md),
[plan](DEVICE_IMPLEMENTATION_PLAN.md), and [proposed ADR-0011](../07-decisions/0011-component-service-catalogue.md)
still govern the unresolved production contract. Example values are synthetic;
controller-owned counters, service policy, history, persistence, protocol, and
hardware behavior are not implemented.

**Fact (Programs host-only presentation):** Native LVGL Programs, Program
details and Program stages now implement the approved styling pass while
preserving the existing fixture content, route meanings, graph-node/editor
routing, Load boundary and local preview semantics. Library cards use neutral
aligned summaries; paging is in the action toolbar; detail facts are grouped
beside the graph; Delete is a restrained red-outline action; and stage cards
use outlined ordinal badges with a separate inherited-target caption. The
[style proposal](../03-hmi/PROGRAMS_STYLE_PROPOSAL.md) and
[plan](PROGRAMS_STYLE_PLAN.md) govern this presentation-only change.

The native MSVC UI-lab build and full CTest preset pass at 800 x 480,
800 x 640 and 1024 x 600, with zero capture-geometry errors. This remains
host-only HMI presentation evidence: no controller, protocol, firmware,
persistence, physical touchscreen or safety behavior changed.

**Fact (browser demo extension):** The shared HTML now opens Home and supports
quick launch, Load/Start demo, Graph/Split/Furnace Running, pause/resume/Stop,
and local stage editing through cards/graph nodes. All-stage Save/Discard and
run-copy isolation are browser-only. See the [demo plan](HOME_RUNNING_DEMO_PLAN.md).
Native firmware and website deployment are unchanged by this extension.

**Fact (browser and native keyboards):** Full text/numbers/symbols and
numeric/sign touch keyboards now open from program/stage names, Settings
values and editable stage values. Apply/Cancel preserve local transaction
boundaries. The host-only native LVGL lab mirrors the layouts, uses an active
up-arrow Shift key, page-matching `#+=`/`123` More labels, and routes program,
stage and Settings edits into bounded local state. Browser verification passed
15 layouts at three sizes; native smoke and geometry checks pass at the three
native review sizes. The latest refinement displays Delete, keeps the
number/symbol cycle closed, and retains active Shift feedback. See the
[keyboard plan](TOUCH_KEYBOARD_PLAN.md). Embedded keyboard/controller behavior
is not implemented.

## Current gate

**Fact:** The [Graphite UI completion plan](GRAPHITE_UI_COMPLETION_PLAN.md)
has completed implementation and native visual inspection at all three review
sizes. The [verification record](GRAPHITE_UI_VERIFICATION.md) contains the
per-page matrix, actual screenshots, logs, launch commands, and remaining limits.
Final documentation/index verification passed. Operator approval and
physical-panel testing remain separate pending gates.

A local program-edit follow-up is also complete at 800 x 480: it refines the transparent notification header and dotted status pill, empty quick launch, program management controls, direct 3 x 3 stage editing, and bounded local all-stage save/discard preview. The host MSVC UI-lab CTest preset passed 10/10 and its capture run reported zero geometry errors; wider viewport and physical-panel review were not repeated for this follow-up.

A Running-view presentation follow-up is complete at all three review sizes:
unboxed separated view selectors, centered full-graph statistic cards without
vertical separators, greater bottom-axis clearance, slightly inset
temperature labels, and high-contrast amber measured trace. Fresh captures
reported zero geometry errors and each host MSVC UI-lab CTest preset passed
10/10.

The repository foundation and first desktop-visible UI vertical slice are
complete in the local worktree. The current host-only UI-lab follow-up is
implemented and headlessly verified: Home is a furnace overview with local
favourites/recent quick launch, Programs has two full six-card library pages
plus loading/overview/stage/editor routes, and a dedicated Running page has
graph/split/visual modes with ordinary navigation contained. The latest visual
pass applies the graphite instrument-panel visual system across every existing
route: shared charcoal surfaces, restrained deep-blue navigation, grouped
readings, deliberate state accents, stable planned/measured graph colors,
proportioned furnace visuals, and touch-sized controls. It keeps the running
graph's complete predicted domain until live data leaves its headroom and
gives the continuous bottom-navigation control an owner-only active-tab glow.
HEATING, HOLD,
and COOL are presentation/draft assistance only. The lab starts fail-closed in
`UNAVAILABLE`, withholds operational values and controls until current state
exists, and preserves the Control CPU authority boundary. Lab edits and action
buttons are local previews only; furnace business logic, production protocol
semantics, controller state machines, and operational screens remain absent.

## Foundation evidence

| Area | State | Evidence |
| --- | --- | --- |
| Documentation vault and governance | Complete | [Index](../INDEX.md), root `AGENTS.md`, root `PLANS.md` |
| Requirements and architecture | Baseline complete; architecture findings fixed | [Requirements](../00-project/REQUIREMENTS.md), [ADRs](../07-decisions/README.md), [review policy](../06-testing/REVIEW_POLICY.md) |
| Agent skills/reviewers | Three skills and six read-focused reviewer configurations validate | Repository `.agents/` and `.codex/` configuration |
| Zephyr 4.4.0 environment | Exact pin and project-local tools verified | [Development environment](../05-platform/DEVELOPMENT_ENVIRONMENT.md), root `west.yml` |
| Minimal Zephyr proof | `qemu_x86` build and compilation database passed | Foundation application under `app/zephyr/` |
| Desktop LVGL/SDL2 UI | Visible fail-closed availability screen, retained pointer/text diagnostic, and MSVC source-debug path passed | [Simulator strategy](../05-platform/DESKTOP_SIMULATOR_STRATEGY.md), `simulator/desktop/` |
| Desktop operator workflow | One Python command configures, builds, tests, and opens the exact MSVC desktop artifact; check-only mode is available | [Developer runbook](../05-platform/DEVELOPER_RUNBOOK.md), `tools/run_desktop_ui.py` |
| Host-only semantic UI laboratory | Separate MSVC preset and launcher render deterministic disconnected/idle/running/Manual/paused/fault/stale/overrun scenarios; the no-scroll explorer now applies the graphite visual system across Home, Programs, Program editor, Running, Device, Settings, dialogs, and shared navigation; simulator code is guarded from Zephyr | [UI-lab plan](UI_LAB_VERTICAL_SLICE_PLAN.md), `tools/run_ui_lab.py`, `simulator/ui_lab/` |
| First simulated dashboard | Bounded session/revision observation model, provenance/validity fields, planned/measured graph, controller-reported service gate, and host-only presentation | `app/hmi/model/`, `app/hmi/presentation/dashboard/`, `simulator/semantic_controller/` |
| First reusable presentation | `UNAVAILABLE`/`STALE`/`CURRENT` mapping, invalid-input fallback, non-interactive structure, parent lifetime, and minimum viewport verified | [UI slice plan](UI_VERTICAL_SLICE_PLAN.md), `app/hmi/presentation/state_availability/` |
| Host/Zephyr tests | Shared host Debug/Release/MSVC desktop/core: 10/10, 10/10, 10/10, 8/8. All three UI-lab viewport suites: 10/10 each, with 165 native captures and zero geometry errors. | [Current verification record](GRAPHITE_UI_VERIFICATION.md) |
| Static analysis/debug | Zephyr GCC analysis completed; SDK GDB and desktop `cppvsdbg` stopped in project source | [Environment verification record](../05-platform/DEVELOPMENT_ENVIRONMENT.md#verification-record--2026-08-25) |
| Deterministic indexer V1 | Schema, tooling regression cases, fail-closed input validation, generation, and `--check` passed | [Generated policy](../_generated/README.md), [generated index](../_generated/CODEBASE_INDEX.md) |
| Foundation reviewer gate | Complete; architecture, embedded, indexer, software-critic, error-auditor, and workflow findings resolved | Phase 9 in [roadmap](ROADMAP.md) |
| UI slice reviewer gate | Complete; fail-open default, platform copy, state/link wording, allocation contract, lifetime, viewport, and coverage findings resolved | [UI slice plan](UI_VERTICAL_SLICE_PLAN.md) |

## Accepted baseline

- Control CPU authority and HMI/safety boundary: [ADR-0001](../07-decisions/0001-authority-boundary.md)
- Zephyr 4.4.0 pin: [ADR-0002](../07-decisions/0002-zephyr-4-4-0.md)
- Protocol separation principle: [ADR-0003](../07-decisions/0003-protocol-layering.md)
- Project-owned desktop simulator: [ADR-0004](../07-decisions/0004-desktop-simulator.md)
- Single LVGL execution owner: [ADR-0005](../07-decisions/0005-lvgl-single-owner.md)

## Known limitations

- The unrelated global MinGW GDB is broken because its expected Python runtime
  DLL is absent. It is not part of either verified debugger path: Zephyr uses
  SDK GDB, and the desktop proof uses MSVC PDBs with `cppvsdbg`.
- Python 3.13.3 passed the local Zephyr workflow, but upstream recommends Python
  3.12 specifically for Windows; new Windows setups should prefer 3.12.
- The proof uses `qemu_x86`; it provides no evidence for the still-unselected
  production MCU, board, display, touch device, or resource budgets.
- The reusable availability component is exercised by the desktop target and,
  since Phase 21 M21-2, by the Zephyr application on the simulated native_sim
  display. No production display or touch device is selected or wired.
- The host-only UI laboratory is a visual and semantic HMI test environment;
  its synthetic controller cannot validate Control CPU safety, thermal physics,
  or production protocol behavior. Its program edits, service acknowledgement,
  and run controls are request previews, not persistent/controller behavior.
- The current UI-lab graph and stage values are illustrative. Exact
  HEATING/HOLD/COOL execution limits, rounding, and controller acceptance
  behavior remain open.
- The one-command UI runner is intentionally Windows/MSVC-only and does not
  imply a Zephyr build, an embedded graphical target, or visual correctness.
- Manual operator visual sign-off for the graphite pass at 800 x 480, 800 x
  640, and 1024 x 600 remains pending. Author inspection of actual native captures is complete; automated tests
  cover geometry and interaction. Physical touch-target review is not performed.
- Two GCC analyzer warnings remain in upstream Zephyr libc `malloc.c`; no
  analyzer warning was emitted from repository-owned sources.

## Scope guard

No foundation or availability proof should be interpreted as furnace behavior.
Questions are resolved at the decision gate that needs them: early presentation
work may continue with reversible simulated data, while operational controls,
protocol behavior, safety claims, and target integration wait for their
requirements.

See [open questions](OPEN_QUESTIONS.md), [session log](SESSION_LOG.md), and
[traceability](../06-testing/TRACEABILITY.md).

## 2026-09-15 - HMI web demo publishing

**Fact:** Renamed the shared browser source to `hmi-web-demo.html` and added
a repeatable client adaptation to the Telamorph website build. Build and
headless browser interaction checks passed. See the
[web demo record](HMI_WEB_DEMO.md) for workflow, deployment result and limits.

**Deployment:** Attempted; blocked by expired Firebase login. Local preview
is available; live publishing requires `firebase.cmd login --reauth`.
