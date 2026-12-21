# SPDX-License-Identifier: Apache-2.0
"""SIMULATION ONLY. Verify the TEST-006 host relay independently of native_sim."""

import os
import unittest

if os.name == "posix":
    from tools.controller_workflow_check import PacedReplies


@unittest.skipUnless(os.name == "posix", "the paired PTY runner uses POSIX")
class PacedReplyTests(unittest.TestCase):
    # Draft 0.20 SNAPSHOT_END typical vector, including the delimiter.
    end = bytes.fromhex("01 05 14 04 80 18 02 01 01 01 02 02 01 01 02 03 01 01 "
                        "02 04 01 01 02 05 01 01 02 06 01 01 05 24 ce 96 ba 00")
    other = bytes.fromhex("01 03 14 03 02 04 01 01 01 01 05 fe 3e b8 07 00")

    def test_selective_loss_across_every_read_boundary(self):
        damaged = self.end[:-2] + b"\xbb\x00"
        stream = self.other + self.end + damaged + self.end + self.other
        for split in range(len(stream) + 1):
            replies = PacedReplies()
            replies.lose_end = True
            replies.feed(stream[:split])
            replies.feed(stream[split:])
            self.assertEqual(replies.lost, 2)
            replies.lose_end = False
            replies.feed(self.end)
            self.assertEqual(replies.take(0), self.other + damaged + self.other + self.end)
            self.assertFalse(replies.pending)

    def test_rate_limit_and_no_catch_up_burst(self):
        replies = PacedReplies()
        data = self.end * 12
        replies.feed(data)
        first = replies.take(0)
        self.assertEqual(len(first), 120)
        self.assertEqual(replies.take(0.009), b"")
        second = replies.take(0.010)
        self.assertEqual(len(second), 120)
        third = replies.take(5)
        self.assertEqual(len(third), 120)
        self.assertEqual(replies.take(5), b"")
        self.assertEqual(first + second + third + replies.take(6), data)
        self.assertEqual(replies.sent, len(data))

    def test_unterminated_input_is_bounded(self):
        with self.assertRaises(OSError):
            PacedReplies().feed(b"x" * 1040)
