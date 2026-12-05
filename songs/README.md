# Songs

`demo/` holds the songs a release puts on the unit, and the web build plays them:

| File | Song | Scenes |
|---|---|---|
| `DE000001.CFG` | Faded Wire | 3 |
| `DE000002.CFG` | Static Basin | 3 |
| `DE000003.CFG` | Mellow Quartz | 2 |
| `DE000005.CFG` | Liquid Ember | 3 |
| `DE00001A.CFG` | Iron Comet | 3 |
| `DE00001E.CFG` | Woven Fern | 3 |
| `DE000029.CFG` | Narrow Spiral | 3 |
| `DE000044.CFG` | Lunar Maple | 3 |

A song is a text file in `SHUTTLE/DATA/PATCH/` on the unit's disk. Its name is its id in hex. The
demos use ids from `DE000001` up, so copying them onto a unit doesn't replace an owner's songs, which
count up from `00000001`. Shuttle lists every file it finds there.

**Every demo has scenes.** `tests/host/demos.py` loads each demo in Shuttle on the computer and
checks three things: the song names no module the release lacks, it sounds when played, and it has
more than one scene. To add a demo, save it on the unit and copy it from `SHUTTLE/DATA/PATCH/` into
`demo/` (`tools/songs.py backup` copies them all). A song the owner made on a unit that has the
demos may already have a `DE` id (Iron Comet came as `DE00001A`); keep it, so a release
doesn't add a second copy beside the owner's. Then run `make test`.

## Songs from the rack

Before it became Shuttle, the app kept its songs in `RACK/DATA/`. Shuttle reads only `SHUTTLE/`.
To bring old songs across, mount the unit's disk from the launcher's menu and run the converter
once:

    tools/convert_rack.py /media/$USER/ELZ_1 /media/$USER/ELZ_1

The first path is where to read `RACK/DATA/`, and the second is where to write `SHUTTLE/DATA/`;
they can be the same disk or a copy of it. The converter renames `RACK.CFG` to `SHUTTLE.CFG` and
`RACKSET.CFG` to `SET.CFG`. It copies everything else as it is; the song files never named the
folder.

It deletes nothing and is safe to run again. If a file in `SHUTTLE/DATA/` already differs from the
old one, it keeps that file and prints its name. Once you've checked your songs, you can delete
`RACK/` from the computer.
