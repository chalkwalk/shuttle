# Testing Shuttle

Three layers, each run from the repository's root.

## On the computer: `make test`

`tests/host/run.sh` builds the app and every module for the computer (on `tools/hostrack/`,
fakes of the unit's drivers over Hako's SDK) and runs the host tests. They cover each module's
sound and limits, the app's grammar walked by its own test (`shuttle_test`), songs and their
format, the demo songs, the converter for the rack's old songs, the release zip and its catalogue,
and the web build. **The last line is the result:** `ALL PASS: N tests`, and nothing less counts.
A run that left a test out says so (`NOT A FULL RUN`). `HOST_TEST_SKIP="web release"` leaves
parts out on purpose.

`make check` runs `hako check` on the app and every module: nothing built may call outside itself.

To hear a change without a unit: `make deskrack` builds Shuttle's chain for the computer with every
module, and `make web` builds it for a browser (Emscripten), the same build as
[shuttle.chalkwalkmusic.com/try](https://shuttle.chalkwalkmusic.com/try).

## On the unit: `make unit-test`

With Shuttle running on the unit (`make run`), the scripts in `tests/unit/` drive it over USB
MIDI through Hako's lab protocol and read back the screen's text rows, and some listen on the
audio interface. [tests/unit/README.md](../tests/unit/README.md) lists them and the cabling.
`make unit-test` runs the suite under `hako test`; its last line is `ALL PASS` or how many failed.
On a unit someone else may be using, take turns: Hako's `HAKO_LOCK`.

Why something is slow or late: `tools/profile.py` reads Shuttle's own profile (app/prof.h) by
peek, with the build's symbols (`work/app/app.out` must be what the unit runs): the audio part by
the bar's 16th, the dearest blocks with each track's share, and the slowest controls with the
screen pieces they waited on. `profile.py run -- CMD` reports what CMD did alone.
`tools/latelog.py` gives the last 8 late blocks (when, where in the song, each part's and each
track's time, the screen's piece) and the last 8 voices the governor took.

## By ear

Some things only a person can judge: whether a sound is good, whether a cut-over is heard. Those
rounds are recorded from the unit's line outs and compared blind; the numbers that decided a
module's level are in [LEVELS.md](LEVELS.md).
