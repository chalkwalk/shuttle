# scrolltest: does the panel scroll by itself?

For seq2's roll (`docs/design/2026-12-01-seq2-design.md`): if the panel's own vertical scroll
works, the roll costs one new row a step instead of the whole roll re-sent. Only someone looking
at the unit can answer: `hako screen shot` reads the framebuffer in RAM, never the panel.

Run it (from the Shuttle checkout; RAM only, nothing written to the disk, no sound):

    tests/unit/scrolltest/run.sh

Then watch the screen for about 25 seconds:

| phase | what you should see | what it means |
|---|---|---|
| all | a blue band at the top and a grey one at the bottom, with words, **not moving** | the fixed areas work |
| 1 (10 s) | the numbered green/grey stripes between them **move up**, smoothly | the panel scrolls (VSCRDEF 0x33, VSCRSADD 0x37): yes |
| 1 | nothing moves | the panel ignores them: the roll stays as it is (redrawn into RAM) |
| 2 (10 s) | a red bar appears each second: does it **move up with the stripes**? | yes: writes land in memory rows (expected); fb.h would draw the roll in memory rows plus the offset |
| 2 | the red bar stays in one place on the screen | the panel maps writes through the scroll too |
| 3 | everything still, the stripes where they were first drawn | scrolling switched off (NORON, 0x13) |

Three clicks of the power button leave at any time; the next app resets the panel (lcd_init
pulses its reset line), so nothing stays scrolled. `hako menu` also goes back to the launcher.

Tried once (2026-12-01, overnight, unwatched): it runs through all three phases, stays
reachable, and hands back to the launcher and Shuttle. The answer to the questions above waits for
someone's eyes.
