#!/usr/bin/env python3
# SPDX-License-Identifier: MIT
"""The site's pages made from the repository's own documents, so the two never drift apart:
each copied to website/docs/ with a title for Docusaurus, its links to the other synced pages
kept, and its links to anything else in the repository sent to GitHub.

    tools/sitedocs.py            (make site does it before the build)

The pages written for the site alone (intro, install, try) live in website/docs/ and are
tracked; the made ones are listed in website/.gitignore."""
import json
import os
import re
import sys

ROOT = os.path.abspath(os.path.join(os.path.dirname(os.path.abspath(__file__)), ".."))
REPO = "https://github.com/chalkwalk/shuttle/blob/main/"
# repository document -> (the site's page, its place in the sidebar)
PAGES = {
    "docs/MANUAL.md": ("manual.md", 3),
    "docs/TUTORIAL.md": ("tutorial.md", 4),
    "songs/README.md": ("songs.md", 5),
    "docs/GMFONT.md": ("gm-font.md", 6),
    "docs/MODULES.md": ("modules.md", 7),
}
LINK = re.compile(r"(\]\()([^)\s]+)(\))")


def rewrite(src, text):
    base = os.path.dirname(src)

    def one(m):
        target = m[2]
        if re.match(r"[a-z]+:", target) or target.startswith("#"):
            return m[0]
        path, _, frag = target.partition("#")
        rel = os.path.normpath(os.path.join(base, path)).replace(os.sep, "/")
        if rel in PAGES:
            new = PAGES[rel][0]
        else:
            new = REPO + rel
        return m[1] + new + ("#" + frag if frag else "") + m[3]
    return LINK.sub(one, text)


def page(src, name, pos):
    text = open(os.path.join(ROOT, src)).read()
    m = re.match(r"#\s+(.+)\n", text)
    title = m[1].strip() if m else name[:-3]
    body = rewrite(src, text[m.end():] if m else text)
    head = "---\ntitle: %s\nsidebar_position: %d\ncustom_edit_url: %s\nformat: md\n---\n\n" % (
        json.dumps(title), pos, REPO + src)     # (quoted: a title may hold a colon)
    head += "<!-- Made by tools/sitedocs.py from %s: edit that, not this. -->\n" % src
    return head + body


def main():
    out = os.path.join(ROOT, "website", "docs")
    os.makedirs(out, exist_ok=True)
    for src, (name, pos) in PAGES.items():
        with open(os.path.join(out, name), "w") as f:
            f.write(page(src, name, pos))
    print("sitedocs: %d pages into website/docs/" % len(PAGES))
    return 0


if __name__ == "__main__":
    sys.exit(main())
