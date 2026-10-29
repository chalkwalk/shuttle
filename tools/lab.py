# SPDX-License-Identifier: MIT
"""Hako's lab module (hako/tools/hako/lab.py) with Shuttle's names for the buttons: what is printed on
the panel and what Shuttle calls it (NO is SAVE, KEEP is PLUS, PLAY is OK...). `lab.py ARGS` is
`hako` with them: press NO, screen text, open SHUTTLE."""
import os
import sys

sys.path.insert(0, os.path.join(os.path.dirname(os.path.dirname(os.path.abspath(__file__))), "hako", "tools"))
from hako import lab as _lab  # noqa: E402
from hako.lab import *  # noqa: E402,F401,F403
from hako.lab import (BUTTONS, ENCODERS, EVENT_NAMES, EV_BTN_DOWN, EV_BTN_UP, EV_ENC,  # noqa: E402,F401
                      EV_KEY_DOWN, EV_KEY_UP, Video, cmd, event, press, rows, shot, turn)

# Shuttle's names, to the printed ones (app/main.c's buttons)
SHUTTLE = dict(UP="MINUS", KEEP="PLUS", NO="SAVE", REC="TAP", DOWN="MENU", TRACKS="DOWN", OK="UP", PLAY="OK")

_lab.ALIASES.update(SHUTTLE)


def button(name):
    n = name.upper()
    return BUTTONS[SHUTTLE[n[8:]]] if n.startswith("SHUTTLE:") else _lab.button(n)


if __name__ == "__main__":
    from hako import cli
    sys.exit(cli.main(sys.argv[1:]))
