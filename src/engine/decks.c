/*
 * MTG_SNES — Fase 3: 5 Decks Balanceados de 40 Cartas (Pool Core 60)
 */
#include "decks.h"

const DeckPreset deck_presets[DECK_PRESET_COUNT] = {
    /* 0: WHITE ANGELS & KNIGHTS (40 cartas: 16 lands + 24 spells) */
    {
        "WHITE ANGELS",
        "AGGRO + REMOVAL",
        COL_W,
        11,
        {
            { CARD_PLAINS,               14 },
            { CARD_SAVANNAH,              2 },
            { CARD_SAVANNAH_LIONS,        4 },
            { CARD_WHITE_KNIGHT,          4 },
            { CARD_SERRA_ANGEL,           3 },
            { CARD_SWORDS_TO_PLOWSHARES,  3 },
            { CARD_PACIFISM,              2 },
            { CARD_RAISE_THE_ALARM,       3 },
            { CARD_CRUSADE,               2 },
            { CARD_HEALING_SALVE,         2 },
            { CARD_WRATH_OF_GOD,          1 }
        }
    },
    /* 1: BLUE CONTROL (40 cartas: 16 lands + 24 spells) */
    {
        "BLUE CONTROL",
        "FLYERS + COUNTER",
        COL_U,
        11,
        {
            { CARD_ISLAND,           14 },
            { CARD_TUNDRA,            2 },
            { CARD_PHANTOM_MONSTER,   4 },
            { CARD_AIR_ELEMENTAL,     3 },
            { CARD_MAHAMOTI_DJINN,    2 },
            { CARD_COUNTERSPELL,      3 },
            { CARD_UNSUMMON,          3 },
            { CARD_BOOMERANG,         2 },
            { CARD_DIVINATION,        3 },
            { CARD_OPT,               2 },
            { CARD_CONTROL_MAGIC,     2 }
        }
    },
    /* 2: BLACK SHADOW (40 cartas: 16 lands + 24 spells) */
    {
        "BLACK SHADOW",
        "VAMPIRES + KILL",
        COL_B,
        11,
        {
            { CARD_SWAMP,             14 },
            { CARD_UNDERGROUND_SEA,    2 },
            { CARD_TYPHOID_RATS,       4 },
            { CARD_BLACK_KNIGHT,       4 },
            { CARD_HYPNOTIC_SPECTER,   3 },
            { CARD_VAMPIRE_NIGHTHAWK,  3 },
            { CARD_SENGIR_VAMPIRE,     2 },
            { CARD_DARK_RITUAL,        2 },
            { CARD_DOOM_BLADE,         2 },
            { CARD_MURDER,             2 },
            { CARD_SIGN_IN_BLOOD,      2 }
        }
    },
    /* 3: RED BURN (40 cartas: 16 lands + 24 spells) */
    {
        "RED BURN",
        "SPEED + FIRE",
        COL_R,
        11,
        {
            { CARD_MOUNTAIN,       14 },
            { CARD_BADLANDS,        2 },
            { CARD_RAGING_GOBLIN,   4 },
            { CARD_GOBLIN_PIKER,    4 },
            { CARD_SHIVAN_DRAGON,   2 },
            { CARD_LIGHTNING_BOLT,  4 },
            { CARD_SHOCK,           3 },
            { CARD_INCINERATE,      3 },
            { CARD_FIREBALL,        2 },
            { CARD_LAVA_AXE,        1 },
            { CARD_PYROCLASM,       1 }
        }
    },
    /* 4: GREEN STOMPY (40 cartas: 16 lands + 24 spells) */
    {
        "GREEN STOMPY",
        "RAMP + BEASTS",
        COL_G,
        11,
        {
            { CARD_FOREST,             14 },
            { CARD_TAIGA,               2 },
            { CARD_LLANOWAR_ELVES,      4 },
            { CARD_ELVISH_MYSTIC,       2 },
            { CARD_GRIZZLY_BEARS,       4 },
            { CARD_LEATHERBACK_BALOTH,  3 },
            { CARD_GIANT_SPIDER,        3 },
            { CARD_COLOSSAL_DREADMAW,   2 },
            { CARD_GIANT_GROWTH,        3 },
            { CARD_RAMPANT_GROWTH,      2 },
            { CARD_OVERRUN,             1 }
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
