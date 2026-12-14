# Requirements traceability

This baseline maps requirements to intended evidence. `Not implemented` is an
honest state, not a failed test. Update this file as design and tests land.

| Requirement group | Intended verification | Current state |
| --- | --- | --- |
| ARCH-INV-007, ARCH-INV-008 | Ownership review plus request/rejection component tests (`TEST-001`) | Documentation baseline; controller request behavior not implemented |
| ARCH-INV-001; REQ-FUN-001; REQ-NFR-006 | Table-driven availability rendering, fail-closed invalid/zero/NULL input, non-interactive tree, and parent-lifetime checks in `desktop.state_availability_smoke` and, with the same checks on Zephyr native_sim, `furnace_hmi.presentation.availability` | Partial UI evidence in the [availability component](../../app/hmi/presentation/state_availability/); no controller/session data path is implemented |
| ARCH-INV-002, ARCH-INV-006 | Architecture review and controller contract/system priority tests | Controller implementation outside current scope |
| ARCH-INV-003, ARCH-INV-004; REQ-FUN-007 | Reconnect/session/snapshot component and integration tests (`TEST-002`, `TEST-003`) | Partial (Phase 21 M21-3): `host.controller_client` and `furnace_hmi.client.controller_link` (scripted controller: reconnect, restart, repeated session ID, unresolved request, no replay) and `tools/controller_link_demo.py` against the controller's simulated program. No operator command exists yet, so command replay is shown only for the snapshot request |
| ARCH-INV-005; REQ-NFR-004 | Static ownership review, queue-bound tests, host/Zephyr concurrency tests (`TEST-005`) | Partial (Phase 21 M21-3): the link thread publishes to a single-slot mailbox that the GUI context reads without waiting (`app/zephyr/src/controller_link.c`); bounded polls are tested. No concurrency stress test yet |
| ARCH-INV-009; REQ-FUN-002 | Revision/draft scenario tests | Domain behavior not implemented |
| REQ-FUN-003 | Dedicated active-Program navigation-containment smoke plus later controller-permission scenarios | Partial host-only evidence: the UI-lab smoke verifies that ordinary bottom navigation is hidden and rejected on the dedicated Running view. It is a presentation rule only; controller permission behavior remains unimplemented. |
| ARCH-INV-010; REQ-FUN-012 | Immutable history and create-draft scenario tests | Domain behavior not implemented |
| REQ-FUN-004, REQ-FUN-005 | Manual lifecycle/deadline controller contract tests | Semantics not implemented; expiry transition open |
| REQ-FUN-016; PROTO-010; TEST-009 | Controller service-policy/preflight and one-time acknowledgement lifecycle tests; recorded-maintenance visibility and session/reconnect tests | Partial host-only presentation evidence: a bounded controller-observation field and a simulated warning dialog exist. The controller-owned one-time policy and maintenance record are specified but not implemented. |
| REQ-FUN-017; PROTO-011; TEST-010 | Host Program-editor route/type/field applicability smoke, then controller capability/validation/rejection integration tests | Partial host-only visual evidence: Program/Stage pages use New program/Add stage terminology and show local HEATING target and rate/duration cross-calculation at 1 °C, 0.1 °C/min, and 1-minute controls, HOLD duration with inherited preview target, and FASTEST/controlled COOL modes. No controller capability snapshot, persistence, validation, or request semantics are implemented. Partial (Phase 21 M21-7d, draft): the editors, Manual and the stage rules take the controller's `CAPABILITIES` limits and planning reference (`host.controller_client`, `limits_checks` in the operator content checks with limits unlike the old constants, the Zephyr operator suite, and `test_f_limits_and_planning_reference` against firmware `link_pty`); web parity by its smoke test. WI-A06 slice 1 (draft): the controller's check of an unsaved draft (`PROGRAM_CHECK`, codec synced at furnace 8523867): the client asks it with the newest draft only, one in flight, stale or unanswered states, and the labs' and web demo's simulated answers follow the controller's `core/program` (evidence: eleven client scenarios in `host.controller_client`, `host.simulated_program_check` and the web smoke test with the firmware's own cases, `test_k_program_check` against firmware `link_pty`). WI-A06 slice 2 (draft): the editors' first error, curing estimate and Heating durations are the controller's answer, a typed Heating duration takes the controller's rate (closer of the two nearest; equally close: the slower), and pending, unanswered and refused checks keep the editor usable (evidence: `program_check_checks` in the operator content checks, host and Zephyr, with six mutants killed; the labs' workflows answered by the simulated controller; the web smoke test). A stored program's durations are not yet the controller's (HMI-A06-STORED-PREVIEW). Slice 3 (2026-12-03, draft): a stored program's Heating durations and graph come from the controller's check when it opens (`stored_preview_checks` 1090 to 1100, the web smoke test). |
| REQ-FUN-018 to REQ-FUN-023; PROTO-012; TEST-011 | Hot-start, live-proposal, invalidation, telemetry-loss, sensor-fault and degraded-mode presentation scenarios in both presentations, then controller integration tests against the shared specification | Partial (WI-H07, HMI 9fa48af). `start_requires_current_intent` checks wire traffic across cooling, reconnect, both restarts, invalid readings and proposal replacement. `start_checks` covers the LVGL panel and late taps. `tools/hmi_web_demo_p1_smoke.cjs` covers loss and restoration in the web demo. WI-H03 (51bc8e9) adds sensor class, source, recovery and stale tap checks in operator_content_checks, scripted Degraded and warning states in both presentations, and paired measurement loss and explicit Resume in test_5_sensor_fault. TEST-011 remains partial. Controller-emitted Degraded, named restrictions, a dedicated event action and target evidence remain open. See [ADR-0013](../07-decisions/0013-explicit-start-and-hot-start.md), [ADR-0014](../07-decisions/0014-live-hot-start-confirmation-and-sensor-faults.md). Known implementation gaps (furnace `docs/architecture/hmi-reference.md` HMI-DIFF-01/-02/-03/-06/-07): the labs' simulated controller evaluates an open proposal again only at Confirm, not while it is open (against a controller the Zephyr application has the proposal and its invalidation since Phase 21 M21-7b, `furnace_hmi_operator_start_check`); authored COOL stages and a leading delayed-start Hold remain in the labs; Cyrillic glyphs come from a Tektur fallback of the font since WI-H10 (ADR-0012, below). Closed in M21-7b: 18 stages in both presentations (`furnace_hmi_operator_library_check`, two stage pages; the web demo's limit by inspection), and names of 31 characters in up to 124 bytes in the keyboard, the editor and the save request (`furnace_hmi_operator_library_command_check`) and in the running program's name (the dashboard tests); the web demo's keyboard limit of 31 is checked by its smoke test. Closed in M21-7d-2 (draft): the labs' simulated controller answers a Start by the controller's rules (start stage at the measured temperature, estimate, advisory duration, refusals), so both labs show the controller's proposal panel, its Confirm and Cancel, a new revision and a withdrawal at Confirm, the duration acknowledgement and the refusals, and ask the save acknowledgement (`desktop.ui_lab_smoke`, including the simulated controller's reasons 6, 8, 9, 10, 11, 12, 23, 26, 27 and 28 by its interface; the `start-proposal` capture's geometry check; the web demo's smoke test). Closed for REQ-FUN-020 in WI-H10 (draft, owner decisions 2026-11-30): Cyrillic program names are drawn by the font's cap-height-matched Tektur fallback and the touch keyboard offers the Bulgarian BDS layout behind a build configuration (`CONFIG_FURNACE_HMI_CYRILLIC_KEYBOARD`, off by default): `cyrillic_checks` in the operator content checks (switch key only with the toggle on, the typed UTF-8, 31 characters counted by character, every Cyrillic glyph resolved through the font chain, a Cyrillic name on the Programs list and the Running page) and the web smoke test with `?cyrillic-keyboard=1`; `build_fonts.py --check` covers the fonts. Not verified: the layout with a Bulgarian operator, and the Zephyr build with the Kconfig symbol on. |
| REQ-FUN-024; TEST-012 | Hold presentation scenarios from scripted controller Hold progress in both presentations, then controller integration tests against the shared specification | Host evidence (WI-H03, HMI 4592fbd). `hold_observation` decodes and clears the optional group, `running_program` checks the dashboard, `furnace_hmi_operator_lifecycle_check` and `tools/hmi_web_demo_workflows.cjs` exercise all six states and requalification. `test_1b_hot_start_into_hold` checks controller entry, Pause and Resume. Geometry captures `hold-active` and `hold-interrupted`. Review and target checks pending ([ADR-0015](../07-decisions/0015-hold-qualification-and-treatment-time.md), [ADR-0016](../07-decisions/0016-program-execution-presentation.md)). |
| REQ-FUN-025; TEST-013 | Execution presentation scenarios from scripted controller status and events in both presentations, then controller integration tests against the shared specification | Partial (WI-H03, HMI a61e0e7). `ramp_observation`, `running_program`, `furnace_hmi_operator_lifecycle_check` and the browser workflows exercise ramp progress, holdback, deviation, target wait and delay. The paired hot-start workflow checks controller readings and Pause. Outcome, pause-reason and rejection coverage require separate review. See [ADR-0016](../07-decisions/0016-program-execution-presentation.md). |
| REQ-FUN-026; TEST-014 | Fault and diagnostics presentation scenarios from scripted controller status and events in both presentations, then controller integration tests against the shared specification | Requirements only ([ADR-0017](../07-decisions/0017-fault-classes-and-control-diagnostics-presentation.md)). Known implementation gap: no latched-fault or protective-trip view; the simulator treats every stop as resumable; no transition-deviation or diagnostics presentation. |
| REQ-FUN-027; TEST-015 | Fault-manager and Hold-approach presentation scenarios from scripted controller status, entries and events in both presentations, then controller integration tests against the shared specification | Requirements only ([ADR-0018](../07-decisions/0018-fault-manager-and-hold-approach-presentation.md)). Known implementation gap: no fault entry list or acknowledgement command; simulated sensor warnings are resumable; no Hold-approach presentation. |
| REQ-FUN-028; TEST-016 | Duration, decision and runtime presentation scenarios from scripted controller proposals, status and events in both presentations, then controller integration tests against the shared specification | Partial (WI-H03, HMI a61e0e7). Program clocks, chamber identification, overrun and runtime-limit stop are exercised in the native operator and browser tests. The paired hot-start workflow compares all five clocks and checks the Pause exclusion. Other TEST-016 items, including fault categories and excursion counts, remain outside this evidence. See [ADR-0019](../07-decisions/0019-duration-decisions-and-runtime-presentation.md). |
| REQ-FUN-029; TEST-017 | Diagnostics presentation scenarios (Device log, system health, recording schedules) from scripted controller diagnostic data in both presentations, then controller integration tests against the shared specification | Partial (Phase 21 M21-7c, draft): the Device log and Health from the controller's `EVENT_HISTORY_PAGE` and `HEALTH` ([ADR-0020](../07-decisions/0020-diagnostics-presentation.md); furnace WI-I08). Evidence: client scenarios in `tests/client/controller_client_tests.c` (health; history read, BUSY, lost, stale and repeated pages, failed, unavailable and silent logs, link loss, session change), `furnace_hmi_operator_diagnostics_check` (900-924), the UI-lab captures `device-log` and `device-health`, the web smoke test, and `test_e_device_log_and_health` against firmware `link_pty`. WI-H13-c1 (draft): filters by severity, controller start, run and period, Summary counts and fault details with the current state; evidence: the five filtered-read client scenarios, `furnace_hmi_operator_log_filters_check` (1400-1432), captures `device-log-filters`, `device-log-filtered`, `device-log-summary`, the web smoke test and `test_j_filtered_history`. WI-H13-c2 (draft): Device > Health as a dashboard of five sections with their decoded parts, unknown never healthy and this display's link apart; evidence: the client scenarios "health conditions" and "handshake to current", `furnace_hmi_operator_health_check` (1100-1131), captures `device-health`, `device-health-<section>` and `device-health-runtime-stale`, the web smoke test and `test_e_device_log_and_health`. Gaps: export (SD-25); per-sensor diagnostics and a service interval (not on the wire); recording schedules (furnace WI-I09, Phase 24); runs named by ID (CTRL-EVENT-NAMES); the labs simulate the controller's log from their own events. |
| REQ-FUN-006; REQ-NFR-001, REQ-NFR-002, REQ-NFR-003; PROTO-006 | Interaction latency and priority under load (`TEST-006`) | Partial, WI-H07 8cca2bf. `stop_during_history` holds a page until the Stop result. `test_3_manual` measures first-pass feedback, matching acceptance and cooling under background history load. See STATUS for samples. Other loads, event delivery and physical latency remain open. |
| REQ-FUN-008 through REQ-FUN-012; REQ-FUN-014; REQ-NFR-006, REQ-NFR-007 | Model/formatting/graph scenario tests (`TEST-007`) | Partial host-only evidence: bounded dashboard observation model and planned/measured graph presentation exist; program semantics, persistence, controller agreement, and production graph behavior remain unimplemented |
| REQ-FUN-013 | Catalog completeness and invalid-ID tests on the [host](../../tests/host/ui_strings_smoke.c) and [Zephyr](../../tests/zephyr/foundation/src/main.c), plus desktop source review | Partial foundation evidence: initial English proof strings are separated in the [catalog](../../app/hmi/presentation/strings/); production-screen coverage and additional locales are not implemented |
| REQ-FUN-009; REQ-NFR-006, REQ-NFR-007 | Host-only semantic UI-lab scenarios and trajectory presentation smoke at 640 x 360, then accepted-semantics/controller-agreement tests (`TEST-007`) | Partial host-only evidence: denser rectangular axis/grid with numeric range labels, solid planned path, solid measured segments above it, unavailable-value gaps, synthetic color-coded preview-stage nodes, and overrun-only domain expansion render in the canonical UI-lab smoke. Manual 800 x 480 review, controller agreement, and production telemetry semantics remain deferred. |
| REQ-FUN-015 | Ownership/permission contract tests per future operation | Operations intentionally not designed |
| REQ-NFR-005, REQ-NFR-009 | Host simulator and declared Zephyr target builds (`TEST-008`) | Foundation build evidence tracked in [status](../09-progress/STATUS.md) |
| REQ-NFR-008; ARCH-INV-011 | Health-supervisor design review and fault-injection tests | Watchdog production logic intentionally deferred |
| PROTO-001 through PROTO-009 | Protocol vectors, codec/framer tests, lifecycle and fault-injection suites (`TEST-004`) | Requirements only; no wire schema approved |

When adding a test, link its stable path or target here rather than copying the
requirement text. When changing behavior, update the requirement, ADR (if
consequential), implementation, test, and this mapping in one change.

## Graphite host presentation evidence - 2026-09-09

**Fact:** [Native verification](../09-progress/GRAPHITE_UI_VERIFICATION.md)
adds 165 inspected captures and `desktop.ui_lab_visual_geometry` alongside
`desktop.ui_lab_smoke`. This supplies partial host evidence for REQ-FUN-003
(Program lock/Manual navigation), REQ-FUN-009 (planned/measured graph) and REQ-FUN-013 (shared English
string catalog), REQ-FUN-017 (editor fields and local draft containment),
REQ-NFR-002/006 (Stop priority and invalid observations), and
ARCH-INV-005 (owner-only rendering and callback cleanup). It does not establish
physical touch performance, controller validation, production request latency,
protocol recovery, persistence, or safety. Those intended tests remain pending.

## Settings host-only presentation evidence - 2026-09-14

**Fact:** The host-only LVGL Settings route now supplies partial presentation
evidence for REQ-FUN-010, REQ-FUN-013, REQ-FUN-015, REQ-NFR-001,
REQ-NFR-004, REQ-NFR-006, ARCH-INV-001, ARCH-INV-005, and ARCH-INV-007.
The focused smoke path exercises numeric editing, unsaved navigation,
Display paging/save, and scoped reset confirmation. Native capture coverage
exercises the default Settings page, Display page 2, Date & time, Connections,
and Maintenance at 800 x 480 with zero geometry errors.

This evidence is limited to HMI-local presentation and simulated outcomes. It
does not establish controller validation, persistence/recovery, protocol
lifecycle, clock ownership, connectivity, deletion, restart, physical touch,
or safety behavior.

## Device host-only presentation evidence - 2026-09-14

**Fact:** The native LVGL Device route supplies partial presentation evidence
for REQ-FUN-010, REQ-FUN-011, REQ-FUN-013, REQ-FUN-016, REQ-NFR-004,
REQ-NFR-006, ARCH-INV-001, ARCH-INV-004, ARCH-INV-005, ARCH-INV-007,
PROTO-008, and PROTO-010. The route covers the five proposed Device
categories, generic component/task rendering, filters, three-row pagination,
read-only details/history/info, stale/unavailable states, and dirty Settings
navigation containment.

The editable host-only catalogue at
`simulator/ui_lab/data/device_service_catalogue.txt` is loaded before LVGL
startup, parsed into bounded records, and copied beside each build by CMake.
Changing an interval in that file changes the rendered cards without a
component-specific renderer branch. Direct native smoke verifies catalogue
backed interval display, all Device categories, filters, details, notices,
history, info, and the Settings guard. The complete host UI-lab preset passes
10/10 at 800 x 480, 800 x 640, and 1024 x 600; Device capture geometry reports
zero errors at each size.

This remains host-only HMI presentation evidence. It does not establish the
controller-owned catalogue/counter source, service-policy evaluation,
revision/session transport, persistence, history authority, protocol
lifecycle, manufacturer intervals, physical touch, or safety behavior. ADR-0011
remains Proposed and those production tests are pending.

## Programs host-only styling evidence - 2026-09-15

**Fact:** The native LVGL Programs library, Program details and Program stages
routes now supply partial presentation evidence for REQ-FUN-002, REQ-FUN-003,
REQ-FUN-009, REQ-FUN-012, REQ-FUN-013, REQ-FUN-014 and REQ-FUN-017;
REQ-NFR-004 and REQ-NFR-006; and ARCH-INV-001, ARCH-INV-005, ARCH-INV-007,
ARCH-INV-009 and ARCH-INV-010. The implementation preserves existing
six-card/nine-stage paging, graph-node and editor routing, full-card targets,
Load-before-Start meaning, illustrative graph values and local preview
boundaries while applying the approved neutral cards, aligned facts, toolbar
pagination, restrained Delete action and outlined stage badges.

The native MSVC UI-lab build and complete CTest preset passed 10/10 at 800 x
480, 800 x 640 and 1024 x 600. The native capture geometry check reported zero
errors at every size. This is presentation-only evidence: it does not establish
controller-owned program truth, validation, persistence, protocol behavior,
thermal/safety behavior or physical touch performance. Manual native image
inspection was unavailable because the local image viewer could not open the
generated BMP captures.

## Programs visual and keyboard refinement evidence - 2026-09-15

**Fact:** The follow-up supplies partial host-only evidence for REQ-FUN-002,
REQ-FUN-003, REQ-FUN-009, REQ-FUN-013 and REQ-FUN-017; REQ-NFR-004 and
REQ-NFR-006; and ARCH-INV-001, ARCH-INV-005, ARCH-INV-007, ARCH-INV-009 and
ARCH-INV-010. It covers Delete labels on text and numeric keyboards, active
Shift feedback, closed number/symbol cycling, larger centered Program titles,
a drawn five-point favourite star, opaque View stages styling, graph-axis
clearance, and centered background statistic cards without separators.

The native MSVC build, complete CTest suite and capture harness passed 10/10
at 800 x 480, 800 x 640 and 1024 x 600; all native capture geometry checks
reported zero errors. The evidence remains presentation-only and does not
establish controller ownership, protocol behavior, persistence, safety,
embedded LVGL integration or physical touch performance.

## Running time control outline evidence - 2026-09-15

**Fact:** The native and browser implementations retain the elapsed/remaining
time button and its local toggle, while removing the trailing swap glyph and
background fill. The control is now transparent with a colored blue border.
This supplies additional partial host-only evidence for REQ-FUN-009,
REQ-FUN-013 and REQ-NFR-004/006, and ARCH-INV-001 and ARCH-INV-005.

Native MSVC builds, complete CTest suites and capture geometry checks passed
10/10 at 800 x 480, 800 x 640 and 1024 x 600. The standalone HTML script syntax
and targeted running-time style assertions also passed. Browser
interaction/capture was not rerun for this presentation-only edit. This does
not establish embedded LVGL integration, physical touch performance, controller
ownership, protocol behavior, persistence or safety.

## Running/program control styling evidence - 2026-09-16

**Fact:** Removed the secondary power Estimate caption; flattened the native
and browser Running Graph/Split/Furnace selectors to text plus an active
colored bottom border; matched quick-launch width to one bottom-nav item;
filled the Program detail View stages and Delete actions; and aligned browser
stage-type and numeric plus/minus colors with native LVGL.

Native MSVC builds and complete CTest suites passed 10/10 at 800 x 480,
800 x 640 and 1024 x 600; native capture geometry checks reported zero errors.
Standalone HTML syntax and targeted style assertions also passed. Browser
interaction/capture was not rerun for this presentation-only edit. This does
not establish embedded LVGL integration, physical touch performance, controller
ownership, protocol behavior, persistence or safety.

## Controller clock evidence - 2026-11-24 (Phase 21 M21-7e-2, draft)

**Fact:** REQ-FUN-011's clock part against the controller (furnace API-13, interface "Clock"):
the client keeps the controller's clock from `STATUS` and from `CLOCK_RESULT`, and a `STATUS`
captured before a set does not undo it (`host.controller_client`, "controller clock"); Settings >
Date & time shows the controller's time to the minute in UTC, "Not set" while the controller
reports it unknown and "Unavailable" without a controller clock, and Set date & time sends
`CLOCK_SET` and shows the controller's answer (`furnace_hmi_operator_clock_check`, desktop and
Zephyr); the Zephyr converter advances the reading to now across the uptime's wrap; the operator
workflow `test_g_controller_clock` sets and reads the clock of firmware 7e-1's `link_pty`. The
labs show their simulated clock in UTC (the web demo through UTC getters, its smoke test with a
summer-time instant). Review fixes: the time only while the link is current and within the
controller's range, the redraw scope, an unanswered set not called "not set", Set off on an
unknown clock's placeholder, the year limits and an out-of-range answer
(`furnace_hmi_operator_clock_check`), and the range's edges against the controller
(`test_g_controller_clock`).
This does not establish a hardware clock (furnace HW-BLOCK-013) or a time zone other than UTC.

## Paired workflow evidence · 2026-12-14

Firmware WI-I01 and WI-H07, HMI `ed8a7be` with controller `239ee46` over the
simulated serial link. Client 14/14 and operator 9/9 passed, no skips.
This includes the seven-stream recording check, W6b recurring quality fault
under a Continue cover and W10 link loss with reconnection. See the 14 December
entry in `docs/09-progress/STATUS.md` for provenance and the limitation of
the earlier #44 and #46 reports. Existing reconnect coverage does not prove
every TEST-011 safeguard. HMI-COVER-FAULT-LIST and physical integration remain open.

## Operator workflow evidence - 2026-11-24 (Phase 21 M21-8, draft)

**Fact:** furnace WI-H07's host workflows through the HMI's own screens against the controller:
`tests/zephyr/operator_workflows` taps the shared operator screens, runs the application's GUI pass
(`app/zephyr/src/gui_host.c`) and controller link, and checks both what the controller reports and
what the screens show, against firmware 7e-1's `link_pty` (`tools/controller_workflow_check.py
--suite operator`): program edit and save (a 31-character name, Heating and Hold, revision 2,
delete), a hot start with its confirmation (an explicit Start only, furnace START-10), Pause,
Resume, Stop with the final cooling, contained navigation, the quality decision with Continue, a
sensor loss that pauses the session with its assistance countdown and is resumed once the
measurement is qualified again (furnace SENS-10, WI-E13; the latch after the assistance time is the
firmware's host tests'), Manual for the controller's longest session, link loss and
reconnection during a session, a protective trip that is not offered for recovery, and the Device
log. `tools/hmi_web_demo_workflows.cjs` runs the same operator steps in the web demo against its
simulated controller, for parity only. This does not establish recurrence summaries (furnace
WI-F03), an operator end of the final cooling, the production link, or anything on hardware.

## Wire 0.17 presentation evidence - 2026-11-30 (WI-E15, WI-F03)

Owner decisions of 2026-11-30, on the codec synced to wire 0.17 (firmware PR #86): the pause banner
counts a measurement-loss pause down (WI-E15), and the cover counts of a Continue are shown
(WI-F03).

| Behaviour | Where it is checked |
|---|---|
| A paused run counting its assistance time shows "Measurement lost - the run ends in m:ss unless the measurement returns" on Running and on Manual; it follows each observation without rebuilding the page; a value that is not current, or a lost link, shows "Unknown"; nothing shows when no time counts | `tests/presentation/operator` (`assistance_countdown`, `cover_manual`, `cover_running`); `check_assistance_and_cover` in the UI lab smoke test; `tools/hmi_web_demo_p1_smoke.cjs` |
| A completed or stopped run shows "Covered repeats: n" when n is current and above zero | the same checks (`covered_summary`) |
| The Faults dialog tells per entry "Continued for this run", or "n repeats were covered", with "cover used up" when a cover ran out, and follows a change of the counts | `cover_dialog`; the UI lab check; the web smoke test |
| Both cases can be played in both labs | UI lab scenarios `measurement-lost` and `covered`; web demo scenarios of the same names |

Limits: host and lab checks only. The countdown, the counts and the Resume rules are the
controller's; the labs and the demo simulate them (the demo ends nothing at zero). The web demo
cannot start a Manual run in a measurement-loss pause; the Manual page shows the same notice
through the shared code and the screen checks.
