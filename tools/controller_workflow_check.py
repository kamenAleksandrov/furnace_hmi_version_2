#!/usr/bin/env python3
# SPDX-License-Identifier: Apache-2.0
"""Run the HMI's operator workflows against the controller over a simulated serial link.

SIMULATION ONLY (Phase 21 M21-5, M21-8). Linux (WSL) only: both programs are native_sim
builds. The controller is the furnace firmware's ``tests/sim/link_pty`` program (with
its scenario channel, firmware PR #53). The HMI side is one of two suites:

- ``client``: ``tests/zephyr/controller_workflows``, which drives the HMI's controller
  link and command mailbox and checks every result;
- ``operator``: ``tests/zephyr/operator_workflows`` (M21-8), which taps the HMI's own
  screens. Its link runs through a relay here, which holds the bytes on the suite's
  request (``--relay_port``: lines ``hold`` and ``release``, each answered ``ok``), so
  the link can be lost and come back while both programs run. WI-H07 adds pace,
  lose-end, check-loss and recover on the same simulation-only control port.

Its temperatures and faults are the controller's simulation, never furnace measurements.

Usage:
  controller_workflow_check.py --controller <link_pty zephyr.exe>
                               --workflows <workflows zephyr.exe> [--suite client|operator]
"""

from __future__ import annotations

import argparse
import os
import re
import select
import subprocess
import sys
import threading
import time
import tty

if __package__:
    from .controller_link_demo import FrameTap
else:
    from controller_link_demo import FrameTap

TIMEOUT_S = 900.0


def make_raw(path: str) -> None:
    """Raw bytes on a pseudo-terminal: no echo, no line editing, no newline translation."""
    fd = os.open(path, os.O_RDWR | os.O_NOCTTY)
    try:
        tty.setraw(fd)
    finally:
        os.close(fd)


def announced_ports(proc: subprocess.Popen) -> tuple[str, str] | None:
    """The controller's link and scenario pseudo-terminals; None at the deadline."""
    text = b""
    deadline = time.monotonic() + 30.0
    while time.monotonic() < deadline:
        ready, _, _ = select.select([proc.stdout], [], [], 0.2)
        if ready:
            chunk = os.read(proc.stdout.fileno(), 4096)
            if not chunk:
                return None
            text += chunk
            link = re.search(rb"uart_1 connected to pseudotty: (\S+)", text)
            scenario = re.search(rb"uart_2 connected to pseudotty: (\S+)", text)
            if link and scenario:
                return link.group(1).decode(), scenario.group(1).decode()
    return None


class PacedReplies:
    """SIMULATION ONLY. Bound the reply rate without delaying reads of operator commands."""

    BURST = 120
    INTERVAL = 0.010

    def __init__(self) -> None:
        self.partial = bytearray()
        self.pending = bytearray()
        self.next_send = 0.0
        self.lose_end = False
        self.lost = 0
        self.sent = 0

    def feed(self, data: bytes) -> None:
        # Keep original encoded bytes, including malformed packets. Only whole,
        # CRC-valid draft 0.20 SNAPSHOT_END frames are eligible for removal.
        self.partial.extend(data)
        while 0 in self.partial:
            end = self.partial.index(0) + 1
            packet = bytes(self.partial[:end])
            del self.partial[:end]
            if self.lose_end and any(kind == 0x8004 and version == (0, 20) and len(payload) == 24
                                     for kind, payload, version in FrameTap().feed(packet)):
                self.lost += 1
            else:
                self.pending.extend(packet)
        if len(self.partial) > 1039:  # FURNACE_WIRE_MAX_ENCODED
            raise OSError("unterminated controller frame in paced test")

    def take(self, now: float) -> bytes:
        if not self.pending or now < self.next_send:
            return b""
        chunk = bytes(self.pending[:self.BURST])
        del self.pending[:len(chunk)]
        self.next_send = now + self.INTERVAL
        self.sent += len(chunk)
        return chunk


class Relay:
    """Copies the link's bytes between the controller and the HMI, or drops them while held.

    The HMI gets a pseudo-terminal of its own; a second one carries the control lines.
    Both slave ends stay open here, so the masters never read EIO between opens.
    """

    def __init__(self, controller_port: str) -> None:
        self.controller = os.open(controller_port, os.O_RDWR | os.O_NOCTTY | os.O_NONBLOCK)
        tty.setraw(self.controller)
        self.hmi_master, self._hmi_slave = os.openpty()
        tty.setraw(self._hmi_slave)
        self.control_master, self._control_slave = os.openpty()
        tty.setraw(self._control_slave)
        self.hmi_port = os.ttyname(self._hmi_slave)
        self.control_port = os.ttyname(self._control_slave)
        self.paced: PacedReplies | None = None
        self.held = False
        self.dropped = 0
        self.error: str | None = None
        self.stopping = False
        self._line = b""
        self.thread = threading.Thread(target=self._run, daemon=True)

    def start(self) -> None:
        self.thread.start()

    def stop(self) -> None:
        self.stopping = True
        self.thread.join(timeout=2.0)

    def _control(self, data: bytes) -> None:
        self._line += data
        while b"\n" in self._line:
            line, self._line = self._line.split(b"\n", 1)
            word = line.strip().decode(errors="replace")
            p = self.paced
            if word == "pace" and p is None and not self.held:
                self.paced = PacedReplies()
            elif word == "lose-end" and p is not None and not p.lose_end:
                p.lose_end = True
            elif (word in ("check-loss", "recover") and p is not None and p.lose_end and
                  p.lost >= (2 if word == "recover" else 1)):
                print(f"relay: suppressed {p.lost} snapshot endings after {p.sent} paced bytes", flush=True)
                if word == "recover":
                    p.lose_end = False
            elif word == "release":
                self.held = False
                if p is not None:
                    self._write_all(self.hmi_master, bytes(p.pending + p.partial))
                    self.paced = None
            elif word == "hold" and p is None:
                self.held = True
            else:
                os.write(self.control_master, b"refused\n")
                continue
            print(f"relay: {word}", flush=True)
            os.write(self.control_master, b"ok\n")

    def _write_all(self, fd: int, data: bytes) -> None:
        """Every byte, in order, or an error recorded: a full pseudo-terminal is waited for."""
        deadline = time.monotonic() + 2.0
        while data:
            try:
                written = os.write(fd, data)
            except BlockingIOError:
                written = 0
            data = data[written:]
            if data:
                if time.monotonic() > deadline:
                    raise OSError(f"the link stalled with {len(data)} bytes unwritten")
                select.select([], [fd], [], 0.05)

    def _run(self) -> None:
        pairs = {self.controller: self.hmi_master, self.hmi_master: self.controller}
        for fd in pairs:
            os.set_blocking(fd, False)
        try:
            while not self.stopping:
                readers = [self.control_master, self.hmi_master]
                timeout = 0.1
                p = self.paced
                if p is not None:
                    self._write_all(self.hmi_master, p.take(time.monotonic()))
                # Backpressure stays in the PTY. Never accumulate an unbounded
                # Python queue or sleep through a command in the other direction.
                if p is not None and p.pending:
                    timeout = max(0.0, p.next_send - time.monotonic())
                else:
                    readers.append(self.controller)
                ready, _, _ = select.select(readers, [], [], timeout)
                for fd in ready:
                    try:
                        data = os.read(fd, 4096)
                    except BlockingIOError:
                        continue
                    if not data:
                        raise OSError(f"end of file on fd {fd}")
                    if fd == self.control_master:
                        self._control(data)
                    elif self.held:
                        self.dropped += len(data)
                    elif fd == self.controller and self.paced is not None:
                        self.paced.feed(data)
                    else:
                        self._write_all(pairs[fd], data)
        except OSError as error:
            # Only an error while the workflows still run matters; it fails the check.
            if not self.stopping:
                self.error = str(error)
                print(f"relay: stopped, {error}", flush=True)


def main() -> int:
    parser = argparse.ArgumentParser()
    parser.add_argument("--controller", required=True)
    parser.add_argument("--workflows", required=True)
    parser.add_argument("--suite", choices=("client", "operator"), default="client")
    args = parser.parse_args()

    controller = subprocess.Popen([args.controller], stdout=subprocess.PIPE,
                                  stderr=subprocess.STDOUT)
    controller_output: list[bytes] = []
    output = ""
    returncode = None
    relay = None
    try:
        ports = announced_ports(controller)
        if ports is None:
            print("controller_workflow_check: the controller announced no pseudo-terminals")
            return 1
        # Keep reading the controller's console, so a full pipe never stalls it.
        threading.Thread(target=lambda: controller_output.extend(iter(
            lambda: os.read(controller.stdout.fileno(), 4096), b"")), daemon=True).start()
        for port in ports:
            make_raw(port)
        command = [args.workflows, "--seed-random", f"--scenario_port={ports[1]}"]
        if args.suite == "operator":
            relay = Relay(ports[0])
            relay.start()
            command += [f"--controller_link_port={relay.hmi_port}",
                        f"--relay_port={relay.control_port}"]
        else:
            command += [f"--controller_link_port={ports[0]}"]
        workflows = subprocess.run(command, stdout=subprocess.PIPE, stderr=subprocess.STDOUT,
                                   timeout=TIMEOUT_S, check=False)
        output = workflows.stdout.decode(errors="replace")
        returncode = workflows.returncode
    except subprocess.TimeoutExpired as timeout:
        output = (timeout.stdout or b"").decode(errors="replace")
        print("controller_workflow_check: the workflows did not finish")
    finally:
        if relay is not None:
            relay.stop()
        controller.kill()
        controller.wait()
    lines = output.splitlines()
    for index, line in enumerate(lines):
        if line.startswith(("workflow:", " PASS", " FAIL", "    Assertion", "SUITE", "PROJECT")) \
                or "Assertion failed" in line:
            print(line)
            # The assertion's own message follows it.
            if "Assertion failed" in line and index + 1 < len(lines):
                print("   ", lines[index + 1])
    if relay is not None:
        print(f"relay: {relay.dropped} bytes dropped while held")
    # Every test ran and passed: a suite that ran none, or skipped some, is no evidence.
    summary = re.search(r"SUITE \w+ - .*pass = (\d+), fail = (\d+), skip = (\d+)", output)
    complete = summary is not None and int(summary.group(1)) > 0 and \
        int(summary.group(2)) == 0 and int(summary.group(3)) == 0
    passed = returncode == 0 and "PROJECT EXECUTION SUCCESSFUL" in output and complete and \
        (relay is None or relay.error is None)
    if relay is not None and relay.error is not None:
        print(f"relay error: {relay.error}")
    if not passed:
        traces = [line for line in output.splitlines() if line.startswith("hmi-link:")]
        print("last link trace:", traces[-1] if traces else "none")
        print(f"workflows exit code {returncode}; last lines:",
              *[line for line in lines if not line.startswith("hmi-link:")][-8:], sep="\n  ")
        tail = b"".join(controller_output).decode(errors="replace").splitlines()[-5:]
        print("controller output (last lines):", *tail, sep="\n  ")
    print(f"controller_workflow_check: {'PASS' if passed else 'FAIL'}")
    return 0 if passed else 1


if __name__ == "__main__":
    sys.exit(main())
