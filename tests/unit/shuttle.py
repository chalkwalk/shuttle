# SPDX-License-Identifier: MIT
"""Shared helpers for the unit scenarios: the unit, the lab text rows, a scratch song.

Each scenario runs against Shuttle running on the unit (`make run` or installed), over USB MIDI,
under `hako test tests/unit/NAME.py` or alone (`python3 tests/unit/NAME.py`). `from shuttle import u`
connects (under `hako test`, on its port); `u` is a perform.Player. Outputs (screenshots, wavs) go
to work/scenarios/ unless OUT is set in the environment. To film one: `hako film`.
"""
import atexit, os, re, select, sys, time

REPO = os.path.dirname(os.path.dirname(os.path.dirname(os.path.abspath(__file__))))
TOOLS = os.path.join(REPO, "tools")
sys.path.insert(0, TOOLS)
import perform, lab, lab_tracks, sendapp            # noqa: E402

OUT = os.environ.get("OUT", os.path.join(REPO, "work", "scenarios"))
os.makedirs(OUT, exist_ok=True)
K = perform.KEYS


def _port():
    """hako test's port when it runs us (one process may hold the unit's raw MIDI port), else ours."""
    from hako import testing
    if testing._shared is not None:
        return testing._shared.port
    return sendapp.Port(sendapp.find_device())


u = perform.Player(_port())

# The songs this script was given by new_song: free before it began, so forgotten when it ends (
# Shuttle's lab command 0x1B deletes one), else test runs fill the unit's 99 slots (they did, 2026-11-24).
made = []


def song_slot():
    """The slot of the song loaded (lab 0x1C; the screen names songs, not slots), 0 unknown."""
    u.port.send(sendapp.message(0x1C))
    for _ in range(4):
        r = u.port.reply(1.0)
        if r is None:
            return 0
        if r[:1] == b"\x41" and r[1:].isdigit():
            return int(r[1:])
    return 0


def forget_made():
    for n in made:
        u.port.send(sendapp.message(0x1B, bytes([n & 0x7F, n >> 7])))
        u.port.reply(1.0)                   # (ACK, or "no such song": never saved)
    del made[:]


atexit.register(forget_made)

# Lab text rows (app/main.c): 0 the status, 13 the slot costs, 14 the status message,
# 15 the pass costs, 16 the last late block's cause and the screen regions' costs.
R0 = re.compile(r"(PLAY|STOP) St\d+ (\d+)% late (\d+)")
R15 = re.compile(r"a(\d+) s(\d+) ui(\d+)/(\d+) q(\d+) ov(\d+)")     # (n before 6593649, 2026-11-08: unmatched until 2026-11-15)


def row(n):
    return u.rows().get(n, "").strip()


def r0():
    """(needed %, late blocks, playing) from row 0."""
    for _ in range(20):
        m = R0.search(u.rows().get(0, ""))
        if m:
            return int(m[2]), int(m[3]), m[1] == "PLAY"
    raise SystemExit("row 0 unreadable: " + row(0))


def r15():
    """[audio %, screen %, ui avg ms, ui max ms, meant gaps (a disk write), overruns] from row 15."""
    for _ in range(20):
        m = R15.search(u.rows().get(15, ""))
        if m:
            return [int(x) for x in m.groups()]
    raise SystemExit("row 15 unreadable: " + row(15))


def status(tag):
    """One line: row 0, row 15's costs, row 16's late cause. Returns row 15's numbers."""
    r = u.rows(); b = R15.search(r.get(15, ""))
    print("%-34s | %s | %s | %s" % (tag, r.get(0, "").strip(), b.group(0) if b else "?",
          " ".join(r.get(16, "").split()[:2])), flush=True)
    return [int(x) for x in b.groups()] if b else None


def down(n): lab.event(u.port, lab_tracks.EV_KEY_DOWN, K[n]); time.sleep(0.03)
def up(n): lab.event(u.port, lab_tracks.EV_KEY_UP, K[n]); time.sleep(0.03)


def chord(notes, hold=0.2):
    for n in notes: down(n)
    time.sleep(hold)
    for n in notes: up(n)


def hold(notes):
    """The notes held by the hold module (modules/hold): loaded into SOURCE if it isn't there, the
    chord played and let go (it latches). The set sounds while playing, not stopped (its design)."""
    if "hold" not in u.rows().get(1, "").split():
        load("SOURCE", "hold")
    chord(notes, 0.2)


def load(s, name):
    """Load a module; take the over-budget prompt's 'do it' if it comes up."""
    u.load(s, name); time.sleep(0.4)
    if "over:" in row(14):
        u.turn("TYPE", 1); time.sleep(0.2); u.tap("OK"); time.sleep(0.5)
        print("   over the budget at %s %s: did it" % (s, name), flush=True)


def playing(on=True):
    if u.state()["running"] != on:
        perform.transport(u); time.sleep(0.3)


def new_song():
    """Stop, the set's SONG, TYPE to "a new song" (the first free number), OK (songs are scratch).
    Out of the set and stopped after."""
    playing(False)
    u.stage("SET"); u.tap(perform.SET_STAGE["SONG"]); time.sleep(0.3)
    for _ in range(120):
        if "a new song" in row(14):
            break
        u.turn("TYPE", -1); time.sleep(0.1)
    else:
        raise SystemExit("no new song offered: " + row(14))
    u.tap("OK"); time.sleep(1.0)
    if "unsaved" in row(14):                # the song had changes: asked once more (2026-11-23)
        u.tap("OK"); time.sleep(1.0)
    if "a new song" not in row(14):         # a press can be lost: never measure on the old set
        raise SystemExit("no new song: " + row(0) + " | " + row(14))
    n = song_slot()
    if n:
        made.append(n)
    if abs(float(row(0).split()[1]) - 120) > 0.2:   # a new song keeps the last one's tempo: a journey
        u.set("SET SONG", "tempo", 120, tol=0.2)    # ran at whatever the one before left (30 BPM:
    u.out_of_set()                                  # rec_gesture's bars 8 s, 2026-11-18)
    playing(False)


def finish():
    """Stop the transport and all notes (NO + OK, the panic): leave the unit quiet."""
    playing(False)
    u.down("NO"); time.sleep(0.05); u.tap("OK"); time.sleep(0.05); u.up("NO"); time.sleep(0.5)
    print("end", row(0), flush=True)


# MIDI out, read from the computer on lab's port (R1, R2, E1): no console row may be asked for
# while a capture runs, as a reply's reader drops what came before it.
def capture(secs, during=None):
    """the bytes the unit sends for secs seconds (during() run at the start), lab's SysEx taken out"""
    while u.port.reply(0.05) is not None:          # what is left of earlier reads
        pass
    if FILM:
        FILM.pause()                                # (the video's reader would take the bytes)
    u.port.rx.clear()
    buf = bytearray()
    u.port.other = bytearray()                      # what lab's own acks would have dropped
    try:
        if during:
            during()
        end = time.time() + secs
        while time.time() < end:
            r, _, _ = select.select([u.port.fd], [], [], max(0, end - time.time()))
            if r:
                buf += os.read(u.port.fd, 4096)
        buf = u.port.other + u.port.rx + buf        # in the order they came
        u.port.rx.clear()
    finally:
        u.port.other = None
        if FILM:
            FILM.resume()
    out, sysex = [], False
    for b in buf:                                   # real-time bytes may fall anywhere, SysEx too
        if b >= 0xF8:
            out.append(b)
        elif b == 0xF0:
            sysex = True
        elif b == 0xF7:
            sysex = False
        elif not sysex:
            out.append(b)
    return out


def messages(bs):
    """(status, data...) tuples, running status kept"""
    msgs, status, data = [], None, []
    for b in bs:
        if b >= 0xF8:
            msgs.append((b,))
        elif b >= 0x80:
            status, data = b, []
            if b in (0xF6,):
                msgs.append((b,))
        elif status is not None:
            data.append(b)
            need = 1 if (status & 0xF0) in (0xC0, 0xD0) else 2
            if len(data) == need:
                msgs.append((status,) + tuple(data))
                data = []
    return msgs


def notes(msgs, ch):
    on = [m for m in msgs if m[0] == 0x90 + ch - 1 and len(m) == 3 and m[2] > 0]
    off = [m for m in msgs if len(m) == 3 and (m[0] == 0x80 + ch - 1 or (m[0] == 0x90 + ch - 1 and m[2] == 0))]
    return on, off


def lab_run(*args, timeout=120):
    """tools/lab.py (hako, with Shuttle's button names) with the scenario's port let go first (ALSA gives a raw MIDI port to one
    process), then the unit found again: a trip through the launcher brings USB up anew."""
    import subprocess
    if FILM:
        FILM.before_port_closed()
    u.port.close()
    try:
        r = subprocess.run([sys.executable, os.path.join(TOOLS, "lab.py")] + list(args),
                           capture_output=True, text=True, timeout=timeout)
    finally:
        for _ in range(60):
            try:
                u.port = sendapp.Port(sendapp.find_device())
                from hako import testing
                if testing._shared is not None:     # (hako test's next script uses its port)
                    testing._shared.port = u.port
                break
            except (SystemExit, OSError):
                time.sleep(1)
        else:
            raise SystemExit("the unit's MIDI port did not come back")
        if FILM:
            FILM.after_port_opened()
    out = [l for l in r.stdout.splitlines() if l.strip()][-3:]      # (not run's progress lines)
    print("lab %s: %s %s" % (" ".join(args), " / ".join(out), r.stderr.strip()[-200:]), flush=True)
    return r


FILM = None                                         # (filming: hako film tests/unit/NAME.py OUT.mp4)
