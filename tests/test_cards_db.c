/* Testes Unitarios (PC GCC) — Validacao do Banco de 60 Cartas (Card Forge DSL -> C99) */
#include <stdio.h>
#include <string.h>
#include "cards_db.h"

static int failures = 0;

#define CHECK(cond, msg) do { \
    if (!(cond)) { \
        printf("FAIL: %s (line %d)\n", msg, __LINE__); \
        failures++; \
    } \
} while (0)

int main(void)
{
    int i;
    int lands = 0, w_cnt = 0, u_cnt = 0, b_cnt = 0, r_cnt = 0, g_cnt = 0;

    CHECK(CARD_COUNT == 60, "Pool deve ter exatamente 60 cartas");

    /* 1. Valida integridade estrutural de todas as 60 cartas e seus bytecodes */
    for (i = 0; i < CARD_COUNT; i++)
    {
        const CardDef *c = &card_defs[i];
        CHECK(c->id == (u16)i, "card_defs[i].id deve casar com indice");
        CHECK(c->name != NULL && strlen(c->name) > 0, "Carta sem nome");
        CHECK(c->type_str != NULL && strlen(c->type_str) > 0, "Carta sem tipo");
        CHECK(c->bc_offset + c->bc_len <= CARD_BYTECODE_SIZE, "Bytecode fora dos limites");
        CHECK(c->bc_len >= 1, "Bytecode vazio");
        CHECK(card_bytecode[c->bc_offset + c->bc_len - 1] == OP_END, "Bytecode deve terminar com OP_END");

        if (c->type_mask & TYPE_LAND) lands++;
        else if (c->color_mask & COL_W) w_cnt++;
        else if (c->color_mask & COL_U) u_cnt++;
        else if (c->color_mask & COL_B) b_cnt++;
        else if (c->color_mask & COL_R) r_cnt++;
        else if (c->color_mask & COL_G) g_cnt++;
    }

    CHECK(lands == 10, "Deve haver 10 terrenos (5 basicos + 5 duais)");
    CHECK(w_cnt == 10, "Deve haver 10 cartas Brancas");
    CHECK(u_cnt == 10, "Deve haver 10 cartas Azuis");
    CHECK(b_cnt == 10, "Deve haver 10 cartas Pretas");
    CHECK(r_cnt == 10, "Deve haver 10 cartas Vermelhas");
    CHECK(g_cnt == 10, "Deve haver 10 cartas Verdes");

    /* 2. Spot-checks de cartas iconicas e seus opcodes Forge-lite */
    {
        const CardDef *bolt = &card_defs[CARD_LIGHTNING_BOLT];
        CHECK(strcmp(bolt->name, "Lightning Bolt") == 0, "Lightning Bolt nome");
        CHECK((bolt->type_mask & TYPE_INSTANT) != 0, "Lightning Bolt eh Instant");
        CHECK(bolt->cost_r == 1 && bolt->cmc == 1, "Lightning Bolt custa R");
        CHECK(card_bytecode[bolt->bc_offset] == OP_DEAL_DAMAGE, "Bolt opcode OP_DEAL_DAMAGE");
        CHECK(card_bytecode[bolt->bc_offset + 1] == TGT_ANY, "Bolt target Any");
        CHECK(card_bytecode[bolt->bc_offset + 2] == 3, "Bolt 3 dano");
    }
    {
        const CardDef *serra = &card_defs[CARD_SERRA_ANGEL];
        CHECK(serra->power == 4 && serra->toughness == 4, "Serra Angel 4/4");
        CHECK(serra->cost_generic == 3 && serra->cost_w == 2 && serra->cmc == 5, "Serra Angel 3WW");
        CHECK((serra->keywords & (KW_FLYING | KW_VIGILANCE)) == (KW_FLYING | KW_VIGILANCE), "Serra Flying+Vigilance");
    }
    {
        const CardDef *cs = &card_defs[CARD_COUNTERSPELL];
        CHECK(cs->cost_u == 2 && cs->cmc == 2, "Counterspell UU");
        CHECK(card_bytecode[cs->bc_offset] == OP_COUNTER, "Counterspell OP_COUNTER");
    }
    {
        const CardDef *nh = &card_defs[CARD_VAMPIRE_NIGHTHAWK];
        CHECK(nh->power == 2 && nh->toughness == 3, "Nighthawk 2/3");
        CHECK((nh->keywords & (KW_FLYING | KW_DEATHTOUCH | KW_LIFELINK)) ==
              (KW_FLYING | KW_DEATHTOUCH | KW_LIFELINK), "Nighthawk Flying+Deathtouch+Lifelink");
    }
    {
        const CardDef *shivan = &card_defs[CARD_SHIVAN_DRAGON];
        CHECK(shivan->power == 5 && shivan->toughness == 5, "Shivan Dragon 5/5");
        CHECK((shivan->keywords & KW_FLYING) != 0, "Shivan Flying");
        CHECK(card_bytecode[shivan->bc_offset] == OP_PUMP, "Shivan OP_PUMP");
    }
    {
        const CardDef *elves = &card_defs[CARD_LLANOWAR_ELVES];
        CHECK(elves->power == 1 && elves->toughness == 1 && elves->cost_g == 1, "Llanowar Elves 1/1 G");
        CHECK(card_bytecode[elves->bc_offset] == OP_ADD_MANA, "Llanowar OP_ADD_MANA");
        CHECK(card_bytecode[elves->bc_offset + 1] == COL_G, "Llanowar produz G");
    }
    {
        const CardDef *wrath = &card_defs[CARD_WRATH_OF_GOD];
        CHECK(wrath->cmc == 4 && wrath->cost_w == 2, "Wrath of God 2WW");
        CHECK(card_bytecode[wrath->bc_offset] == OP_DESTROY_ALL, "Wrath OP_DESTROY_ALL");
    }
    {
        const CardDef *tundra = &card_defs[CARD_TUNDRA];
        CHECK((tundra->type_mask & TYPE_LAND) != 0, "Tundra eh Land");
        CHECK(card_bytecode[tundra->bc_offset] == OP_ADD_MANA, "Tundra OP_ADD_MANA");
        CHECK(card_bytecode[tundra->bc_offset + 1] == (COL_W | COL_U), "Tundra produz W ou U");
    }

    if (failures == 0)
    {
        printf("ALL TESTS PASSED! (60 cards, %d bytecode bytes verified)\n", CARD_BYTECODE_SIZE);
        return 0;
    }
    printf("FAILED: %d check(s) failed.\n", failures);
    return 1;
}
