# ADR-0020: Diagnostics presentation: controller-backed Device log, health dashboard and recording schedules

- Status: Accepted (product-owner mandate) for the behavior below; operations, fields and screen placement Proposed
- Date: 2026-10-26
- Owners: product owner; HMI and Control CPU maintainers
- Governing requirements: REQ-FUN-029, TEST-017, REQ-FUN-010, REQ-FUN-011, REQ-FUN-027, ARCH-INV-001, ARCH-INV-004, PROTO-007; furnace DIAG-06…DIAG-14, API-10, API-01, FAULT-07
- Relates to: [Device screen proposal](../03-hmi/DEVICE_SCREEN_PROPOSAL.md), [ADR-0018](0018-fault-manager-and-hold-approach-presentation.md) (fault entries and history)

## Context

**Fact:** on 2026-10-26 the product owner required a comprehensive diagnostic system for the finished controller. The furnace repository records this in `prompts/18-p14-review-merge-logging-audit.md` and the audit `docs/architecture/diagnostics-logging.md`. The controller will record three things:

- events when they happen;
- periodic telemetry streams, each with its own interval;
- health information, with separate check, snapshot and publication periods (furnace DIAG-06…DIAG-14).

Clients read health status and paginated history and update permitted recording preferences through furnace API-10. The owner approved that logging and health monitoring have separately configurable timing, and that different periodic logging streams have independent recording intervals.

**Fact:** the owner also required the HMI to include diagnostic functionality, not merely receive events:

- an event-log viewer;
- a system-health dashboard;
- separate recording-schedule controls validated by the controller.

There are no accounts or authorization tiers.

**Fact:** the labs already have a Device screen (Overview, Device log, Maintenance, Service history, Device info) against simulated data, with a one-month simulated Device log. There is no health dashboard and no recording-schedule control. Controller work is in the backlog as CTRL-EVENTS and CTRL-EVENT-LOG. The furnace plan schedules the following:

| Furnace item | Phase | Content |
|---|---|---|
| WI-I08 | 20 | Basic diagnostic API |
| WI-H12 | 21 | Basic controller-backed Device log and health overview |
| WI-I09 | 24 | Complete diagnostic API |
| WI-H13 | 25 | Full viewer, dashboard and recording schedules |

## Decision drivers

- The controller owns history, health, counters, clock and diagnostic settings (ARCH-INV-001, REQ-FUN-010, REQ-FUN-011).
- A restarted HMI reconstructs from controller data, never from its own history (ARCH-INV-004).
- Unknown or unmonitored parts are never shown as healthy (Device screen proposal).
- Large history reads must not starve commands, faults or status (PROTO-007).

## Options considered

1. **The HMI keeps its own log of received events.** This works without a history query, but it loses everything recorded while the link was down or the HMI was off, and contradicts ARCH-INV-004.
2. **The controller history, read on demand (selected).** One authoritative record; works after restarts and link loss; needs paged queries.

## Decision

- **Device log.** Becomes a viewer of controller history:
  - filters by category, severity, time range and run/session;
  - occurrence counts and fault details;
  - paged browsing bound to a controller history revision, so pages never mix;
  - active and historical faults distinguished;
  - export where the controller supports it.

  The one-month window of the labs is a presentation assumption, not a retention decision (furnace SD-22).
- **System health.** Overall controller status and subsystem health, each with validity: sensors, actuator, fan where reported, link, storage, runtime. Current warnings and faults, runtime and communication diagnostics, and relevant maintenance statistics are shown alongside. An unknown or unmonitored subsystem is shown as unknown. **Proposal:** extend the Device Overview and add a health category only if the content does not fit; placement is decided with the implementation in both presentations.
- **Recording schedules.** Separate controls for:
  - health reporting;
  - periodic temperature logging;
  - control-performance logging;
  - other controller-supported streams;
  - the HMI's own history display interval.

  Values, bounds and writability come from the controller, which validates every change (furnace DIAG-13). Engineering-only items are shown read-only. Any operator may change the operator-adjustable items; there are no accounts.
- **Link loss.** Diagnostics are shown as stale. The HMI never implies that recording stopped, because the controller keeps recording (furnace DIAG-14). The HMI never synthesizes history or health it did not receive.
- **Placement (product owner, 2026-11-30, furnace WI-H13):**
  - the recording settings go in a new **Settings > Recording** tab;
  - the stored run records go in **Programs > Run history**: a list, then one record with its stages and its temperature trace;
  - the log filters and the health dashboard follow in a later slice.
- **Recording settings as built (WI-H13-b1):**
  - The controller's streams are read when the tab opens; `DIAG_CONFIG` and `RECORDING_CHANGE` are in the wire 0.17 amendment.
  - Each stream shows its interval with its bounds and its on/off. An operator-adjustable stream opens a keypad in whole seconds and toggles on a tap; both send `RECORDING_CHANGE`, and the controller's answer is shown on the stream.
  - An engineering-only stream is shown only. The event log is shown as always on.
  - Execution holds the Running and Manual pages, so the tab is not open during a run. The controller refuses a change then anyway (`SESSION_ACTIVE`), and the refusal is shown.
  - The labs and the web demo simulate an adjustable trace and engineering-only health snapshots. These are simulation values; the defaults and bounds are still SD-23.
- **Run history as built (WI-H13-b2):**
  - Programs has a **Run history** button. It is shown even when the library is not known, because the run records do not depend on the library.
  - Opening Run history lists the controller's stored runs, newest first: the start time (or "Time not set"), the program name or "Manual session", the outcome (a run cut by a restart is "Interrupted by a restart; not resumed") and the duration. Refresh lists them again.
  - Tapping a run opens it by its sequence. Until that record arrives, no other run is shown in its place.
  - A run has two views:
    - **Trace:** a chart of the setpoint and the highest and lowest measured temperature per point, beside the facts (start, outcome, duration, processing time, paused time, start temperature, record state);
    - **Stages:** each stage's kind, target, result, duration and largest deviation.
  - A run no longer stored, a controller without run records, a failed read and an empty history are each said as such, never shown as empty.
  - The labs and the web demo simulate three runs. These are simulation values.
- **Device log filters (product owner, 2026-12-01, furnace WI-H13-c):** the group tabs stay; a Filters dialog sets severity, controller start, run and period; a List/Summary toggle counts repeated events; fault details say whether the fault is current; the health dashboard reworks Device > Health into sections (sensors, runtime, communication, storage and recording, maintenance).
- **Device log filters as built (WI-H13-c1):**
  - Severity, controller start and run are asked of the controller (`EVENT_HISTORY_REQUEST`), so older matching entries are found; a run is its controller start and the monotonic range from its first entry read until the next run of that start begins. The period is judged by the HMI on the controller's clock; entries without a date are left out and that is said.
  - The screens also judge every filter on the entries they hold, so the list matches the filters while a read runs and in the labs.
  - The starts and runs offered are those of the latest read over every start and severity.
  - Summary groups the listed entries by event and subject. Its counts are of the entries read, never of the whole log; the dialog says so.
  - A fault entry's details show the controller's fault list state for that fault and source: active, latched, still listed, or not a current fault.
  - A filtered read searches the newest 480 entries of each log; this is a provisional HMI value until the log capacities are known (furnace SD-22, PCB-25).
- **Health dashboard as built (WI-H13-c2):**
  - Device > Health shows the overall state, the fault counts and five section cards: Sensors, Runtime, Communication, Storage & recording, Maintenance. A tap opens a section's parts; Back returns.
  - Runtime (control loop, the four threads, configuration, uptime, reset cause), Communication (the controller's link) and Storage & recording (storage, recorder, event log) take their worst part, ranked as the controller ranks its overall state (FAULT, WARNING, UNKNOWN, OK), and name it. A subsystem not reported is UNKNOWN, never OK.
  - Each detail is decoded as the controller interface defines it (furnace interface, Diagnostics); a code this HMI does not know is shown as a number.
  - Sensors: HEALTH has no sensor subsystem, so the section shows the controller's `measurement_state` from STATUS, with an HMI colour mapping (QUALIFIED OK; UNQUALIFIED, STALE warning; INVALID, QUALIFICATION_FAILED fault; startup qualification unknown). The controller's `warning_active` keeps the section at WARNING ("Warning active") even when the measurement is qualified, until the controller clears it. The temperature is shown only when qualified. Per-sensor diagnostics are said not to be reported.
  - Communication shows this display's connection, protocol and link errors apart from the controller's link subsystem; they are never merged.
  - Storage & recording adds the fault record store (`store_readiness`) and the recording streams.
  - Maintenance shows service hours and controller starts; the service interval is said not to be reported.
- **Wire 0.18 subsystems as built (furnace WI-J12-a, 2026-12-03, draft):**
  - HEALTH carries up to 16 subsystems; the controller adds `SENSORS` 11, `ACTUATOR` 12, `FAN` 13 and `WATCHDOG` 14.
  - Sensors gains the "Sensor channels" part (the chamber state, faulted channels by the controller's numbers, excluded channels, a supervisor trip, aged or lost since the start). Its card stays the measurement unless the sensor channels are worse; then it names them, so a trip under a qualified measurement is never shown as fine.
  - A sixth card, **Outputs**, takes the grid's free place: "Heater outputs" (commanded SSR and contactor, a write failure, contactor closes) and "Fan" (command, a Stop's force, failed writes). Without feedback both are UNKNOWN and say "no feedback". Placement is the agent's default, open to the owner.
  - Runtime's "Reset cause" fact becomes the "Watchdog and reset" part (no watchdog yet, the reset cause, unusual when the controller says so), so Runtime keeps eight rows.
- **Seven recording streams as built (furnace WI-J12-b, wire 0.18 amendment, 2026-12-03, draft):** `DIAG_CONFIG` carries up to 8 streams. Settings > Recording names the furnace's grouped DIAG-08 streams (Sensor temperatures, Heater and fan outputs, Run progress, Link statistics, Runtime statistics) after the trace and health snapshots, two per page with the same three-row layout, the event log's row below them and a pager beside it when there is more than one page. Page size and names are the agent's default, open to the owner.
- **Robustness records in the Device log (furnace WI-J12-c, 2026-12-03, draft; no wire change):** the controller summarizes a flapping source in one record per window (event 3, furnace ADR-0011 amendment) and records a storage write class that fails or works again (34) and a log's lost entries (35). The Device log names them: "<source>: <n> more changes" (a sensor channel, the operator display link, sensing, measurement, saving a class, or the fault's title), "Saving <class> failed" / "works again", "<n> entries of the <log> lost". They are filtered like any entry (alarms by category and severity). Texts are the agent's default, open to the owner.
- **Still open:** retention (furnace SD-22); the default intervals and bounds (SD-23); export path (SD-25); the record count and trace size (SD-24).

## Consequences

- The simulated Device log and Overview are replaced in Phase 21 (furnace WI-H12) and completed in Phase 25 (WI-H13). Web demo and LVGL parity apply.
- Recording-schedule controls are controller-owned settings under REQ-FUN-010, not HMI preferences. Only the HMI history display interval is HMI-owned.
- The HMI's own health supervision (REQ-NFR-008, ARCH-INV-011) stays separate from controller health. The dashboard may show HMI link state but does not merge the two.

## Verification and follow-up

- TEST-017 scenarios from scripted controller diagnostic data in both presentations; then integration against the furnace diagnostic API.
- Update this ADR when the furnace interface specification defines the diagnostic operations.

## Review record

Documentation only, from the owner's request. No UI, simulator, firmware, font or build file changed. Awaiting owner review of the planning pull requests in both repositories.
