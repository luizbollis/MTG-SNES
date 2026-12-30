# Roadmap Técnico — Magic: The Gathering Fan-Made para SNES (`MTG_SNES`)

> **Projeto:** Engine e jogo fan-made de *Magic: The Gathering* nativo para **Super Nintendo (65c816 / PVSnesLib 4.8.0)**.
> **Referência de Regras:** [Card Forge](https://card-forge.github.io/forge/) (arquitetura data-driven de Card Scripts, Turn Structure, Priority, The Stack, SBAs, Triggers e Layers).
> **Referência de Cartas & Artes:** [Scryfall API](https://scryfall.com/docs/api) (`art_crop` / `art`, metadados Oracle, cache local e Bulk Data).
> **Aviso:** Projeto não-comercial fan-made para fins de estudo/preservação de desenvolvimento SNES (respeitando a *Wizards of the Coast Fan Content Policy* e os *Rate Limits* da Scryfall).

---

## 1. Arquitetura-Alvo no Hardware SNES

Projetar MTG para um console de **3.58 MHz (65c816)** com **128 KiB WRAM** e **64 KiB VRAM** exige decisões arquiteturais sólidas desde o Dia 0:

### 1.1 Cartucho, Memória e Compilação
- **Mapeamento:** **HiROM + FastROM (`HIROM=1 FASTROM=1`)** — bancos lineares de **64 KiB** em `$C0–$FF` rodando a **3.58 MHz (6 master clocks)**, permitindo armazenar dezenas ou centenas de artes de cartas sem quebrar dados em fronteiras de 32 KiB.
- **Tamanho da ROM:** início em **1 MiB (16 bancos)** escalando facilmente para **2–4 MiB (32–64 bancos)** conforme o pool de cartas cresce.
- **SRAM:** `CARTRIDGETYPE = 02`, `SRAMSIZE = 03` (**64 Kbits = 8 KiB**) — armazena coleção do jogador, até 4–8 decks customizados, progresso de campanha/torneio e estatísticas.
- **Arquitetura Dual-Target (PC + SNES):**
  - `src/engine/` (regras puras de MTG) + `src/ai/` (IA) escritos em **C99 portátil**, sem `#include <snes.h>`.
  - Compilam no **PC (GCC 16.2 do `w64devkit`)** em milissegundos para rodar uma **suíte de testes unitários de regras** (`tests/`), e compilam no **SNES (`816-tcc` + `816-opt 2.0.0`)** para gerar a ROM `.sfc`.

### 1.2 Estratégia Gráfica (PPU / VRAM 64 KiB / CGRAM 256 cores)
- **Tela de Mesa de Duelo (`BG_MODE1`, 16+16+4 cores):**
  - **BG0 (4bpp, 16 cores):** Playmat / mesa sombria + molduras das zonas (Campo P1/P2, Cemitério, Grimório, Exílio, Stack, barra de vida/mana).
  - **BG1 (4bpp, 16 cores):** **Cartas em campo & Painel de Inspeção lateral** — cada carta no campo é representada como mini-card (`3×4` ou `4×5` tiles) com borda na cor da carta (W/U/B/R/G/Artifact/Land), mini-ícone/arte, P/T e estado virado (*Tapped*). Ao apontar o cursor sobre qualquer carta, o **Painel Inspetor** carrega via DMA em VBlank a **arte da carta (`64×48` ou `80×56` px, 4bpp com paleta própria em 1 das 8 paletas BG da CGRAM!)**.
  - **BG2 (2bpp, High Priority `BG3_MODE1_PRIORITY_HIGH`):** Textos nítidos usando **VWF (Variable Width Font)** nativo do PVSnesLib 4.8.0 (`consoleInitvwText`) para exibir nomes de cartas, custo de mana, P/T, texto de regras resumido, fases do turno e prompts!
  - **Sprites (OBJ, `OBJ_SIZE8_L16` ou `OBJ_SIZE16_L32`):** Cursor de seleção, símbolos de mana WUBRG + genérico, indicadores de ataque/bloqueio (setas), marcadores de dano/contadores `+1/+1`, ícones de keywords (Flying, Deathtouch, First Strike) e animações de conjuração/dano!
- **Tela de Zoom / Visualização de Carta (Opcional na Fase 3/8 — `BG_MODE3` 8bpp / 256 cores):**
  - Ao pressionar `SELECT` ou `Y` sobre uma carta, pode abrir uma tela de inspeção full-screen em **Mode 3 (256 cores na arte)** ou **Mode 1 com 4 paletas**, exibindo a arte da Scryfall com fidelidade de 16-bit impressionante + texto Oracle completo!

### 1.3 Orçamento de ROM para Artes da Scryfall
| Formato de Arte | Dimensão | Tiles 8×8 | Bytes/Carta (+ paleta) | 100 Cartas | 300 Cartas |
|---|---|---:|---:|---:|---:|
| **Arte Inspetor 4bpp** (padrão) | `64×48` px | 48 (8×6) | `1.568 B` (~1,53 KB) | ~157 KB | ~470 KB |
| **Arte Inspetor 4bpp Alta** | `80×56` px | 70 (10×7) | `2.272 B` (~2,22 KB) | ~227 KB | ~681 KB |
| **Mini-Arte Campo 4bpp** | `24×16` px | 6 (3×2) | `192 B` (paleta por cor) | ~19 KB | ~58 KB |
| **Zoom Full-Art 8bpp (Mode 3)** | `112×80` px | 140 (14×10) | `9.472 B` (~9,25 KB) | ~947 KB | ~2,8 MB |

> Com `64×48` 4bpp (ou `80×56` 4bpp) em **HiROM 2–4 MiB**, cabem facilmente **200 a 500 cartas únicas** com arte real da Scryfall, paletas BGR555 individuais, textos Oracle e áudio SPC700!

---

## 2. Adaptação da Arquitetura Card Forge para C / 65c816

O **Card Forge** resolve a complexidade de MTG não hardcodando cartas, mas usando um **DSL declarativo (`.txt`)** separado do motor de regras. No SNES, trazemos exatamente essa filosofia com um **compilador offline** em Python:

```
  [Scryfall API]                      [Card Scripts Forge-style (.txt)]
   (Oracle, Mana, Tipos, art_crop)     (K:, A:SP$, A:AB$, T:, S:, Cost$, ValidTgts$)
          │                                         │
          ▼                                         ▼
  tools/scryfall_fetch.py                 tools/card_compiler.py (+ Linter!)
   (cache JSON/PNG local, <=10 req/s)      (valida chaves, gera bytecode compacto)
          │                                         │
          ▼                                         ▼
  tools/art_to_snes.py                    data/generated/cards_db.c & .asm
   (resize, dithering Floyd-Steinberg,     (structs const em ROM HiROM +
    quantizacao BGR555 -> .pic/.pal)        bytecode de habilidades + tabelas VWF)
          └──────────────────────┬──────────────────┘
                                 ▼
                    [PVSnesLib 4.8.0 HiROM Build]
                   816-tcc -> 816-opt -> wla-65816 -> wlalink
                                 ▼
                         MTG_SNES.sfc (2-4 MiB)
```

### 2.1 Exemplo de Card Script Compatível com Forge (`data/scripts/lightning_bolt.txt`)
```text
Name:Lightning Bolt
ManaCost:R
Types:Instant
A:SP$ DealDamage | Cost$ R | ValidTgts$ Any | NumDmg$ 3
Oracle:Lightning Bolt deals 3 damage to any target.
```
O compilador `tools/card_compiler.py` traduz isso para uma `const CardDef` em ROM + instruções de bytecode compactas:
`[OP_TARGET_ANY, OP_DEAL_DAMAGE, 3, OP_END]` — **4 bytes na ROM**, executados por um pequeno interpretador em `src/engine/stack.c` sem alocação dinâmica e sem recursão!

### 2.2 Estruturas de Dados Estáticas em S-WRAM (Zero `malloc` em Duelo!)
- `CardInstance cards[MAX_GAME_CARDS]` (ex.: 120 cartas nos dois decks + até 24 tokens = 144 instâncias × ~24 bytes = **~3,5 KiB WRAM**!).
  - Cada instância guarda: `card_def_id`, `owner`, `controller`, `zone`, `tapped`, `summoning_sick`, `damage_marked`, `counters_p1p1`, `attached_to`, `temp_pow_mod`, `temp_tgh_mod`, `granted_keywords`.
- `ZoneList zones[2][ZONE_COUNT]` (Library, Hand, Battlefield, Graveyard, Exile — arrays fixos de `u8` índices!).
- `StackEntry stack[MAX_STACK]` (pilha LIFO até 16 objetos: spell ou triggered/activated ability, controller, source instance, targets, bytecode offset).
- `ContinuousEffect effects[MAX_CONT_EFFECTS]` (até 32 efeitos temporários "until end of turn" ou estáticos de auras/lords, recalculados em ordem de Layers simplificada!).

---

## 3. Roadmap Faseado (Entregáveis & Critérios de Aceite)

### Fase 0 — Fundação & Infraestrutura (1–2 dias)
- **Objetivo:** Estrutura de projeto, Makefile **HiROM + FastROM + SRAM**, pipeline dual-target (PC GCC + SNES `816-tcc`).
- **Entregáveis:**
  - Estrutura `DEV/MTG_SNES/` organizada (`src/engine`, `src/ui`, `src/ai`, `src/snes`, `tools`, `data`, `tests`).
  - `Makefile` compilando uma ROM HiROM/FastROM+SRAM "boot ok" no Mesen 2 e um alvo `make test` rodando testes unitários em C no PC via `w64devkit/bin/gcc`.
  - Definição do pool inicial de cartas do MVP (`data/sets/core_mvp.json` — ~40 cartas icônicas nas 5 cores WUBRG + terrenos básicos).
- **Critério de aceite:** `make test` passa no PC e `make all` gera `MTG_SNES.sfc` (HiROM/FastROM/SRAM) rodando a 60 FPS no Mesen 2.

---

### Fase 1 — Pipeline Scryfall & Compilador de Card Scripts Forge-Style (3–5 dias)
- **Objetivo:** Automatizar 100% da ingestão de cartas, artes e scripts — nunca editar bytes ou BMPs de carta na mão.
- **Entregáveis:**
  - `tools/scryfall_fetch.py`:
    - Consulta Scryfall API com `User-Agent` próprio, `Accept: application/json` e throttle educado (120 ms/request).
    - Cache persistente em `data/cache/` (`cards/*.json` e `art/*.jpg|webp`) para rodar offline depois do 1º download.
    - Suporte futuro a Scryfall Bulk Data (`oracle-cards.jsonl.gz`).
  - `tools/art_to_snes.py`:
    - Converte `art_crop` / `art` para **`64×48` px (4bpp, 15 cores BGR555 + transparência)** com quantização median-cut/k-means + dithering ordenado/Floyd-Steinberg ajustável para ficar bonito em CRT/pixel art!
    - Gera também mini-thumbnails (`24×16`) e arquivos `.pic`/`.pal` + `assets/cards/cards_art.asm` distribuídos automaticamente em bancos HiROM de 64 KiB!
  - `tools/card_compiler.py` (+ Linter inspirado no `CardScriptLinterTest` do Forge):
    - Lê `data/scripts/*.txt` (formato Forge) + metadados Scryfall.
    - Valida tipos, custos de mana, chaves obrigatórias (`Cost$`, `ValidTgts$`, `NumDmg$`, etc.).
    - Gera `src/engine/cards_db.h` e `src/engine/cards_db.c` com structs `const` + tabela de bytecode de habilidades.
- **Critério de aceite:** Comando `make cards` baixa (com cache), converte 40 cartas do MVP com artes nítidas em BGR555 (validadas via preview PNG) e compila o banco de cartas em ROM sem warnings.

---

### Fase 2 — Motor de Regras Core (Forge-Lite em C, Testado no PC) (1–2 semanas)
- **Objetivo:** Núcleo de regras fiéis a MTG rodando em C puro, testado exaustivamente no PC antes de desenhar um único pixel de mesa.
- **Escopo de Regras v1 (Cobre ~85% do Magic clássico!):**
  - **Estrutura de Turno:** `UNTAP → UPKEEP → DRAW → MAIN1 → COMBAT (BEGIN / ATTACKERS / BLOCKERS / FIRST_STRIKE_DMG / COMBAT_DMG / END) → MAIN2 → END → CLEANUP`.
  - **Sistema de Zonas:** Library (embaralhamento PRNG 16-bit), Hand, Battlefield, Graveyard, Exile, Stack.
  - **Mana & Custos:** 5 cores (`W, U, B, R, G`) + Genérico (`C`), 1 terreno por turno, virar terrenos básicos/duais para gerar mana, auto-tapper inteligente + opção manual.
  - **The Stack (LIFO) & Prioridade:** conjurar *Instants* e ativar habilidades em resposta; passar prioridade; resolver topo da pilha; verificação automática de alvos válidos na resolução (*fizzle*).
  - **State-Based Actions (SBAs):** vida ≤ 0 (derrota), compra com grimório vazio (derrota), criatura com resistência ≤ 0 ou dano ≥ resistência (vai para cemitério), dano letal de Deathtouch, Auras sem objeto válido.
  - **Keywords Core (bitmask `u16`):** `Flying`, `Reach`, `First Strike`, `Double Strike`, `Trample`, `Haste`, `Vigilance`, `Deathtouch`, `Lifelink`, `Defender`, `Hexproof`, `Menace`.
  - **Opcode Bytecode v1 (inspirado em `AbilityFactory` do Forge):**
    - `DealDamage`, `Destroy`, `DrawCards`, `GainLife`, `LoseLife`, `PumpPT` (+X/+Y até fim do turno), `CounterSpell`, `AddMana`, `CreateToken`, `Tap/Untap`, `AddCounter (+1/+1)`, `Bounce (ReturnToHand)`, `Exile`, `Discard`.
  - **Triggers Core:** `ETB` (Enters the Battlefield), `DIES`, `ATTACKS`, `UPKEEP`, `CAST_SPELL`.
  - **Layers Simplificadas:** recálculo determinístico de P/T e keywords (Base → Set P/T → Modificadores/Contadores → Efeitos Temporários/Auras).
- **Entregáveis:** `src/engine/{game_state,zones,mana,stack,combat,sba,abilities,triggers}.c` + `tests/test_rules.c` com **30+ cenários reais de MTG** (ex.: *Giant Growth em resposta a Lightning Bolt*, *Counterspell na Stack*, *First Strike + Deathtouch*, *Trample sobre bloqueador*, *Llanowar Elves summoning sickness*, *Wrath of God*).
- **Critério de aceite:** 100% dos testes unitários passando no PC (`make test`) e compilando limpo no `816-tcc`.

---

### Fase 3 — Interface de Duelo SNES (UI/UX, Inspetor de Carta & VWF) (1–2 semanas)
- **Objetivo:** Tornar o jogo visualmente lindo, legível e gostoso de controlar no controle de 12 botões do SNES!
- **Mapeamento de Controles SNES (ergonômico e intuitivo):**
  - `D-Pad`: navega entre zonas e cartas (Mão ↔ Campo P1 ↔ Campo P2 ↔ Stack).
  - `A`: confirmar / jogar carta / declarar atacante ou bloqueador / escolher alvo.
  - `B`: cancelar / voltar.
  - `L / R`: alternar rapidamente entre Mão, Campo e Stack (ou navegar abas no inspetor).
  - `X`: passar prioridade / avançar fase (com confirmação rápida!).
  - `Y`: abrir **Zoom / Inspetor detalhado da carta** (arte + texto Oracle completo em VWF).
  - `START`: menu da partida (Ver Cemitérios, Log de Ações, Passar Turno, Salvar/Sair).
- **Layout de Tela (256×224):**
  - **Topo (y=0..15):** Barra do Oponente (Nome, Vida, Cartas na Mão/Grimório, Fase atual).
  - **Esquerda (x=0..175):** Mesa de Duelo (Campo Oponente em cima, Campo Jogador embaixo, linha de terrenos compacta e fileira de criaturas).
  - **Direita (x=176..255):** **Painel Inspetor em tempo real** — arte `64×48` da carta selecionada (carregada em VBlank via DMA!), custo WUBRG, nome, P/T e keywords!
  - **Rodapé (y=176..223):** Mão do Jogador (leque horizontal rolável) + Mana Pool + Vida P1 + prompt contextual (`[A] CAST  [X] NEXT PHASE`).
- **Critério de aceite:** Partida jogável do turno 1 ao fim da partida (Vitória/Derrota) no Mesen 2 com arte das cartas carregando suavemente sem flicker ou VBlank overrun.

---

### Fase 4 — Combate Completo, The Stack Visual & Animações (1 semana)
- **Objetivo:** Feedback visual e clareza total nas interações mais icônicas de MTG.
- **Entregáveis:**
  - **Visualizador da Stack:** quando há mágicas/habilidades na pilha, abre uma faixa lateral mostrando a ordem LIFO com setas ligando cada spell ao seu alvo!
  - **Combate Visual:** setas de ataque/bloqueio, ordenação de bloqueadores múltiplos, distribuição de dano de Trample, animação de golpe/dano/morte de criatura, efeito visual de *tap* (inclinação/escurecimento) e números flutuantes de dano/cura.
  - **Prompts de Prioridade Inteligentes (estilo MTG Arena / Forge):** auto-passa prioridade quando o jogador não tem respostas legais (sem Instant ou mana disponível), mantendo o ritmo rápido no SNES — com toggle *Full Control* no `SELECT`!
- **Critério de aceite:** Combates complexos (múltiplos bloqueadores, First Strike, Instants em resposta na Stack) jogáveis de forma fluida e intuitiva.

---

### Fase 5 — Oponente IA (Inspirado no `AiController` do Forge) (1 semana)
- **Objetivo:** Um oponente desafiador que joga Magic de verdade dentro do orçamento de CPU do 65c816 (espalhando cálculos pesados por múltiplos frames se necessário para nunca dar lag!).
- **Entregáveis:**
  - **Avaliação de Mesa (Board Evaluator):** pontua vida, criaturas (P/T + keywords como Flying/Deathtouch), vantagem de cartas e mana.
  - **Lógica por Fase:**
    - Main 1/2: baixa terrenos, curva de mana (criaturas antes de combate se Haste; senão avalia Main 2), usa remoções contra maiores ameaças.
    - Combate (Ataque): calcula trocas favoráveis e evasão (Flying vs sem Reach/Flying), detecta **letal na mesa**!
    - Combate (Bloqueio): bloqueia para evitar letal, faz *chump block* quando necessário ou trocas positivas (*double-block* quando compensa).
    - Respostas (Instants): guarda mana para *Counterspell* ou *Lightning Bolt* / *Giant Growth* em combate!
  - **Personalidades por Cor/Arquétipo:** Aggro Vermelho, Controle Azul, Ramp Verde, Necromante Preto, Anjos/Soldados Branco.
- **Critério de aceite:** IA joga partidas completas sem jogadas ilegais (validado com 50 partidas automatizadas `IA vs IA` no PC via `make test-ai`!).

---

### Fase 6 — Coleção, Deckbuilder, SRAM & Expansão de Pool (1–2 semanas)
- **Objetivo:** Experiência completa de TCG no SNES com progressão persistente.
- **Entregáveis:**
  - **Title Screen Dark/Fantasy + Menu Clássico SNES** (`DUEL`, `CAMPAIGN`, `DECK BUILDER`, `COLLECTION`, `CONTINUE`).
  - **Pool v1 Curado (80–120 cartas clássicas):** 5 decks pré-construídos balanceados (Mono-W, Mono-U, Mono-B, Mono-R, Mono-G) + suporte a decks bicoloridos (terrenos duais!).
  - **Deckbuilder em tela limpa:** filtrar por cor/tipo/custo, adicionar/remover até 4 cópias (ilimitado para terrenos básicos), validar mínimo de 40 ou 60 cartas e curva de mana visual!
  - **Save SRAM robusto:** salva decks, coleção desbloqueada, vitórias e progresso de campanha com checksum.
- **Critério de aceite:** Criar um deck customizado, salvar na SRAM, fechar e reabrir o Mesen 2 e duelar com o deck salvo.

---

### Fase 7 — Modo Campanha RPG / Torneio + Áudio SPC700 (1–2 semanas)
- **Objetivo:** Dar alma de clássico SNES (inspirado em *MTG: Shandalar* + *Pokémon TCG GBC* + *Pocket Summoning Duelers / MTG Pocket GBA* + *Dark Half*)!
- **Entregáveis:**
  - **Modo Jumpstart (inspiração direta de *MTG Pocket*):** escolher 2 pacotes temáticos de 20 cartas (ex.: *Angels*, *Burn*, *Vampires*, *Elves*, *Control*) → embaralha instantaneamente um deck bicolorido de 40 cartas!
  - **Modo Campanha Clubes / Overworld (estilo *Pokémon TCG GBC* / *MTG Pocket*):** explorar cidades/clubes, conquistar medalhas WUBRG, enfrentar Grand Masters e rival!
  - **Modo Quest / Shandalar (Roguelike):** mapa com inimigos errantes, dungeons e 5 Castelos dos Magos levando ao Boss Final, ganhando boosters e cartas raras!
  - **Driver de Áudio SPC700 (SNESMod):**
    - Trilha sonora em formato `.it` (Menu, Duelo normal, Duelo contra Boss, Vitória/Derrota).
    - Efeitos sonoros BRR curtos: comprar carta, virar terreno, pagar mana, conjurar magia, dano/explosão, counterspell, mudança de turno!
- **Critério de aceite:** Campanha completa jogável do início ao Boss final com música e SFX rodando sem travamentos no SPC700.

---

### Fase 8 — Polimento, Performance & Hardware Real (Contínuo)
- **Objetivo:** Acabamento digno de cartucho real de Super Nintendo.
- **Entregáveis:**
  - Profiling de CPU/VBlank com `perf/` (garantir 0 *lag frames* e 0 VBlank overrun em NTSC 60Hz e PAL 50Hz).
  - Validação em **Mesen 2** (cycle-accurate) e **snes9x** (testes automatizados de regressão).
  - Suporte a **2 Jogadores (Hotseat ou Pass-and-Play)** com tela de transição ocultando a mão!
  - Ferramenta fácil para adicionar novos *Sets* / pacotes de expansão via Scryfall + Forge scripts.

---

## 4. Pool Inicial Recomendado para o MVP (Fase 1 & 2 — 35 Cartas)

Escolhido estrategicamente para exercitar **todas** as mecânicas principais do motor sem complexidade excessiva no início:

- **Terrenos Básicos (5):** `Plains`, `Island`, `Swamp`, `Mountain`, `Forest`
- **Branco (6):** `Savannah Lions`, `Serra Angel` (Flying, Vigilance), `Swords to Plowshares` (Exile + GainLife), `Pacifism` (Aura), `Healing Salve`, `Wrath of God` (Board Wipe)
- **Azul (6):** `Air Elemental` (Flying), `Phantom Monster`, `Counterspell` (The Stack!), `Unsummon` (Bounce), `Divination` (Draw 2), `Cancel` / `Opt`
- **Preto (6):** `Black Knight` (First Strike), `Sengir Vampire` (Flying + Trigger), `Typhoid Rats` (Deathtouch), `Murder` / `Terror` (Destroy), `Sign in Blood` (Draw + LoseLife), `Vampire Nighthawk` (Flying, Deathtouch, Lifelink)
- **Vermelho (6):** `Goblin Guide` / `Raging Goblin` (Haste), `Shivan Dragon` (Flying + Activated Pump!), `Lightning Bolt` (Any Target 3 dmg), `Shock`, `Fireball` / `Lava Axe`, `Pyroclasm`
- **Verde (6):** `Llanowar Elves` (Mana dork!), `Grizzly Bears`, `Giant Spider` (Reach), `Craw Wurm` / `Colossal Dreadmaw` (Trample), `Giant Growth` (+3/+3 Instant), `Rampant Growth`
