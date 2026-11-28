---
sidebar_position: 2
title: Install
---

<!-- SPDX-License-Identifier: MIT -->

Shuttle is an app for Hako: **install Hako first** ([Hako's guide](https://hako.chalkwalkmusic.com/docs/owners)).
Then there are two ways.

## From Hako's Apps page

In Chrome or Edge, open [Hako's Apps page](https://hako.chalkwalkmusic.com/apps/) with the unit on
USB and the launcher's menu showing (three quick clicks of the power button from any app).

- **Try it** runs Shuttle from the unit's memory and writes nothing. Three clicks go back to the
  menu, and Shuttle is gone again.
- **Install** copies the `SHUTTLE` folder to the unit's disk. SHUTTLE is in the menu from then on.
  It needs Hako's launcher 8 or later for the three demo songs (launcher 7 writes files two folders
  deep at most, and leaves them out); they are in the release zip too.

## By hand, from the release zip

The zip from the [releases](https://github.com/chalkwalk/shuttle/releases) holds a `SHUTTLE`
folder and `INSTALL.TXT`.

1. On the unit, go to the launcher's menu. While it shows, the unit is a USB disk for the computer.
2. Copy the `SHUTTLE` folder to the root of the unit's disk. If an older Shuttle is there, replace
   its files: your songs in `SHUTTLE/DATA/PATCH/` keep their own names, which the demo songs
   (`DE000001.CFG` and on) never use.
3. Eject the disk on the computer. SHUTTLE is in the menu; OK starts it.

## Room

The unit's disk is 8 MB. Measured on a disk made like the unit's, `SHUTTLE/` takes about 2 MB,
and a unit with Hako and the stock synth's file (`STOCK/ELZ_1.BIN`) has about 4.6 MB free, so it
fits with room for songs. `INSTALL.TXT` in each release gives that release's measured numbers.
A recorded GM font takes about 2.2 MB more: see [A better GM font](./gm-font.md).
