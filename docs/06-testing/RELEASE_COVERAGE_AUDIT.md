# HMI release coverage audit (furnace WI-H11)

## Recheck on 2026-12-14

Compared HMI main `ed8a7be315c7f6c3be5503855576b7eac2c4e05e` with
firmware main `239ee4608390d0ec2a9d6894939a876b3abddc6b`. Both matched
their remote heads. The firmware stack records the clean pairing in
`docs/verification/WI-I01-2026-12-14-host-workflows.md`. This review used
that run and checked the named workflow sources. It did not repeat the
pairing or grant release acceptance.

| Evidence | Main pair | Unmerged HMI evidence |
|---|---|---|
| Paired workflows | 14/14 client and 9/9 operator, no skips | 14/14 and 10/10 at 8cca2bf. The additional operator workflow is `test_1b_hot_start_into_hold`. |
| Start, WI-H07 | Hot start and link loss have separate workflows | 9fa48af checks stale intent, reconnect and restart. Full TEST-011 stays open. |
| Hold and runtime, WI-H03 | The wire supplies progress and clocks. The original live reading gaps still apply to main. | 4592fbd covers Hold, a61e0e7 covers ramp and runtime readings. Remaining outcomes need review. |
| Sensor warnings, WI-H03 | Firmware `app/api/src/status_map.c` reports Normal only | 51bc8e9 shows scripted Degraded and paired measurement loss. Restriction meanings and model policy remain open. |
| English labels, WI-H11 | Running already checks Est. power kW in both labs. The original document-only assessment missed that evidence. | 91aac03 checks Celsius and estimated kW in Running and Manual, rejects a second Estimate caption and checks unavailable controller power. |
| Priority, WI-H07 | The Manual workflow covers Stop without explicit history load | 8cca2bf exercises Stop during history reads. Other loads, event priority and physical timing remain open. |
| Recurring quality fault, WI-F03 and WI-H07 | `test_4b_quality_recurrence_under_cover` passed. The browser has no cover budget. | HMI-COVER-FAULT-LIST needs a refresh decision. No browser parity claim. |

The requirements register still has 29 functional, 9 nonfunctional and 12
protocol rows. The integration backlog now has **48** rows including
E2E-FAULTS. Since the original sweep, HMI-A06-STORED-PREVIEW was decided
(check on opening) and HMI-COVER-FAULT-LIST was added. The original workflow
inventory included documented and browser scenarios as well as paired
tests. The paired pass counts cannot replace its coverage classifications.

## Original 2026-12-03 audit at HMI b24d87d

Historical counts only. The original row-level classification is held with
HMI PR #45. This recheck covers changes and cited gaps. It does not rescore
the full historical inventory.

137 rows were reviewed. 48 are covered by an automated test, 67 partly covered, 16 have no evidence, 2 are only described, and 4 are deferred by an existing record.

| Source | Rows | Covered | Partial | Missing | Document only | Deferred |
|---|---|---|---|---|---|---|
| REQ-FUN (REQUIREMENTS.md) | 29 | 3 | 24 | 1 | 1 | 0 |
| REQ-NFR | 9 | 0 | 4 | 3 | 1 | 1 |
| PROTO | 12 | 6 | 5 | 1 | 0 | 0 |
| Controller integration backlog | 47 | 8 | 25 | 11 | 0 | 3 |
| Workflows (operator, client, web, documented) | 40 | 31 | 9 | 0 | 0 | 0 |

## Gaps that need a decision

| Gap | Rows | What has to be decided |
|---|---|---|
| COOL in the program editor | REQ-FUN-017, PROTO-011 | REQUIREMENTS.md lists COOL drafts and the screens still have COOL actions (`operator_screens.c:161-163`), while the implementation plan and WI-H02 say no authored COOL (furnace CFL-01, WI-A08). Remove the actions and amend the requirement, or keep COOL for WI-A08 |
| Run reuse | REQ-FUN-012 | Whether "reuse a run as a new draft" is in the first release; no action or work item exists |
| Service-period policy | REQ-FUN-016, PROTO-010 | The one-time acknowledgement has no controller support; furnace SD-20 made service hours first-release but did not define a service period |
| Light request | CTRL-LIGHT, documented Light workflow | No work item and no test; whether the first furnace has a light (hardware) |
| HMI health supervision | REQ-NFR-008 | Deferred only in TRACEABILITY; needs a recorded decision or a work item |
| Open backlog designs | HMI-BACKGROUND-COOLING, HMI-MANUAL-COOLING-TARGET, HMI-IDLE-INHIBIT, CTRL-COOLING, CTRL-SETPOINT, CTRL-EVENT-NAMES, CTRL-ALERTS | Each row is open in the backlog without an owner decision |

## Record corrections and remaining work

TRACEABILITY.md now distinguishes test evidence from missing scenarios for
the controller path, editing, Manual, history, reset and restart, faults,
runtime, diagnostic recording and protocol. Diagnostics checks are named
by function. PROTOCOL_REQUIREMENTS.md includes PROTO-012. The run-record
workflow is `test_cd_run_records`.

The original sweep found 13 requirements and 42 of 47 backlog rows without
a named work item. Those counts are historical. Reconcile all current IDs
with work items and reviewer-approved exclusions before release. No open
scope question above has been treated as an exclusion.

## Evidence

The full row-by-row table, with file and line for each claim, is kept with this audit's pull request. Main test sources: `tests/zephyr/operator_workflows`, `tests/zephyr/controller_workflows`, `tests/client/controller_client_tests.c`, `tests/client/controller_dashboard_tests.c`, `tests/presentation/operator/src/operator_content_checks.c`, `tools/hmi_web_demo_workflows.cjs`.

Not verified in this audit: the wire-conformance vector contents, the mutation counts claimed in TRACEABILITY, and the screenshots.
