# weather: wind, rain, surf and fire in one engine

The four weather engines as one, each with its own level (the review of 2026-11-11: a bed is one
track with a mix a hand can ride, not four of the five tracks; the user: "okay with us making
weather from which you can select 1 of the 4"). It does both: one element up and the rest at 0
is that element alone; all four up is the whole storm, if the block has room for it.

Like the elements it sounds with no notes (`MOD_F_DRONE`), and the track's mute swells each away
over `swell`. A key goes to all four: a gust (and the whistle's pitch), a shower, a wave, a stoking.

Pages:
- **mix**: `wind`, `rain`, `surf`, `fire`, each 0-100 % (rain 100, the others 0, to start). At 0 an
  element is not run at all, so it costs nothing; a level moved glides across the block.
- **wind**: `strength`, `gusts`, `whistle`, `rumble`.
- **water & fire**, a pick page: encoder 1 chooses the element, encoders 2-4 set its three knobs.
  **rain**: `amount`, `drops`, `water`; **surf**: `waves`, `sea`, `foam`; **fire**: `crackle`,
  `pops`, `roar`. (They had a page each; with the page budget at five, 2026-11-18, they share one.)
- **out**: `low cut` and `high cut` on the sum (one filter for all, in place of each element's own),
  `width` (100 is each element's own width: wind's 70, the others' 100) and `swell` (all four's).

Wind's `tone` is left at its default: the cuts do that job here. Everything else is the element's
own parameter, with its range and default; see each module's README (`modules/wind`, `rain`, `surf`,
`fire`).

How it is built: the elements are the modules as they are, compiled again here, each in a file of
its own (`el_wind.c` ... `el_fire.c`, which `#include` the module's source under another
descriptor name) so their statics stay apart, and `weather.c` runs them as the rack would. A change
to an element's module changes weather too (the Makefile's `MOD_DEP_weather` rebuilds it). One
element alone gives the same samples as its module (weathermix_test checks it); with more than one,
the sum goes through the elements' ceiling once more.

Level: at the defaults it is rain, -24 LUFS; each element alone at 100 is at its own -24.

Cost: each element running costs what its module does alone (`app/COSTS.CFG`: wind 2.1-2.2 %,
rain 5.8-7.9, surf 2.7-4.2, fire 3.1-4.1), plus a mixing loop; all four together about 18 % of a
block before making them cheaper. Not yet measured as weather on the unit: the rack learns it
until a measured row is in COSTS.CFG.

The four modules are on the shelf in the rack's TYPE list (still there, dimmed, and songs that use
them load them).

Test: `tests/host/weathermix_test.c`.
