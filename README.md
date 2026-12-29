# Blue Stinger Recompiled

<a href="https://recomplauncher.com/game/bluestingerrecomp"><picture><source media="(prefers-color-scheme: dark)" srcset="https://recomplauncher.com/assets/press/launcher/badge-light.svg"><img alt="Get it on RecompLauncher" src="https://recomplauncher.com/assets/press/launcher/badge-dark.svg" height="48"></picture></a>

Também disponível no [RecompLauncher](https://recomplauncher.com/game/bluestingerrecomp), que instala e atualiza o jogo
direto deste repositório.

*Also available on [RecompLauncher](https://recomplauncher.com/game/bluestingerrecomp), which installs and updates the
game straight from this repository.*

Recompilação estática (AOT) de **Blue Stinger** (Sega Dreamcast, 1999) para um executável nativo de **Windows x64**, em
C++20. O código do jogo é traduzido instrução por instrução para C++, e as partes do console (arquivos, tempo, controles,
saves, filmes, áudio e vídeo) foram trocadas, uma por vez, por versões nativas de PC, sempre comparadas com o jogo
original rodando no emulador Flycast. Não usa BIOS nem emulação do processador.

*A static (AOT) recompilation of **Blue Stinger** (Sega Dreamcast, 1999) into a native **Windows x64** executable, in
C++20. The game code is translated instruction by instruction into C++, and the console parts (files, timing, controls,
saves, movies, audio and video) were replaced, one at a time, by native PC versions, always checked against the original
game running in the Flycast emulator. No BIOS and no CPU emulation.*

> **Este repositório não contém o jogo** nem nenhum dado dele. Você precisa da sua própria cópia do disco (GDI, CUE/BIN,
> CHD ou CDI). Ver [LEGAL.md](LEGAL.md).
>
> ***This repository does not contain the game** or any of its data. You need your own copy of the disc (GDI, CUE/BIN,
> CHD or CDI). See [LEGAL.md](LEGAL.md).*

## Status

Atualizado em 29/12/2026. O jogo já roda no Windows a partir do seu disco, com controles (teclado e controle), saves,
filmes, áudio e vídeo nativos, renderização Vulkan, câmera livre, texturas HD, antialiasing e legendas em português, inglês,
espanhol, francês, russo, japonês e chinês. A versão atual é uma **pré-release**:
[v0.9.7-20](https://github.com/DCRecomp/BlueStingerRecomp/releases/tag/v0.9.7-20), com suporte completo ao RecompLauncher
(instalação fácil, saves na nuvem e configurações no launcher). Os 16 filmes widescreen estão publicados.

*Updated on 2026-12-29. The game already runs on Windows from your disc, with native controls (keyboard and gamepad),
saves, movies, audio and video, Vulkan rendering, a free camera, HD textures, antialiasing and subtitles in Portuguese,
English, Spanish, French, Russian, Japanese and Chinese. The current version is a **pre-release**:
[v0.9.7-20](https://github.com/DCRecomp/BlueStingerRecomp/releases/tag/v0.9.7-20), with full RecompLauncher support (easy
setup, cloud saves and settings in the launcher). All 16 widescreen movies are published.*

Rumo à versão 1.0: as etapas N0 a N6 estão concluídas, N7 e N8 estão em 95% e o N9 tem 6 de 8 partes com o trabalho
técnico concluído. A campanha completa ainda não começou. Isso dá **cerca de 88%**: as 11 etapas da 1.0 (N0 a N9 e a
campanha) têm o mesmo peso, e cada parte com trabalho técnico concluído conta como inteira.

*Towards version 1.0: stages N0 to N6 are done, N7 and N8 are at 95%, and N9 has 6 of its 8 parts technically done. The
full playthrough has not started yet. That is **about 88%**: the 11 stages of 1.0 (N0 to N9 and the playthrough) have equal
weight, and each technically finished part counts as complete.*

## Planejamento / Roadmap

O caminho foi dividido em duas fases: o que entra na **versão 1.0** e o que vem **depois dela**. Em 22/11/2026 o escopo
da 1.0 foi reduzido: controles avançados, acessibilidade, recursos extras e otimização saíram do N9 e passaram para o
N10, e os mods passaram para o N11.

*The plan is split into two phases: what goes into **version 1.0** and what comes **after it**. On 2026-11-22 the 1.0
scope was reduced: advanced controls, accessibility, extra features and optimization moved from N9 to N10, and mods moved
to N11.*

✅ concluído / done · 🟡 em andamento ou aguardando conferência / in progress or awaiting review · ⬜ não iniciado / not started

### Versão 1.0 / Version 1.0

| Etapa / Stage | O que é / What it is | Status |
|---|---|---|
| N0–N6 | Base, arquivos, tempo, controles, saves, filmes e áudio nativos / Foundation, native files, timing, controls, saves, movies and audio | ✅ |
| N7 | Renderização Vulkan / Vulkan rendering | 🟡 95%: falta uma comparação de neblina com o original / one fog comparison against the original is missing |
| N8 | Remoção da simulação do console / Console simulation removed | 🟡 95%: falta a campanha completa e uma falha de áudio intermitente / full playthrough and an intermittent audio fault pending |
| N9 | Remasterização: edições **Original** e **Remastered** do mesmo jogo / Remaster: **Original** and **Remastered** editions of the same game | 🟡 ver abaixo / see below |
| Campanha / Playthrough | Zerar o jogo do início ao fim, gravado e reproduzível, nas duas edições / Finish the game start to end, recorded and reproducible, in both editions | ⬜ obrigatória para a 1.0 / required for 1.0 |

| N9 | Parte / Part | Status |
|---|---|---|
| N9.0 | Duas edições no mesmo executável / Two editions in the same executable | ✅ |
| N9.1 | Instalador gráfico / Graphical installer | 🟡 pronto, falta conferência visual / done, visual review pending |
| N9.2 | Interface da Remastered / Remastered interface | 🟡 pronto, falta conferência visual / done, visual review pending |
| N9.3 | Widescreen 16:9 e HUD, incluindo os filmes widescreen / 16:9 widescreen and HUD, including widescreen movies | 🟡 pronto, falta conferência visual; filmes: 16 de 16 aprovados e publicados / done, visual review pending; movies: 16 of 16 approved and published |
| N9.4 | Iluminação, sombras e oclusão ambiente / Lighting, shadows and ambient occlusion | 🟡 pronto, falta conferência visual / done, visual review pending |
| N9.5 | Água remasterizada / Remastered water | 🟡 só o cais; faltam outras áreas / docks only; other areas pending |
| N9.6 | Texturas HD, antialiasing e pós-processamento / HD textures, antialiasing and post-processing | 🟡 publicado na v0.9.7-6, falta conferência visual / released in v0.9.7-6, visual review pending |
| N9.7 | Estabilização final / Final stabilization | ⬜ |
| N9.7 (60 FPS) | 60 imagens distintas por segundo, com opção nas duas edições / 60 distinct images per second, with an option in both editions | ⬜ obrigatório para a 1.0; hoje o jogo desenha 30 / required for 1.0; the game draws 30 today |

O suporte a Linux (N9-L) segue em paralelo: os passos L0 a L5 já foram publicados.

*Linux support (N9-L) runs in parallel: steps L0 to L5 are already published.*

### Depois da 1.0 / After 1.0

| Etapa / Stage | O que é / What it is | Status |
|---|---|---|
| N10.0 | Controles e experiência de PC: remapeamento no menu, ícones por controle, vários monitores / Controls and PC experience: in-menu remapping, per-gamepad icons, multiple monitors | 🟡 remapeamento pronto; faltam os ícones e os monitores / remapping done; icons and monitors pending |
| N10.1 | Cinemáticas, áudio e acessibilidade: filmes e músicas substituíveis, opções de legenda e de HUD / Cutscenes, audio and accessibility: replaceable movies and music, subtitle and HUD options | ⬜ |
| N10.2 | Recursos extras: mapa, estatísticas, modo foto, conquistas locais / Extra features: map, statistics, photo mode, local achievements | ⬜ |
| N10.3 | Desempenho e compatibilidade: NVIDIA, AMD e Intel, até 4K, Linux / Performance and compatibility: NVIDIA, AMD and Intel, up to 4K, Linux | ⬜ |
| N11 | Mods e sistemas do jogo em C++ editável / Mods and game systems as editable C++ | ⬜ |

Os números antigos continuam nos documentos e nos commits anteriores. Equivalência: N9.5 → N9.3, N9.6 → N9.4, N9.7 →
N9.5, N9.8 → N9.6, N9.12 → N9.7, N9.4 → N10.0, N9.9 → N10.1, N9.10 → N10.2, N9.11 → N10.3 e N10 → N11. O antigo N9.3
(saves de PC) foi cancelado. Detalhes em [docs/N9-PLANO.md](docs/N9-PLANO.md).

*The old numbers remain in earlier documents and commits. Mapping: N9.5 → N9.3, N9.6 → N9.4, N9.7 → N9.5, N9.8 → N9.6,
N9.12 → N9.7, N9.4 → N10.0, N9.9 → N10.1, N9.10 → N10.2, N9.11 → N10.3 and N10 → N11. The old N9.3 (PC saves) was
cancelled. Details in [docs/N9-PLANO.md](docs/N9-PLANO.md).*

## Bugs reportados / Reported bugs

Problemas e pedidos enviados pelas [issues](https://github.com/DCRecomp/BlueStingerRecomp/issues) e o estado de cada um.
Se o seu problema não estiver aqui, abra uma issue.

*Problems and requests sent through [issues](https://github.com/DCRecomp/BlueStingerRecomp/issues) and the status of
each one. If your problem is not listed, please open an issue.*

✅ resolvido / fixed · ❌ em aberto / open

| Issue | Problema / Problem | Status | Versão / Version |
|---|---|---|---|
| [#1](https://github.com/DCRecomp/BlueStingerRecomp/issues/1) | CDIs de outras fontes eram recusados / CDIs from other sources were rejected | ✅ | v0.9.7-3 |
| [#1](https://github.com/DCRecomp/BlueStingerRecomp/issues/1) | O instalador fecha depois de escolher a imagem / The installer closes after choosing the image | ❌ não reproduzido nos nossos testes; quem abriu a issue já instala, falta o retorno de outro usuário / not reproduced in our tests; the reporter can install now, waiting for another user's feedback | — |
| [#2](https://github.com/DCRecomp/BlueStingerRecomp/issues/2) | Imagens CHD não eram aceitas / CHD images were not accepted | ✅ confirmado por quem relatou / confirmed by the reporter | v0.9.7-3 |
| [#3](https://github.com/DCRecomp/BlueStingerRecomp/issues/3) | Imagens GDI não eram aceitas / GDI images were not accepted | ✅ | v0.9.7-3 |
| [#3](https://github.com/DCRecomp/BlueStingerRecomp/issues/3) | O instalador fechava após o seletor de arquivos, por causa de uma extensão do Explorer / The installer closed after the file picker, because of an Explorer extension | ✅ | v0.9.7-4 |
| [#3](https://github.com/DCRecomp/BlueStingerRecomp/issues/3) | A instalação exigia o Visual Studio / Installing required Visual Studio | ✅ | v0.9.7-5 |
| [#3](https://github.com/DCRecomp/BlueStingerRecomp/issues/3) | O menu de pausa (Esc) da Remastered ficava a cerca de 1 FPS / The Remastered pause menu (Esc) ran at about 1 FPS | ✅ corrigido; falta a confirmação de quem relatou / fixed; waiting for the reporter's confirmation | próxima / next |
| [#4](https://github.com/DCRecomp/BlueStingerRecomp/issues/4), [#5](https://github.com/DCRecomp/BlueStingerRecomp/issues/5) | O Director's Cut não era suportado / The Director's Cut was not supported | ✅ | v0.9.7-4 |
| [#4](https://github.com/DCRecomp/BlueStingerRecomp/issues/4) | Versão PAL em 480p perde a sincronia e trava na primeira cena da Janine no QG / PAL version at 480p loses sync and freezes in the first Janine scene at HQ | ❌ ainda não testado / not tested yet | — |
| [#7](https://github.com/DCRecomp/BlueStingerRecomp/issues/7) | Jogo muito lento, com som falhando, também no software (RX 580) / Game extremely slow, with broken audio, also in software (RX 580) | ❌ não reproduzido; na próxima versão, o relatório do F5 mostrará o que limita o ritmo / not reproduced; in the next version, the F5 report will show what limits the speed | — |
| [#12](https://github.com/DCRecomp/BlueStingerRecomp/issues/12) | Pedido: menu de configurações no jogo, com vídeo, controles e sair / Request: in-game settings menu with video, controls and quit | ✅ remapear teclado e controle, trocar os analógicos e sair do jogo; o vídeo já estava no menu (Esc). Fora: limite de FPS (o ritmo do jogo é fixo) e sensibilidade do mouse (não há câmera pelo mouse) / keyboard and gamepad remapping, stick swap and quit; video was already in the menu (Esc). Not included: FPS cap (the game pace is fixed) and mouse sensitivity (there is no mouse camera) | próxima / next |
| RecompLauncher | "Jogar" abria o desinstalador e a instalação fácil não aparecia / "Play" opened the uninstaller and easy setup was missing | ✅ | v0.9.7-6 |
| RecompLauncher | O jogo parava de avançar no mercado, depois da luta contra o mutante de camisa amarela / The game stopped advancing in the market, after the yellow-shirt mutant fight | ❌ não reproduzido; na próxima versão, o jogo gravará sozinho um relatório ao congelar / not reproduced; in the next version, the game will save a report on its own when it freezes | — |
| RecompLauncher | Objetos surgem de repente no Hello Market / Objects pop in at Hello Market | ❌ não reproduzido; na próxima versão, o relatório do F5 trará imagens, câmera e objetos desenhados / not reproduced; in the next version, the F5 report will include images, camera and drawn objects | — |
| RecompLauncher | Jogo lento com qualquer opção em GPU integrada (Radeon 780M) / Game slow with any option on an integrated GPU (Radeon 780M) | ✅ padrões mais leves em GPU integrada, sombras mais rápidas e "Gráficos leves" no menu; falta a confirmação de quem relatou / lighter defaults on integrated GPUs, faster shadows and "Light graphics" in the menu; waiting for the reporter's confirmation | próxima / next |
| RecompLauncher | Som falhando num portátil (Ryzen Z1 Extreme) / Audio stutter on a handheld (Ryzen Z1 Extreme) | ❌ não reproduzido; o log indica jogo abaixo do ritmo, e os gráficos leves da próxima versão devem ajudar / not reproduced; the log points to the game running below speed, and the light graphics of the next version should help | — |
| testes internos / internal tests | Falhas intermitentes no áudio em tempo real / Intermittent real-time audio dropouts | ❌ | — |

## Versões suportadas / Supported versions

| Produto / Product | Versão / Version | Região / Region | Edições / Editions |
|---|---|---|---|
| T13001N | V1.000 (1999-07-05) | NTSC-U (EUA / USA) | Original e Remastered / Original and Remastered |
| T13001D 18 | V1.000 | PAL alemã / German PAL | Original, 50 Hz |
| T13001D-05 | V1.000 | PAL inglesa / English PAL | Original, 50 Hz |
| T13001D 09 | V1.000 | PAL francesa / French PAL | Original, 50 Hz |
| HDR-0003 | V1.006 | NTSC-J (Japão / Japan) | Original |
| Director's Cut | EN e FR / EN and FR | japonesa com o patch de [espouaisso](https://github.com/espouaisso/Blue-Stinger-Directors-Cut-Patcher) / Japanese with the patch by [espouaisso](https://github.com/espouaisso/Blue-Stinger-Directors-Cut-Patcher) | Original |

## Como usar / How to use

Baixe a [última versão](https://github.com/DCRecomp/BlueStingerRecomp/releases), abra o `BlueStinger-Recompiler.exe` e
escolha o seu disco. O instalador compila o jogo na sua máquina e nada do disco sai dela. Imagens aceitas: **GDI**,
**CUE/BIN** (como as do Redump), **CHD** e **CDI**, também dentro de **.zip** ou **.7z**.

*Download the [latest release](https://github.com/DCRecomp/BlueStingerRecomp/releases), open `BlueStinger-Recompiler.exe`
and pick your disc. The installer builds the game on your machine and nothing from the disc leaves it. Accepted images:
**GDI**, **CUE/BIN** (like Redump's), **CHD** and **CDI**, also inside **.zip** or **.7z**.*

Para compilar, o instalador usa o Visual Studio (ou os Build Tools), se estiver instalado. Se não estiver, ele oferece um
**compilador portátil**: baixa o Zig, o CMake e o Ninja oficiais (cerca de 125 MB, cada arquivo conferido pelo SHA-256) e
os guarda só no seu perfil, em `%LOCALAPPDATA%\BlueStingerRecomp\compilador`, sem instalar nada no sistema. No Proton ou
no Wine, onde o Zig não funciona, o Builder baixa o llvm-mingw no lugar dele (cerca de 190 MB ao todo, com a mesma
conferência). Lá os filmes não são convertidos: o jogo toca os do próprio disco.

*To build, the installer uses Visual Studio (or the Build Tools) when it is installed. Otherwise it offers a **portable
compiler**: it downloads the official Zig, CMake and Ninja (about 125 MB, each file checked by SHA-256) and keeps them only
in your profile, in `%LOCALAPPDATA%\BlueStingerRecomp\compilador`, without installing anything on the system. On Proton or
Wine, where Zig does not work, the Builder downloads llvm-mingw instead (about 190 MB in total, checked the same way). There
the movies are not converted: the game plays the ones from the disc itself.*

Pela linha de comando, o Builder faz o mesmo:

*From the command line, the Builder does the same:*

```
bs-builder --disc <seu_disco.cdi> --out <pasta> --kit . --sdl3 build/msvc-release/_deps/sdl3-src
bs-builder ... --compilador-portatil
```

### Relatar um problema (F5) / Reporting a problem (F5)

Nas versões depois da v0.9.7-13, o relatório do F5 junta tudo o que precisamos para investigar:

1. Aperte **F5** um pouco antes do problema. Se ele acabou de acontecer, aperte logo em seguida: os últimos segundos já
   estão guardados.
2. Quando o problema aparecer, aperte **F5** de novo, descreva o que houve e confirme.
3. Compacte a pasta `bug-…` indicada pelo jogo em um .zip e anexe na [issue](https://github.com/DCRecomp/BlueStingerRecomp/issues).

Sem teclado, use o controle, nas duas edições:

- **Pelo menu:** aperte View/Back na Original ou abra a pausa na Remastered e escolha **Gravar problema**. Para salvar,
  volte ao menu e escolha **Parar e salvar gravação**.
- **Sem abrir o menu:** segure **LB + RB** por 1,5 segundo para começar e de novo para salvar. Dá para desligar em
  **Configurações > Controles**.

Um aviso na tela mostra quando a gravação começa e quando foi salva. Pelo controle o jogo não pede a descrição: conte o que
houve ao abrir a issue. Fechar o jogo antes de salvar perde a gravação. Com o XInput de reserva, só o F5 funciona.

A pasta fica em `bugs`, junto dos dados do jogo. Se o jogo congelar, espere cerca de 20 segundos antes de fechar: ele grava
sozinho uma pasta `travamento-…` no mesmo lugar. Nada é enviado pela internet. O relatório tem imagens do jogo, comandos,
desempenho, câmera, configurações e o log, sem o nome de usuário do computador.

*In versions after v0.9.7-13, the F5 report gathers everything we need to investigate:*

1. *Press **F5** shortly before the problem. If it has just happened, press it right after: the last seconds are already
   kept.*
2. *When the problem shows up, press **F5** again, describe what happened and confirm.*
3. *Zip the `bug-…` folder shown by the game and attach it to the
   [issue](https://github.com/DCRecomp/BlueStingerRecomp/issues).*

*Without a keyboard, use the gamepad, in both editions:*

- ***From the menu:** press View/Back in Original, or open the pause menu in Remastered, and choose **Record a problem**. To
  save, go back to the menu and choose **Stop and save recording**.*
- ***Without opening the menu:** hold **LB + RB** for 1.5 seconds to start, and again to save. It can be turned off in
  **Settings > Controls**.*

*A message on the screen shows when the recording starts and when it was saved. With the gamepad the game does not ask for a
description: tell us what happened when you open the issue. Closing the game before saving loses the recording. With the
fallback XInput, only F5 works.*

*The folder is in `bugs`, next to the game's data. If the game freezes, wait about 20 seconds before closing it: it saves a
`travamento-…` folder in the same place on its own. Nothing is sent over the internet. The report has game images, inputs,
performance, camera, settings and the log, without the computer's user name.*

## Para desenvolvedores / For developers

Requisitos: Visual Studio 2022 ou mais novo (ou os Build Tools) com CMake e Ninja, ou Clang. O jogo também compila com o
Zig no alvo `x86_64-windows-gnu`. Abra um *Developer PowerShell* e rode:

*Requirements: Visual Studio 2022 or newer (or the Build Tools) with CMake and Ninja, or Clang. The game also builds with
Zig for the `x86_64-windows-gnu` target. Open a *Developer PowerShell* and run:*

```
cmake --preset msvc-debug
cmake --build --preset msvc-debug
ctest --preset msvc-debug -R <nome>
```

Rode só os testes ligados ao que você mudou, escolhidos com `-R`, e diga no PR quais rodou e quais não. A suíte inteira
(sem `-R`) fica para mudanças que afetam quase tudo.

*Run only the tests related to what you changed, picked with `-R`, and say in the PR which ones you ran and which you did
not. The whole suite (without `-R`) is for changes that affect almost everything.*

O teste `real_disc` usa a sua imagem quando `BS_DISC_IMAGE` aponta para o `.cdi`, `.gdi`, `.cue` ou `.chd`. Sem essa
variável, ele é ignorado.

*The `real_disc` test uses your image when `BS_DISC_IMAGE` points to the `.cdi`, `.gdi`, `.cue` or `.chd`. Without that
variable it is skipped.*

Ferramentas de linha de comando:

*Command-line tools:*

```
bs-extract --info "ISO/Blue Stinger.cdi"            # mostra faixas e hash sem gravar nada / shows tracks and hash, writes nothing
bs-extract "ISO/Blue Stinger.cdi" game-data         # extrai e valida o hash / extracts and checks the hash
bs-recomp  config/bluestinger_us.toml               # gera generated/*.cpp / generates generated/*.cpp
bs-disasm  game-data/1ST_READ.BIN 0x8C010000 0x8C010000 64   # disassembly: base, início, quantidade / base, start, count
```

O executável `1ST_READ.BIN` precisa ter o SHA-256 de uma versão suportada (`tools/extractor/known_versions.h`). Com
`--force`, a extração acontece mesmo assim, e o resultado fica marcado como não verificado.

*The `1ST_READ.BIN` executable must match the SHA-256 of a supported version (`tools/extractor/known_versions.h`). With
`--force` it is extracted anyway, and the result is marked as unverified.*

Detalhes e evidências de cada verificação estão no [STATUS.md](STATUS.md). A arquitetura está no
[ARCHITECTURE.md](ARCHITECTURE.md), e os planos de cada etapa, em [docs/](docs/).

*Details and evidence for every check are in [STATUS.md](STATUS.md). The architecture is in
[ARCHITECTURE.md](ARCHITECTURE.md), and each stage's plans are in [docs/](docs/).*

As pastas locais `ISO/`, `game-data/`, `generated/`, `analysis/`, `saves/` e `build/` são ignoradas pelo git.

*The local folders `ISO/`, `game-data/`, `generated/`, `analysis/`, `saves/` and `build/` are ignored by git.*
