# SPDX-License-Identifier: MIT
"""**pass/fail**: the panel's grammar walked on the unit (tools/lab_tracks.py): the SET face, the
targets on the black keys, mutes, encoders, transpose, states and scenes, a key group, relaunch;
no late block in the whole walk. A new song; ends as it began."""
import sys
from shuttle import u
import lab_tracks

sys.exit(lab_tracks.main([], u.port))
