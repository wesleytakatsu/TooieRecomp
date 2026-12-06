---
title: "Índice da documentação"
description: "Índice geral da documentação do TooieRecomp."
status: current
updated: 2026-11-09
tags: [vault, index, tooierecomp]
---

# Índice da documentação

## Raiz

- [[HANDOFF]] — Estado atual, pendências e próxima ação
- [[AGENTS]] — Regras para agentes
- [[README]] — Entrada da documentação

## releases

- [[releases/v0.1.9]] — Notas da pré-release Windows x64 e PortMaster em inglês e português brasileiro
- [[releases/v0.1.8]] — Notas da pré-release Windows x64 e PortMaster em inglês e português brasileiro
- [[releases/v0.1.7]] — Notas da pré-release Windows x64 e PortMaster em inglês e português brasileiro
- [[releases/v0.1.6]] — Notas da pré-release Windows x64 e PortMaster em inglês e português brasileiro
- [[releases/v0.1.5]] — Notas da pré-release Windows x64 e PortMaster em inglês e português brasileiro
- [[releases/v0.1.4]] — Notas da pré-release Windows x64 em inglês e português brasileiro

## future

- [[future/implementation-ideas]] — Cogitações futuras, incluindo o plano de varredura automatizada de mapas
- [[future/visual-atmosphere/README]] — Guia dos planos visuais e de atmosfera: texturas, luz, água, clima e efeitos por cenário, sem ray tracing
- [[future/visual-atmosphere/implementation-roadmap]] — Roteiro revisado: protótipos independentes, dependências e decisões de continuar, simplificar ou adiar

Planos de implementação antigos foram retirados. Contratos atuais ficam nas specs; detalhes dos controladores em
[[reverse-engineering/systems/minigame-controllers]]; validação manual pendente em [[specs/Tooie/testing-and-oracle]].
Propostas não implementadas ficam na nota de cogitações e no guia de atmosfera, sem autorização automática de execução.
Histórico de implementação e medições permanece no Git.

## specs

- [[specs/index]] — Índice das specs e matriz de requisitos
- [[specs/Tooie/index]] — Hub das specs do port nativo
- [[specs/Tooie/build-and-generator]] — Build e gerador do recompilador
- [[specs/Tooie/packaging-and-dependencies]] — Empacotamento, releases e dependências
- [[specs/Tooie/handheld-portmaster]] — Build de portáteis (`TK64_MOBILE`) e pacote PortMaster
- [[specs/Tooie/asset-and-licensing-manifest]] — Fronteiras de assets e licenças
- [[specs/Tooie/runtime-and-overlays]] — Runtime, overlays dinâmicos e preempção
- [[specs/Tooie/audio-system]] — Áudio, microcódigo RSP e pacotes MP3
- [[specs/Tooie/graphics-and-presentation]] — RT64, widescreen e interpolação
- [[specs/Tooie/input-and-controllers]] — Entrada e controles
- [[specs/Tooie/window-ui-and-config]] — Janela, UI e configuração
- [[specs/Tooie/save-system]] — Saves
- [[specs/Tooie/gameplay-parity]] — Paridade de gameplay
- [[specs/Tooie/diagnostics-and-telemetry]] — Diagnósticos e telemetria
- [[specs/Tooie/testing-and-oracle]] — Testes e oráculo
- [[specs/Tooie/angrylion-control-oracle]] — Oráculo ANGRYLION_CONTROL
- [[specs/Tooie/modding-and-extensions]] — Modding e extensões
- [[specs/Tooie/language-packs]] — Idiomas do jogo (pacotes de texto e fontes)

## reverse-engineering

- [[reverse-engineering/README]] — Base de conhecimento
- [[reverse-engineering/glossary]] — Estados, proveniência, aliases
- [[reverse-engineering/corrections]] — Correções de identidade
- [[reverse-engineering/symbols/functions]] — Funções (também `symbols/functions.csv`)
- [[reverse-engineering/symbols/overlays]] — Overlays
- [[reverse-engineering/symbols/structs]] — Structs / offsets
- [[reverse-engineering/assets/README]] — Assets e recursos (também `assets/resource-ids.csv`)
- [[reverse-engineering/assets/animations]] — Animações
- [[reverse-engineering/assets/models]] — Modelos
- [[reverse-engineering/characters/banjo]] — Banjo
- [[reverse-engineering/characters/kazooie]] — Kazooie
- [[reverse-engineering/characters/mumbo]] — Mumbo
- [[reverse-engineering/systems/view-volume]] — Volume de visão e culling
- [[reverse-engineering/systems/camera-controls]] — Entrada, propriedade por jogador e filtros nativos da câmera
- [[reverse-engineering/systems/minigames]] — Catálogo de 23 sinalizadores de replay e suspensão por sala do cooperativo e limitação conhecida
- [[reverse-engineering/systems/minigame-controllers]] — Descritores, callbacks e fluxo nativo por família de minigame
- [[reverse-engineering/systems/transform-interpolation]] — Interpolação de transforms (RT64)
- [[reverse-engineering/systems/model-renderer]] — Renderizador de modelos
- [[reverse-engineering/systems/player-lighting]] — Iluminação por jogador e vértices de saída independentes
- [[reverse-engineering/systems/lighting]] — Luz de vértice na CPU: fontes, conjuntos de luz e fórmula
- [[reverse-engineering/systems/player-transformations]] — Transformações individuais e transição entre cenários
- [[reverse-engineering/systems/geocmd]] — GeoCmd
- [[reverse-engineering/systems/animation]] — Animação
- [[reverse-engineering/systems/secondary-animation]] — Animação secundária (bawobble)
- [[reverse-engineering/systems/resource-system]] — Sistema de recursos
- [[reverse-engineering/systems/overlays]] — Sistemas de overlay
- [[reverse-engineering/systems/audio-sequence-volume]] — Volume de sequências e BGM
- [[reverse-engineering/systems/text-and-fonts]] — Texto e fontes (assets de texto, mapeamento de glifos)
- [[reverse-engineering/systems/guest-heap]] — Heap do guest, estrutura da free-list, validação de ponteiros e memória expandida
- [[reverse-engineering/modding/README]] — Mapa de modding
- [[reverse-engineering/modding/known-extension-points]] — Pontos de extensão

## Launcher startup and graphics backend selection

[Launcher Startup and Backends](specs/Tooie/startup-and-backends.md) — TK64 integration, Windows recovery, API preference, independent pause music and opt-in logs.
