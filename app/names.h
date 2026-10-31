/* Song names: two words (after Lockstep's naming, seq_play's NameGen). Typing on 37 keys and
 * five knobs is slow: a song is named when first kept (name_pick), and renamed on SONG's name
 * page, a word on each of encoders 1 and 2. Six letters a word at most: the name is 13 at most,
 * and a word fits a value cell.
 *
 * Since 2026-11-25 (docs/design/2026-11-25-song-names-design.md) a song is known by
 * its name: the title bar shows its short form, the first two letters of each word ("Faded
 * Wire" is FaWi). So no two words of a list start with the same two letters: a name of the
 * lists and its short form are one to one, 128 x 128 = 16384 of them (tests/host/names_test.c). */

#ifndef NAMES_H
#define NAMES_H
#include <stdint.h>

#define NAME_WORDS      128
#define NAME_SHOWN      10                  /* the words a side's knob offers a song */
#define NAME_LEN        16                  /* "Amber Fox" and its 0: room to spare */

static const char *const name_words[2][NAME_WORDS] = {
    {
        "Absent", "Acid", "Adrift", "Agile", "Airy", "Alpine", "Amber", "Analog", "Arctic", "Ashen",
        "Atomic", "Aural", "Awake", "Azure", "Bare", "Bitter", "Blue", "Bold", "Bright", "Buried",
        "Calm", "Cerise", "Chrome", "Clear", "Cobalt", "Crisp", "Curved", "Cyan", "Dark", "Deep",
        "Dim", "Dreamy", "Dusky", "Early", "Eerie", "Empty", "Epic", "Exotic", "Faded", "Feral",
        "Fiery", "Fluid", "Foggy", "Frozen", "Fuzzy", "Gauzy", "Gentle", "Gilded", "Glass",
        "Golden", "Grey", "Hazy", "Heavy", "Hidden", "Hollow", "Humid", "Icy", "Idle", "Indigo",
        "Iron", "Ivory", "Jaded", "Keen", "Late", "Liquid", "Lone", "Lunar", "Lyric", "Magic",
        "Mellow", "Misty", "Molten", "Muted", "Mystic", "Narrow", "Neon", "Nimble", "Noble",
        "Ochre", "Opal", "Ornate", "Pale", "Pearly", "Pink", "Plain", "Polar", "Proud", "Pure",
        "Quiet", "Rapid", "Remote", "Rising", "Rosy", "Rusty", "Salt", "Scenic", "Secret", "Shy",
        "Silent", "Slow", "Smoky", "Snowy", "Soft", "Sparse", "Static", "Sunken", "Swift", "Tawny",
        "Tender", "Thin", "Tidal", "Tribal", "Ultra", "Umber", "Uneven", "Urban", "Vast", "Velvet",
        "Violet", "Vocal", "Warm", "Weary", "White", "Wild", "Woven", "Yellow", "Young", "Zesty", },
    {
        "Abyss", "Acorn", "Altar", "Amulet", "Anchor", "Apex", "Arrow", "Aspen", "Atlas", "Aurora",
        "Axis", "Basin", "Beacon", "Birch", "Bloom", "Bridge", "Cable", "Cedar", "Chord", "Cinder",
        "Cloud", "Comet", "Crane", "Cycle", "Dawn", "Delta", "Dome", "Drift", "Dune", "Eagle",
        "Echo", "Elm", "Ember", "Engine", "Epoch", "Falcon", "Fern", "Field", "Flare", "Fox",
        "Frost", "Garden", "Geyser", "Ghost", "Glider", "Gong", "Grove", "Harbor", "Heron", "Hive",
        "Horn", "Icicle", "Inlet", "Iris", "Island", "Ivy", "Jade", "Jewel", "Jungle", "Kite",
        "Lagoon", "Light", "Lute", "Lynx", "Maple", "Meadow", "Mirror", "Moth", "Muse", "Myth",
        "Nebula", "Night", "Nova", "Oasis", "Ocean", "Olive", "Onyx", "Opera", "Orbit", "Otter",
        "Owl", "Petal", "Phase", "Pine", "Planet", "Portal", "Prism", "Pulse", "Pylon", "Quartz",
        "Raven", "Reed", "Rhythm", "River", "Rocket", "Ruin", "Scroll", "Seed", "Shore", "Signal",
        "Sky", "Slope", "Smoke", "Snow", "Song", "Spiral", "Storm", "Summit", "Swan", "Temple",
        "Thread", "Tide", "Tower", "Train", "Tundra", "Umbra", "Valley", "Vine", "Voice", "Wave",
        "Well", "Whale", "Wire", "Wolf", "Wren", "Yacht", "Zephyr", "Zone", },
};

static uint32_t name_rand(uint32_t *s)
{
    *s = *s * 1664525u + 1013904223u;
    return *s >> 8;
}

/* The words a side offers for seed: ten of its list, none twice. */
static void name_row(uint32_t seed, unsigned side, uint8_t out[NAME_SHOWN])
{
    uint8_t idx[NAME_WORDS];
    unsigned i;
    (void)side;
    for (i = 0; i < NAME_WORDS; i++)
        idx[i] = (uint8_t)i;
    for (i = 0; i < NAME_SHOWN; i++) {      /* the first ten of a shuffle */
        unsigned j = i + name_rand(&seed) % (NAME_WORDS - i);
        uint8_t t = idx[i];
        idx[i] = idx[j], idx[j] = t;
        out[i] = idx[i];
    }
}

/* A name's short form, for the title bar: the first two letters of each of its first two words,
 * as written ("Faded Wire": FaWi; a one-letter word gives one); no name: "new". */
static void name_short(const char *name, char out[8])
{
    unsigned k = 0, w, i;
    for (w = 0; w < 2; w++) {
        while (*name == ' ')
            name++;
        for (i = 0; *name && *name != ' '; name++, i++)
            if (i < 2)
                out[k++] = *name;
    }
    if (!k)
        out[k++] = 'n', out[k++] = 'e', out[k++] = 'w';
    out[k] = 0;
}
#endif
