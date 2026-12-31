/*
 * MTG_SNES — Fase 2: Tipos e Constantes do Motor de Regras (Forge-Lite)
 * C99/C89 portatil: compila no PC (GCC) e no SNES (816-tcc), zero malloc/float.
 */
#ifndef MTG_TYPES_H
#define MTG_TYPES_H

#include "cards_db.h"

#define MAX_PLAYERS       2
#define MAX_GAME_CARDS    160  /* 60 + 60 + ate 40 tokens */
#define MAX_ZONE_CARDS    72
#define MAX_STACK         16
#define MAX_ATTACKERS     16
#define MAX_BLOCKERS      16
#define MAX_EVENT_LOG     32

#define CARD_NONE         0xFF
#define PLAYER_NONE       0xFF
#define CARD_DEF_TOKEN    0xFF00

#define STARTING_LIFE     20
#define MAX_HAND_SIZE     7

/* Cores de Mana (indices 0..4 = W,U,B,R,G) */
enum ManaIndex {
    MANA_W = 0,
    MANA_U = 1,
    MANA_B = 2,
    MANA_R = 3,
    MANA_G = 4,
    MANA_COLOR_COUNT = 5
};

/* Zonas do jogo */
enum ZoneId {
    ZONE_NONE = 0,
    ZONE_LIBRARY = 1,
    ZONE_HAND = 2,
    ZONE_BATTLEFIELD = 3,
    ZONE_GRAVEYARD = 4,
    ZONE_EXILE = 5,
    ZONE_STACK = 6,
    ZONE_COUNT = 7
};

/* Fases e Steps do Turno (estrutura MTG / Forge) */
enum PhaseId {
    PHASE_UNTAP = 0,
    PHASE_UPKEEP = 1,
    PHASE_DRAW = 2,
    PHASE_MAIN1 = 3,
    PHASE_COMBAT_BEGIN = 4,
    PHASE_COMBAT_ATTACKERS = 5,
    PHASE_COMBAT_BLOCKERS = 6,
    PHASE_COMBAT_FIRST_STRIKE = 7,
    PHASE_COMBAT_DAMAGE = 8,
    PHASE_COMBAT_END = 9,
    PHASE_MAIN2 = 10,
    PHASE_END_STEP = 11,
    PHASE_CLEANUP = 12
};

/* Tipo de alvo */
enum TargetKind {
    TGT_KIND_NONE = 0,
    TGT_KIND_CARD = 1,   /* tgt_id = indice em g->cards[] */
    TGT_KIND_PLAYER = 2, /* tgt_id = 0 ou 1 */
    TGT_KIND_STACK = 3   /* tgt_id = uid do StackItem (u16) */
};

/* Resultado da partida */
enum GameResult {
    RESULT_ONGOING = 0,
    RESULT_P0_WIN = 1,
    RESULT_P1_WIN = 2,
    RESULT_DRAW = 3
};

/* Codigos de retorno das acoes do motor */
enum ActionResult {
    ACT_OK = 0,
    ACT_ERR_GAME_OVER = 1,
    ACT_ERR_NOT_PRIORITY = 2,
    ACT_ERR_WRONG_PHASE = 3,
    ACT_ERR_INVALID_CARD = 4,
    ACT_ERR_LAND_LIMIT = 5,
    ACT_ERR_NO_MANA = 6,
    ACT_ERR_INVALID_TARGET = 7,
    ACT_ERR_SUMMONING_SICK = 8,
    ACT_ERR_TAPPED = 9,
    ACT_ERR_CANT_ATTACK = 10,
    ACT_ERR_CANT_BLOCK = 11,
    ACT_ERR_STACK_FULL = 12,
    ACT_ERR_NO_ABILITY = 13,
    ACT_ERR_ZONE_FULL = 14
};

/* Tipo de item na Stack */
enum StackItemKind {
    STACK_SPELL = 0,
    STACK_ABILITY = 1,
    STACK_TRIGGER = 2
};

/* Eventos estruturados para UI SNES e depuracao */
enum LogEventKind {
    EV_NONE = 0,
    EV_TURN_START = 1,
    EV_PHASE_CHANGE = 2,
    EV_PLAY_LAND = 3,
    EV_CAST_SPELL = 4,
    EV_RESOLVE = 5,
    EV_FIZZLE = 6,
    EV_COUNTERED = 7,
    EV_DAMAGE = 8,
    EV_DESTROY = 9,
    EV_EXILE = 10,
    EV_DRAW = 11,
    EV_DISCARD = 12,
    EV_LIFE_CHANGE = 13,
    EV_TOKEN_CREATED = 14,
    EV_GAME_OVER = 15
};

typedef struct {
    u8  generic;
    u8  w;
    u8  u;
    u8  b;
    u8  r;
    u8  g;
} ManaCost;

typedef struct {
    u8  mana[MANA_COLOR_COUNT];
} ManaPool;

typedef struct {
    u8  count;
    u8  cards[MAX_ZONE_CARDS];
} ZoneList;

typedef struct {
    u16 def_id;             /* Indice em card_defs[] ou CARD_DEF_TOKEN */
    u8  owner;              /* Dono original (0 ou 1) */
    u8  controller;         /* Controlador efetivo (Layer 2) */
    u8  zone;               /* ZoneId atual */
    u8  is_token;           /* 1 se for token */
    u8  tapped;             /* 1 se virada */
    u8  summoning_sick;     /* 1 se entrou neste turno sem Haste */
    u8  cant_attack_block;  /* Layer 6 (Pacifism) */
    u8  deathtouch_damaged; /* 1 se recebeu dano de fonte com Deathtouch */
    u8  attacking;          /* 1 se declarada atacante */
    u8  blocking;           /* 1 se declarada bloqueadora */
    u8  attached_to;        /* CARD_NONE ou card_idx encantado (Auras) */
    u8  damaged_by_sengir;  /* CARD_NONE ou card_idx do Sengir Vampire */
    u8  base_power;
    u8  base_toughness;
    u8  base_color_mask;
    u8  counters_p1p1;      /* Contadores +1/+1 */
    s8  temp_pow_mod;       /* Modificador ate fim do turno */
    s8  temp_tgh_mod;       /* Modificador ate fim do turno */
    s8  eff_power;          /* Poder efetivo (Layers) */
    s8  eff_toughness;      /* Resistencia efetiva (Layers) */
    u8  damage_marked;      /* Dano marcado neste turno */
    u8  eff_color_mask;
    u8  eff_type_mask;
    u16 granted_keywords;   /* Keywords concedidas ate fim do turno */
    u16 eff_keywords;       /* Keywords efetivas (Layers) */
} CardInst;

typedef struct {
    u16 uid;            /* ID unico da entrada na pilha (para Counterspell) */
    u8  kind;           /* StackItemKind */
    u8  controller;     /* Jogador que controla este objeto na pilha */
    u8  card_idx;       /* Carta sendo conjurada ou fonte da habilidade */
    u8  tgt_kind;       /* TargetKind */
    u16 tgt_id;         /* card_idx, player_id ou stack uid */
    u8  x_value;        /* Valor de X (ex.: Fireball) */
    u16 bc_offset;      /* Offset no card_bytecode[] (se spell/ability) */
    u8  trigger_kind;   /* Para STACK_TRIGGER */
} StackItem;

typedef struct {
    u8  attacker_idx;   /* card_idx do atacante */
    u8  blocker_idx;    /* card_idx do bloqueador */
} BlockerPair;

typedef struct {
    u8          attacker_count;
    u8          attackers[MAX_ATTACKERS];
    u8          blocker_count;
    BlockerPair blockers[MAX_BLOCKERS];
    u8          any_first_strike;
} CombatState;

typedef struct {
    s16      life;
    u8       lands_played_turn;
    u8       decked_out;
    ManaPool pool;
    ZoneList zones[ZONE_COUNT];
} PlayerState;

typedef struct {
    u8  kind;
    u8  player;
    u8  arg1;
    u8  arg2;
} LogEvent;

typedef struct {
    u16         rng_state;
    u16         turn_number;
    u8          active_player;
    u8          priority_player;
    u8          passed_count;
    u8          phase;
    u8          result;
    u16         next_stack_uid;

    u8          card_count;
    CardInst    cards[MAX_GAME_CARDS];

    PlayerState players[MAX_PLAYERS];

    u8          stack_count;
    StackItem   stack[MAX_STACK];

    CombatState combat;

    u8          log_count;
    u8          log_head;
    LogEvent    log[MAX_EVENT_LOG];
} GameState;

#endif /* MTG_TYPES_H */
