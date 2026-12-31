/* Testes Unitarios (PC GCC) — Validacao do Banco de 120 Cartas (Card Forge DSL -> C99) */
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

    CHECK(CARD_COUNT == 120, "Pool deve ter exatamente 120 cartas");

    /* 1. Valida integridade estrutural de todas as 120 cartas e seus bytecodes */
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

    CHECK(lands == 15, "Deve haver 15 terrenos (5 basicos + 10 duais)");
    CHECK(w_cnt == 21, "Deve haver 21 cartas Brancas");
    CHECK(u_cnt == 21, "Deve haver 21 cartas Azuis");
    CHECK(b_cnt == 21, "Deve haver 21 cartas Pretas");
    CHECK(r_cnt == 21, "Deve haver 21 cartas Vermelhas");
    CHECK(g_cnt == 21, "Deve haver 21 cartas Verdes");

    /* 2. Spot-checks de cartas iconicas (Core 60 + 60 novas!) */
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
        const CardDef *bsa = &card_defs[CARD_BANESLAYER_ANGEL];
        CHECK(bsa->power == 5 && bsa->toughness == 5 && bsa->cmc == 5, "Baneslayer Angel 5/5 3WW");
        CHECK((bsa->keywords & (KW_FLYING | KW_FIRST_STRIKE | KW_LIFELINK)) ==
              (KW_FLYING | KW_FIRST_STRIKE | KW_LIFELINK), "Baneslayer Flying+FirstStrike+Lifelink");
    }
    {
        const CardDef *hs = &card_defs[CARD_HOLY_STRENGTH];
        CHECK((hs->type_mask & TYPE_AURA) != 0, "Holy Strength eh Aura");
        CHECK(card_bytecode[hs->bc_offset] == OP_AURA_PUMP, "Holy Strength OP_AURA_PUMP");
        CHECK(card_bytecode[hs->bc_offset + 1] == 1 && card_bytecode[hs->bc_offset + 2] == 2, "Holy Strength +1/+2");
    }
    {
        const CardDef *sphinx = &card_defs[CARD_SPHINX_OF_JWAR_ISLE];
        CHECK(sphinx->power == 5 && sphinx->toughness == 5, "Sphinx 5/5");
        CHECK((sphinx->keywords & (KW_FLYING | KW_HEXPROOF)) == (KW_FLYING | KW_HEXPROOF), "Sphinx Flying+Hexproof");
    }
    {
        const CardDef *bm = &card_defs[CARD_BAD_MOON];
        CHECK(card_bytecode[bm->bc_offset] == OP_STATIC_PUMP, "Bad Moon OP_STATIC_PUMP");
        CHECK(card_bytecode[bm->bc_offset + 1] == COL_B && card_bytecode[bm->bc_offset + 2] == 0, "Bad Moon all black");
    }
    {
        const CardDef *ed = &card_defs[CARD_ESSENCE_DRAIN];
        CHECK(card_bytecode[ed->bc_offset] == OP_DRAIN, "Essence Drain OP_DRAIN");
        CHECK(card_bytecode[ed->bc_offset + 2] == 3 && card_bytecode[ed->bc_offset + 3] == 3, "Essence Drain 3/3");
    }
    {
        const CardDef *fw = &card_defs[CARD_FURNACE_WHELP];
        CHECK(fw->power == 2 && fw->toughness == 2 && (fw->act_cost & ACT_COST_R), "Furnace Whelp 2/2 pump R");
    }
    {
        const CardDef *ps = &card_defs[CARD_PLATED_SLAGWURM];
        CHECK(ps->power == 8 && ps->toughness == 8 && (ps->keywords & KW_HEXPROOF), "Plated Slagwurm 8/8 Hexproof");
    }
    {
        const CardDef *vi = &card_defs[CARD_VOLCANIC_ISLAND];
        CHECK((vi->type_mask & TYPE_LAND) != 0, "Volcanic Island eh Land");
        CHECK(card_bytecode[vi->bc_offset + 1] == (COL_U | COL_R), "Volcanic Island produz U ou R");
    }

    if (failures == 0)
    {
        printf("ALL TESTS PASSED! (120 cards, %d bytecode bytes verified)\n", CARD_BYTECODE_SIZE);
        return 0;
    }
    printf("FAILED: %d check(s) failed.\n", failures);
    return 1;
}
