# SPDX-License-Identifier: MIT
"""Hako's unit module (hako/tools/hako/unit.py) under the name Shuttle's tools import: the port, the
SysEx messages, finding the unit. Taking turns on the shared unit (devlease) is Hako's: HAKO_LOCK."""
import os
import sys

sys.path.insert(0, os.path.join(os.path.dirname(os.path.dirname(os.path.abspath(__file__))), "hako", "tools"))
from hako.unit import *  # noqa: E402,F401,F403
from hako.unit import ACK, HELLO, NAK, HEAD, CHUNK, Port, encode7, find_device, message, ping  # noqa: E402,F401

if __name__ == "__main__":
    from hako.unit import main
    sys.exit(main())
