#!/usr/bin/env python3
# SPDX-License-Identifier: MIT
"""catalogue.json for Hako's Apps page: an app's folder, file for file, each with its size and
sha256, at a URL relative to the catalogue (the page resolves it against the catalogue's own URL).
The format is Hako's (website/static/apps/catalogue.mjs).

    tools/catalogue.py ROOT FOLDER --name Shuttle --version 1.0 [--about TEXT] [--needs-files]

ROOT holds FOLDER/ (SHUTTLE/ with SHUTTLE.APP inside); the catalogue goes to ROOT/catalogue.json."""
import argparse
import hashlib
import json
import os
import re

# What the launcher writes (Hako's sdk/appsysex.h asx_path_ok, launcher 8): NAME.APP, or folders
# (8.3) then FILE.EXT, 128 bytes at most (ASX_PATH_MAX). A file it would refuse is left out and named, so one odd
# file doesn't stop the whole install; the zip still has it. (Launcher 7 took two folders at most:
# Hako's page leaves the demo songs out there itself.)
W = r"[A-Z0-9_-]"
TAKES = re.compile(r"%s{1,8}\.APP|(%s{1,8}/)+%s{1,15}\.%s{1,3}" % (W, W, W, W))


def launcher_takes(path):
    return len(path) <= 128 and bool(TAKES.fullmatch(path))


def catalogue(root, folder, name, version, about="", needs_files=False, left_out=None):
    files = []
    for base, dirs, names in os.walk(os.path.join(root, folder)):
        dirs.sort()
        for f in sorted(names):
            p = os.path.join(base, f)
            rel = os.path.relpath(p, root).replace(os.sep, "/")
            if not launcher_takes(rel):
                if left_out is not None:
                    left_out.append(rel)
                continue
            data = open(p, "rb").read()
            files.append({"path": rel, "url": rel, "size": len(data), "sha256": hashlib.sha256(data).hexdigest()})
    app = folder + ".APP"
    files.sort(key=lambda f: f["path"] != folder + "/" + app)     # the app first, as installed
    return {"name": name, "version": version, "folder": folder, "app": app, "about": about,
            "needs_files": needs_files, "files": files, "bytes": sum(f["size"] for f in files)}


def write(root, cat):
    with open(os.path.join(root, "catalogue.json"), "w") as f:
        json.dump(cat, f, indent=1)


def main(argv=None):
    ap = argparse.ArgumentParser(description=__doc__.split("\n")[0])
    ap.add_argument("root")
    ap.add_argument("folder")
    ap.add_argument("--name", required=True)
    ap.add_argument("--version", required=True)
    ap.add_argument("--about", default="")
    ap.add_argument("--needs-files", action="store_true")
    a = ap.parse_args(argv)
    out = []
    cat = catalogue(a.root, a.folder, a.name, a.version, a.about, a.needs_files, out)
    write(a.root, cat)
    print("wrote %s: %d files, %d bytes%s" % (os.path.join(a.root, "catalogue.json"), len(cat["files"]), cat["bytes"],
                                            "; left out (paths the launcher refuses): %s" % " ".join(out) if out else ""))


if __name__ == "__main__":
    main()
