# HMI release coverage audit (furnace WI-H11)

**As of:** HMI `main` `b24d87d`, 2026-12-03. Furnace work items read from the firmware's `docs/planning/work-items.toml`.
**Method:** a read-only sweep of every HMI requirement, protocol requirement, controller-integration backlog row and workflow against its tests. An agent did the sweep. The main citations were then checked by hand: the TRACEABILITY line ranges, `test_cd_run_records`, the COOL actions in the screens, and the absence of live Hold presentation. Nothing was built or run for this audit.
**Status:** this is an audit, not an acceptance. It names gaps and the decisions they need. It decides nothing, and it does not mark any requirement excluded.

## Result

137 rows were reviewed. 48 are covered by an automated test, 67 partly covered, 16 have no evidence, 2 are only described, and 4 are deferred by an existing record.

| Source | Rows | Covered | Partial | Missing | Document only | Deferred |
|---|---|---|---|---|---|---|
| REQ-FUN (REQUIREMENTS.md) | 29 | 3 | 24 | 1 | 1 | 0 |
| REQ-NFR | 9 | 0 | 4 | 3 | 1 | 1 |
| PROTO | 12 | 6 | 5 | 1 | 0 | 0 |
| Controller integration backlog | 47 | 8 | 25 | 11 | 0 | 3 |
| Workflows (operator, client, web, documented) | 40 | 31 | 9 | 0 | 0 | 0 |

The workflows are well covered: 8 of 8 operator workflows and 13 of 14 client workflows run against the controller simulation. The gaps are in the requirement register and in what the screens present while a run executes.

## Gaps that need work only (no decision)

1. **Live Hold presentation (REQ-FUN-024, CTRL-HOLD-QUALIFICATION).** *2026-12-14 follow-up on WI-H03, branch 4592fbd.* TEST-012 now covers the host implementation. See TRACEABILITY and STATUS for verification limits. **Original audit finding.** The screens show the stage kind only. Hold qualifying, treatment started and the treatment countdown are not presented; they appear only as Device log texts and in run records. The WI-H03 notes say Hold presentation is implemented on main; the code does not bear that out. *Needs:* the controller fields on the wire (check the interface) and a screen and check.
2. **Live run readings (REQ-FUN-025, REQ-FUN-028).** *2026-12-14 follow-up on WI-H03, HMI a61e0e7.* The live readings now have host evidence. See TRACEABILITY and STATUS for coverage limits. **Original audit finding.** Holdback, nominal time, tracking deviation, runtime limit and accepted duration are on the wire (`wire_messages.h:322-324`) but not in the dashboard model.
3. **Degraded mode (REQ-FUN-022, CTRL-SENSOR-FAULT).** *2026-12-14 follow-up on WI-H03, HMI 51bc8e9.* Both presentations show scripted Degraded status. The paired controller emits Normal only. See TRACEABILITY and STATUS for limits. **Original audit finding.** `operating_mode` is decoded by the client and not presented.
4. **Start safeguards (REQ-FUN-018, REQ-FUN-021).** No test shows that no Start is sent after a reconnect or restart, or that Confirm is disabled on stale telemetry.
5. **Celsius, power wording (REQ-FUN-014, REQ-NFR-007).** Only described; a check of the unit and of the removed power caption is cheap.
6. **Latency and priority (REQ-NFR-001, REQ-NFR-003, PROTO-006).** *2026-12-14 follow-up on WI-H07, HMI 8cca2bf.* TEST-006 now covers Manual Stop during history reads in simulation. See STATUS for timing and remaining gaps. **Original audit finding.** No test. The furnace side measures the priority Stop (R2/R3 review); the HMI side has no latency test.
7. **Recurring quality faults (WI-F03, SD-04).** The operator workflow is being added on WI-H07 (`test_9_quality_recurrence_under_cover`); the web demo simulates no cover budget (recorded as a parity gap, as W8).

## Gaps that need a decision

| Gap | Rows | What has to be decided |
|---|---|---|
| COOL in the program editor | REQ-FUN-017, PROTO-011 | REQUIREMENTS.md lists COOL drafts and the screens still have COOL actions (`operator_screens.c:161-163`), while the implementation plan and WI-H02 say no authored COOL (furnace CFL-01, WI-A08). Remove the actions and amend the requirement, or keep COOL for WI-A08 |
| Run reuse | REQ-FUN-012 | Whether "reuse a run as a new draft" is in the first release; no action or work item exists |
| Service-period policy | REQ-FUN-016, PROTO-010 | The one-time acknowledgement has no controller support; furnace SD-20 made service hours first-release but did not define a service period |
| Light request | CTRL-LIGHT, documented Light workflow | No work item and no test; whether the first furnace has a light (hardware) |
| HMI health supervision | REQ-NFR-008 | Deferred only in TRACEABILITY; needs a recorded decision or a work item |
| Open backlog designs | HMI-BACKGROUND-COOLING, HMI-MANUAL-COOLING-TARGET, HMI-IDLE-INHIBIT, CTRL-COOLING, CTRL-SETPOINT, CTRL-EVENT-NAMES, CTRL-ALERTS | Each row is open in the backlog without an owner decision |

## Records to correct (stale or wrong)

These describe the state before Phase 21. Each should be corrected in TRACEABILITY.md when the row is next touched.

- REQ-FUN-001, 002, 004/005, 015, 026, 027, 028 and PROTO-001..009: the cells say "not implemented" or "requirements only"; the client, screens and workflows now implement them (see the evidence column of the sweep).
- REQ-FUN-029: the line ranges cited for the diagnostics, health and log-filter checks (900-924, 1100-1131, 1400-1432) point at other code; the functions start at lines 2467, 2797 and 3117 of `operator_content_checks.c`.
- WI-H13 notes name `test_i_run_records`; the test is `test_cd_run_records`.
- PROTOCOL_REQUIREMENTS.md lists PROTO-001..011; REQUIREMENTS.md defines PROTO-012.

## Register structure

The furnace WI-H items list furnace requirement IDs (PROG, START, API, ...), never HMI REQ-* IDs; only notes link them. A release claim needs each HMI requirement mapped to a work item. 13 requirements and 42 of 47 backlog rows have no work item that names them.

## Evidence

The full row-by-row table, with file and line for each claim, is kept with this audit's pull request. Main test sources: `tests/zephyr/operator_workflows`, `tests/zephyr/controller_workflows`, `tests/client/controller_client_tests.c`, `tests/client/controller_dashboard_tests.c`, `tests/presentation/operator/src/operator_content_checks.c`, `tools/hmi_web_demo_workflows.cjs`.

Not verified in this audit: the wire-conformance vector contents, the mutation counts claimed in TRACEABILITY, and the screenshots.
