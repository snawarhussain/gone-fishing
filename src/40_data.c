
/* =================================================================== data */

enum { TR_PINE, TR_BLOSSOM, TR_REED, TR_SPARSE };
enum { FX_NONE, FX_PETALS, FX_FIREFLY, FX_AURORA };
enum { LM_CABIN, LM_PAGODA, LM_HUT, LM_LIGHTHOUSE };

typedef struct {
    const char *name, *blurb;
    int price;
    u32 seed;
    int nl;                       /* mountain layers, far to near */
    float mbase[3], mamp[3], mfreq[3];
    u32 mcol[3];
    float snow;                   /* snow line in U above the shore, 0 = none */
    int tree;
    u32 tcol[2], hill[2], shore;
    float k[3];                   /* water absorption per channel (Beer-Lambert), per full depth */
    u32 scat;                     /* colour of light scattered back by the water */
    u32 bed0, bed1;
    float dbase, dvar, weed;
    u32 weed0, weed1;
    int landmark, fx, snowfall;
    float mist;
} Loc;

#define NLOC 4
static const Loc LOCS[NLOC] = {
    { "Pinewater Lake", "Cold clear water under the pines. Trout, perch, and something old.", 0, 11,
      3, { 7, 5, 2.5f }, { 22, 15, 8 }, { .011f, .017f, .030f }, { 0x6f7f9e, 0x566e8a, 0x44635e }, 21,
      TR_PINE, { 0x2c5a40, 0x1c402c }, { 0x3f6a4c, 0x2a5236 }, 0x7a8658,
      { 3.4f, 1.15f, 0.75f }, 0x3aa8b8, 0x9a8660, 0x5a5040, .62f, .22f, .5f, 0x2a7a3a, 0x7abf52,
      LM_CABIN, FX_NONE, 0, .6f },
    { "Blossom Creek", "Slow jade water and falling petals. Koi drift past the pagoda.", 300, 23,
      2, { 6, 2.5f, 0 }, { 15, 8, 0 }, { .012f, .022f, 0 }, { 0x8fa8c4, 0x6a9a78, 0 }, 0,
      TR_BLOSSOM, { 0xf4a8c4, 0xdc7aa4 }, { 0x6aa868, 0x4a8a52 }, 0x8aa860,
      { 2.8f, 1.0f, 1.5f }, 0x52b89a, 0xa89870, 0x6a6048, .50f, .18f, .6f, 0x3a8a4a, 0x8acf6a,
      LM_PAGODA, FX_PETALS, 0, .4f },
    { "Reedmere Marsh", "Tea-coloured shallows, reeds and fireflies. Big things in the mud.", 1100, 37,
      2, { 3.5f, 1.5f, 0 }, { 8, 4, 0 }, { .008f, .020f, 0 }, { 0x8a98a4, 0x66785e, 0 }, 0,
      TR_REED, { 0x7a8a3a, 0x4a5a2a }, { 0x5a6a3c, 0x44522c }, 0x6a6a38,
      { 1.9f, 1.3f, 2.9f }, 0x86903a, 0x5a4a30, 0x38301e, .42f, .16f, 1.0f, 0x3a6a2a, 0x9aa83a,
      LM_HUT, FX_FIREFLY, 0, 1.0f },
    { "Nordfjord", "Black water between cliffs, snow, and lights in the sky.", 3200, 53,
      3, { 6, 4, 2.5f }, { 21, 15, 8 }, { .013f, .020f, .035f }, { 0x7684a8, 0x4a5878, 0x2e3a4c }, 11,
      TR_SPARSE, { 0x1e4034, 0x16302a }, { 0x3a4450, 0x2a323c }, 0x4a4c56,
      { 3.8f, 1.7f, 0.95f }, 0x2f72a4, 0x565660, 0x2c2c36, .78f, .20f, .3f, 0x5a4a1a, 0x9a8a2a,
      LM_LIGHTHOUSE, FX_AURORA, 1, .3f },
};

enum { SH_FUSI, SH_DEEP, SH_PIKE, SH_EEL, SH_CAT, SH_FLAT, SH_SHARK };
enum { PT_NONE, PT_BARS, PT_SPOTS, PT_STRIPE, PT_PATCH, PT_MOTTLE, PT_WAVY };
enum { TL_FORK, TL_FAN, TL_POINT, TL_LUNATE };
#define D 1 /* active by day */
#define TW 2 /* at dawn and dusk */
#define N 4 /* at night */

/* body profile per shape: a, b (half height ~ s^a (1-s)^b), peduncle, wiggle,
   dorsal fin (from, to, height), anal fin (from, to, height); u runs tail -1 .. nose +1 */
static const float SHAPE[7][10] = {
    { .62f, .95f, .22f, .035f, 0.00f, 0.38f, .50f, -.45f, -.12f, .38f },
    { .75f, .80f, .20f, .030f, -.30f, 0.42f, .40f, -.45f, -.05f, .30f },
    { .32f, .42f, .30f, .040f, -.52f, -.20f, .75f, -.52f, -.22f, .65f },
    { .12f, .30f, .28f, .090f, -.55f, 0.30f, .55f, -.55f, 0.00f, .45f },
    { .20f, .85f, .20f, .050f, 0.15f, 0.40f, .55f, -.50f, -.10f, .38f },
    { .90f, .90f, .18f, .030f, -.50f, 0.55f, .22f, -.50f, 0.50f, .22f },
    { .50f, .90f, .18f, .045f, 0.02f, 0.32f, 1.2f, -.36f, -.20f, .45f },
};

typedef struct {
    const char *name;
    u8 loc, rar, shape, pat, tail, when, school;
    float asp, lmin, lmax;        /* body height / length; length range in cm */
    float wa, wb;                 /* weight in grams = wa * L^wb (length-weight relation) */
    float d0, d1;                 /* preferred depth band, fraction of the water column */
    float spd, fight;
    u32 back, belly, fin, mark;
    int val;
} Sp;

static const Sp SPECIES[] = {
    /* Pinewater Lake */
    { "Roach", 0, 0, SH_DEEP, PT_NONE, TL_FORK, D | TW, 1, .28f, 12, 35, .0090f, 3.10f, .08f, .50f, 7.0f, .22f, 0x7f8f98, 0xe6ecec, 0xd8553a, 0, 6 },
    { "European Perch", 0, 0, SH_DEEP, PT_BARS, TL_FORK, D | TW, 0, .31f, 15, 45, .0120f, 3.10f, .20f, .70f, 6.0f, .38f, 0x5c7a3a, 0xe9e3c0, 0xe07a2a, 0x2a3a1c, 9 },
    { "Whitefish", 0, 0, SH_FUSI, PT_NONE, TL_FORK, D | TW | N, 1, .23f, 25, 60, .0080f, 3.10f, .40f, .90f, 7.0f, .32f, 0x8fa3ad, 0xf2f5f5, 0x9aa7ad, 0, 11 },
    { "Brown Trout", 0, 1, SH_FUSI, PT_SPOTS, TL_FAN, D | TW, 0, .25f, 25, 80, .0110f, 3.00f, .10f, .60f, 8.0f, .60f, 0x8a6a2e, 0xe8d48a, 0xb0762c, 0x3a2410, 24 },
    { "Rainbow Trout", 0, 1, SH_FUSI, PT_STRIPE, TL_FAN, D, 0, .25f, 25, 75, .0110f, 3.00f, .05f, .50f, 9.0f, .62f, 0x5f7f6a, 0xe6e9e2, 0x88988c, 0xe0708c, 26 },
    { "Burbot", 0, 1, SH_EEL, PT_MOTTLE, TL_POINT, TW | N, 0, .13f, 30, 90, .0050f, 3.10f, .80f, 1.0f, 4.0f, .50f, 0x6a5a34, 0xc9bb8a, 0x5a4a2a, 0x2c2412, 30 },
    { "Arctic Char", 0, 2, SH_FUSI, PT_SPOTS, TL_FORK, TW | N, 0, .25f, 30, 80, .0100f, 3.05f, .60f, 1.0f, 8.0f, .78f, 0x2f4a4a, 0xe8643a, 0xe8643a, 0xf2d8c0, 70 },
    { "Northern Pike", 0, 2, SH_PIKE, PT_SPOTS, TL_FORK, D | TW, 0, .15f, 45, 130, .0045f, 3.10f, .15f, .70f, 10.f, .95f, 0x4a6230, 0xd9d6a8, 0xa8622a, 0xcfd89a, 85 },
    { "Old Mossback", 0, 4, SH_PIKE, PT_MOTTLE, TL_FORK, TW | N, 0, .17f, 150, 195, .0045f, 3.10f, .70f, 1.0f, 9.0f, 1.60f, 0x2c4424, 0x9aa86a, 0x6a7a3a, 0x7fae5a, 1500 },
    /* Blossom Creek */
    { "Pale Chub", 1, 0, SH_FUSI, PT_BARS, TL_FORK, D, 1, .24f, 8, 18, .0100f, 3.00f, .05f, .45f, 7.5f, .15f, 0x6a9ab0, 0xf0e6e6, 0xe88aa0, 0xe07a98, 5 },
    { "Ayu", 1, 0, SH_FUSI, PT_NONE, TL_FORK, D | TW, 1, .21f, 12, 30, .0070f, 3.10f, .10f, .55f, 8.0f, .25f, 0x7a8a4a, 0xeeeacc, 0xd8c24a, 0, 8 },
    { "Crucian Carp", 1, 0, SH_DEEP, PT_NONE, TL_FORK, D | TW, 0, .40f, 15, 40, .0200f, 3.00f, .40f, .95f, 5.0f, .35f, 0x8a7a3a, 0xe0d0a0, 0x9a7a3a, 0, 10 },
    { "Cherry Salmon", 1, 1, SH_FUSI, PT_BARS, TL_FORK, TW, 0, .25f, 20, 60, .0105f, 3.02f, .10f, .60f, 9.0f, .60f, 0x5a7a7a, 0xf0e8e4, 0xd88a9a, 0x3a4a5a, 28 },
    { "Common Carp", 1, 1, SH_DEEP, PT_NONE, TL_FORK, D | TW | N, 0, .33f, 35, 100, .0200f, 2.95f, .50f, 1.0f, 5.5f, .85f, 0x7a6a34, 0xe8c870, 0xb07a34, 0, 34 },
    { "Japanese Eel", 1, 1, SH_EEL, PT_NONE, TL_POINT, N, 0, .08f, 40, 100, .0010f, 3.20f, .75f, 1.0f, 6.0f, .55f, 0x3a3a34, 0xd8d4c0, 0x4a4a40, 0, 38 },
    { "Kohaku Koi", 1, 2, SH_DEEP, PT_PATCH, TL_FAN, D, 0, .30f, 30, 90, .0190f, 2.98f, .15f, .70f, 6.0f, .80f, 0xf4f0ec, 0xfaf8f4, 0xf4e8e4, 0xe8442c, 90 },
    { "Golden Koi", 1, 3, SH_DEEP, PT_NONE, TL_FAN, D | TW, 0, .30f, 40, 95, .0190f, 2.98f, .20f, .80f, 6.0f, .90f, 0xf0b030, 0xffe490, 0xf8c850, 0, 240 },
    { "Lantern Koi", 1, 4, SH_DEEP, PT_PATCH, TL_FAN, TW, 0, .31f, 120, 150, .0190f, 2.98f, .40f, .95f, 7.0f, 1.50f, 0xfff0d0, 0xfff8e8, 0xffd070, 0xff8a2a, 1600 },
    /* Reedmere Marsh */
    { "Bluegill", 2, 0, SH_FLAT, PT_BARS, TL_FORK, D | TW, 1, .46f, 8, 28, .0150f, 3.15f, .10f, .60f, 5.5f, .22f, 0x4a6a5a, 0xe89a3a, 0x5a7a8a, 0x2a4a4a, 6 },
    { "Rudd", 2, 0, SH_DEEP, PT_NONE, TL_FORK, D, 1, .31f, 12, 35, .0100f, 3.10f, .05f, .40f, 6.5f, .22f, 0xa8943a, 0xf0e0a0, 0xe0442a, 0, 7 },
    { "Black Crappie", 2, 0, SH_FLAT, PT_MOTTLE, TL_FORK, TW | N, 1, .42f, 15, 40, .0110f, 3.20f, .30f, .80f, 5.5f, .30f, 0x8a9a8a, 0xe8ece4, 0x6a7a6a, 0x1a2a22, 10 },
    { "Tench", 2, 1, SH_DEEP, PT_NONE, TL_FAN, TW | N, 0, .30f, 20, 60, .0150f, 3.05f, .60f, 1.0f, 4.5f, .55f, 0x4a5a2a, 0xb0a04a, 0x3a4a2a, 0, 26 },
    { "Largemouth Bass", 2, 1, SH_FUSI, PT_STRIPE, TL_FORK, D | TW, 0, .29f, 25, 70, .0120f, 3.10f, .15f, .70f, 8.0f, .75f, 0x5a7a3a, 0xe8e8d0, 0x6a8a4a, 0x24341c, 32 },
    { "Channel Catfish", 2, 1, SH_CAT, PT_NONE, TL_FORK, N | TW, 0, .20f, 30, 110, .0080f, 3.05f, .65f, 1.0f, 5.0f, .80f, 0x5a5a5e, 0xd8d8d0, 0x4a4a4e, 0, 36 },
    { "Bowfin", 2, 2, SH_EEL, PT_MOTTLE, TL_FAN, N, 0, .17f, 40, 90, .0090f, 3.00f, .40f, .95f, 6.0f, .90f, 0x5a6a3a, 0xd8d0a0, 0x4a6a4a, 0x2a3a1a, 75 },
    { "Longnose Gar", 2, 2, SH_PIKE, PT_SPOTS, TL_FAN, D, 0, .10f, 60, 150, .0020f, 3.15f, .03f, .35f, 9.0f, .90f, 0x6a6a3a, 0xe8e0c0, 0xb08a4a, 0x2a2a1a, 95 },
    { "The Mud King", 2, 4, SH_CAT, PT_MOTTLE, TL_FAN, N, 0, .21f, 180, 260, .0080f, 3.02f, .80f, 1.0f, 6.0f, 1.80f, 0x3a3a2a, 0xb8b090, 0x2a2a20, 0x1a1a12, 1800 },
    /* Nordfjord */
    { "Atlantic Herring", 3, 0, SH_FUSI, PT_NONE, TL_FORK, D | TW | N, 1, .21f, 20, 40, .0060f, 3.10f, .05f, .50f, 9.0f, .20f, 0x4a6a9a, 0xe8f0f4, 0x7a8a9a, 0, 7 },
    { "Atlantic Mackerel", 3, 0, SH_FUSI, PT_WAVY, TL_LUNATE, D, 1, .19f, 25, 55, .0060f, 3.15f, .03f, .40f, 12.f, .40f, 0x2a8a8a, 0xeef4f4, 0x5a7a8a, 0x10343a, 10 },
    { "Saithe", 3, 0, SH_FUSI, PT_NONE, TL_FORK, D | TW, 1, .22f, 40, 110, .0085f, 3.02f, .20f, .75f, 8.0f, .60f, 0x3a4a3a, 0xd0d8d0, 0x3a4a40, 0, 14 },
    { "Atlantic Cod", 3, 1, SH_FUSI, PT_SPOTS, TL_FAN, D | TW | N, 0, .24f, 40, 140, .0085f, 3.05f, .50f, 1.0f, 6.5f, .80f, 0x7a7a4a, 0xe8e4d4, 0x7a7a5a, 0x4a3a1a, 36 },
    { "Redfish", 3, 1, SH_DEEP, PT_NONE, TL_FORK, D | N, 1, .33f, 25, 70, .0120f, 3.08f, .60f, 1.0f, 5.0f, .50f, 0xe8502a, 0xffb08a, 0xf06a3a, 0, 34 },
    { "Atlantic Salmon", 3, 2, SH_FUSI, PT_SPOTS, TL_FORK, TW, 0, .22f, 50, 130, .0100f, 3.00f, .05f, .50f, 12.f, 1.05f, 0x5a6a7a, 0xf0f2f4, 0x6a7a8a, 0x1a1a22, 110 },
    { "Atlantic Wolffish", 3, 2, SH_EEL, PT_BARS, TL_FAN, D | N, 0, .18f, 60, 140, .0060f, 3.10f, .75f, 1.0f, 5.0f, 1.00f, 0x5a6a8a, 0xb8c0d0, 0x4a5a7a, 0x2a3248, 100 },
    { "Atlantic Halibut", 3, 3, SH_FLAT, PT_MOTTLE, TL_LUNATE, D | TW | N, 0, .40f, 80, 250, .0050f, 3.20f, .85f, 1.0f, 5.5f, 1.40f, 0x5a5238, 0x8a8468, 0x4a4430, 0x2a2618, 320 },
    { "The Old Grey", 3, 4, SH_SHARK, PT_MOTTLE, TL_LUNATE, N, 0, .17f, 280, 460, .0040f, 3.10f, .75f, 1.0f, 5.0f, 2.00f, 0x5a6068, 0x9aa0a4, 0x4a5058, 0x3a4048, 2400 },
};
#undef D
#undef TW
#undef N
#define NSP ((int)(sizeof SPECIES / sizeof SPECIES[0]))

static const char *RAR_NAME[5] = { "common", "uncommon", "rare", "epic", "legendary" };
static const u32 RAR_COL[5] = { 0xd0d4d8, 0x8fe08a, 0x6ab8ff, 0xd08aff, 0xffcf5a };
static const float RAR_W[5] = { 10, 5, 2, 0.7f, 0.07f };

/* gear: four tracks, five tiers each */
static const char *GEAR_TRACK[4] = { "Rod", "Reel", "Line", "Lure" };
static const char *GEAR_WHAT[4] = { "casts farther, forgives more", "reels faster", "holds stronger fish", "draws fish from farther, rarer ones too" };
static const char *GEAR_NAME[4][5] = {
    { "Willow Switch", "Fibreglass Rod", "Graphite Rod", "Carbon Pro", "Heirloom Bamboo" },
    { "Tin Spool", "Brass Reel", "Smooth Drag", "Twin Gear", "Silent Bearing" },
    { "Cotton Line", "Mono 6 lb", "Braid 12 lb", "Fluoro 20 lb", "Spider Silk" },
    { "Bent Pin", "Brass Spinner", "Feather Jig", "Glow Minnow", "Golden Fly" },
};
static const int GEAR_PRICE[5] = { 0, 70, 260, 800, 2200 };
static const float GEAR_CAST[5] = { 42, 56, 70, 84, 100 };
static const float GEAR_REEL[5] = { 9, 11.5f, 14, 17, 20 };
static const float GEAR_LINE[5] = { 1.0f, 1.3f, 1.7f, 2.2f, 2.9f };
static const float GEAR_LURE[5] = { 1.0f, 1.25f, 1.5f, 1.8f, 2.2f };
static const u32 LURE_COL[5] = { 0xc8c8c8, 0xffc840, 0xff5a4a, 0x7affc8, 0xffe060 };

/* the player's save */
static struct {
    int coins, gear[4], loc;
    u8 unlocked[NLOC];
    int caught[64];
    float best[64];
    int total;
} PL;
