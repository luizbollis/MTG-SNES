# MTG-SNES — Magic: The Gathering Fan-Made para Super Nintendo

Jogo fan-made de **Magic: The Gathering** rodando nativamente no **Super Nintendo (65c816)** em **HiROM + FastROM + SRAM (8 KiB)**, construído com o fork aprimorado da **[PVSnesLib](https://github.com/luizbollis/pvsneslib)**.

![Preview das 120 Cartas em BGR555](assets/cards/preview_120_cards.png)

> **Roadmap técnico completo (Fases 0 a 8):** [ROADMAP.md](ROADMAP.md)

## Funcionalidades Atuais
- **120 Cartas jogáveis (Core 120)** — 5 terrenos básicos, as 10 Dual Lands originais e 21 cartas clássicas por cor (W/U/B/R/G), com artes reais do [Scryfall](https://scryfall.com/docs/api) convertidas em 4bpp BGR555 64×48.
- **5 Decks Oficiais de 60 Cartas (Constructed)** — *White Angels*, *Blue Control*, *Black Shadow*, *Red Burn* e *Green Stompy* (24 terrenos + 36 mágicas, respeitando estritamente o limite oficial de 4 cópias por carta não-terreno básico).
- **Motor de Regras Forge-Lite em C99 portátil** (`26` suítes de regras + `10/10` duelos IA vs IA de 60 cartas validados via GCC no PC):
  - Pilha (LIFO), prioridade, resposta a mágicas, Fizzle, State-Based Actions, camadas contínuas (Layer 2 / Layer 6 / Layer 7), Auras de controle/pacifismo/buff (`Pacifism`, `Control Magic`, `Holy Strength`, `Unholy Strength`, `Flight`, `Giant Strength`, `Oakenform`), Anthems (`Crusade`, `Honor of the Pure`, `Bad Moon`, `Gaea's Anthem`), Drain (`Essence Drain`, `Sorin's Thirst`), Tokens, habilidades ativadas (`{R}: +1/+0`), `X`-spells, Mulligan e Auto-Pass / Full Control.
- **Modos de Jogo:** `1P VS CPU`, `1P VS 2P` (Hotseat com tela de privacidade), `CPU VS CPU` e `GALLERY` das 120 cartas.
- **UI BG_MODE1 em 3 Camadas (Zero-Flicker):**
  - **BG1 (4bpp):** tabuleiro, símbolos oficiais de mana MTG (WUBRG + genéricos), cartas 24×24 com indicador de *Tapped*, ataque, bloqueio e Aura.
  - **BG2 (4bpp):** sobreposição da mão e Popup de Inspeção (`Y`) com carregamento de arte 24-bit sob demanda via **VBlank Far DMA Queue** (`dmaQueueVramFar` / `dmaQueueCGramFar` + atualização parcial de linhas), sem `setScreenOff()`.
  - **BG3 (2bpp High Priority):** HUD multicolorido sem tearing (`consoleInitText2bpp`, `consoleBeginText`/`consoleEndText`, `consoleDrawTextAttr`) diferenciando P1 (Ciano), P2/CPU (Coral), destaques (Ouro) e neutro (Branco).
- **Hardware 5A22 & Persistência em SRAM:**
  - Embaralhamento, paginação e navegação acelerados no multiplicador/divisor do 5A22 (`snesMul8x8`, `snesDiv16x8`, `snesMod16x8`).
  - Profiler de scanlines em tempo real (`snesGetScanline`) exibido no menu de Pausa (`START`).
  - Save automático em SRAM protegido por **CRC-16/CCITT** (`sramSaveChecked` / `sramLoadChecked`) guardando placar `1P vs CPU`, placar `1P vs 2P`, últimos decks e modo `[AUTO]`/`[FULL]`.

## Controles (Duelo)
| Botão | Ação |
| --- | --- |
| **D-Pad ← / →** | Seleciona carta na zona atual |
| **D-Pad ↑ / ↓** ou **L / R** | Alterna zona (`HAND` ↔ `FIELD` ↔ `OPP`) |
| **A** | Jogar terreno / Conjurar / Atacar / Bloquear / Ativar habilidade |
| **X** | Avançar fase / Resolver pilha / Passar prioridade |
| **Y** | Abrir/fechar Popup de Inspeção com arte 64×48 via DMA |
| **SELECT** | Alternar `[AUTO]` (Auto-Pass) ↔ `[FULL]` (Full Control) |
| **START** | Menu de Pausa (Resumo, Passar Turno, Sair, Telemetria Scanline/SRAM) |

## Como Compilar

Requer o fork atualizado da [PVSnesLib](https://github.com/luizbollis/pvsneslib) (`PVSNESLIB_HOME` configurado no ambiente):

```bash
# Compilar a ROM HiROM FastROM (MTG_SNES.sfc)
make all

# Rodar a suíte de testes unitários de regras + duelos IA vs IA no PC (GCC)
make test

# (Opcional) Re-baixar artes e metadados do Scryfall
make fetch
```

## Estrutura do Projeto

```text
MTG-SNES/
├── Makefile                # Build dual-target (SNES HiROM/FastROM + testes PC GCC)
├── hdr.asm                 # Cabeçalho HiROM + FastROM + SRAM 8 KiB
├── ROADMAP.md              # Roadmap técnico detalhado
├── src/
│   ├── engine/             # Motor de regras MTG em C99 portátil
│   ├── ai/                 # IA básica para 1P vs CPU e CPU vs CPU
│   ├── ui/                 # Render BG_MODE1 3 camadas + interface de duelo
│   └── snes/               # Entry point, save SRAM CRC-16, tabelas 24-bit de artes
├── tools/                  # Pipeline Scryfall -> BGR555 + compilador de cartas + assets UI
├── data/
│   ├── sets/core_120.json  # Pool oficial das 120 cartas
│   └── scripts/            # 120 card scripts declarativos (.txt)
├── assets/
│   ├── ui/                 # Tileset 4bpp, fonte 2bpp 4 cores e paletas BGR555
│   └── cards/              # 120 artes convertidas (.pic/.pal) + preview_120_cards.png
└── tests/                  # Testes unitários (cards_db, rules, ai_duel)
```
