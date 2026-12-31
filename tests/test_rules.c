/*
 * MTG_SNES — Fase 2: Suite de Testes Unitarios do Motor de Regras (Forge-Lite)
 * 32 cenarios reais de Magic: The Gathering testados em C99 puro no PC.
 */
#include <stdio.h>
#include <string.h>
#include "game_state.h"
#include "decks.h"

static int total_checks = 0;
static int total_fails  = 0;
static int total_tests  = 0;

#define CHECK(cond, msg) do { \
    total_checks++; \
    if (!(cond)) { \
        printf("  FAIL [line %d]: %s\n", __LINE__, msg); \
        total_fails++; \
    } \
} while (0)

#define RUN_TEST(fn) do { \
    int before = total_fails; \
    total_tests++; \
    fn(); \
    if (total_fails == before) \
        printf("  [OK] %s\n", #fn); \
    else \
        printf("  [XX] %s\n", #fn); \
} while (0)

static GameState gs;

static void setupSimpleMain1(u16 seed)
{
    mtgInitGame(&gs, seed);
    gs.turn_number     = 1;
    gs.active_player   = 0;
    gs.priority_player = 0;
    mtgEnterPhase(&gs, PHASE_MAIN1);
}

static void addLibraryFiller(u8 player, u16 def_id, u8 count)
{
    u8 i;
    for (i = 0; i < count; i++)
        mtgAddCardToZone(&gs, def_id, player, ZONE_LIBRARY);
}

/* 1. Estrutura de Turno, 1o turno sem draw, untap, 1 land por turno */
static void test_turn_structure_and_land_limit(void)
{
    u8 p0_land1, p0_land2;
    mtgInitGame(&gs, 1234);
    addLibraryFiller(0, CARD_PLAINS, 15);
    addLibraryFiller(1, CARD_MOUNTAIN, 15);

    mtgStartMatch(&gs, 0);
    CHECK(gs.turn_number == 1 && gs.active_player == 0, "Turno 1 comeca com P0");
    CHECK(gs.phase == PHASE_MAIN1, "StartMatch entra em MAIN1");
    CHECK(gs.players[0].zones[ZONE_HAND].count == 7, "P0 compra 7 cartas");
    CHECK(gs.players[1].zones[ZONE_HAND].count == 7, "P1 compra 7 cartas");

    p0_land1 = gs.players[0].zones[ZONE_HAND].cards[0];
    p0_land2 = gs.players[0].zones[ZONE_HAND].cards[1];
    CHECK(mtgPlayLand(&gs, 0, p0_land1) == ACT_OK, "1o terreno no turno permitido");
    CHECK(mtgPlayLand(&gs, 0, p0_land2) == ACT_ERR_LAND_LIMIT, "2o terreno no turno bloqueado");

    /* Vira o terreno e passa o turno inteiro para P1 */
    CHECK(mtgTapForMana(&gs, 0, p0_land1, COL_W) == ACT_OK, "Vira Plains para {W}");
    CHECK(gs.players[0].pool.mana[MANA_W] == 1, "Pool P0 tem 1 W");

    /* Avanca ate Turno 2 (P1) -> P1 compra carta no Draw Step (turn_number == 2) */
    mtgAdvanceToPhase(&gs, PHASE_CLEANUP);
    /* Cleanup ja trocou para P1, turno 2, PHASE_UPKEEP */
    CHECK(gs.turn_number == 2 && gs.active_player == 1, "Turno 2 pertence a P1");
    CHECK(gs.phase == PHASE_UPKEEP, "Apos Cleanup entra em Upkeep do proximo jogador");
    CHECK(gs.players[0].pool.mana[MANA_W] == 0, "Mana pool esvaziou ao mudar de fase");

    mtgAdvanceToPhase(&gs, PHASE_MAIN1);
    CHECK(gs.players[1].zones[ZONE_HAND].count == 8, "P1 comprou carta no Turno 2 (7 -> 8)");

    /* Avanca ate Turno 3 (P0) -> Plains de P0 desvira no Untap! */
    mtgAdvanceToPhase(&gs, PHASE_CLEANUP);
    CHECK(gs.turn_number == 3 && gs.active_player == 0, "Turno 3 volta para P0");
    CHECK(gs.cards[p0_land1].tapped == 0, "Plains de P0 desvirou no Untap");
}

/* 2. Mana, Dual Lands, Auto-Tapper e Llanowar Elves (Summoning Sickness) */
static void test_mana_dual_lands_and_llanowar(void)
{
    u8 tundra, forest, elves, bears;
    setupSimpleMain1(42);

    tundra = mtgAddCardToZone(&gs, CARD_TUNDRA, 0, ZONE_BATTLEFIELD);
    forest = mtgAddCardToZone(&gs, CARD_FOREST, 0, ZONE_BATTLEFIELD);
    elves  = mtgAddCardToZone(&gs, CARD_LLANOWAR_ELVES, 0, ZONE_BATTLEFIELD);
    bears  = mtgAddCardToZone(&gs, CARD_GRIZZLY_BEARS, 0, ZONE_HAND);

    /* Llanowar Elves entrou agora -> summoning_sick == 1 -> nao pode virar para mana! */
    CHECK(mtgTapForMana(&gs, 0, elves, COL_G) == ACT_ERR_SUMMONING_SICK,
          "Llanowar Elves sofre enjoo de invocacao no 1o turno");

    /* Dual land Tundra produz U ou W */
    CHECK(mtgTapForMana(&gs, 0, tundra, COL_U) == ACT_OK, "Tundra gera {U}");
    CHECK(gs.players[0].pool.mana[MANA_U] == 1, "Pool tem 1 U");
    CHECK(mtgTapForMana(&gs, 0, tundra, COL_W) == ACT_ERR_TAPPED, "Tundra ja virada");

    /* Auto-tapper usa Forest para completar {1}{G} do Grizzly Bears (1 U ja no pool!) */
    CHECK(mtgCastSpell(&gs, 0, bears, TGT_KIND_NONE, 0, 0) == ACT_OK, "Conjura Grizzly Bears");
    CHECK(gs.cards[forest].tapped == 1, "Auto-tapper virou Forest");
    mtgResolveAllStack(&gs);
    CHECK(gs.cards[bears].zone == ZONE_BATTLEFIELD, "Grizzly Bears entrou no campo");

    /* No turno seguinte, Llanowar Elves perde summoning sickness e gera {G} */
    gs.cards[elves].summoning_sick = 0;
    CHECK(mtgTapForMana(&gs, 0, elves, COL_G) == ACT_OK, "Llanowar Elves gera {G} sem enjoo");
    CHECK(gs.players[0].pool.mana[MANA_G] == 1, "Pool tem 1 G de Llanowar Elves");
}

/* 3. ICONICO: Giant Growth em resposta a Lightning Bolt na Stack (LIFO)! */
static void test_giant_growth_responds_to_lightning_bolt(void)
{
    u8 bears, mtn, forest, bolt, growth;
    setupSimpleMain1(100);

    mtn    = mtgAddCardToZone(&gs, CARD_MOUNTAIN, 0, ZONE_BATTLEFIELD);
    bolt   = mtgAddCardToZone(&gs, CARD_LIGHTNING_BOLT, 0, ZONE_HAND);

    forest = mtgAddCardToZone(&gs, CARD_FOREST, 1, ZONE_BATTLEFIELD);
    bears  = mtgAddCardToZone(&gs, CARD_GRIZZLY_BEARS, 1, ZONE_BATTLEFIELD);
    growth = mtgAddCardToZone(&gs, CARD_GIANT_GROWTH, 1, ZONE_HAND);
    (void)mtn; (void)forest;

    /* P0 conjura Lightning Bolt dando alvo no Grizzly Bears (2/2) de P1 */
    CHECK(mtgCastSpell(&gs, 0, bolt, TGT_KIND_CARD, bears, 0) == ACT_OK, "P0 conjura Bolt");
    CHECK(gs.stack_count == 1, "Stack tem 1 spell (Bolt)");

    /* P0 passa prioridade para P1 */
    CHECK(mtgPassPriority(&gs) == ACT_OK, "P0 passa prioridade");
    CHECK(gs.priority_player == 1, "P1 recebe prioridade para responder");

    /* P1 responde com Giant Growth (+3/+3) no Grizzly Bears! */
    CHECK(mtgCastSpell(&gs, 1, growth, TGT_KIND_CARD, bears, 0) == ACT_OK, "P1 responde com Giant Growth");
    CHECK(gs.stack_count == 2, "Stack tem 2 spells (Bolt embaixo, Growth no topo)");

    /* P1 passa -> P0 passa -> Giant Growth resolve PRIMEIRO (LIFO)! */
    mtgPassPriority(&gs);
    mtgPassPriority(&gs);
    CHECK(gs.stack_count == 1, "Growth resolveu, resta Bolt na pilha");
    CHECK(gs.cards[bears].eff_power == 5 && gs.cards[bears].eff_toughness == 5,
          "Grizzly Bears virou 5/5 antes do Bolt resolver");

    /* P0 passa -> P1 passa -> Lightning Bolt resolve (3 dano em 5/5 -> sobrevive!) */
    mtgPassPriority(&gs);
    mtgPassPriority(&gs);
    CHECK(gs.stack_count == 0, "Stack vazia");
    CHECK(gs.cards[bears].zone == ZONE_BATTLEFIELD, "Grizzly Bears sobreviveu ao Bolt!");
    CHECK(gs.cards[bears].damage_marked == 3, "Grizzly Bears tem 3 de dano marcado");
    CHECK(gs.cards[bolt].zone == ZONE_GRAVEYARD, "Bolt foi ao cemiterio");
    CHECK(gs.cards[growth].zone == ZONE_GRAVEYARD, "Giant Growth foi ao cemiterio");
}

/* 4. Counterspell anulando Lightning Bolt na Stack */
static void test_counterspell_on_stack(void)
{
    u8 bolt, cs;
    u16 bolt_uid;
    setupSimpleMain1(101);

    mtgAddCardToZone(&gs, CARD_MOUNTAIN, 0, ZONE_BATTLEFIELD);
    bolt = mtgAddCardToZone(&gs, CARD_LIGHTNING_BOLT, 0, ZONE_HAND);

    mtgAddCardToZone(&gs, CARD_ISLAND, 1, ZONE_BATTLEFIELD);
    mtgAddCardToZone(&gs, CARD_ISLAND, 1, ZONE_BATTLEFIELD);
    cs = mtgAddCardToZone(&gs, CARD_COUNTERSPELL, 1, ZONE_HAND);

    CHECK(mtgCastSpell(&gs, 0, bolt, TGT_KIND_PLAYER, 1, 0) == ACT_OK, "P0 conjura Bolt em P1");
    bolt_uid = gs.stack[0].uid;

    mtgPassPriority(&gs);
    CHECK(mtgCastSpell(&gs, 1, cs, TGT_KIND_STACK, bolt_uid, 0) == ACT_OK, "P1 responde com Counterspell");
    mtgResolveAllStack(&gs);

    CHECK(gs.players[1].life == 20, "P1 nao sofreu dano (Bolt anulado!)");
    CHECK(gs.cards[bolt].zone == ZONE_GRAVEYARD, "Bolt anulado foi para o cemiterio");
    CHECK(gs.cards[cs].zone == ZONE_GRAVEYARD, "Counterspell foi para o cemiterio");
}

/* 5. Fizzle na resolucao: Unsummon salva criatura em resposta a Murder */
static void test_fizzle_via_unsummon(void)
{
    u8 angel, murder, unsummon;
    setupSimpleMain1(102);

    mtgAddCardToZone(&gs, CARD_SWAMP, 0, ZONE_BATTLEFIELD);
    mtgAddCardToZone(&gs, CARD_SWAMP, 0, ZONE_BATTLEFIELD);
    mtgAddCardToZone(&gs, CARD_SWAMP, 0, ZONE_BATTLEFIELD);
    murder = mtgAddCardToZone(&gs, CARD_MURDER, 0, ZONE_HAND);

    mtgAddCardToZone(&gs, CARD_ISLAND, 1, ZONE_BATTLEFIELD);
    angel    = mtgAddCardToZone(&gs, CARD_SERRA_ANGEL, 1, ZONE_BATTLEFIELD);
    unsummon = mtgAddCardToZone(&gs, CARD_UNSUMMON, 1, ZONE_HAND);

    CHECK(mtgCastSpell(&gs, 0, murder, TGT_KIND_CARD, angel, 0) == ACT_OK, "P0 conjura Murder na Serra Angel");
    mtgPassPriority(&gs);
    CHECK(mtgCastSpell(&gs, 1, unsummon, TGT_KIND_CARD, angel, 0) == ACT_OK, "P1 responde com Unsummon");
    mtgResolveAllStack(&gs);

    CHECK(gs.cards[angel].zone == ZONE_HAND, "Serra Angel voltou para a mao de P1 salva!");
    CHECK(gs.cards[murder].zone == ZONE_GRAVEYARD, "Murder fizzled e foi ao cemiterio");
}

/* 6. Swords to Plowshares: exila criatura e controlador ganha vida = poder efetivo */
static void test_swords_to_plowshares(void)
{
    u8 shivan, swords;
    setupSimpleMain1(103);

    mtgAddCardToZone(&gs, CARD_PLAINS, 0, ZONE_BATTLEFIELD);
    swords = mtgAddCardToZone(&gs, CARD_SWORDS_TO_PLOWSHARES, 0, ZONE_HAND);
    shivan = mtgAddCardToZone(&gs, CARD_SHIVAN_DRAGON, 1, ZONE_BATTLEFIELD);

    CHECK(mtgCastSpell(&gs, 0, swords, TGT_KIND_CARD, shivan, 0) == ACT_OK, "P0 conjura Swords");
    mtgResolveAllStack(&gs);

    CHECK(gs.cards[shivan].zone == ZONE_EXILE, "Shivan Dragon foi EXILADO (nao cemiterio)");
    CHECK(gs.players[1].life == 25, "P1 ganhou 5 de vida (20 -> 25)");
}

/* 7. Wrath of God e Pyroclasm (Board Wipes) */
static void test_board_wipes_wrath_and_pyroclasm(void)
{
    u8 lions, bears, angel, pyro, wrath;
    setupSimpleMain1(104);

    mtgAddCardToZone(&gs, CARD_MOUNTAIN, 0, ZONE_BATTLEFIELD);
    mtgAddCardToZone(&gs, CARD_MOUNTAIN, 0, ZONE_BATTLEFIELD);
    mtgAddCardToZone(&gs, CARD_PLAINS, 0, ZONE_BATTLEFIELD);
    mtgAddCardToZone(&gs, CARD_PLAINS, 0, ZONE_BATTLEFIELD);
    mtgAddCardToZone(&gs, CARD_PLAINS, 0, ZONE_BATTLEFIELD);
    mtgAddCardToZone(&gs, CARD_PLAINS, 0, ZONE_BATTLEFIELD);

    lions = mtgAddCardToZone(&gs, CARD_SAVANNAH_LIONS, 1, ZONE_BATTLEFIELD); /* 2/1 */
    bears = mtgAddCardToZone(&gs, CARD_GRIZZLY_BEARS, 1, ZONE_BATTLEFIELD);  /* 2/2 */
    angel = mtgAddCardToZone(&gs, CARD_SERRA_ANGEL, 1, ZONE_BATTLEFIELD);    /* 4/4 */
    pyro  = mtgAddCardToZone(&gs, CARD_PYROCLASM, 0, ZONE_HAND);
    wrath = mtgAddCardToZone(&gs, CARD_WRATH_OF_GOD, 0, ZONE_HAND);

    CHECK(mtgCastSpell(&gs, 0, pyro, TGT_KIND_NONE, 0, 0) == ACT_OK, "Conjura Pyroclasm");
    mtgResolveAllStack(&gs);
    CHECK(gs.cards[lions].zone == ZONE_GRAVEYARD, "Savannah Lions morreu para Pyroclasm");
    CHECK(gs.cards[bears].zone == ZONE_GRAVEYARD, "Grizzly Bears morreu para Pyroclasm");
    CHECK(gs.cards[angel].zone == ZONE_BATTLEFIELD && gs.cards[angel].damage_marked == 2,
          "Serra Angel sobreviveu com 2 de dano");

    CHECK(mtgCastSpell(&gs, 0, wrath, TGT_KIND_NONE, 0, 0) == ACT_OK, "Conjura Wrath of God");
    mtgResolveAllStack(&gs);
    CHECK(gs.cards[angel].zone == ZONE_GRAVEYARD, "Wrath of God destruiu Serra Angel");
}

/* 8. Raise the Alarm (Tokens) + Unsummon fazendo token sumir via SBA */
static void test_tokens_and_sba_cease_to_exist(void)
{
    u8 rta, unsummon, tok0, tok1;
    setupSimpleMain1(105);

    mtgAddCardToZone(&gs, CARD_PLAINS, 0, ZONE_BATTLEFIELD);
    mtgAddCardToZone(&gs, CARD_PLAINS, 0, ZONE_BATTLEFIELD);
    mtgAddCardToZone(&gs, CARD_ISLAND, 0, ZONE_BATTLEFIELD);
    rta      = mtgAddCardToZone(&gs, CARD_RAISE_THE_ALARM, 0, ZONE_HAND);
    unsummon = mtgAddCardToZone(&gs, CARD_UNSUMMON, 0, ZONE_HAND);

    CHECK(mtgCastSpell(&gs, 0, rta, TGT_KIND_NONE, 0, 0) == ACT_OK, "Conjura Raise the Alarm");
    mtgResolveAllStack(&gs);

    /* 3 lands + 2 spells + 2 tokens = card_count == 7 (indices 5 e 6 sao os tokens) */
    tok0 = (u8)(gs.card_count - 2);
    tok1 = (u8)(gs.card_count - 1);
    CHECK(gs.cards[tok0].is_token && gs.cards[tok0].zone == ZONE_BATTLEFIELD, "Token 1 criado no campo");
    CHECK(gs.cards[tok1].is_token && gs.cards[tok1].eff_power == 1 && gs.cards[tok1].eff_toughness == 1,
          "Token 2 e 1/1");

    /* Unsummon no Token 1 -> vai pra mao -> SBA remove o token do jogo (ZONE_NONE)! */
    CHECK(mtgCastSpell(&gs, 0, unsummon, TGT_KIND_CARD, tok0, 0) == ACT_OK, "Unsummon no Token");
    mtgResolveAllStack(&gs);
    CHECK(gs.cards[tok0].zone == ZONE_NONE, "Token deixou de existir via SBA ao sair do campo");
    CHECK(gs.players[0].zones[ZONE_HAND].count == 0, "Token nao permaneceu na mao");
}

/* 9. Combate: Flying vs Solo, Flying vs Reach (Giant Spider), Vigilance e Haste */
static void test_combat_flying_reach_vigilance_haste(void)
{
    u8 angel, goblin, bears, spider;
    setupSimpleMain1(106);

    angel  = mtgAddCardToZone(&gs, CARD_SERRA_ANGEL, 0, ZONE_BATTLEFIELD);
    gs.cards[angel].summoning_sick = 0;
    goblin = mtgAddCardToZone(&gs, CARD_RAGING_GOBLIN, 0, ZONE_BATTLEFIELD);
    /* Raging Goblin tem summoning_sick == 1, mas tem HASTE! */

    bears  = mtgAddCardToZone(&gs, CARD_GRIZZLY_BEARS, 1, ZONE_BATTLEFIELD);
    spider = mtgAddCardToZone(&gs, CARD_GIANT_SPIDER, 1, ZONE_BATTLEFIELD);

    mtgEnterPhase(&gs, PHASE_COMBAT_ATTACKERS);
    CHECK(mtgDeclareAttacker(&gs, 0, angel) == ACT_OK, "Serra Angel ataca");
    CHECK(gs.cards[angel].tapped == 0, "Vigilance: Serra Angel NAO vira ao atacar!");
    CHECK(mtgDeclareAttacker(&gs, 0, goblin) == ACT_OK, "Haste: Raging Goblin ataca no 1o turno!");
    CHECK(gs.cards[goblin].tapped == 1, "Raging Goblin vira ao atacar");

    mtgEnterPhase(&gs, PHASE_COMBAT_BLOCKERS);
    CHECK(mtgDeclareBlocker(&gs, 1, bears, angel) == ACT_ERR_CANT_BLOCK,
          "Grizzly Bears (sem Flying/Reach) NAO pode bloquear Serra Angel");
    CHECK(mtgDeclareBlocker(&gs, 1, spider, angel) == ACT_OK,
          "Giant Spider (Reach) PODE bloquear Serra Angel");

    mtgAdvanceToPhase(&gs, PHASE_COMBAT_END);
    CHECK(gs.cards[spider].zone == ZONE_GRAVEYARD, "Giant Spider (2/4) morreu para Serra Angel (4/4)");
    CHECK(gs.cards[angel].zone == ZONE_BATTLEFIELD && gs.cards[angel].damage_marked == 2,
          "Serra Angel sobreviveu com 2 de dano");
    CHECK(gs.players[1].life == 19, "Raging Goblin passou 1 de dano ao defensor (20 -> 19)");
}

/* 10. Combate: First Strike (White Knight 2/2 FS mata Grizzly Bears 2/2 sem sofrer dano!) */
static void test_combat_first_strike(void)
{
    u8 wk, bears;
    setupSimpleMain1(107);

    wk    = mtgAddCardToZone(&gs, CARD_WHITE_KNIGHT, 0, ZONE_BATTLEFIELD);
    bears = mtgAddCardToZone(&gs, CARD_GRIZZLY_BEARS, 1, ZONE_BATTLEFIELD);
    gs.cards[wk].summoning_sick = 0;

    mtgEnterPhase(&gs, PHASE_COMBAT_ATTACKERS);
    CHECK(mtgDeclareAttacker(&gs, 0, wk) == ACT_OK, "White Knight ataca");
    mtgEnterPhase(&gs, PHASE_COMBAT_BLOCKERS);
    CHECK(mtgDeclareBlocker(&gs, 1, bears, wk) == ACT_OK, "Grizzly Bears bloqueia White Knight");

    mtgAdvanceToPhase(&gs, PHASE_COMBAT_END);
    CHECK(gs.cards[bears].zone == ZONE_GRAVEYARD, "Grizzly Bears morreu no First Strike step");
    CHECK(gs.cards[wk].zone == ZONE_BATTLEFIELD && gs.cards[wk].damage_marked == 0,
          "White Knight sobreviveu com 0 de dano!");
}

/* 11. Combate: Deathtouch + Lifelink (Vampire Nighthawk 2/3 vs Colossal Dreadmaw 6/6) */
static void test_combat_deathtouch_lifelink(void)
{
    u8 hawk, maw;
    setupSimpleMain1(108);

    maw  = mtgAddCardToZone(&gs, CARD_COLOSSAL_DREADMAW, 0, ZONE_BATTLEFIELD);
    hawk = mtgAddCardToZone(&gs, CARD_VAMPIRE_NIGHTHAWK, 1, ZONE_BATTLEFIELD);
    gs.cards[maw].summoning_sick = 0;

    mtgEnterPhase(&gs, PHASE_COMBAT_ATTACKERS);
    CHECK(mtgDeclareAttacker(&gs, 0, maw) == ACT_OK, "Colossal Dreadmaw (6/6 Trample) ataca");
    mtgEnterPhase(&gs, PHASE_COMBAT_BLOCKERS);
    CHECK(mtgDeclareBlocker(&gs, 1, hawk, maw) == ACT_OK, "Vampire Nighthawk (2/3 DT/LL) bloqueia");

    mtgAdvanceToPhase(&gs, PHASE_COMBAT_END);
    CHECK(gs.cards[maw].zone == ZONE_GRAVEYARD, "Colossal Dreadmaw (6/6) morreu para 2 de dano com Deathtouch!");
    CHECK(gs.cards[hawk].zone == ZONE_GRAVEYARD, "Vampire Nighthawk (2/3) morreu para 3 de dano");
    /* P1 recebeu 3 de Trample (6 - 3 = 3) e ganhou 2 de Lifelink -> 20 - 3 + 2 = 19! */
    CHECK(gs.players[1].life == 19, "Trample passou 3 de dano e Lifelink curou 2 (20 - 3 + 2 = 19)");
}

/* 12. Combate: Trample puro e Multiplos Bloqueadores */
static void test_combat_trample_and_double_block(void)
{
    u8 maw, b1, b2;
    setupSimpleMain1(109);

    maw = mtgAddCardToZone(&gs, CARD_COLOSSAL_DREADMAW, 0, ZONE_BATTLEFIELD); /* 6/6 Trample */
    b1  = mtgAddCardToZone(&gs, CARD_GRIZZLY_BEARS, 1, ZONE_BATTLEFIELD);     /* 2/2 */
    b2  = mtgAddCardToZone(&gs, CARD_SAVANNAH_LIONS, 1, ZONE_BATTLEFIELD);    /* 2/1 */
    gs.cards[maw].summoning_sick = 0;

    mtgEnterPhase(&gs, PHASE_COMBAT_ATTACKERS);
    CHECK(mtgDeclareAttacker(&gs, 0, maw) == ACT_OK, "Dreadmaw ataca");
    mtgEnterPhase(&gs, PHASE_COMBAT_BLOCKERS);
    CHECK(mtgDeclareBlocker(&gs, 1, b1, maw) == ACT_OK, "Grizzly Bears bloqueia #1");
    CHECK(mtgDeclareBlocker(&gs, 1, b2, maw) == ACT_OK, "Savannah Lions bloqueia #2");

    mtgAdvanceToPhase(&gs, PHASE_COMBAT_END);
    CHECK(gs.cards[b1].zone == ZONE_GRAVEYARD, "Bear (2/2) recebeu 2 letal e morreu");
    CHECK(gs.cards[b2].zone == ZONE_GRAVEYARD, "Lions (2/1) recebeu 1 letal e morreu");
    CHECK(gs.cards[maw].zone == ZONE_BATTLEFIELD && gs.cards[maw].damage_marked == 4,
          "Dreadmaw recebeu 2+2=4 de dano e sobreviveu");
    /* 6 - 2 - 1 = 3 de dano excedente de Trample no defensor! */
    CHECK(gs.players[1].life == 17, "Trample passou 3 de dano excedente (20 -> 17)");
}

/* 13. Protection (DEBT): White Knight (Protection from Black) */
static void test_protection_debt(void)
{
    u8 wk, bk, murder, doom;
    setupSimpleMain1(110);

    wk = mtgAddCardToZone(&gs, CARD_WHITE_KNIGHT, 0, ZONE_BATTLEFIELD);
    gs.cards[wk].summoning_sick = 0;

    bk     = mtgAddCardToZone(&gs, CARD_BLACK_KNIGHT, 1, ZONE_BATTLEFIELD);
    murder = mtgAddCardToZone(&gs, CARD_MURDER, 1, ZONE_HAND);
    doom   = mtgAddCardToZone(&gs, CARD_DOOM_BLADE, 1, ZONE_HAND);
    mtgAddCardToZone(&gs, CARD_SWAMP, 1, ZONE_BATTLEFIELD);
    mtgAddCardToZone(&gs, CARD_SWAMP, 1, ZONE_BATTLEFIELD);
    mtgAddCardToZone(&gs, CARD_SWAMP, 1, ZONE_BATTLEFIELD);

    /* T (Target): Murder e Doom Blade (pretos) NAO podem dar alvo em White Knight */
    mtgPassPriority(&gs); /* P1 recebe prioridade */
    CHECK(mtgCastSpell(&gs, 1, murder, TGT_KIND_CARD, wk, 0) == ACT_ERR_INVALID_TARGET,
          "Protection(Black): Murder nao pode dar alvo em White Knight");
    CHECK(mtgCastSpell(&gs, 1, doom, TGT_KIND_CARD, wk, 0) == ACT_ERR_INVALID_TARGET,
          "Protection(Black): Doom Blade nao pode dar alvo em White Knight");

    /* B (Block): Black Knight NAO pode bloquear White Knight */
    mtgEnterPhase(&gs, PHASE_COMBAT_ATTACKERS);
    CHECK(mtgDeclareAttacker(&gs, 0, wk) == ACT_OK, "White Knight ataca");
    mtgEnterPhase(&gs, PHASE_COMBAT_BLOCKERS);
    CHECK(mtgDeclareBlocker(&gs, 1, bk, wk) == ACT_ERR_CANT_BLOCK,
          "Protection(Black): Black Knight nao pode bloquear White Knight");

    /* D (Damage): Dano de fonte preta e prevenido a 0 */
    mtgDealDamageToCard(&gs, bk, COL_B, 1, 0, wk, 5);
    CHECK(gs.cards[wk].damage_marked == 0, "Protection(Black): dano de fonte preta prevenido a 0");
}

/* 14. Auras & Layers: Pacifism + Disenchant + SBA quando criatura morre */
static void test_aura_pacifism_and_disenchant(void)
{
    u8 bears, pacifism, disenchant;
    setupSimpleMain1(111);

    mtgAddCardToZone(&gs, CARD_PLAINS, 0, ZONE_BATTLEFIELD);
    mtgAddCardToZone(&gs, CARD_PLAINS, 0, ZONE_BATTLEFIELD);
    pacifism = mtgAddCardToZone(&gs, CARD_PACIFISM, 0, ZONE_HAND);

    bears = mtgAddCardToZone(&gs, CARD_GRIZZLY_BEARS, 1, ZONE_BATTLEFIELD);
    gs.cards[bears].summoning_sick = 0;
    mtgAddCardToZone(&gs, CARD_PLAINS, 1, ZONE_BATTLEFIELD);
    mtgAddCardToZone(&gs, CARD_PLAINS, 1, ZONE_BATTLEFIELD);
    disenchant = mtgAddCardToZone(&gs, CARD_DISENCHANT, 1, ZONE_HAND);

    CHECK(mtgCastSpell(&gs, 0, pacifism, TGT_KIND_CARD, bears, 0) == ACT_OK, "P0 encanta Bears com Pacifism");
    mtgResolveAllStack(&gs);
    CHECK(gs.cards[pacifism].zone == ZONE_BATTLEFIELD && gs.cards[pacifism].attached_to == bears,
          "Pacifism anexado ao Grizzly Bears");
    CHECK(gs.cards[bears].cant_attack_block == 1, "Layer 6: Bears marcado cant_attack_block");

    /* Turno de P1: Bears NAO pode atacar enquanto pacifismo esta ativo */
    gs.active_player = 1;
    mtgEnterPhase(&gs, PHASE_COMBAT_ATTACKERS);
    CHECK(mtgDeclareAttacker(&gs, 1, bears) == ACT_ERR_CANT_ATTACK, "Bears com Pacifism nao pode atacar");

    /* P1 destroi Pacifism com Disenchant -> Bears volta a poder atacar! */
    CHECK(mtgCastSpell(&gs, 1, disenchant, TGT_KIND_CARD, pacifism, 0) == ACT_OK, "P1 usa Disenchant no Pacifism");
    mtgResolveAllStack(&gs);
    CHECK(gs.cards[pacifism].zone == ZONE_GRAVEYARD, "Pacifism destruido");
    CHECK(gs.cards[bears].cant_attack_block == 0, "Layer 6 recalculado: Bears liberado!");
    CHECK(mtgDeclareAttacker(&gs, 1, bears) == ACT_OK, "Bears agora pode atacar normalmente");
}

/* 15. Control Magic (Layer 2) + Naturalize devolvendo controle ao dono */
static void test_control_magic_layer2(void)
{
    u8 djinn, cm, nat;
    setupSimpleMain1(112);

    mtgAddCardToZone(&gs, CARD_ISLAND, 0, ZONE_BATTLEFIELD);
    mtgAddCardToZone(&gs, CARD_ISLAND, 0, ZONE_BATTLEFIELD);
    mtgAddCardToZone(&gs, CARD_ISLAND, 0, ZONE_BATTLEFIELD);
    mtgAddCardToZone(&gs, CARD_ISLAND, 0, ZONE_BATTLEFIELD);
    cm = mtgAddCardToZone(&gs, CARD_CONTROL_MAGIC, 0, ZONE_HAND);

    djinn = mtgAddCardToZone(&gs, CARD_MAHAMOTI_DJINN, 1, ZONE_BATTLEFIELD);
    gs.cards[djinn].summoning_sick = 0;
    mtgAddCardToZone(&gs, CARD_FOREST, 1, ZONE_BATTLEFIELD);
    mtgAddCardToZone(&gs, CARD_FOREST, 1, ZONE_BATTLEFIELD);
    nat = mtgAddCardToZone(&gs, CARD_NATURALIZE, 1, ZONE_HAND);

    CHECK(mtgCastSpell(&gs, 0, cm, TGT_KIND_CARD, djinn, 0) == ACT_OK, "P0 conjura Control Magic no Djinn de P1");
    mtgResolveAllStack(&gs);
    CHECK(gs.cards[djinn].controller == 0, "Layer 2: P0 agora controla Mahamoti Djinn");
    CHECK(gs.cards[djinn].owner == 1, "Dono original continua sendo P1");
    CHECK(gs.cards[djinn].summoning_sick == 1, "Criatura roubada ganha enjoo de invocacao");

    /* P1 usa Naturalize no Control Magic -> Djinn retorna ao controle de P1! */
    mtgPassPriority(&gs);
    CHECK(mtgCastSpell(&gs, 1, nat, TGT_KIND_CARD, cm, 0) == ACT_OK, "P1 usa Naturalize no Control Magic");
    mtgResolveAllStack(&gs);
    CHECK(gs.cards[cm].zone == ZONE_GRAVEYARD, "Control Magic destruido");
    CHECK(gs.cards[djinn].controller == 1, "Layer 2: controle retornou para P1");
}

/* 16. Crusade (Layer 7c): +1/+1 estatico para todas as criaturas brancas */
static void test_crusade_static_layer7(void)
{
    u8 lions, bears, crusade, boom;
    setupSimpleMain1(113);

    mtgAddCardToZone(&gs, CARD_PLAINS, 0, ZONE_BATTLEFIELD);
    mtgAddCardToZone(&gs, CARD_PLAINS, 0, ZONE_BATTLEFIELD);
    mtgAddCardToZone(&gs, CARD_ISLAND, 0, ZONE_BATTLEFIELD);
    mtgAddCardToZone(&gs, CARD_ISLAND, 0, ZONE_BATTLEFIELD);

    lions   = mtgAddCardToZone(&gs, CARD_SAVANNAH_LIONS, 0, ZONE_BATTLEFIELD); /* 2/1 W */
    bears   = mtgAddCardToZone(&gs, CARD_GRIZZLY_BEARS, 0, ZONE_BATTLEFIELD);  /* 2/2 G */
    crusade = mtgAddCardToZone(&gs, CARD_CRUSADE, 0, ZONE_HAND);
    boom    = mtgAddCardToZone(&gs, CARD_BOOMERANG, 0, ZONE_HAND);

    CHECK(mtgCastSpell(&gs, 0, crusade, TGT_KIND_NONE, 0, 0) == ACT_OK, "Conjura Crusade");
    mtgResolveAllStack(&gs);

    CHECK(gs.cards[lions].eff_power == 3 && gs.cards[lions].eff_toughness == 2,
          "Savannah Lions (branco) virou 3/2 com Crusade");
    CHECK(gs.cards[bears].eff_power == 2 && gs.cards[bears].eff_toughness == 2,
          "Grizzly Bears (verde) NAO recebeu buff de Crusade");

    /* Boomerang devolve Crusade para a mao -> buff some! */
    CHECK(mtgCastSpell(&gs, 0, boom, TGT_KIND_CARD, crusade, 0) == ACT_OK, "Boomerang no Crusade");
    mtgResolveAllStack(&gs);
    CHECK(gs.cards[crusade].zone == ZONE_HAND, "Crusade voltou para a mao");
    CHECK(gs.cards[lions].eff_power == 2 && gs.cards[lions].eff_toughness == 1,
          "Savannah Lions voltou a ser 2/1");
}

/* 17. Shivan Dragon (Habilidade Ativada {R}: +1/+0) + Reset no Cleanup */
static void test_shivan_dragon_activated_pump(void)
{
    u8 shivan;
    setupSimpleMain1(114);

    mtgAddCardToZone(&gs, CARD_MOUNTAIN, 0, ZONE_BATTLEFIELD);
    mtgAddCardToZone(&gs, CARD_MOUNTAIN, 0, ZONE_BATTLEFIELD);
    shivan = mtgAddCardToZone(&gs, CARD_SHIVAN_DRAGON, 0, ZONE_BATTLEFIELD);

    CHECK(mtgActivateAbility(&gs, 0, shivan, TGT_KIND_NONE, 0) == ACT_OK, "Ativa Shivan #1");
    CHECK(mtgActivateAbility(&gs, 0, shivan, TGT_KIND_NONE, 0) == ACT_OK, "Ativa Shivan #2");
    CHECK(gs.stack_count == 2, "Duas habilidades ativadas na Stack");
    mtgResolveAllStack(&gs);

    CHECK(gs.cards[shivan].eff_power == 7 && gs.cards[shivan].eff_toughness == 5,
          "Shivan Dragon virou 7/5 ate o fim do turno");

    mtgEnterPhase(&gs, PHASE_CLEANUP);
    CHECK(gs.cards[shivan].eff_power == 5 && gs.cards[shivan].eff_toughness == 5,
          "No Cleanup, Shivan Dragon volta a 5/5");
}

/* 18. Fireball (X Spell) + Dark Ritual */
static void test_fireball_x_and_dark_ritual(void)
{
    u8 ritual, fb;
    setupSimpleMain1(115);

    mtgAddCardToZone(&gs, CARD_SWAMP, 0, ZONE_BATTLEFIELD);
    mtgAddCardToZone(&gs, CARD_MOUNTAIN, 0, ZONE_BATTLEFIELD);
    mtgAddCardToZone(&gs, CARD_MOUNTAIN, 0, ZONE_BATTLEFIELD);
    ritual = mtgAddCardToZone(&gs, CARD_DARK_RITUAL, 0, ZONE_HAND);
    fb     = mtgAddCardToZone(&gs, CARD_FIREBALL, 0, ZONE_HAND);

    /* Dark Ritual: paga {B}, adiciona {B}{B}{B} */
    CHECK(mtgCastSpell(&gs, 0, ritual, TGT_KIND_NONE, 0, 0) == ACT_OK, "Conjura Dark Ritual");
    mtgResolveAllStack(&gs);
    CHECK(gs.players[0].pool.mana[MANA_B] == 3, "Pool tem 3 B do Dark Ritual");

    /* Fireball com X=4 (custa 4R): paga 3B do pool + 2 Mountains (1R + 1 generic) */
    CHECK(mtgCastSpell(&gs, 0, fb, TGT_KIND_PLAYER, 1, 4) == ACT_OK, "Conjura Fireball X=4 em P1");
    mtgResolveAllStack(&gs);
    CHECK(gs.players[1].life == 16, "P1 sofreu 4 de dano do Fireball (20 -> 16)");
}

/* 19. Triggers: Hypnotic Specter (descarte) e Sengir Vampire (+1/+1 counter) */
static void test_triggers_specter_and_sengir(void)
{
    u8 specter, sengir, bears, shock;
    setupSimpleMain1(116);

    specter = mtgAddCardToZone(&gs, CARD_HYPNOTIC_SPECTER, 0, ZONE_BATTLEFIELD);
    sengir  = mtgAddCardToZone(&gs, CARD_SENGIR_VAMPIRE, 0, ZONE_BATTLEFIELD);
    gs.cards[specter].summoning_sick = 0;
    gs.cards[sengir].summoning_sick  = 0;

    mtgAddCardToZone(&gs, CARD_PLAINS, 1, ZONE_HAND);
    mtgAddCardToZone(&gs, CARD_ISLAND, 1, ZONE_HAND);
    bears = mtgAddCardToZone(&gs, CARD_GRIZZLY_BEARS, 1, ZONE_BATTLEFIELD);

    mtgEnterPhase(&gs, PHASE_COMBAT_ATTACKERS);
    CHECK(mtgDeclareAttacker(&gs, 0, specter) == ACT_OK, "Hypnotic Specter ataca");
    CHECK(mtgDeclareAttacker(&gs, 0, sengir) == ACT_OK, "Sengir Vampire ataca");

    /* Bears bloqueia Sengir? Nao pode (Sengir tem Flying)! Vamos testar dano direto do Specter */
    mtgEnterPhase(&gs, PHASE_COMBAT_BLOCKERS);
    mtgAdvanceToPhase(&gs, PHASE_COMBAT_END);

    CHECK(gs.players[1].life == 14, "P1 levou 2 (Specter) + 4 (Sengir) = 6 de dano (20 -> 14)");
    CHECK(gs.players[1].zones[ZONE_HAND].count == 1, "Hypnotic Specter fez P1 descartar 1 carta!");
    CHECK(gs.players[1].zones[ZONE_GRAVEYARD].count == 1, "Carta descartada foi ao cemiterio");

    /* Agora Sengir causa 1 de dano no Bears e depois Shock mata Bears -> Sengir ganha +1/+1! */
    mtgDealDamageToCard(&gs, sengir, COL_B, 0, 0, bears, 1);
    mtgAddCardToZone(&gs, CARD_MOUNTAIN, 0, ZONE_BATTLEFIELD);
    shock = mtgAddCardToZone(&gs, CARD_SHOCK, 0, ZONE_HAND);
    mtgEnterPhase(&gs, PHASE_MAIN2);
    CHECK(mtgCastSpell(&gs, 0, shock, TGT_KIND_CARD, bears, 0) == ACT_OK, "Shock finaliza Bears");
    mtgResolveAllStack(&gs);

    CHECK(gs.cards[bears].zone == ZONE_GRAVEYARD, "Bears morreu");
    CHECK(gs.cards[sengir].counters_p1p1 == 1, "Sengir Vampire ganhou 1 contador +1/+1!");
    CHECK(gs.cards[sengir].eff_power == 5 && gs.cards[sengir].eff_toughness == 5,
          "Sengir Vampire agora e 5/5!");
}

/* 20. Overrun (+3/+3 e Trample para todas as suas criaturas) */
static void test_overrun_pump_all_trample(void)
{
    u8 l1, l2, opp_b, over;
    setupSimpleMain1(117);

    mtgAddCardToZone(&gs, CARD_FOREST, 0, ZONE_BATTLEFIELD);
    mtgAddCardToZone(&gs, CARD_FOREST, 0, ZONE_BATTLEFIELD);
    mtgAddCardToZone(&gs, CARD_FOREST, 0, ZONE_BATTLEFIELD);
    mtgAddCardToZone(&gs, CARD_FOREST, 0, ZONE_BATTLEFIELD);
    mtgAddCardToZone(&gs, CARD_FOREST, 0, ZONE_BATTLEFIELD);

    l1    = mtgAddCardToZone(&gs, CARD_GRIZZLY_BEARS, 0, ZONE_BATTLEFIELD);
    l2    = mtgAddCardToZone(&gs, CARD_LLANOWAR_ELVES, 0, ZONE_BATTLEFIELD);
    opp_b = mtgAddCardToZone(&gs, CARD_GRIZZLY_BEARS, 1, ZONE_BATTLEFIELD);
    over  = mtgAddCardToZone(&gs, CARD_OVERRUN, 0, ZONE_HAND);

    CHECK(mtgCastSpell(&gs, 0, over, TGT_KIND_NONE, 0, 0) == ACT_OK, "Conjura Overrun");
    mtgResolveAllStack(&gs);

    CHECK(gs.cards[l1].eff_power == 5 && gs.cards[l1].eff_toughness == 5 &&
          (gs.cards[l1].eff_keywords & KW_TRAMPLE), "Bears P0 virou 5/5 Trample");
    CHECK(gs.cards[l2].eff_power == 4 && gs.cards[l2].eff_toughness == 4 &&
          (gs.cards[l2].eff_keywords & KW_TRAMPLE), "Elves P0 virou 4/4 Trample");
    CHECK(gs.cards[opp_b].eff_power == 2 && !(gs.cards[opp_b].eff_keywords & KW_TRAMPLE),
          "Bears do oponente NAO foi afetado por Overrun");
}

/* 21. Rampant Growth, Divination, Sign in Blood, Duress, Healing Salve, Lava Axe */
static void test_utility_spells_suite(void)
{
    u8 ramp, div, sib, dur, salve, axe, opp_bolt, opp_bear;
    setupSimpleMain1(118);

    addLibraryFiller(0, CARD_FOREST, 4);
    addLibraryFiller(0, CARD_PLAINS, 4);
    addLibraryFiller(1, CARD_SWAMP, 4);

    /* Mana sobrando no pool para testar todos os efeitos em sequencia */
    mtgManaAdd(&gs, 0, MANA_G, 4);
    mtgManaAdd(&gs, 0, MANA_U, 4);
    mtgManaAdd(&gs, 0, MANA_B, 4);
    mtgManaAdd(&gs, 0, MANA_W, 4);
    mtgManaAdd(&gs, 0, MANA_R, 6);

    ramp  = mtgAddCardToZone(&gs, CARD_RAMPANT_GROWTH, 0, ZONE_HAND);
    div   = mtgAddCardToZone(&gs, CARD_DIVINATION, 0, ZONE_HAND);
    sib   = mtgAddCardToZone(&gs, CARD_SIGN_IN_BLOOD, 0, ZONE_HAND);
    dur   = mtgAddCardToZone(&gs, CARD_DURESS, 0, ZONE_HAND);
    salve = mtgAddCardToZone(&gs, CARD_HEALING_SALVE, 0, ZONE_HAND);
    axe   = mtgAddCardToZone(&gs, CARD_LAVA_AXE, 0, ZONE_HAND);

    opp_bear = mtgAddCardToZone(&gs, CARD_GRIZZLY_BEARS, 1, ZONE_HAND);
    opp_bolt = mtgAddCardToZone(&gs, CARD_LIGHTNING_BOLT, 1, ZONE_HAND);

    /* Rampant Growth busca terreno basico e poe virado no campo */
    CHECK(mtgCastSpell(&gs, 0, ramp, TGT_KIND_NONE, 0, 0) == ACT_OK, "Rampant Growth");
    mtgResolveAllStack(&gs);
    CHECK(gs.players[0].zones[ZONE_BATTLEFIELD].count == 1, "Rampant Growth trouxe 1 terreno");
    CHECK(gs.cards[gs.players[0].zones[ZONE_BATTLEFIELD].cards[0]].tapped == 1,
          "Terreno do Rampant Growth entra virado");

    /* Divination compra 2 cartas */
    {
        u8 before_h = gs.players[0].zones[ZONE_HAND].count;
        CHECK(mtgCastSpell(&gs, 0, div, TGT_KIND_NONE, 0, 0) == ACT_OK, "Divination");
        mtgResolveAllStack(&gs);
        CHECK(gs.players[0].zones[ZONE_HAND].count == before_h - 1 + 2, "Divination comprou 2");
    }

    /* Sign in Blood dando alvo no oponente: P1 compra 2 e perde 2 de vida! */
    CHECK(mtgCastSpell(&gs, 0, sib, TGT_KIND_PLAYER, 1, 0) == ACT_OK, "Sign in Blood em P1");
    mtgResolveAllStack(&gs);
    CHECK(gs.players[1].life == 18, "P1 perdeu 2 de vida do Sign in Blood");

    /* Duress descarta Lightning Bolt (nao-criatura/nao-terreno), ignorando Grizzly Bears */
    CHECK(mtgCastSpell(&gs, 0, dur, TGT_KIND_PLAYER, 1, 0) == ACT_OK, "Duress em P1");
    mtgResolveAllStack(&gs);
    CHECK(gs.cards[opp_bolt].zone == ZONE_GRAVEYARD, "Duress descartou Lightning Bolt");
    CHECK(gs.cards[opp_bear].zone == ZONE_HAND, "Duress nao descartou Grizzly Bears");

    /* Healing Salve (+3 vida) e Lava Axe (5 dano em P1) */
    CHECK(mtgCastSpell(&gs, 0, salve, TGT_KIND_NONE, 0, 0) == ACT_OK, "Healing Salve");
    mtgResolveAllStack(&gs);
    CHECK(gs.players[0].life == 23, "P0 ganhou 3 de vida (20 -> 23)");

    CHECK(mtgCastSpell(&gs, 0, axe, TGT_KIND_PLAYER, 1, 0) == ACT_OK, "Lava Axe em P1");
    mtgResolveAllStack(&gs);
    CHECK(gs.players[1].life == 13, "P1 sofreu 5 de dano do Lava Axe (18 -> 13)");
}

/* 22. Condicoes de Vitoria / Derrota via SBA: Vida <= 0 e Decked Out */
static void test_win_loss_conditions_sba(void)
{
    u8 bolt;
    setupSimpleMain1(119);

    /* Vitoria por dano letal */
    gs.players[1].life = 3;
    mtgAddCardToZone(&gs, CARD_MOUNTAIN, 0, ZONE_BATTLEFIELD);
    bolt = mtgAddCardToZone(&gs, CARD_LIGHTNING_BOLT, 0, ZONE_HAND);
    CHECK(mtgCastSpell(&gs, 0, bolt, TGT_KIND_PLAYER, 1, 0) == ACT_OK, "Bolt letal");
    mtgResolveAllStack(&gs);
    CHECK(gs.result == RESULT_P0_WIN, "P0 venceu quando P1 chegou a 0 de vida");

    /* Derrota por compra de grimorio vazio (Decked Out) */
    setupSimpleMain1(120);
    mtgDrawCard(&gs, 0); /* grimorio vazio! */
    mtgCheckSBAs(&gs);
    CHECK(gs.result == RESULT_P1_WIN, "P0 perdeu por tentar comprar de grimorio vazio");
}

/* 23. Simulação Completa de Mini-Partida (Turnos 1..4) ate Vitoria */
static void test_full_mini_match_simulation(void)
{
    u8 m1, m2, gob, bolt1, bolt2, axe;
    setupSimpleMain1(777);
    gs.players[1].life = 12; /* Mini-duelo rapido */

    addLibraryFiller(0, CARD_MOUNTAIN, 10);
    addLibraryFiller(1, CARD_PLAINS, 10);

    m1    = mtgAddCardToZone(&gs, CARD_MOUNTAIN, 0, ZONE_HAND);
    m2    = mtgAddCardToZone(&gs, CARD_MOUNTAIN, 0, ZONE_HAND);
    gob   = mtgAddCardToZone(&gs, CARD_RAGING_GOBLIN, 0, ZONE_HAND);
    bolt1 = mtgAddCardToZone(&gs, CARD_LIGHTNING_BOLT, 0, ZONE_HAND);
    bolt2 = mtgAddCardToZone(&gs, CARD_LIGHTNING_BOLT, 0, ZONE_HAND);
    axe   = mtgAddCardToZone(&gs, CARD_LAVA_AXE, 0, ZONE_HAND);
    (void)axe;

    /* Turno 1 P0: Mountain + Raging Goblin (Haste) -> ataca por 1 (12 -> 11) */
    CHECK(mtgPlayLand(&gs, 0, m1) == ACT_OK, "T1: joga Mountain 1");
    CHECK(mtgCastSpell(&gs, 0, gob, TGT_KIND_NONE, 0, 0) == ACT_OK, "T1: Raging Goblin");
    mtgResolveAllStack(&gs);
    mtgAdvanceToPhase(&gs, PHASE_COMBAT_ATTACKERS);
    CHECK(mtgDeclareAttacker(&gs, 0, gob) == ACT_OK, "T1: Goblin ataca com Haste");
    mtgAdvanceToPhase(&gs, PHASE_CLEANUP);
    CHECK(gs.players[1].life == 11, "Fim T1: P1 tem 11 de vida");

    /* Turno 2 P1: passa direto */
    CHECK(gs.active_player == 1 && gs.turn_number == 2, "T2 de P1");
    mtgAdvanceToPhase(&gs, PHASE_CLEANUP);

    /* Turno 3 P0: Mountain 2 + 2x Lightning Bolt (6) + Goblin ataca (1) -> 11 - 7 = 4 */
    CHECK(gs.active_player == 0 && gs.turn_number == 3, "T3 de P0");
    mtgAdvanceToPhase(&gs, PHASE_MAIN1);
    CHECK(mtgPlayLand(&gs, 0, m2) == ACT_OK, "T3: joga Mountain 2");
    CHECK(mtgCastSpell(&gs, 0, bolt1, TGT_KIND_PLAYER, 1, 0) == ACT_OK, "T3: Bolt #1");
    CHECK(mtgCastSpell(&gs, 0, bolt2, TGT_KIND_PLAYER, 1, 0) == ACT_OK, "T3: Bolt #2");
    mtgResolveAllStack(&gs);
    mtgAdvanceToPhase(&gs, PHASE_COMBAT_ATTACKERS);
    CHECK(mtgDeclareAttacker(&gs, 0, gob) == ACT_OK, "T3: Goblin ataca");
    mtgAdvanceToPhase(&gs, PHASE_CLEANUP);
    CHECK(gs.players[1].life == 4, "Fim T3: P1 tem 4 de vida");

    /* Turno 4 P1 passa -> Turno 5 P0: Shock + Incinerate finalizam! */
    mtgAdvanceToPhase(&gs, PHASE_CLEANUP);
    mtgAdvanceToPhase(&gs, PHASE_MAIN1);
    {
        u8 inc = mtgAddCardToZone(&gs, CARD_INCINERATE, 0, ZONE_HAND);
        CHECK(mtgCastSpell(&gs, 0, inc, TGT_KIND_PLAYER, 1, 0) == ACT_OK, "T5: Incinerate (3 dmg)");
        mtgResolveAllStack(&gs);
    }
    mtgAdvanceToPhase(&gs, PHASE_COMBAT_ATTACKERS);
    CHECK(mtgDeclareAttacker(&gs, 0, gob) == ACT_OK, "T5: Goblin ataque final (1 dmg)");
    mtgAdvanceToPhase(&gs, PHASE_COMBAT_END);

    CHECK(gs.players[1].life == 0, "P1 chegou a 0 de vida");
    CHECK(gs.result == RESULT_P0_WIN, "P0 venceu a mini-partida!");
}

/* 24. Orcamento de WRAM do SNES */
static void test_snes_wram_budget(void)
{
    unsigned long sz = (unsigned long)sizeof(GameState);
    printf("    [INFO] sizeof(GameState) = %lu bytes (%.2f KiB / 128 KiB WRAM)\n",
           sz, (double)sz / 1024.0);
    CHECK(sz < 16384, "GameState deve caber folgado em < 16 KiB de WRAM do SNES");
}

/* 25. Validacao Oficial Constructed: Decks de 60 cartas + limite de 4 copias nao-basicas */
static void test_official_60_card_decks(void)
{
    u8 d, e;
    CHECK(DECK_SIZE == 60, "DECK_SIZE oficial deve ser 60 cartas");
    for (d = 0; d < DECK_PRESET_COUNT; d++)
    {
        const DeckPreset *dp = &deck_presets[d];
        u16 total = 0;
        u8  lands = 0;
        CHECK(dp->entry_count <= DECK_MAX_ENTRIES, "entry_count dentro do limite");
        for (e = 0; e < dp->entry_count; e++)
        {
            u16 cid = dp->entries[e].card_id;
            u8  cnt = dp->entries[e].count;
            const CardDef *c = &card_defs[cid];
            CHECK(cid < CARD_COUNT, "card_id valido no deck");
            CHECK(cnt >= 1, "quantidade >= 1");
            if (!(c->type_mask & TYPE_BASIC))
                CHECK(cnt <= 4, "Regra oficial MTG: max 4 copias por carta nao-basica");
            if (c->type_mask & TYPE_LAND)
                lands = (u8)(lands + cnt);
            total = (u16)(total + cnt);
        }
        CHECK(total == 60, "Cada deck pre-construido deve ter exatamente 60 cartas");
        CHECK(lands >= 20 && lands <= 26, "Base de mana saudavel (20..26 terrenos)");
    }

    /* Carrega 2 decks de 60 cartas simultaneamente (120 cartas no GameState!) */
    mtgInitGame(&gs, 909);
    mtgLoadDeckPreset(&gs, 0, 0);
    mtgLoadDeckPreset(&gs, 1, 3);
    CHECK(gs.card_count == 120, "Dois decks oficiais = 120 cartas em jogo");
    CHECK(gs.players[0].zones[ZONE_LIBRARY].count == 60, "Grimorio P0 = 60");
    CHECK(gs.players[1].zones[ZONE_LIBRARY].count == 60, "Grimorio P1 = 60");
    mtgStartMatch(&gs, 0);
    CHECK(gs.players[0].zones[ZONE_HAND].count == 7 && gs.players[0].zones[ZONE_LIBRARY].count == 53,
          "Inicio de partida: 7 na mao, 53 no grimorio");
}

/* 26. Novos opcodes Core 120: OP_AURA_PUMP (Holy Strength/Flight), OP_DRAIN, OP_STATIC_PUMP (Bad Moon/Gaea's Anthem) */
static void test_new_opcodes_aura_pump_drain_anthems(void)
{
    u8 bears, holy, flight, drain, moon, rats;
    setupSimpleMain1(222);

    mtgManaAdd(&gs, 0, MANA_W, 4);
    mtgManaAdd(&gs, 0, MANA_U, 4);
    mtgManaAdd(&gs, 0, MANA_B, 8);

    bears  = mtgAddCardToZone(&gs, CARD_GRIZZLY_BEARS, 0, ZONE_BATTLEFIELD);
    rats   = mtgAddCardToZone(&gs, CARD_TYPHOID_RATS, 0, ZONE_BATTLEFIELD);
    holy   = mtgAddCardToZone(&gs, CARD_HOLY_STRENGTH, 0, ZONE_HAND);
    flight = mtgAddCardToZone(&gs, CARD_FLIGHT, 0, ZONE_HAND);
    drain  = mtgAddCardToZone(&gs, CARD_ESSENCE_DRAIN, 0, ZONE_HAND);
    moon   = mtgAddCardToZone(&gs, CARD_BAD_MOON, 0, ZONE_HAND);

    /* Holy Strength (+1/+2) + Flight (Flying) no Grizzly Bears (2/2 -> 3/4 Flying) */
    CHECK(mtgCastSpell(&gs, 0, holy, TGT_KIND_CARD, bears, 0) == ACT_OK, "Conjura Holy Strength");
    mtgResolveAllStack(&gs);
    CHECK(gs.cards[bears].eff_power == 3 && gs.cards[bears].eff_toughness == 4, "Holy Strength deu +1/+2");

    CHECK(mtgCastSpell(&gs, 0, flight, TGT_KIND_CARD, bears, 0) == ACT_OK, "Conjura Flight");
    mtgResolveAllStack(&gs);
    CHECK((gs.cards[bears].eff_keywords & KW_FLYING) != 0, "Flight concedeu Flying");

    /* Essence Drain (3 dano em P1 + ganha 3 de vida) */
    CHECK(mtgCastSpell(&gs, 0, drain, TGT_KIND_PLAYER, 1, 0) == ACT_OK, "Conjura Essence Drain");
    mtgResolveAllStack(&gs);
    CHECK(gs.players[1].life == 17 && gs.players[0].life == 23, "Essence Drain drenou 3 de vida");

    /* Bad Moon (+1/+1 em criaturas pretas -> Typhoid Rats 1/1 vira 2/2, Bears 3/4 nao muda) */
    CHECK(mtgCastSpell(&gs, 0, moon, TGT_KIND_NONE, 0, 0) == ACT_OK, "Conjura Bad Moon");
    mtgResolveAllStack(&gs);
    CHECK(gs.cards[rats].eff_power == 2 && gs.cards[rats].eff_toughness == 2, "Bad Moon bufou Typhoid Rats para 2/2");
    CHECK(gs.cards[bears].eff_power == 3 && gs.cards[bears].eff_toughness == 4, "Bad Moon nao afetou criatura verde");
}

int main(void)
{
    printf("=== MTG_SNES Forge-Lite Rules Engine Unit Tests ===\n");

    RUN_TEST(test_snes_wram_budget);
    RUN_TEST(test_turn_structure_and_land_limit);
    RUN_TEST(test_mana_dual_lands_and_llanowar);
    RUN_TEST(test_giant_growth_responds_to_lightning_bolt);
    RUN_TEST(test_counterspell_on_stack);
    RUN_TEST(test_fizzle_via_unsummon);
    RUN_TEST(test_swords_to_plowshares);
    RUN_TEST(test_board_wipes_wrath_and_pyroclasm);
    RUN_TEST(test_tokens_and_sba_cease_to_exist);
    RUN_TEST(test_combat_flying_reach_vigilance_haste);
    RUN_TEST(test_combat_first_strike);
    RUN_TEST(test_combat_deathtouch_lifelink);
    RUN_TEST(test_combat_trample_and_double_block);
    RUN_TEST(test_protection_debt);
    RUN_TEST(test_aura_pacifism_and_disenchant);
    RUN_TEST(test_control_magic_layer2);
    RUN_TEST(test_crusade_static_layer7);
    RUN_TEST(test_shivan_dragon_activated_pump);
    RUN_TEST(test_fireball_x_and_dark_ritual);
    RUN_TEST(test_triggers_specter_and_sengir);
    RUN_TEST(test_overrun_pump_all_trample);
    RUN_TEST(test_utility_spells_suite);
    RUN_TEST(test_win_loss_conditions_sba);
    RUN_TEST(test_full_mini_match_simulation);
    RUN_TEST(test_official_60_card_decks);
    RUN_TEST(test_new_opcodes_aura_pump_drain_anthems);

    printf("---------------------------------------------------\n");
    if (total_fails == 0)
    {
        printf("ALL %d RULE SUITES PASSED! (%d/%d assertions OK)\n",
               total_tests, total_checks, total_checks);
        return 0;
    }
    printf("FAILED: %d/%d assertions failed!\n", total_fails, total_checks);
    return 1;
}
