/*
 * MTG_SNES — 5 Decks Oficiais Balanceados de 60 Cartas (Pool Core 120)
 * Todos seguem regras oficiais Constructed: 60 cartas (24 terrenos + 36 magicas), max 4 copias.
 */
#include "decks.h"

const DeckPreset deck_presets[DECK_PRESET_COUNT] = {
    /* 0: WHITE ANGELS & KNIGHTS (60 cartas: 24 lands + 24 criaturas + 12 magicas) */
    {
        "WHITE ANGELS",
        "60C AGGRO + ANGELS",
        COL_W,
        17,
        {
            { CARD_PLAINS,               20 },
            { CARD_SAVANNAH,              2 },
            { CARD_PLATEAU,               2 },
            { CARD_SAVANNAH_LIONS,        4 },
            { CARD_ELITE_VANGUARD,        3 },
            { CARD_SUNTAIL_HAWK,          3 },
            { CARD_WHITE_KNIGHT,          4 },
            { CARD_SILVER_KNIGHT,         3 },
            { CARD_FENCING_ACE,           2 },
            { CARD_SERRA_ANGEL,           3 },
            { CARD_BANESLAYER_ANGEL,      2 },
            { CARD_SWORDS_TO_PLOWSHARES,  4 },
            { CARD_PACIFISM,              2 },
            { CARD_RAISE_THE_ALARM,       2 },
            { CARD_HOLY_STRENGTH,         2 },
            { CARD_CRUSADE,               1 },
            { CARD_HONOR_OF_THE_PURE,     1 }
        }
    },
    /* 1: BLUE CONTROL (60 cartas: 24 lands + 20 criaturas + 16 magicas) */
    {
        "BLUE CONTROL",
        "60C FLYERS + COUNTER",
        COL_U,
        18,
        {
            { CARD_ISLAND,                20 },
            { CARD_TUNDRA,                 2 },
            { CARD_TROPICAL_ISLAND,        2 },
            { CARD_FLYING_MEN,             3 },
            { CARD_WALL_OF_FROST,          2 },
            { CARD_WIND_DRAKE,             4 },
            { CARD_PHANTOM_MONSTER,        4 },
            { CARD_AIR_ELEMENTAL,          3 },
            { CARD_SERRA_SPHINX,           2 },
            { CARD_MAHAMOTI_DJINN,         1 },
            { CARD_SPHINX_OF_JWAR_ISLE,    1 },
            { CARD_COUNTERSPELL,           4 },
            { CARD_CANCEL,                 2 },
            { CARD_UNSUMMON,               3 },
            { CARD_DIVINATION,             2 },
            { CARD_PONDER,                 2 },
            { CARD_JACES_INGENUITY,        1 },
            { CARD_CONTROL_MAGIC,          2 }
        }
    },
    /* 2: BLACK SHADOW (60 cartas: 24 lands + 24 criaturas + 12 magicas) */
    {
        "BLACK SHADOW",
        "60C VAMPIRES + DRAIN",
        COL_B,
        17,
        {
            { CARD_SWAMP,             20 },
            { CARD_UNDERGROUND_SEA,    2 },
            { CARD_SCRUBLAND,          2 },
            { CARD_TYPHOID_RATS,       4 },
            { CARD_CHILD_OF_NIGHT,     3 },
            { CARD_BLACK_KNIGHT,       3 },
            { CARD_GIFTED_AETHERBORN,  3 },
            { CARD_HYPNOTIC_SPECTER,   3 },
            { CARD_VAMPIRE_NIGHTHAWK,  4 },
            { CARD_ABYSSAL_SPECTER,    2 },
            { CARD_SENGIR_VAMPIRE,     2 },
            { CARD_DARK_RITUAL,        2 },
            { CARD_UNHOLY_STRENGTH,    2 },
            { CARD_BAD_MOON,           2 },
            { CARD_DOOM_BLADE,         2 },
            { CARD_MURDER,             2 },
            { CARD_SORINS_THIRST,      2 }
        }
    },
    /* 3: RED BURN (60 cartas: 24 lands + 22 criaturas + 14 magicas) */
    {
        "RED BURN",
        "60C SPEED + DRAGONS",
        COL_R,
        16,
        {
            { CARD_MOUNTAIN,            20 },
            { CARD_BADLANDS,             2 },
            { CARD_VOLCANIC_ISLAND,      2 },
            { CARD_RAGING_GOBLIN,        4 },
            { CARD_GOBLIN_PIKER,         4 },
            { CARD_GOBLIN_CHARIOT,       4 },
            { CARD_LIGHTNING_ELEMENTAL,  3 },
            { CARD_FURNACE_WHELP,        3 },
            { CARD_FIRE_ELEMENTAL,       2 },
            { CARD_SHIVAN_DRAGON,        2 },
            { CARD_LIGHTNING_BOLT,       4 },
            { CARD_SHOCK,                3 },
            { CARD_SEARING_SPEAR,        3 },
            { CARD_FLAME_SLASH,          2 },
            { CARD_FIREBALL,             1 },
            { CARD_DRAGON_FODDER,        1 }
        }
    },
    /* 4: GREEN STOMPY (60 cartas: 24 lands + 26 criaturas + 10 magicas) */
    {
        "GREEN STOMPY",
        "60C RAMP + BEASTS",
        COL_G,
        19,
        {
            { CARD_FOREST,              20 },
            { CARD_TAIGA,                2 },
            { CARD_BAYOU,                2 },
            { CARD_LLANOWAR_ELVES,       4 },
            { CARD_ELVISH_MYSTIC,        4 },
            { CARD_FYNDHORN_ELVES,       2 },
            { CARD_GARRUKS_COMPANION,    3 },
            { CARD_KALONIAN_TUSKER,      3 },
            { CARD_LEATHERBACK_BALOTH,   3 },
            { CARD_GIANT_SPIDER,         2 },
            { CARD_CRAW_WURM,            2 },
            { CARD_COLOSSAL_DREADMAW,    2 },
            { CARD_PLATED_SLAGWURM,      1 },
            { CARD_GIANT_GROWTH,         3 },
            { CARD_TITANIC_GROWTH,       2 },
            { CARD_RAMPANT_GROWTH,       2 },
            { CARD_OAKENFORM,            1 },
            { CARD_GAEAS_ANTHEM,         1 },
            { CARD_OVERRUN,              1 }
        }
    }
};

void mtgLoadDeckPreset(GameState *g, u8 player, u8 preset_idx)
{
    const DeckPreset *dp;
    u8 e, k;

    if (player >= MAX_PLAYERS)
        return;
    if (preset_idx >= DECK_PRESET_COUNT)
        preset_idx = 0;

    dp = &deck_presets[preset_idx];
    for (e = 0; e < dp->entry_count; e++)
    {
        for (k = 0; k < dp->entries[e].count; k++)
            mtgAddCardToZone(g, dp->entries[e].card_id, player, ZONE_LIBRARY);
    }
}
