#!/usr/bin/env python3
"""
Compilador & Linter de Card Scripts (formato Card Forge) -> C99 / SNES ROM.
1. Gera (se ainda nao existir) scripts .txt no formato Card Forge em data/scripts/<id>.txt
   combinando os metadados reais da Scryfall (data/cache/json/<id>.json) com definicoes de
   habilidades no DSL do Forge (K:, A:SP$, A:AB$, T:, S:).
2. Executa o Linter estilo CardScriptLinterTest do Forge em todos os 60 scripts.
3. Compila os 60 scripts em:
     - src/engine/cards_db.h
     - src/engine/cards_db.c
"""
import json
import re
import sys
from pathlib import Path

ROOT = Path(__file__).resolve().parent.parent
SET_FILE = ROOT / "data" / "sets" / "core_120.json"
CACHE_JSON = ROOT / "data" / "cache" / "json"
SCRIPTS_DIR = ROOT / "data" / "scripts"
OUT_H = ROOT / "src" / "engine" / "cards_db.h"
OUT_C = ROOT / "src" / "engine" / "cards_db.c"

# ===========================================================================
# Definicoes de habilidades Forge-DSL para as 60 cartas do Core 60
# (quando nao especificado, deriva automaticamente de Basic Land / Keywords)
# ===========================================================================
FORGE_RULES: dict[str, list[str]] = {
    # 10 Classic Dual Lands
    "tundra":          ["A:AB$ Mana | Cost$ T | Produced$ W U"],
    "underground_sea": ["A:AB$ Mana | Cost$ T | Produced$ U B"],
    "badlands":        ["A:AB$ Mana | Cost$ T | Produced$ B R"],
    "taiga":           ["A:AB$ Mana | Cost$ T | Produced$ R G"],
    "savannah":        ["A:AB$ Mana | Cost$ T | Produced$ G W"],
    "scrubland":       ["A:AB$ Mana | Cost$ T | Produced$ W B"],
    "volcanic_island": ["A:AB$ Mana | Cost$ T | Produced$ U R"],
    "bayou":           ["A:AB$ Mana | Cost$ T | Produced$ B G"],
    "plateau":         ["A:AB$ Mana | Cost$ T | Produced$ R W"],
    "tropical_island": ["A:AB$ Mana | Cost$ T | Produced$ G U"],

    # White (21)
    "white_knight":         ["K:First Strike", "K:Protection:Black"],
    "serra_angel":          ["K:Flying", "K:Vigilance"],
    "swords_to_plowshares": ["A:SP$ Exile | Cost$ W | ValidTgts$ Creature | SubAbility$ GainLifePower"],
    "pacifism":             ["K:Enchant:Creature", "S:Mode$ Continuous | Affected$ Creature.EnchantedBy | AddHiddenKeyword$ CantAttackBlock"],
    "healing_salve":        ["A:SP$ GainLife | Cost$ W | NumLife$ 3"],
    "wrath_of_god":         ["A:SP$ DestroyAll | Cost$ 2 W W | ValidCards$ Creature | NoRegen$ True"],
    "raise_the_alarm":      ["A:SP$ Token | Cost$ 1 W | TokenAmount$ 2 | TokenPow$ 1 | TokenTgh$ 1"],
    "disenchant":           ["A:SP$ Destroy | Cost$ 1 W | ValidTgts$ Artifact,Enchantment"],
    "crusade":              ["S:Mode$ Continuous | Affected$ Creature.White | AddPower$ 1 | AddToughness$ 1"],
    "suntail_hawk":         ["K:Flying"],
    "youthful_knight":      ["K:First Strike"],
    "silver_knight":        ["K:First Strike"],
    "mesa_pegasus":         ["K:Flying"],
    "fencing_ace":          ["K:Double Strike"],
    "baneslayer_angel":     ["K:Flying", "K:First Strike", "K:Lifelink"],
    "holy_strength":        ["K:Enchant:Creature", "S:Mode$ Continuous | Affected$ Creature.EnchantedBy | AddPower$ 1 | AddToughness$ 2"],
    "angelic_blessing":     ["A:SP$ Pump | Cost$ 2 W | ValidTgts$ Creature | NumAtt$ 3 | NumDef$ 3 | KW$ Flying"],
    "day_of_judgment":      ["A:SP$ DestroyAll | Cost$ 2 W W | ValidCards$ Creature"],
    "honor_of_the_pure":    ["S:Mode$ Continuous | Affected$ Creature.White+YouCtrl | AddPower$ 1 | AddToughness$ 1"],

    # Blue (21)
    "phantom_monster":     ["K:Flying"],
    "air_elemental":       ["K:Flying"],
    "mahamoti_djinn":      ["K:Flying"],
    "counterspell":        ["A:SP$ Counter | Cost$ U U | ValidTgts$ Spell"],
    "unsummon":            ["A:SP$ Bounce | Cost$ U | ValidTgts$ Creature"],
    "boomerang":           ["A:SP$ Bounce | Cost$ U U | ValidTgts$ Permanent"],
    "divination":          ["A:SP$ Draw | Cost$ 2 U | NumCards$ 2"],
    "opt":                 ["A:SP$ ScryDraw | Cost$ U | ScryNum$ 1 | NumCards$ 1"],
    "brainstorm":          ["A:SP$ Draw | Cost$ U | NumCards$ 3"],
    "control_magic":       ["K:Enchant:Creature", "S:Mode$ Continuous | Affected$ Creature.EnchantedBy | GainControl$ You"],
    "flying_men":          ["K:Flying"],
    "wind_drake":          ["K:Flying"],
    "azure_drake":         ["K:Flying"],
    "serra_sphinx":        ["K:Flying", "K:Vigilance"],
    "sphinx_of_jwar_isle": ["K:Flying", "K:Hexproof"],
    "wall_of_frost":       ["K:Defender"],
    "cancel":              ["A:SP$ Counter | Cost$ 1 U U | ValidTgts$ Spell"],
    "ponder":              ["A:SP$ ScryDraw | Cost$ U | ScryNum$ 1 | NumCards$ 1"],
    "preordain":           ["A:SP$ ScryDraw | Cost$ U | ScryNum$ 2 | NumCards$ 1"],
    "jaces_ingenuity":     ["A:SP$ Draw | Cost$ 3 U U | NumCards$ 3"],
    "flight":              ["K:Enchant:Creature", "S:Mode$ Continuous | Affected$ Creature.EnchantedBy | AddPower$ 0 | AddToughness$ 0 | KW$ Flying"],

    # Black (21)
    "typhoid_rats":      ["K:Deathtouch"],
    "black_knight":      ["K:First Strike", "K:Protection:White"],
    "hypnotic_specter":  ["K:Flying", "T:Mode$ DamageDone | ValidSource$ Card.Self | ValidTarget$ Player | Execute$ DiscardRandom"],
    "vampire_nighthawk": ["K:Flying", "K:Deathtouch", "K:Lifelink"],
    "sengir_vampire":    ["K:Flying", "T:Mode$ ChangesZone | Origin$ Battlefield | Destination$ Graveyard | ValidCard$ Creature | Execute$ AddCounterP1P1"],
    "dark_ritual":       ["A:SP$ Mana | Cost$ B | Produced$ B B B"],
    "duress":            ["A:SP$ Discard | Cost$ B | ValidTgts$ Opponent | NumCards$ 1"],
    "doom_blade":        ["A:SP$ Destroy | Cost$ 1 B | ValidTgts$ Creature.nonBlack"],
    "murder":            ["A:SP$ Destroy | Cost$ 1 B B | ValidTgts$ Creature"],
    "sign_in_blood":     ["A:SP$ DrawLoseLife | Cost$ B B | ValidTgts$ Player | NumCards$ 2 | NumLife$ 2"],
    "child_of_night":    ["K:Lifelink"],
    "vampire_hexmage":   ["K:First Strike"],
    "gifted_aetherborn": ["K:Deathtouch", "K:Lifelink"],
    "giant_scorpion":    ["K:Deathtouch"],
    "abyssal_specter":   ["K:Flying", "T:Mode$ DamageDone | ValidSource$ Card.Self | ValidTarget$ Player | Execute$ DiscardRandom"],
    "unholy_strength":   ["K:Enchant:Creature", "S:Mode$ Continuous | Affected$ Creature.EnchantedBy | AddPower$ 2 | AddToughness$ 1"],
    "bad_moon":          ["S:Mode$ Continuous | Affected$ Creature.Black | AddPower$ 1 | AddToughness$ 1"],
    "terror":            ["A:SP$ Destroy | Cost$ 1 B | ValidTgts$ Creature.nonBlack"],
    "mind_rot":          ["A:SP$ Discard | Cost$ 2 B | ValidTgts$ Opponent | NumCards$ 2"],
    "sorins_thirst":     ["A:SP$ Drain | Cost$ B B | ValidTgts$ Creature | NumDmg$ 2 | NumLife$ 2"],
    "essence_drain":     ["A:SP$ Drain | Cost$ 4 B | ValidTgts$ Any | NumDmg$ 3 | NumLife$ 3"],

    # Red (21)
    "raging_goblin":       ["K:Haste"],
    "shivan_dragon":       ["K:Flying", "A:AB$ Pump | Cost$ R | NumAtt$ 1 | NumDef$ 0"],
    "lightning_bolt":      ["A:SP$ DealDamage | Cost$ R | ValidTgts$ Any | NumDmg$ 3"],
    "shock":               ["A:SP$ DealDamage | Cost$ R | ValidTgts$ Any | NumDmg$ 2"],
    "incinerate":          ["A:SP$ DealDamage | Cost$ 1 R | ValidTgts$ Any | NumDmg$ 3 | NoRegen$ True"],
    "fireball":            ["A:SP$ DealDamage | Cost$ X R | ValidTgts$ Any | NumDmg$ X"],
    "lava_axe":            ["A:SP$ DealDamage | Cost$ 4 R | ValidTgts$ Player | NumDmg$ 5"],
    "pyroclasm":           ["A:SP$ DamageAll | Cost$ 1 R | ValidCards$ Creature | NumDmg$ 2"],
    "shatter":             ["A:SP$ Destroy | Cost$ 1 R | ValidTgts$ Artifact"],
    "goblin_chariot":      ["K:Haste"],
    "lightning_elemental": ["K:Haste"],
    "furnace_whelp":       ["K:Flying", "A:AB$ Pump | Cost$ R | NumAtt$ 1 | NumDef$ 0"],
    "dragon_fodder":       ["A:SP$ Token | Cost$ 1 R | TokenAmount$ 2 | TokenPow$ 1 | TokenTgh$ 1"],
    "searing_spear":       ["A:SP$ DealDamage | Cost$ 1 R | ValidTgts$ Any | NumDmg$ 3"],
    "volcanic_hammer":     ["A:SP$ DealDamage | Cost$ 1 R | ValidTgts$ Any | NumDmg$ 3"],
    "flame_slash":         ["A:SP$ DealDamage | Cost$ R | ValidTgts$ Creature | NumDmg$ 4"],
    "blaze":               ["A:SP$ DealDamage | Cost$ X R | ValidTgts$ Any | NumDmg$ X"],
    "giant_strength":      ["K:Enchant:Creature", "S:Mode$ Continuous | Affected$ Creature.EnchantedBy | AddPower$ 2 | AddToughness$ 2"],

    # Green (21)
    "llanowar_elves":       ["A:AB$ Mana | Cost$ T | Produced$ G"],
    "elvish_mystic":        ["A:AB$ Mana | Cost$ T | Produced$ G"],
    "giant_spider":         ["K:Reach"],
    "colossal_dreadmaw":    ["K:Trample"],
    "giant_growth":         ["A:SP$ Pump | Cost$ G | ValidTgts$ Creature | NumAtt$ 3 | NumDef$ 3"],
    "rampant_growth":       ["A:SP$ RampLand | Cost$ 1 G | NumLands$ 1"],
    "naturalize":           ["A:SP$ Destroy | Cost$ 1 G | ValidTgts$ Artifact,Enchantment"],
    "overrun":              ["A:SP$ PumpAll | Cost$ 2 G G G | ValidCards$ Creature.YouCtrl | NumAtt$ 3 | NumDef$ 3 | KW$ Trample"],
    "fyndhorn_elves":       ["A:AB$ Mana | Cost$ T | Produced$ G"],
    "garruks_companion":    ["K:Trample"],
    "plated_slagwurm":      ["K:Hexproof"],
    "titanic_growth":       ["A:SP$ Pump | Cost$ 1 G | ValidTgts$ Creature | NumAtt$ 4 | NumDef$ 4"],
    "oakenform":            ["K:Enchant:Creature", "S:Mode$ Continuous | Affected$ Creature.EnchantedBy | AddPower$ 3 | AddToughness$ 3"],
    "explosive_vegetation": ["A:SP$ RampLand | Cost$ 3 G | NumLands$ 2"],
    "gaeas_anthem":         ["S:Mode$ Continuous | Affected$ Creature.YouCtrl | AddPower$ 1 | AddToughness$ 1"],
}

BASIC_LAND_MANA = {
    "plains": "W",
    "island": "U",
    "swamp": "B",
    "mountain": "R",
    "forest": "G",
}

# Trigger bitmask (u8)
TRIGGERS_BIT = {
    "DamagePlayerDiscard": 0,  # Hypnotic Specter
    "DamagedDiesP1P1":     1,  # Sengir Vampire
}

# Activated ability cost flags (u8)
ACT_COST_NONE = 0x00
ACT_COST_TAP  = 0x01
ACT_COST_R    = 0x02

# Opcodes do bytecode de habilidades (SNES 65c816 VM)
OPCODES = {
    "OP_END":            0x00,
    "OP_ADD_MANA":       0x01,  # arg: color_mask (bit0..4=WUBRG), amount
    "OP_DEAL_DAMAGE":    0x02,  # arg: tgt_filter, amount (0xFF = X)
    "OP_DAMAGE_ALL":     0x03,  # arg: card_filter, amount
    "OP_DESTROY":        0x04,  # arg: tgt_filter
    "OP_DESTROY_ALL":    0x05,  # arg: card_filter
    "OP_EXILE":          0x06,  # arg: tgt_filter, extra_flag (1=gain life eq power)
    "OP_DRAW":           0x07,  # arg: num_cards
    "OP_DRAW_LOSELIFE":  0x08,  # arg: num_cards, lose_life
    "OP_GAIN_LIFE":      0x09,  # arg: amount
    "OP_PUMP":           0x0A,  # arg: tgt_filter, +att, +def, kw_lo
    "OP_PUMP_ALL":       0x0B,  # arg: card_filter, +att, +def, kw_lo
    "OP_COUNTER":        0x0C,  # arg: tgt_filter (Spell)
    "OP_BOUNCE":         0x0D,  # arg: tgt_filter
    "OP_DISCARD":        0x0E,  # arg: tgt_filter, num_cards
    "OP_TOKEN":          0x0F,  # arg: count, pow, tgh
    "OP_RAMP_LAND":      0x10,  # arg: count
    "OP_SCRY_DRAW":      0x11,  # arg: scry_n, draw_n
    "OP_AURA_PACIFY":    0x12,
    "OP_AURA_CONTROL":   0x13,
    "OP_STATIC_PUMP_W":  0x14,  # alias legado / agora usa OP_STATIC_PUMP
    "OP_STATIC_PUMP":    0x14,  # arg: color_mask (0x1F=all), only_you (0/1), +att, +def
    "OP_AURA_PUMP":      0x15,  # arg: +att, +def, kw_lo
    "OP_DRAIN":          0x16,  # arg: tgt_filter, dmg, gain_life
}

TGT_FILTERS = {
    "None":                 0,
    "Any":                  1,
    "Creature":             2,
    "Creature.nonBlack":    3,
    "Player":               4,
    "Opponent":             5,
    "Spell":                6,
    "Permanent":            7,
    "Artifact":             8,
    "Artifact,Enchantment": 9,
    "Creature.YouCtrl":     10,
}

KEYWORDS_BIT = {
    "Flying":            0,
    "Reach":             1,
    "First Strike":      2,
    "Double Strike":     3,
    "Trample":           4,
    "Haste":             5,
    "Vigilance":         6,
    "Deathtouch":        7,
    "Lifelink":          8,
    "Defender":          9,
    "Hexproof":          10,
    "Protection:Black":  11,
    "Protection:White":  12,
    "Enchant:Creature":  13,
}


def scryfall_mana_to_forge(mana_cost: str) -> str:
    if not mana_cost:
        return "no cost"
    tokens = re.findall(r"\{([^}]+)\}", mana_cost)
    return " ".join(tokens) if tokens else "no cost"


def parse_mana_cost(forge_mana: str) -> tuple[int, int, int, int, int, int, int]:
    """Retorna (generic, W, U, B, R, G, has_X)."""
    g = w = u = b = r = gr = has_x = 0
    if not forge_mana or forge_mana == "no cost":
        return (0, 0, 0, 0, 0, 0, 0)
    for tok in forge_mana.split():
        if tok.isdigit():
            g += int(tok)
        elif tok == "W": w += 1
        elif tok == "U": u += 1
        elif tok == "B": b += 1
        elif tok == "R": r += 1
        elif tok == "G": gr += 1
        elif tok == "X": has_x = 1
    return (g, w, u, b, r, gr, has_x)


def ensure_script_file(cid: str, card_json: dict) -> Path:
    path = SCRIPTS_DIR / f"{cid}.txt"
    if path.exists():
        return path

    name = card_json["name"]
    mana = scryfall_mana_to_forge(card_json.get("mana_cost", ""))
    type_line = card_json.get("type_line", "").replace("\u2014", "").strip()
    type_line = re.sub(r"\s+", " ", type_line)
    oracle = card_json.get("oracle_text", "").replace("\n", " ").replace("\u2014", "-").strip()

    lines = [
        f"Name:{name}",
        f"ManaCost:{mana}",
        f"Types:{type_line}",
    ]
    if "power" in card_json and "toughness" in card_json:
        lines.append(f"PT:{card_json['power']}/{card_json['toughness']}")

    if cid in BASIC_LAND_MANA:
        lines.append(f"A:AB$ Mana | Cost$ T | Produced$ {BASIC_LAND_MANA[cid]}")
    elif cid in FORGE_RULES:
        lines.extend(FORGE_RULES[cid])

    if oracle:
        lines.append(f"Oracle:{oracle}")

    path.write_text("\n".join(lines) + "\n", encoding="utf-8")
    return path


def lint_and_parse_script(path: Path) -> dict:
    """Linter + parser estilo Card Forge."""
    text = path.read_text(encoding="utf-8")
    parsed = {
        "name": "",
        "mana_cost": "no cost",
        "types": "",
        "pt": None,
        "keywords": [],
        "abilities": [],
        "triggers": [],
        "statics": [],
        "oracle": "",
    }
    valid_prefixes = ("Name:", "ManaCost:", "Types:", "PT:", "K:", "A:", "T:", "S:", "SVar:", "Oracle:")
    for lineno, raw in enumerate(text.splitlines(), 1):
        line = raw.strip()
        if not line or line.startswith("#"):
            continue
        if not line.startswith(valid_prefixes):
            raise ValueError(f"{path.name}:{lineno}: Invalid Forge script directive: {line}")
        if line.startswith("Name:"):
            parsed["name"] = line[5:].strip()
        elif line.startswith("ManaCost:"):
            parsed["mana_cost"] = line[9:].strip()
        elif line.startswith("Types:"):
            parsed["types"] = line[6:].strip()
        elif line.startswith("PT:"):
            m = re.match(r"^(\d+)/(\d+)$", line[3:].strip())
            if not m:
                raise ValueError(f"{path.name}:{lineno}: Invalid PT format: {line}")
            parsed["pt"] = (int(m.group(1)), int(m.group(2)))
        elif line.startswith("K:"):
            kw = line[2:].strip()
            if kw not in KEYWORDS_BIT:
                raise ValueError(f"{path.name}:{lineno}: Unknown keyword '{kw}'")
            parsed["keywords"].append(kw)
        elif line.startswith("A:"):
            parsed["abilities"].append(line[2:].strip())
        elif line.startswith("T:"):
            parsed["triggers"].append(line[2:].strip())
        elif line.startswith("S:"):
            parsed["statics"].append(line[2:].strip())
        elif line.startswith("Oracle:"):
            parsed["oracle"] = line[7:].strip()

    if not parsed["name"]:
        raise ValueError(f"{path.name}: MISSING-KEY Name")
    if not parsed["types"]:
        raise ValueError(f"{path.name}: MISSING-KEY Types")
    if "Creature" in parsed["types"] and parsed["pt"] is None:
        raise ValueError(f"{path.name}: Creature missing PT")
    return parsed


def parse_kv(expr: str) -> tuple[str, dict[str, str]]:
    parts = [p.strip() for p in expr.split("|")]
    head = parts[0]
    kv = {}
    for p in parts[1:]:
        if "$" in p:
            k, v = p.split("$", 1)
            kv[k.strip()] = v.strip()
    return head, kv


def compile_bytecode(parsed: dict) -> list[int]:
    bc: list[int] = []
    for ab in parsed["abilities"]:
        head, kv = parse_kv(ab)
        if "$" not in head:
            continue
        kind, action = [x.strip() for x in head.split("$", 1)]
        if action == "Mana":
            prod = kv.get("Produced", "").split()
            mask = 0
            for ch in prod:
                if ch == "W": mask |= 1
                elif ch == "U": mask |= 2
                elif ch == "B": mask |= 4
                elif ch == "R": mask |= 8
                elif ch == "G": mask |= 16
            amt = len(prod) if len(set(prod)) == 1 else 1
            bc.extend([OPCODES["OP_ADD_MANA"], mask, amt])
        elif action == "DealDamage":
            tgt = TGT_FILTERS[kv.get("ValidTgts", "Any")]
            dmg_s = kv.get("NumDmg", "1")
            dmg = 0xFF if dmg_s == "X" else int(dmg_s)
            bc.extend([OPCODES["OP_DEAL_DAMAGE"], tgt, dmg])
        elif action == "DamageAll":
            flt = TGT_FILTERS[kv.get("ValidCards", "Creature")]
            dmg = int(kv.get("NumDmg", "1"))
            bc.extend([OPCODES["OP_DAMAGE_ALL"], flt, dmg])
        elif action == "Destroy":
            tgt = TGT_FILTERS[kv.get("ValidTgts", "Creature")]
            bc.extend([OPCODES["OP_DESTROY"], tgt])
        elif action == "DestroyAll":
            flt = TGT_FILTERS[kv.get("ValidCards", "Creature")]
            bc.extend([OPCODES["OP_DESTROY_ALL"], flt])
        elif action == "Exile":
            tgt = TGT_FILTERS[kv.get("ValidTgts", "Creature")]
            extra = 1 if kv.get("SubAbility") == "GainLifePower" else 0
            bc.extend([OPCODES["OP_EXILE"], tgt, extra])
        elif action == "Draw":
            bc.extend([OPCODES["OP_DRAW"], int(kv.get("NumCards", "1"))])
        elif action == "DrawLoseLife":
            bc.extend([OPCODES["OP_DRAW_LOSELIFE"], int(kv.get("NumCards", "2")), int(kv.get("NumLife", "2"))])
        elif action == "GainLife":
            bc.extend([OPCODES["OP_GAIN_LIFE"], int(kv.get("NumLife", "3"))])
        elif action == "Pump":
            tgt = TGT_FILTERS[kv.get("ValidTgts", "None")]
            kw_name = kv.get("KW", "")
            kw_lo = (1 << KEYWORDS_BIT[kw_name]) if kw_name in KEYWORDS_BIT else 0
            bc.extend([OPCODES["OP_PUMP"], tgt, int(kv.get("NumAtt", "1")), int(kv.get("NumDef", "0")), kw_lo & 0xFF])
        elif action == "Drain":
            tgt = TGT_FILTERS[kv.get("ValidTgts", "Any")]
            bc.extend([OPCODES["OP_DRAIN"], tgt, int(kv.get("NumDmg", "2")), int(kv.get("NumLife", "2"))])
        elif action == "PumpAll":
            flt = TGT_FILTERS[kv.get("ValidCards", "Creature.YouCtrl")]
            kw = (1 << KEYWORDS_BIT["Trample"]) if kv.get("KW") == "Trample" else 0
            bc.extend([OPCODES["OP_PUMP_ALL"], flt, int(kv.get("NumAtt", "3")), int(kv.get("NumDef", "3")), kw & 0xFF])
        elif action == "Counter":
            bc.extend([OPCODES["OP_COUNTER"], TGT_FILTERS["Spell"]])
        elif action == "Bounce":
            bc.extend([OPCODES["OP_BOUNCE"], TGT_FILTERS[kv.get("ValidTgts", "Creature")]])
        elif action == "Discard":
            bc.extend([OPCODES["OP_DISCARD"], TGT_FILTERS[kv.get("ValidTgts", "Opponent")], int(kv.get("NumCards", "1"))])
        elif action == "Token":
            bc.extend([OPCODES["OP_TOKEN"], int(kv.get("TokenAmount", "1")), int(kv.get("TokenPow", "1")), int(kv.get("TokenTgh", "1"))])
        elif action == "RampLand":
            bc.extend([OPCODES["OP_RAMP_LAND"], int(kv.get("NumLands", "1"))])
        elif action == "ScryDraw":
            bc.extend([OPCODES["OP_SCRY_DRAW"], int(kv.get("ScryNum", "1")), int(kv.get("NumCards", "1"))])

    for st in parsed["statics"]:
        _, kv = parse_kv(st)
        aff = kv.get("Affected", "")
        if kv.get("AddHiddenKeyword") == "CantAttackBlock":
            bc.append(OPCODES["OP_AURA_PACIFY"])
        elif kv.get("GainControl") == "You":
            bc.append(OPCODES["OP_AURA_CONTROL"])
        elif aff == "Creature.EnchantedBy":
            kw_name = kv.get("KW", "")
            kw_lo = (1 << KEYWORDS_BIT[kw_name]) if kw_name in KEYWORDS_BIT else 0
            bc.extend([OPCODES["OP_AURA_PUMP"], int(kv.get("AddPower", "0")), int(kv.get("AddToughness", "0")), kw_lo & 0xFF])
        elif aff == "Creature.White":
            bc.extend([OPCODES["OP_STATIC_PUMP"], 0x01, 0, int(kv.get("AddPower", "1")), int(kv.get("AddToughness", "1"))])
        elif aff == "Creature.White+YouCtrl":
            bc.extend([OPCODES["OP_STATIC_PUMP"], 0x01, 1, int(kv.get("AddPower", "1")), int(kv.get("AddToughness", "1"))])
        elif aff == "Creature.Black":
            bc.extend([OPCODES["OP_STATIC_PUMP"], 0x04, 0, int(kv.get("AddPower", "1")), int(kv.get("AddToughness", "1"))])
        elif aff == "Creature.YouCtrl":
            bc.extend([OPCODES["OP_STATIC_PUMP"], 0x1F, 1, int(kv.get("AddPower", "1")), int(kv.get("AddToughness", "1"))])

    bc.append(OPCODES["OP_END"])
    return bc


def compute_type_mask(types_str: str) -> int:
    m = 0
    if "Land" in types_str:        m |= 1 << 0
    if "Creature" in types_str:    m |= 1 << 1
    if "Instant" in types_str:     m |= 1 << 2
    if "Sorcery" in types_str:     m |= 1 << 3
    if "Enchantment" in types_str: m |= 1 << 4
    if "Artifact" in types_str:    m |= 1 << 5
    if "Aura" in types_str:        m |= 1 << 6
    if "Basic" in types_str:       m |= 1 << 7
    return m


def compute_color_mask(w: int, u: int, b: int, r: int, gr: int) -> int:
    m = 0
    if w:  m |= 1 << 0
    if u:  m |= 1 << 1
    if b:  m |= 1 << 2
    if r:  m |= 1 << 3
    if gr: m |= 1 << 4
    return m


def ascii_clean(s: str, max_len: int) -> str:
    s = s.replace("\u2014", "-").replace("\u2019", "'").replace("\u201c", '"').replace("\u201d", '"')
    s = "".join(ch if 32 <= ord(ch) < 127 else " " for ch in s)
    s = re.sub(r"\s+", " ", s).strip()
    if len(s) > max_len:
        s = s[: max_len - 2].rstrip() + ".."
    return s


def c_str(s: str) -> str:
    return '"' + s.replace("\\", "\\\\").replace('"', '\\"') + '"'


def main():
    SCRIPTS_DIR.mkdir(parents=True, exist_ok=True)
    OUT_H.parent.mkdir(parents=True, exist_ok=True)

    spec = json.loads(SET_FILE.read_text(encoding="utf-8"))
    cards = spec["cards"]

    compiled_cards = []
    bytecode_blob: list[int] = []

    for idx, entry in enumerate(cards):
        cid = entry["id"]
        json_path = CACHE_JSON / f"{cid}.json"
        if not json_path.exists():
            print(f"MISSING JSON in cache for {cid}! Run tools/scryfall_fetch.py first.", file=sys.stderr)
            sys.exit(1)
        card_json = json.loads(json_path.read_text(encoding="utf-8"))
        script_path = ensure_script_file(cid, card_json)
        parsed = lint_and_parse_script(script_path)

        g, w, u, b, r, gr, has_x = parse_mana_cost(parsed["mana_cost"])
        cmc = g + w + u + b + r + gr
        kw_mask = 0
        for kw in parsed["keywords"]:
            kw_mask |= 1 << KEYWORDS_BIT[kw]

        bc = compile_bytecode(parsed)
        bc_offset = len(bytecode_blob)
        bytecode_blob.extend(bc)

        trig_mask = 0
        for tr in parsed["triggers"]:
            if "DiscardRandom" in tr:
                trig_mask |= 1 << TRIGGERS_BIT["DamagePlayerDiscard"]
            if "AddCounterP1P1" in tr:
                trig_mask |= 1 << TRIGGERS_BIT["DamagedDiesP1P1"]

        act_cost = ACT_COST_NONE
        for ab in parsed["abilities"]:
            head, kv = parse_kv(ab)
            if head.startswith("AB$"):
                cstr = kv.get("Cost", "")
                if "T" in cstr.split():
                    act_cost |= ACT_COST_TAP
                if "R" in cstr.split():
                    act_cost |= ACT_COST_R

        pow_v, tgh_v = parsed["pt"] if parsed["pt"] else (0, 0)
        type_mask = compute_type_mask(parsed["types"])
        color_mask = compute_color_mask(w, u, b, r, gr)

        short_cost = ""
        if has_x: short_cost += "X"
        if g:     short_cost += str(g)
        short_cost += "W" * w + "U" * u + "B" * b + "R" * r + "G" * gr
        if not short_cost:
            short_cost = "-"

        compiled_cards.append({
            "idx": idx,
            "id": cid,
            "enum": "CARD_" + cid.upper(),
            "name": ascii_clean(parsed["name"], 22),
            "cost_str": short_cost,
            "types_str": ascii_clean(parsed["types"], 24),
            "oracle_str": ascii_clean(parsed["oracle"] or "(No rules text)", 84),
            "color_mask": color_mask,
            "type_mask": type_mask,
            "cost_g": g, "cost_w": w, "cost_u": u, "cost_b": b, "cost_r": r, "cost_gr": gr,
            "has_x": has_x,
            "cmc": cmc,
            "power": pow_v,
            "toughness": tgh_v,
            "kw_mask": kw_mask,
            "trig_mask": trig_mask,
            "act_cost": act_cost,
            "bc_offset": bc_offset,
            "bc_len": len(bc),
        })

    # Gera cards_db.h (compativel com PC C99 e SNES PVSnesLib!)
    h_lines = [
        "/* Auto-generated by tools/card_compiler.py (Card Forge DSL -> C99/65816) */",
        "#ifndef MTG_CARDS_DB_H",
        "#define MTG_CARDS_DB_H",
        "",
        "#ifdef __SNES__",
        "#include <snes/snestypes.h>",
        "#else",
        "#include <stdint.h>",
        "typedef uint8_t  u8;",
        "typedef int8_t   s8;",
        "typedef uint16_t u16;",
        "typedef int16_t  s16;",
        "#endif",
        "",
        f"#define CARD_COUNT {len(compiled_cards)}",
        f"#define CARD_BYTECODE_SIZE {len(bytecode_blob)}",
        "",
        "/* Color bitmask */",
        "#define COL_W (1 << 0)",
        "#define COL_U (1 << 1)",
        "#define COL_B (1 << 2)",
        "#define COL_R (1 << 3)",
        "#define COL_G (1 << 4)",
        "",
        "/* Type bitmask */",
        "#define TYPE_LAND        (1 << 0)",
        "#define TYPE_CREATURE    (1 << 1)",
        "#define TYPE_INSTANT     (1 << 2)",
        "#define TYPE_SORCERY     (1 << 3)",
        "#define TYPE_ENCHANTMENT (1 << 4)",
        "#define TYPE_ARTIFACT    (1 << 5)",
        "#define TYPE_AURA        (1 << 6)",
        "#define TYPE_BASIC       (1 << 7)",
        "",
        "/* Keyword bitmask (u16) */",
    ]
    for kw, bit in KEYWORDS_BIT.items():
        kname = "KW_" + re.sub(r"[^A-Z0-9]+", "_", kw.upper())
        h_lines.append(f"#define {kname:<22} (1u << {bit})")

    h_lines.append("")
    h_lines.append("/* Trigger bitmask (u8) */")
    h_lines.append("#define TRIG_DMG_PLAYER_DISCARD (1u << 0)")
    h_lines.append("#define TRIG_DAMAGED_DIES_P1P1  (1u << 1)")
    h_lines.append("")
    h_lines.append("/* Activated ability cost flags (u8) */")
    h_lines.append("#define ACT_COST_NONE 0x00")
    h_lines.append("#define ACT_COST_TAP  0x01")
    h_lines.append("#define ACT_COST_R    0x02")
    h_lines.append("")
    h_lines.append("/* Ability Bytecode Opcodes (Forge-lite VM) */")
    for op, val in OPCODES.items():
        h_lines.append(f"#define {op:<20} 0x{val:02X}")

    h_lines.append("")
    h_lines.append("/* Target Filters */")
    for flt, val in TGT_FILTERS.items():
        fname = "TGT_" + re.sub(r"[^A-Z0-9]+", "_", flt.upper())
        h_lines.append(f"#define {fname:<24} {val}")

    h_lines.append("")
    h_lines.append("enum CardId {")
    for c in compiled_cards:
        h_lines.append(f"    {c['enum']} = {c['idx']},")
    h_lines.append("};")
    h_lines.append("")
    h_lines.extend([
        "typedef struct {",
        "    u16 id;",
        "    u8  color_mask;",
        "    u8  type_mask;",
        "    u8  cost_generic;",
        "    u8  cost_w;",
        "    u8  cost_u;",
        "    u8  cost_b;",
        "    u8  cost_r;",
        "    u8  cost_g;",
        "    u8  has_x;",
        "    u8  cmc;",
        "    u8  power;",
        "    u8  toughness;",
        "    u16 keywords;",
        "    u8  triggers;",
        "    u8  act_cost;",
        "    u16 bc_offset;",
        "    u8  bc_len;",
        "    const char *name;",
        "    const char *cost_str;",
        "    const char *type_str;",
        "    const char *oracle_str;",
        "} CardDef;",
        "",
        "extern const CardDef card_defs[CARD_COUNT];",
        "extern const u8      card_bytecode[CARD_BYTECODE_SIZE];",
        "",
        "#endif /* MTG_CARDS_DB_H */",
        "",
    ])
    OUT_H.write_text("\n".join(h_lines), encoding="utf-8")

    # Gera cards_db.c
    c_lines = [
        '/* Auto-generated by tools/card_compiler.py (Card Forge DSL -> C99/65816) */',
        '#include "cards_db.h"',
        '',
        'const u8 card_bytecode[CARD_BYTECODE_SIZE] = {',
    ]
    for i in range(0, len(bytecode_blob), 16):
        chunk = bytecode_blob[i:i + 16]
        c_lines.append("    " + ", ".join(f"0x{b:02X}" for b in chunk) + ",")
    c_lines.append("};")
    c_lines.append("")
    c_lines.append("const CardDef card_defs[CARD_COUNT] = {")
    for c in compiled_cards:
        c_lines.append(
            f"    {{ {c['idx']}, 0x{c['color_mask']:02X}, 0x{c['type_mask']:02X}, "
            f"{c['cost_g']}, {c['cost_w']}, {c['cost_u']}, {c['cost_b']}, {c['cost_r']}, {c['cost_gr']}, "
            f"{c['has_x']}, {c['cmc']}, {c['power']}, {c['toughness']}, 0x{c['kw_mask']:04X}, "
            f"0x{c['trig_mask']:02X}, 0x{c['act_cost']:02X}, "
            f"{c['bc_offset']}, {c['bc_len']}, "
            f"{c_str(c['name'])}, {c_str(c['cost_str'])}, {c_str(c['types_str'])}, {c_str(c['oracle_str'])} }},"
        )
    c_lines.append("};")
    c_lines.append("")
    OUT_C.write_text("\n".join(c_lines), encoding="utf-8")

    print(f"Linter PASSED! Compiled {len(compiled_cards)} cards -> {len(bytecode_blob)} bytes of Forge-lite bytecode.")


if __name__ == "__main__":
    main()
