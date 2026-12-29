# CLAUDE.md: Blue Stinger Recompiled

Recompilação estática (AOT) de Blue Stinger (Dreamcast, SH-4, NTSC-U T13001N
V1.000) para C++ nativo em Windows x64. Arquitetura e decisões em
`ARCHITECTURE.md`. O que já foi verificado, e como, fica em `STATUS.md`.

## Regras do projeto

- **Nunca versionar** imagem do jogo, BIOS, `game-data/`, `generated/`,
  `analysis/` nem `reviews/` (ver `LEGAL.md` e `.gitignore`).
- Trabalhar em etapas pequenas e testáveis. Antes de decisões grandes de
  arquitetura, apresentar opções e esperar a escolha do mantenedor.
- Licença MIT: não copiar código GPL (Flycast, N64ModernRuntime) nem de projetos
  sem licença. Usá-los só como referência de comportamento.
- **Dependências (regra permanente, 2026-11-03):** nenhuma dependência de compilação, execução ou distribuição pode exigir
  licença paga, royalties, assinatura, autorização comercial individual ou restrição incompatível com distribuição pública,
  gratuita e open source. Permissivas (MIT, BSD, Apache-2.0, zlib) são preferidas; GPL, LGPL e MPL valem com as obrigações
  cumpridas. Conferir também patentes (codecs), marcas e ativos. Não trocar componente funcional só por preferência; toda troca
  tem análise de impacto, testes dirigidos, revisão Codex e prova de equivalência. Inventário: `docs/N9-L-LICENCAS.md`.
- `STATUS.md` registra cada verificação com data e método.
- **Arquivos temporários (regra urgente, 2026-11-08):** nada é criado fora da pasta de trabalho (nem `%TEMP%`, `%LOCALAPPDATA%`
  ou outra pasta de `C:\Source`). Worktrees, logs, cópias de exe e evidências vão em `tmp/` (no `.gitignore`); as suítes
  recebem `-Work`/`-Saida` e o Builder `BS_BUILDER_CACHE` apontando para `tmp/`.
- Commits só quando o mantenedor pedir.
- **Nova numeração (2026-11-22):** a 1.0 é N0–N9 mais o gate de campanha. N9: 9.0 edições, 9.1 instalador, 9.2 interface,
  9.3 widescreen e HUD (antigo 9.5), 9.4 luz e sombras (antigo 9.6), 9.5 água (antigo 9.7), 9.6 texturas e AA (antigo 9.8),
  9.7 estabilização (antigo 9.12). Depois da 1.0: N10.0–N10.3 (antigos N9.4, N9.9, N9.10, N9.11) e N11 mods (antigo N10).
  Usar os números novos daqui em diante; os registros anteriores mantêm os antigos (`docs/N9-PLANO.md` seção 17).
- **Save nativo da Remastered (2026-11-25):** nos pontos de save, a Remastered mostra a lista nativa dos 6 perfis no lugar do
  painel do Dreamcast (`app/remaster/save_nativo.h`, slot nativo `0x8C01D200`); grava pela rotina do jogo (`8C01CCE0`), com
  o mesmo arquivo. A Original não muda (`docs/N9-2-INTERFACE.md` seção 7).
- **README bilíngue (2026-11-22):** cada parágrafo do README em português seguido do mesmo texto em inglês. A seção
  "Bugs reportados" lista cada problema das issues com ✅ (resolvido) ou ❌ (em aberto) e a versão da correção; manter
  atualizada a cada release ou issue nova.
- **N9 (Remasterização)** foi autorizado em 2026-11-02 (`docs/N9-PLANO.md`). N9.0 fechado (`docs/N9-0-EDICOES.md`). N9-L (`docs/N9-L-PLANO.md`) L0–L5 e a v0.8.0 publicados; a validação no Bazzite é do mantenedor e não bloqueia. N9.1 (instalador, `docs/N9-1-INSTALADOR.md`) aceito em 2026-11-04 com ressalvas (janela do Windows e Bazzite com o mantenedor). N9.2 (interface da Remastered, `docs/N9-2-INTERFACE.md`, pontos de entrada em `docs/N9-2-PONTOS-DE-ENTRADA.md`) aceito em 2026-11-05 com as conferências visuais pendentes. **N9.3 (saves de PC) cancelado em 2026-11-05**: os saves, os pontos de save e o fluxo do jogo original não mudam, nada de autosave (`docs/N9-PLANO.md` seção 15). Ordem: N9.5 (widescreen e HUD; auditoria e plano em `docs/N9-5-AUDITORIA.md`; fase 0 na seção 11; fase 1 aprovada e publicada como v0.9.5-1 em 2026-11-08, seção 12: hor+ por translação da IR no Vulkan, só Remastered, `aspect = "16:9"` no `graficos.toml` ou `--proporcao 16:9`, bateria `tools/dev/n95_headless.py` (H1–H5) e `n95_janela.py` (J1–J5); fase 2 publicada como v0.9.5-2 em 2026-11-08, seção 13: marca cena/HUD pela proveniência, só validação, `tools/dev/n95_proveniencia.py`; fase 3 autorizada em duas partes (A: identificação do HUD, seção 14, `kamui/hud_table.h`, `BS_PROVENIENCIA_DMA=1` só validação; B: o HUD do canto na borda esquerda da Remastered 16:9 pela marca leve, `[remaster] hud_chamadas_canto_esquerdo`, `cpu/hud_scope`, diagnóstico `BS_HUD_ANCORAS_LOG`, `BS_HUD_MARCA=1` só validação), publicada como v0.9.5-3; fase 4 (seção 15): bordas pelo pilar dinâmico na Remastered 16:9, `native/render/wide_frame` (`band_uncovered`, `PillarState`), levantamento `tools/dev/n95_bordas.py`, critério H6; fase 5 (seção 16, commits locais 5A `609974a` menu e `graficos.toml`, 5B `304922c` transições e o limite da resolução interna, 5C `f46dd37` telemetria opt-in do produto `BS_TELEMETRIA` (`docs/TELEMETRIA.md`, desligada por padrão, sem rede) e a matriz `tools/dev/n95_desempenho.py`, 5D `5fc25f2` 21:9 avaliado e não habilitado; H1–H7, J1–J7, P1–P5 em `tools/dev/n95_persistencia.py`); commits locais, sem push/tag/release sem autorização; cada etapa aprovada é publicada (push + release, mantenedor 2026-11-08); só validação: `BS_TELA_TESTE=<largura>,<cx>[,<cx_copia>[,<largura_copia>]][,estrutura]`, `BS_TELA_LOGICA43` (com o `msvc-release-mods`), o comando `ir` do assistido e o `bs-ir-tela`) → N9.6 (autorizado em 2026-11-10; `docs/N9-6-AUDITORIA.md`: fase 0 investigação, `bs-ir-tela geometria`; fase 1 oclusão ambiente só na Remastered com o Vulkan, desligada por padrão, `[efeitos] ssao`/`ssao_qualidade` ou `--ssao ligado --ssao-qualidade baixa|media|alta`, suíte `tools/dev/n96_luz.py` (L1–L4, `--qualidade`), alarme `tools/dev/n96_cena.py` (fase 2a, só validação), catálogo de materiais `native/render/material_catalog` por `TextureId` (fase 2b, só Remastered; inventário `bs-ir-tela texturas --cobertura`), luz das fontes do catálogo (fase 3, `[imagem] iluminacao` ou `--iluminacao ligado`); sombras aprimoradas (fase 4, `[imagem] sombras = "aprimoradas"` ou `--sombras aprimoradas`); **as fases 3–5 levam só o nível 1 e a validação vai para o fim, pela lista `docs/N9-6-TESTES-FINAIS.md` (mantenedor, 2026-11-11)**, bateria final e fechamento técnico aprovados no `c81e274`; presets seguros (sombras originais também no Alto, SSAO e luz desligados; as melhorias só por escolha manual; suíte da janela `tools/dev/n96_presets.py`), N9.7 (água, autorizado em 2026-11-11 e integrado ao master em `9bd13ac`: `docs/N9-7-AGUA.md`, `kMaterialWater` no catálogo, variante `-DWATER`, `[imagem] agua` ou `--agua original|aprimorada|alta`, suíte `tools/dev/n97_agua.py` W1–W6, só validação `BS_AGUA_DIAGNOSTICO` e `BS_AGUA_TROCA`; a água original em todos os presets), `BS_AO_DIAGNOSTICO` só validação, `+ao-<qualidade>` no `n95_desempenho`; estabilização pós-N9.7: `BS_VK_DIAG=1` (fault do driver e marcadores) e `BS_VK_FILA_UNICA=1` só validação, reprodutor `tools/dev/n9_vulkan_perda.py`; publicado como `v0.9.7`) → N9.8 (iniciado em 2026-11-12: fase 0 só investigação, `docs/N9-8-AUDITORIA.md`; as decisões D8-1 a D8-6 esperam o mantenedor) → N9.4 → N9.9–N9.11 (N9.13, filmes com IA em widescreen e modernizados, registrada em 2026-11-13: `docs/N9-13-FILMES-IA.md`, recomendada depois do N9.9 e antes do N9.11; os filmes gerados nunca no git nem na release) → N9.12 (estabilização no final do N9, registrada em 2026-11-10 com a estabilização do N9.5: cálculo de VRAM, árvore integrada e riscos identificados; `docs/N9-PLANO.md` seção 16); N10 não iniciado. Suíte sem janela `tools/dist/test_remaster.ps1` (exe de validação); unitários `bs_remaster_tests` (ctest `remaster`). Investigação: `BS_DESLIGAR_FUNCOES=<end>` (só validação) troca rotinas chamadas por ponteiro por nada. Validação nativa prioritária no **Bazzite** (`docs/N9-L-ROTEIRO-BAZZITE.md`; o roteiro Ubuntu fica como alternativa). Cada subetapa
  passa pelo C8 (`tools/dev/test_campanha.py --casos C8`, seção 14.2) e o N9.5–N9.8 não começa com o N7 aberto. Regras permanentes: um projeto e um núcleo C++ com **duas
  edições** (Original e Remastered), escolhidas pelo Recompiler por um perfil de edição separado das preferências; a
  **edição Original** continua fiel ao Dreamcast e validada contra as referências; na **Remastered a câmera Livre é
  obrigatória**; nada de fork, branch por edição ou volta da camada legada; arte do jogo (capa, texturas, áudio) nunca
  no repositório público, só local a partir dos arquivos do usuário (ex.: `icone-local/`).
- **Campanha completa (D-N8-4):** transferida em 2026-11-01 ao gate pós-N9 (`docs/N9-PLANO.md` seção 14): uma única gravação
  valida as duas edições. Continua obrigatória e **não aprovada**; o N8 não fecha 100% sem ela. O N9 preserva os contratos
  da seção 14.2 (controles, estados, saves, sincronização, áudio e vídeo).

## Build e testes

Developer PowerShell do VS (ou `vcvars64.bat`):

```
cmake --preset msvc-debug
cmake --build --preset msvc-debug
ctest --preset msvc-debug -R <nome>             # só os testes ligados à mudança (sem -R, todos: só quando ela afeta quase tudo)
$env:BS_DISC_IMAGE="ISO/Blue Stinger.cdi"; ctest --preset msvc-debug   # + teste com a imagem real
cmake --preset msvc-validacao; cmake --build --preset msvc-validacao    # N8.2: build de validacao (Release)
```

N8.2 (`docs/N8-2-SEPARACAO.md`): `msvc-release` e o Builder fazem o **produto**; `msvc-debug`, `msvc-validacao` e as
pastas `mods`/`watch` sao de **validacao** (`-DBS_VALIDACAO=ON`). So a validacao tem `BS_CICLOS_RUIDO`, `BS_HW_PROBE`
e `BS_CRI_DIAG`; o produto recusa essas variaveis (saida 2). Tempo estavel e instrumentacao das referencias nos dois.
N8.3 (`docs/N8-3-BOOT.md`): o produto atende as syscalls pelo servico nativo (`runtime/system/syscall_service`); o
modelo HLE (BIOS, GD-ROM, flash: `bs_runtime_hle`) so na validacao, com `--sistema hle` (implicito com `--arquivos
legado`, `--flash`, `BS_GDROM_TIMING`), e nas ferramentas. As suites com `--arquivos legado` usam `build\msvc-validacao`.
N8.4 (`docs/N8-4-PERIFERICOS.md`): barramento sem dispositivos (`runtime/system/maple_bus`); o modelo do Maple, `--controles
legado` e `--saves legado` so na validacao (presets `msvc-validacao`, `msvc-release-mods`, `msvc-release-watch`); as suites
do legado conferem o exe com `tools/dist/valida_exe.ps1`.
N8.5 (`docs/N8-5-FILMES.md`): `--video legado` (Sofdec) e o conversor YUV so na validacao; `test_assistido`, `test_ordem`
e `n5_e001` usam o exe de validacao; `test_gameplay` usa o filme nativo e o roteiro `passo_newgame_area1`.
N8.6 (`docs/N8-6-AUDIO.md`): area de som nativa (`runtime/system/sound_bus`); o modelo da AICA, `--audio legado`,
`BS_AUDIO=legado` e `BS_AICA_*` so na validacao (`bs_runtime_hle`); a bateria H do N6 roda no exe de validacao.
N8.7 (`docs/N8-7-GRAFICOS.md`): software e Vulkan sobre a mesma IR, com fog por tabela e volumes modificadores. Raster
pelo TA, texels da VRAM e YUV so na validacao; o produto recusa `BS_RENDER_IR` (saida 2). `BS_RENDER_SEM_FOG_VOLUMES=1`
desliga os dois efeitos, para comparar com as referencias do N8.0. `n87_amd.ps1` repete a prova da AMD. Os quadros novos
ficam em `analysis/n8/referencias_n87`.

Ferramentas:
- `bs-extract <img.cdi> game-data`: extrai e valida o hash. `bs-extract --runtime <img.cdi> <dir>`:
  dados de execução do jogo nativo (o jogo não lê o CDI), conferidos setor a setor.
- `bs-disasm game-data/1ST_READ.BIN 0x8C010000 <início> <n>`: disassembly.
- `bs-recomp config/bluestinger_us.toml [--analyze-only]`: análise + C++ em `generated/`.
- `tools/dev/compare_capstone.py`: decodificador vs. Capstone (venv opcional).
- `bs-builder --disc <img.cdi> --out <pasta> --kit . --sdl3 build/msvc-release/_deps/sdl3-src`:
  fluxo completo do Builder (CDI → BlueStinger.exe) a partir do repositório. Janelas sobre o mesmo núcleo:
  `BlueStinger-Recompiler.exe` (o instalador do N9.1: Win32 + Direct2D, no Linux SDL3 + FreeType; telas em
  `builder/instalador/gui`; `--auto --portatil --edicao --idioma <cod> --sem-filmes [--integrar [--steam]]` para testes (v0.9.7-1: a opção "Adicionar à Steam", desmarcada por padrão, `builder/instalador/steam`); `--captura <pasta>` e
  `--teclas <roteiro>` sem janela; desinstalador `BlueStinger-Desinstalar` no pacote; unitários `bs_instalador_tests`, ctest
  `instalador`; suíte `tools/dist/test_instalador.ps1 -Disc <cdi>`, com a integração desviada por `BS_INSTALADOR_TESTE_RAIZ`) e `BlueStinger-Developer.exe` (três áreas: exportar o projeto C++20 sem compilar, `--somente-exportar` no CLI; compilar projeto Release/Debug sem o CDI pela pasta dos recursos; inspecionar instalação ou projeto sem o CDI).
  Textos por chave em `builder/ui`; unitários `bs_ui_tests` (ctest `ui`).
- Edições (N9.0): `[edicao] perfil` no `instalacao.toml`, escrito só pelo instalador (`--edicao original|remastered` no
  `bs-builder` e no `BlueStinger-Recompiler`). O jogo não tem essa opção. Suíte `tools/dist/test_edicao.ps1`.
- `tools/dist/make_preview.ps1 -Disc <img.cdi>` (pelo próprio Builder), `make_builder.ps1`: distribuições
  em `dist/`; testes `test_preview.ps1`, `test_gameplay.ps1` (NEW GAME até a 1ª área),
  `test_builder.ps1 -Disc <img.cdi>`, `test_projeto.ps1 -Disc <img.cdi>` (projeto editável e mods).
- Regressão completa retomável: `powershell -File tools/dev/regressao.ps1` (builds, unitários, ctest
  com e sem disco, Builder, Preview e todas as suítes em sequência). Pode ser interrompida; rodar de
  novo continua da primeira etapa não aprovada (estado em `%LOCALAPPDATA%\BlueStingerRecomp\regressao`;
  cada etapa tem a sua chave: código, Python, roteiros e produtores refazem tudo; editar só o script de uma
  suíte refaz só ela; uma regressão por vez, `ativo.txt` com a etapa em andamento e batimento a cada 30 s, limite de tempo
  por etapa com rc=124, durações no fim; `python tools/dev/tempos.py` mostra as etapas mais caras). `-Listar`
  mostra o estado, `-Novo` descarta, `-Desde <etapa>` refaz. Teste sintético do executor: `tools/dev/test_regressao.ps1`.
  Política (mantenedor, 2026-10-20, substitui a de 2026-10-18): **nível 1** (desenvolvimento) build
  incremental, unitários e testes ligados à mudança; **nível 2** (fechamento de N5, N6, N7) testes
  completos do subsistema, integração dirigida e comparação com o legado ou o Flycast, sem a regressão
  integral; **nível 3** (marcos críticos) regressão integral obrigatória antes da remoção do legado no N8,
  depois dela (com referências independentes) e na revisão final do N10. Mudança transversal com testes
  dirigidos insuficientes pode exigir uma regressão ampla antes; resultados aprovados e válidos pela chave
  não se repetem. Nunca enfraquecer validação para aprovar.
- Controles (N3-1): `controles.toml` na pasta do usuário (criado na 1ª execução); diagnóstico
  `BS_CONTROLE_VIRTUAL=<roteiro>` (controle virtual do SDL3, janela) com `BS_PAD_LEITURAS`;
  `test_controles.ps1 [-Casos K13] [-RotasK13 r1,r2]`. N3: `--controles nativo|legado` (padrão
  nativo; legado = fallback temporário pelo Maple), `BS_PAD_FECHAMENTO=<arq>` (prova de que servidor/decodificador do SDK e o Maple não atendem o
  controle), `BS_PAD_NATIVO_MUTACAO` (negativos), suíte `test_pd_nativo.ps1 [-Casos P1,...]`. Não rodar suítes que leem
  `dist\BlueStinger-Preview\data` junto com o `make_preview` (a troca da instalação é recusada).
- Diagnóstico do jogo: `bluestinger --headless N --dump-every K --capture <dir>` com
  `BS_INPUT_SCRIPT=tools/dist/roteiros/newgame_area1.txt`.
- Saves (N4): `--saves nativo|legado` (padrão nativo; pasta Documentos\DC-Recomp\Blue Stinger\saves,
  `--saves-pasta`, `--saves-portatil`; no `--headless` sem pasta, cartão temporário vazio por processo),
  `--saves-importar/--saves-exportar <vms>` [`--saves-nome`]. Suíte `test_saves.ps1 [-VmuFlycast <vmu> -PosFlycast x,y,z]`.
  Diagnósticos (build com mods): `BS_SAVES_H1=1` (SAVE pelo título) e `BS_SAVES_H2=<passo>` (simula só o
  save point no gameplay). Oráculo: `flycast_oracle.py bu-trace` (`--forcar-save-point`, `--ler-fim`), `n4_vmu.py`.
- Filmes (N5): `--video nativo|legado` (padrão nativo desde o fim do N5; legado = fallback temporário; nativo = MP4 do Builder em
  `data\video` + `mods\video`, Media Foundation/XAudio2) e `--legendas <idioma>|nenhuma` (padrão en-US; `[legendas] idioma` no `instalacao.toml`). O Builder converte os SFD
  (`--sem-filmes` desliga e apaga). `bs-video-probe [--builder <BSDATA> <saida> | --converter <dir> <SFD>]`;
  primeiro filme no jogo: `tools/dev/n5_e001.ps1`; matriz dos 17 IDs: `tools/dev/n5_matriz.py`; oráculo
  `tools/dev/n5_oraculo.py`. Unitários `bs_video_tests` (ctest `video`). Mods: `docs/MODS-VIDEO.md`.
- Áudio (N6): `--audio nativo|legado` (os três provedores; **padrão nativo** desde a promoção condicional da fase H,
  `kAudioNativeDefault` em `app/main_sdl.cpp`; legado = fallback até o N8), `--audio-efeitos|-falas|-musica nativo|legado`
  valem sobre ela; `BS_AUDIO=nativo|legado` muda o padrão nas baterias. `--dublagem <idioma>` (mods\audio). Bateria da fase H (nível 2): `tools/dev/n6_h.ps1 -Exe <exe>
  [-Casos H1,...] [-BuildAsan <dir>] [-OraculoMusica <tsv>]`; dirigidos `n6_efeitos.ps1`, `n6_falas.ps1`; `bs-musica`.
- Modo espectador (janela): `BS_INPUT_SCRIPT=<roteiro>` sem `--headless` reproduz o roteiro na Preview
  SDL3 (só o roteiro controla; título com passo, sala e botões). Ex.: `$env:BS_RELOGIO_FIXO="1700000000";
  $env:BS_INPUT_SCRIPT="tools\dist\roteiros\passo_cgate.txt"; build\msvc-release\app\bluestinger.exe --data dist\BlueStinger-Preview\data`.
- Gameplay assistido (só desenvolvimento, `app/assist.h`): `python tools/dev/assistido.py iniciar <pasta>`
  e `... cmd <pasta> "pad UP" "passos 30" "quadro x"` (jogo pausado entre VBlanks, capturas PNG,
  RAM, sessão gravada como roteiro `indice passo`); `tools/dev/assistido_ir.py` navega até (x, z).
  Roteiros por passo de jogo valem igual nos dois modos de tempo: `tools/dist/test_assistido.ps1`
  compara `--tempo nativo` e `experimental` (quadros, leituras, áudio, estado por passo).
- Gravações de gameplay (só desenvolvimento): `python tools/dev/gravacoes.py` (interface Tk) ou `... gravar <nome>
  [--save <BLUESTIN.000> --load] [--de <sessão|roteiro> --ate <passo|cpN>]`, `... reproduzir <nome> [--janela]`,
  `... exportar <nome> <vms>`. O jogador joga na janela (teclado ou controle; F5 = checkpoint); `BS_GRAVAR=<arquivo>`
  grava a entrada por passo de jogo (roteiro `indice passo`, o mesmo do `BS_INPUT_SCRIPT` e do oráculo do Flycast) e a
  reprodução headless confere o estado por passo e os saves. Sessões em `%LOCALAPPDATA%\BlueStingerRecomp\gravacoes`.

## Revisão com Codex (revisor independente)

O Claude é o responsável pelo desenvolvimento. O **Codex CLI** atua só como
revisor independente, em modo somente leitura.

**Quando revisar:** ao concluir uma etapa relevante, como um módulo, uma função
complexa ou um sub-marco (decodificador, semântica, analisador, gerador,
subsistemas do runtime). **Não** revisar a cada pequena edição.

**Como:**
```
powershell -File tools/dev/codex_review.ps1 -Scope "<o que foi feito e onde focar>" [-Base <ref>]
```
- O script verifica se o Codex está instalado e autenticado, monta o prompt
  (`tools/dev/codex_review_prompt.md`) com o diff e roda
  `codex exec --sandbox read-only --ephemeral`. O sandbox impede o Codex de
  modificar arquivos.
- O Codex tem acesso de leitura ao repositório, a `game-data/1ST_READ.BIN`, ao
  `bs-disasm` compilado e aos relatórios em `analysis/`.
- O resultado vai para `reviews/codex-<data>.md` (ignorado pelo git).
- Foco: equivalência funcional com o SH-4, ponteiros, memória, estruturas,
  lógica, chamadas de função e particularidades do Dreamcast.

**Depois da revisão:**
1. Analisar cada achado criticamente. Corrigir só o que for tecnicamente
   comprovado.
2. Em divergência entre Claude e Codex, decidir por evidência: bytes e
   disassembly do binário original, manual SH-4, testes (criar um teste que
   reproduza o caso sempre que possível).
3. Rodar os testes de novo depois das correções.
4. Registrar no `STATUS.md` a revisão, os achados aceitos e os rejeitados (com
   motivo).
5. Seguir o desenvolvimento.

Se o Codex não estiver disponível ou autenticado, registrar isso e seguir sem
revisão. Não instalar ferramentas nem mudar configurações globais sem
autorização do mantenedor.
