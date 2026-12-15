# Protocol requirements

The normative constraints are `PROTO-001` through `PROTO-012` in the
[requirements register](../00-project/REQUIREMENTS.md#protocol-requirements).
Since 2026-11-10 the wire format is the controller's 0.x draft series
([ADR-0007](../07-decisions/0007-serialization-and-framing.md)), and the HMI uses
a pinned copy of the controller's codec
([ADR-0009](../07-decisions/0009-protocol-source-sharing.md)). UART parameters
and the production link remain open ([ADR-0006](../07-decisions/0006-transport-selection.md)).

## Current interface reference

WI-I06, WI-H07 and WI-I01, 15 December 2026. The controller owns the
[semantic specification 0.17.0](https://github.com/kamenAleksandrov/furnace-firmware-v2/blob/820c325/docs/interfaces/controller-hmi-interface.md)
and [draft wire 0.20](https://github.com/kamenAleksandrov/furnace-firmware-v2/blob/820c325/docs/interfaces/controller-wire-format.md).
The ADR-0009 pin is 820c325. Update both draft peers together. Under D02
STATUS and SNAPSHOT_END carry a session-local fault list revision. The
client keeps the previous list marked outdated until a complete matching
snapshot arrives. A later differing publication while a request is pending
requires a follow-up when the captured list has been overtaken. No change
to event history, Stop semantics or controller authority.
The client selects advice by fault ID. INHIBITED retains its aggregate
meaning. START_REQUEST stays 32 bytes. The 1024-byte bound is payload only.
See the [cross-check](https://github.com/kamenAleksandrov/furnace-firmware-v2/blob/95b3203/docs/architecture/interface-1.0-freeze-readiness.md#8-draft-018-cross-check)
for the remaining paired review. 1.x negotiation remains open.

D03 adds support counts to HEALTH. Device → Health → Communication
shows received bytes lost at the controller ring, bytes in rejected writes
and positive driver reports since controller startup. Each saturates at
4,294,967,295. A single report can cover several flags. No available UART
provider means “Not reported”. Link resets do not erase history for the boot.
A support count alone never raises an operator alarm or changes the LINK
state. Use existing stale-data and connection loss indications. There is
no cross-boot storage or manual reset.

## Required outcomes

The eventual protocol must let the HMI:

- establish communication and identify the current controller boot/session;
- obtain capabilities, setting metadata, and enough authoritative state to
  reconstruct the operator view after restart or missed events;
- submit requests and distinguish rejection, acceptance, resulting state, and
  completion when relevant;
- receive important state/fault events without starvation by telemetry;
- detect stale data and a controller restart;
- transfer larger program/history/diagnostic data without impairing important
  controller work;
- run over production and in-memory simulator transports.
- present a session-bound controller service condition and, when authorized by
  controller policy, submit a correlated acknowledgement intent without
  confusing it with permission to execute a run;
- obtain current-session program-authoring capability metadata before offering
  stage-type/field/range assistance, then submit drafts for authoritative
  validation.

## State recovery baseline

The design shall investigate controller boot/session identity, monotonic state
revision, run and program identity/revision, mode, phase, temperature validity,
setpoint, demand, faults, readiness, capabilities, and setting metadata. This
is a list of required concepts to evaluate, not a message definition.

For service-period preflight, investigate a stable controller gate/reason plus
the counter, due/limit, forecast values, a one-time acknowledgement event
identity, and recorded-acknowledgement visibility necessary for the HMI to
explain a warning. The current snapshot is presentation evidence only; a
confirmation must still be a controller-validated request and can be rejected
if policy or state changes. The HMI must not synthesize a one-time event from
raw counters or regard dismissal as acknowledgement.

Program-authoring capability metadata must state which stage kinds and fields
are currently permitted and their bounds and steps. The first release authors
Heating and Hold only. Final cooling is automatic (owner D05, 2026-12-15).
It is session-scoped observation, not a substitute for validation. A submitted
draft needs a correlated accepted/rejected result with stable reasons suitable
for a specific field or cross-field relationship.

Reconnect follows this semantic sequence:

1. establish a new communication relationship;
2. determine controller/session identity;
3. invalidate incompatible pending requests;
4. mark prior cache data stale;
5. request authoritative state;
6. reconstruct presentation;
7. resume ordinary traffic.

No step authorizes automatic replay of a pre-disconnect command.

## Traffic behavior

- Immediate/event-driven: command outcomes, state transitions, faults, and
  important lifecycle changes.
- Fast periodic: initially near 1 Hz for temperature, setpoint, run state,
  demand, and live graph samples.
- Slow periodic: initially near 5 seconds for counters and slow statistics.
- On request/very slow: detailed diagnostics and history.

Rates are configurable policy, not permanent protocol constants. Appropriate
telemetry may be dropped or coalesced; important outcomes and state/fault
events must retain priority.

## Deliberately unresolved

Serialization, framing, integrity, transaction IDs, version negotiation and
snapshot partitioning now follow the controller's format
([ADR-0007](../07-decisions/0007-serialization-and-framing.md), with its reopen
triggers and its PROTO-010/PROTO-011 gaps). Retry windows in the client and the
transport parameters remain open.
