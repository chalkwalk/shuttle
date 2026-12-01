#!/usr/bin/env python3
"""Shuttle's songs on the unit's disk, from the computer: list them by name, rename, copy, delete
(to a trash, and back), and back them all up here (the user, 2026-11-21: "a way to browse the
songs; perhaps a way to delete a song, or even to rename one").

A song is named by its name ("Faded Wire"), its short form (FaWi, the title bar's) or its id (the
file's eight hex digits); since 2026-11-25 there are no song numbers
(docs/design/2026-11-25-song-names-design.md).

    songs.py list                       short form, name, id, tempo, size, saved, each track's source,
                                        last loaded first
    songs.py show SONG                  one song: its tracks' modules, states, scenes
    songs.py rename SONG "Two Words"    its name (15 characters; the unit's own words show on its
                                        name encoders, any others show as "-" there but are kept)
    songs.py copy SONG "Two Words"      a copy with a new id and that name (each name is one song's)
    songs.py delete SONG                moved to PATCH/TRASH/ (restore brings it back)
    songs.py trash                      what is in the trash
    songs.py restore FILE               a trashed song back
    songs.py backup [DIR]               every song, the index, SHUTTLE.CFG and the song lists copied to DIR
                                        (default work/song-backups/<time>)

Where: --dir DIR works on a folder (a backup, a stick, a mounted disk: the folder holding the
songs, or a disk with SHUTTLE/DATA/PATCH). Otherwise the unit's disk: used where it is mounted
already, or borrowed from Shuttle (tools/disk.py computer), mounted, and given back after (
Shuttle then reads its songs again; it reloads its modules, so the sound stops a moment: not while a
song plays, unless --playing). Each unit command takes the unit's turn (devlease elz1).

The song Shuttle has loaded is in RAM: renamed or deleted here, its next KEEP writes it back as
the unit has it. Rename that one on the unit (SONG's name page), or load another first; --force
does it anyway.

The index (DATA/SONGS.IDX) is Shuttle's cache of the songs: a rename here writes the name into it
too; a copy, a delete or a restore leave it to Shuttle, which checks it against the files when it
takes the disk back. Old songs (Pnn.CFG) are listed as they are; Shuttle renames them to ids.
"""
import argparse
import os
import re
import shutil
import struct
import subprocess
import sys
import time

TOOLS = os.path.dirname(os.path.abspath(__file__))
REPO = os.path.dirname(TOOLS)
SONG = re.compile(r"^(?:([0-9A-F]{8})|P(\d\d))\.CFG$", re.I)
NAME_MAX = 15                                   # NAME_LEN 16 with its 0 (app/names.h)
IDX_REC, IDX_SIZE = 32, 64 * 512                # app/songs.h: block 0 the header, then records
SLOTS = ("midi", "engine", "fx1", "fx2", "mfx")  # S_MIDI.. in app/main.c, as the file numbers them


def words():
    """The unit's name words (app/names.h), each side's."""
    src = open(os.path.join(REPO, "app/names.h")).read()
    blocks = re.findall(r"\{\s*((?:\"[A-Za-z]+\",?\s*)+)\}", src)
    return [re.findall(r"\"([A-Za-z]+)\"", b) for b in blocks[:2]]


def short(name):
    """A name's short form (names.h name_short): two letters of each of its first two words."""
    s = "".join(w[:2] for w in name.split()[:2])
    return s or "new"


def read_song(path):
    """What a song file says: its name, id, tempo, tracks (slot -> module), states and scenes used."""
    info = {"name": "", "id": None, "tempo": None, "tracks": {}, "format": None, "scenes": 0}
    track = None
    with open(path, encoding="ascii", errors="replace") as f:
        for line in f:
            p = line.split()
            if not p:
                continue
            k = p[0]
            if k == "F":
                info["format"] = p[1] if len(p) > 1 else "?"
            elif k == "N":
                info["name"] = line[2:].strip()
            elif k == "I" and len(p) > 1:
                info["id"] = p[1].upper()
            elif k == "M" and len(p) > 3:
                info["tempo"] = float(p[3])
            elif k == "T" and len(p) > 1:
                track = int(p[1])
                info["tracks"].setdefault(track, {})
            elif k == "S":
                info["scenes"] += 1
            elif k.isdigit() and track is not None and len(p) > 1 and not p[1][0].isdigit():
                slot = int(k)
                info["tracks"][track].setdefault(slot, p[1])
    return info


def source(tr):
    """A track in a few letters: its MIDI source / its engine, or '-'."""
    m, e = tr.get(0), tr.get(1)
    if not m and not e:
        return "-"
    return "/".join(x for x in (m, e) if x)


def songs_in(patch):
    """{key: path}: key the id (8 hex digits) or, for an old song, "Pnn"."""
    out = {}
    for f in os.listdir(patch):
        m = SONG.match(f)
        if m:
            out[m.group(1).upper() if m.group(1) else "P" + m.group(2)] = os.path.join(patch, f)
    return out


def index(patch):
    """The index (DATA/SONGS.IDX): (counter, {id: (loaded, saved, name)}), or (0, {}) if none."""
    try:
        b = open(os.path.join(os.path.dirname(patch), "SONGS.IDX"), "rb").read()
    except OSError:
        return 0, {}
    if len(b) != IDX_SIZE or b[:4] != b"SIDX":
        return 0, {}
    recs = {}
    for o in range(512, IDX_SIZE, IDX_REC):
        i, ld, sv = struct.unpack_from("<III", b, o)
        if i:
            recs["%08X" % i] = (ld, sv, b[o + 12:o + 28].split(b"\0")[0].decode("ascii", "replace"))
    return struct.unpack_from("<I", b, 4)[0], recs


def index_rename(patch, key, name):
    """The index's record of song key renamed (Shuttle reads names from it), if it has one."""
    p = os.path.join(os.path.dirname(patch), "SONGS.IDX")
    try:
        b = bytearray(open(p, "rb").read())
    except OSError:
        return
    if len(b) != IDX_SIZE or b[:4] != b"SIDX" or key.startswith("P"):
        return
    want = int(key, 16)
    for o in range(512, IDX_SIZE, IDX_REC):
        if struct.unpack_from("<I", b, o)[0] == want:
            b[o + 12:o + 28] = name.encode("ascii")[:15].ljust(16, b"\0")
            with open(p, "r+b") as f:           # in place, as Shuttle writes it
                f.write(b)
            return


def loaded(patch):
    """The song Shuttle has loaded (SHUTTLE.CFG's I line; an older one's P), or None."""
    try:
        for line in open(os.path.join(os.path.dirname(patch), "SHUTTLE.CFG")):
            if line.startswith("I "):
                return line.split()[1].upper()
            if line.startswith("P "):
                return "P%02d" % int(line.split()[1])
    except (OSError, ValueError, IndexError):
        pass
    return None


LETTERS = "ABCDEFGHIJKLMNOPQRSTUV"            # the song lists, a white key each (app/songs.h)


def list_files(patch):
    """The song lists' files, by letter: DATA/LISTS/X.CFG; the old SETLIST.CFG is list A while
    there is no A (Shuttle renames it at its first start)."""
    data = os.path.dirname(patch)
    out = {}
    for c in LETTERS:
        p = os.path.join(data, "LISTS", c + ".CFG")
        if os.path.exists(p):
            out[c] = p
    if "A" not in out and os.path.exists(os.path.join(data, "SETLIST.CFG")):
        out["A"] = os.path.join(data, "SETLIST.CFG")
    return out


def song_lists(patch):
    """Each list's lines (names, short forms; an old one's numbers), comments gone: {letter: [..]}."""
    out = {}
    for c, p in list_files(patch).items():
        text = open(p).read()
        out[c] = [ln.strip() for ln in re.sub(r"#.*", "", text).splitlines() if ln.strip()]
    return out


def in_lists(sl, key, name):
    """The letters of the lists the song is in: "AC", or ""."""
    def has(lines):
        return any(ln.lower() in (name.lower(), short(name).lower()) or (key.startswith("P") and ln == str(int(key[1:])))
                   for ln in lines)
    return "".join(c for c in LETTERS if c in sl and has(sl[c]))


def find(patch, ref):
    """The song ref names (name, short form, id): (key, path)."""
    have = songs_in(patch)
    r = ref.strip().lower()
    hits = [k for k, p in have.items()
            if r == k.lower() or r in (read_song(p)["name"].lower(), short(read_song(p)["name"]).lower())]
    if len(hits) == 1:
        return hits[0], have[hits[0]]
    if not hits:
        raise SystemExit("no song %r (songs.py list)" % ref)
    raise SystemExit("%r names %d songs: give the id (%s)" % (ref, len(hits), ", ".join(sorted(hits))))


def name_ok(patch, name, but=None):
    name = " ".join(name.split())
    if not name or len(name) > NAME_MAX or any(not (" " <= c <= "~") for c in name):
        raise SystemExit("a name is 1-%d plain characters" % NAME_MAX)
    t = trash_dir(patch)                        # a song in the trash keeps its name (Shuttle's too)
    every = list(songs_in(patch).items()) + (list(songs_in(t).items()) if os.path.isdir(t) else [])
    for k, p in every:                          # each name, and short form, one song's
        n = read_song(p)["name"]
        if k != but and n and (n.lower() == name.lower() or short(n).lower() == short(name).lower()):
            raise SystemExit("%s is taken by %s (%s)" % (short(name), n, k))
    w = name.split()
    lists = words()
    if len(w) != 2 or w[0] not in lists[0] or w[1] not in lists[1]:
        print("(not two of the unit's words: its name encoders will show \"-\", the name is kept)")
    return name


def set_lines(path, name=None, sid=None):
    """The song file's N (name) and I (id) lines set, after its F line."""
    lines = open(path, encoding="ascii", errors="replace").read().split("\n")
    if name is not None:
        lines = [ln for ln in lines if not ln.startswith("N ")]
        lines.insert(1 if lines and lines[0].startswith("F ") else 0, "N " + name)
    if sid is not None:
        lines = [ln for ln in lines if not ln.startswith("I ")]
        at = next((i + 1 for i, ln in enumerate(lines) if ln.startswith("N ")), 1 if lines and lines[0].startswith("F ") else 0)
        lines.insert(at, "I " + sid)
    tmp = path + ".TMP"
    with open(tmp, "w", encoding="ascii", newline="\n") as f:
        f.write("\n".join(lines))
    os.replace(tmp, path)


def check_loaded(patch, key, a, what):
    if loaded(patch) == key and not a.force:
        raise SystemExit("%s is loaded on the unit: its next KEEP would write it back as it is in RAM.\n"
                         "%s it on the unit, or load another song first (or --force)" % (key, what))


def trash_dir(patch):
    return os.path.join(patch, "TRASH")


# -- the commands: each works on the folder holding the songs ---------------------------------

def cmd_list(patch, a):
    have = songs_in(patch)
    cur, sl = loaded(patch), song_lists(patch)
    _, recs = index(patch)
    if not have:
        print("no songs in %s" % patch)
    order = sorted(have, key=lambda k: (-recs.get(k, (0, 0, ""))[0], -int(k, 16) if not k.startswith("P") else int(k[1:])))
    for k in order:
        p = have[k]
        i = read_song(p)
        st = os.stat(p)
        at = in_lists(sl, k, i["name"])
        tracks = "  ".join(source(i["tracks"].get(t, {})) for t in range(5))
        print("%s%-5s %-15s %-8s %5s  %6.1f KB  %s  %s%s" % (
            "*" if k == cur else " ", short(i["name"]) if i["name"] else "-", i["name"] or "(no name)", k,
            "%g" % i["tempo"] if i["tempo"] else "?", st.st_size / 1024,
            time.strftime("%Y-%m-%d %H:%M", time.localtime(st.st_mtime)), tracks, "  [lists %s]" % at if at else ""))
    if cur:
        print("* loaded on the unit (SHUTTLE.CFG)")
    t = trash_dir(patch)
    if os.path.isdir(t) and os.listdir(t):
        print("%d in the trash (songs.py trash)" % len(os.listdir(t)))


def cmd_show(patch, a):
    k, p = find(patch, a.song)
    i = read_song(p)
    print("%s %s (%s), %g BPM, format %s, %s" % (short(i["name"]), i["name"] or "(no name)", k, i["tempo"] or 0, i["format"],
                                               "%d scenes stored" % i["scenes"] if i["scenes"] else "no scenes stored"))
    for t in range(5):
        tr = i["tracks"].get(t, {})
        print("  T%d  %s" % (t + 1, "  ".join("%s %s" % (SLOTS[s], tr[s]) for s in sorted(tr)) or "empty"))


def lists_rename(patch, old, name):
    """Every song list's lines by the old name or short form get the new name (as Shuttle does
    at a KEEP of a renamed song): spaces, comments and order kept. The letters of the lists
    changed."""
    want, changed = (old.lower(), short(old).lower()), ""
    for c, path in sorted(list_files(patch).items()):
        lines, n = open(path, newline="").read().split("\n"), 0
        for i, ln in enumerate(lines):
            m = re.match(r"^([ \t]*)([^#]*?)([ \t\r]*(#.*)?)$", ln)
            if old and m and m.group(2).lower() in want:
                lines[i], n = m.group(1) + name + m.group(3), n + 1
        if n:
            with open(path, "w", newline="") as f:
                f.write("\n".join(lines))
            changed += c
    return changed


def cmd_rename(patch, a):
    k, p = find(patch, a.song)
    name = name_ok(patch, a.name, but=k)
    check_loaded(patch, k, a, "Rename")
    old = read_song(p)["name"]
    set_lines(p, name=name)
    index_rename(patch, k, name)
    print("%s: %s -> %s" % (k, old or "(no name)", name))
    ch = lists_rename(patch, old, name)
    if ch:
        print("(lists %s follow: their lines say %s)" % (" ".join(ch), name))
    return True


def new_id(patch):
    """The next id: past the index's counter and every file's, in the trash too."""
    top, _ = index(patch)
    t = trash_dir(patch)
    keys = list(songs_in(patch)) + (list(songs_in(t)) if os.path.isdir(t) else [])
    for k in keys:
        if not k.startswith("P"):
            top = max(top, int(k, 16))
    return "%08X" % (top + 1)


def cmd_copy(patch, a):
    k, src = find(patch, a.song)
    name = name_ok(patch, a.name)
    sid = new_id(patch)
    dst = os.path.join(patch, sid + ".CFG")
    shutil.copyfile(src, dst)
    set_lines(dst, name=name, sid=sid)
    print("%s copied as %s %s (%s)" % (read_song(src)["name"] or k, short(name), name, sid))
    return True


def cmd_delete(patch, a):
    k, p = find(patch, a.song)
    check_loaded(patch, k, a, "Delete")
    t = trash_dir(patch)
    os.makedirs(t, exist_ok=True)
    dst = os.path.join(t, os.path.basename(p))  # (its id: never another's)
    name = read_song(p)["name"]
    shutil.move(p, dst)
    print("%s %s moved to the trash (songs.py restore %s)" % (k, name or "(no name)", os.path.basename(dst)))
    at = in_lists(song_lists(patch), k, name)
    if at:
        print("(it is in lists %s: they skip it now, and keep its place)" % " ".join(at))
    return True


def cmd_trash(patch, a):
    t = trash_dir(patch)
    files = sorted(os.listdir(t)) if os.path.isdir(t) else []
    if not files:
        print("the trash is empty")
    for f in files:
        p = os.path.join(t, f)
        i = read_song(p)
        print("%-12s %-5s %-15s %s" % (f, short(i["name"]) if i["name"] else "-", i["name"] or "(no name)",
                                       time.strftime("%Y-%m-%d %H:%M", time.localtime(os.stat(p).st_mtime))))


def cmd_restore(patch, a):
    src = os.path.join(trash_dir(patch), os.path.basename(a.file))
    if not os.path.exists(src):
        raise SystemExit("no %s in the trash (songs.py trash)" % a.file)
    dst = os.path.join(patch, os.path.basename(src))
    if os.path.exists(dst):
        raise SystemExit("%s is there already" % os.path.basename(dst))
    name = read_song(src)["name"]
    if name:
        name_ok(patch, name, but=os.path.splitext(os.path.basename(src))[0])  # (another took it meanwhile: rename it first)
    shutil.move(src, dst)
    print("%s back (%s)" % (os.path.basename(src), name or "no name"))
    return True


def cmd_backup(patch, a):
    dest = a.dest or os.path.join(REPO, "work/song-backups", time.strftime("%Y%m%d-%H%M%S"))
    os.makedirs(dest, exist_ok=True)
    n = 0
    for k, p in sorted(songs_in(patch).items()):
        shutil.copy2(p, dest)
        n += 1
    for extra in ("SHUTTLE.CFG", "SETLIST.CFG", "SONGS.IDX"):
        p = os.path.join(os.path.dirname(patch), extra)
        if os.path.exists(p):
            shutil.copy2(p, dest)
    lists = os.path.join(os.path.dirname(patch), "LISTS")
    if os.path.isdir(lists):
        shutil.copytree(lists, os.path.join(dest, "LISTS"), dirs_exist_ok=True)
    t = trash_dir(patch)
    if os.path.isdir(t) and os.listdir(t):
        shutil.copytree(t, os.path.join(dest, "TRASH"), dirs_exist_ok=True)
    print("%d songs copied to %s" % (n, dest))


COMMANDS = {"list": cmd_list, "show": cmd_show, "rename": cmd_rename, "copy": cmd_copy,
            "delete": cmd_delete, "trash": cmd_trash, "restore": cmd_restore, "backup": cmd_backup}


# -- the unit's disk ---------------------------------------------------------------------------

def patch_of(root):
    """The folder of the songs under a disk or folder given."""
    for sub in ("SHUTTLE/DATA/PATCH", "DATA/PATCH", "PATCH", ""):
        p = os.path.join(root, sub) if sub else root
        if os.path.isdir(p) and (sub or songs_in(p) or os.path.basename(p).upper() == "PATCH"):
            return p
    raise SystemExit("no song folder (PATCH) under %s" % root)


def screen_row0(port, sendapp):
    """Shuttle's top line (lab text, as tools/lab.py text): song, tempo, PLAY or STOP."""
    port.send(sendapp.message(0x12))
    row = ""
    while True:
        r = port.reply(1.0)
        if r is None:
            return row
        if r[0] == 0x52 and r[1] == 0:
            row = r[2:].decode("ascii", "replace")


def on_unit(a, run):
    sys.path.insert(0, TOOLS)
    import sendapp                              # puts Hako's tools on the path
    from hako import disk
    dev = disk.block_device()
    where = disk.mounted_at(dev) if dev else None
    if where:                                   # mounted already (the launcher's, or by hand)
        return run(patch_of(where))
    port = sendapp.Port(sendapp.find_device())
    if not a.playing and " PLAY " in screen_row0(port, sendapp):
        raise SystemExit("a song is playing: giving the disk back reloads Shuttle's modules (the sound\n"
                         "stops a moment). Stop it first, or --playing")
    code, text = disk.ask(port, b"\x00")
    if code != sendapp.HELLO or not dev or not disk.wait_medium(dev, True):
        raise SystemExit("Shuttle didn't give the disk: %s" % text)
    try:
        where = None
        for _ in range(10):
            subprocess.run(["udisksctl", "mount", "-b", dev + "1"], check=False,
                           stdout=subprocess.DEVNULL, stderr=subprocess.DEVNULL)
            where = disk.mounted_at(dev)
            if where:
                break
            time.sleep(1)
        if not where:
            raise SystemExit("the disk came but would not mount")
        return run(patch_of(where))
    finally:
        os.sync()
        disk.let_go(dev)
        disk.ask(port, b"\x01")
        disk.wait_medium(dev, False)


def main(argv=None):
    common = argparse.ArgumentParser(add_help=False)
    common.add_argument("--dir", help="a folder instead of the unit's disk")
    common.add_argument("--force", action="store_true", help="the loaded song too")
    common.add_argument("--playing", action="store_true", help="borrow the disk while a song plays")
    ap = argparse.ArgumentParser(description=__doc__.split("\n\n")[0], formatter_class=argparse.RawDescriptionHelpFormatter,
                                 epilog=__doc__.split("\n\n", 1)[1], parents=[common])
    sub = ap.add_subparsers(dest="cmd", required=True)
    after = argparse.ArgumentParser(add_help=False)  # the same options after the command (no defaults:
    for o in ("--dir",):                             # they would undo one given before it)
        after.add_argument(o, default=argparse.SUPPRESS)
    for o in ("--force", "--playing"):
        after.add_argument(o, action="store_true", default=argparse.SUPPRESS)
    _add = sub.add_parser
    sub.add_parser = lambda name: _add(name, parents=[after])  # noqa: E731
    sub.add_parser("list")
    sub.add_parser("show").add_argument("song")
    c = sub.add_parser("rename")
    c.add_argument("song")
    c.add_argument("name")
    c = sub.add_parser("copy")
    c.add_argument("song")
    c.add_argument("name")
    sub.add_parser("delete").add_argument("song")
    sub.add_parser("trash")
    sub.add_parser("restore").add_argument("file")
    sub.add_parser("backup").add_argument("dest", nargs="?")
    a = ap.parse_args(argv)
    run = lambda patch: COMMANDS[a.cmd](patch, a)  # noqa: E731
    if a.dir:
        run(patch_of(a.dir))
    else:
        on_unit(a, run)
    return 0


if __name__ == "__main__":
    sys.exit(main())
