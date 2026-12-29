# N9 — Blue Stinger Remastered: planejamento

> **Nova numeração (2026-11-22):** o escopo da 1.0 foi reduzido e o N9 foi renumerado. N9.4 e N9.9–N9.11 viraram N10.0–N10.3, e os mods (antigo N10) viraram N11. A equivalência está na seção 17; as seções anteriores a ela usam os números antigos.

**Situação: N9 autorizado e iniciado em 2026-11-02. O mantenedor considerou o fechamento técnico do N8 suficiente para abrir o N9; as ressalvas do N8 e a campanha completa (seção 14) continuam abertas. N9.0 com fechamento técnico confirmado pelo mantenedor (`docs/N9-0-EDICOES.md`). N9-L (`docs/N9-L-PLANO.md`) L0–L5 e a v0.8.0 Preview publicados, com a validação no Bazzite pelo mantenedor, que não bloqueia a remasterização (2026-11-04). N9.1 (instalador, `docs/N9-1-INSTALADOR.md`) com fechamento técnico aceito pelo mantenedor em 2026-11-04, com ressalvas (janela real do Windows e Bazzite pendentes com ele). N9.2 (interface da Remastered, `docs/N9-2-INTERFACE.md`) com fechamento técnico aceito pelo mantenedor em 2026-11-05, com as conferências visuais manuais (Windows e Bazzite) pendentes com ele. **N9.3 (saves de PC) cancelado em 2026-11-05 por decisão do mantenedor: o sistema de saves do jogo original fica como está (seção 15). Próximo: N9.5, widescreen e HUD; a remasterização gráfica (N9.5–N9.8) vem antes do N9.4 (seção 15).** Planejamento aprovado em
2026-10-23 e atualizado com as lições do N8 em 2026-10-28 (seção 13). Este documento registra o escopo, a arquitetura e os critérios. A ordem N0–N10 não muda (`docs/PLANO-PORT-NATIVO.md`, seções 4 e 4.2).

Fontes: o pedido do mantenedor de 2026-10-23 ("Planejamento oficial do N9: Remasterização"), a definição do N9 de
2026-10-22 (`docs/PLANO-PORT-NATIVO.md` seção 4) e os itens transferidos do N7 (`docs/N7-PLANO.md` seção 25.2: SSAO,
widescreen real, MSAA, filtragem, iluminação e sombras aprimoradas, presets).

---

## 1. Visão

O N9 transforma o Blue Stinger num **jogo moderno de PC**, e não só no original executado em 4K. O projeto continua
entregando, do mesmo código, uma **edição Original** fiel à experiência do Dreamcast.

| A Remastered oferece | Base que já existe (N0–N8) |
|---|---|
| Instalação moderna (instalador gráfico) | Builder/Recompiler (`builder/`, `docs/RECOMPILER-UI.md`), `instalacao.toml`, modo portátil |
| Interface integrada ao jogo (menu inicial, pausa, configurações) | menu interno do N7c (`app/settings_menu.*`, `app/menu_overlay.*`), tradução pela língua das legendas |
| Câmera livre obrigatória | câmera livre do N7c (`transitional/free_camera.*`, vista em `0x8C24D680`), movimento relativo à câmera |
| Controles modernos | N3: SDL3 Gamepad, XInput, `controles.toml`, perfis por GUID |
| Saves sem a interface de VMU | N4: saves nativos (`--saves nativo`, Documentos\DC-Recomp\Blue Stinger\saves, importar/exportar `.vms`) |
| Legendas ativadas por padrão | legendas sincronizadas pela voz audível (N7, pacotes locais en-US 0.3.0 e pt-BR 0.2.0) |
| Gráficos e iluminação modernizados; widescreen; texturas HD; água | N7: Vulkan, resolução interna, cadeia de pós-processamento, contrato de texturas HD por conteúdo, shaders |
| Cinemáticas e áudio remasterizáveis | N5 (MP4 do Builder, `mods\video`) e N6 (FLAC/OGG, dublagens, músicas por ID) |
| Acessibilidade e configurações completas | opções de legendas (tamanho, contorno, fundo), volumes por barramento, sensibilidade da câmera |
| Otimização e estabilidade | N2 (tempo lógico), N7 (diagnósticos `BS_VK_LENTOS`, recuperação do dispositivo), N8 (sem legado) |

### 1.1 Objetivos

1. Duas edições instaláveis do **mesmo núcleo C++**: **Blue Stinger Original** e **Blue Stinger Remastered**.
2. Uma experiência de PC completa na Remastered: instalador, menus, saves, controles, câmera, gráficos, áudio e
   acessibilidade.
3. A Original preservada e validada contra as referências que já existem (estado por passo, quadros do modo fiel,
   oráculo do Flycast).
4. Recursos audiovisuais substituíveis sem recompilar o executável, sempre que possível.

### 1.2 Fora de escopo do N9

- **Ferramentas de modificação e APIs de extensão** (editores, carregador geral de pacotes, SDK de mods, elevação dos
  sistemas do jogo para C++ editável): ficam no **N10**.
- Mudar o conteúdo do jogo: história, falas, regras de combate, física, IA, dificuldade e quebra-cabeças.
- Reintroduzir a camada legada removida no N8 (CPU SH-4 interpretada, periféricos simulados, BIOS HLE).
- Distribuir recursos comerciais (CDI, BIOS, arte, áudio, vídeo, texto do jogo) no repositório público ou num pacote
  público sem autorização.
- Multijogador, conteúdo novo de história e serviços online.

---

## 2. Arquitetura: um projeto, duas edições

### 2.1 Princípios (critérios formais)

1. **Original e Remastered compartilham o mesmo núcleo C++**: gameplay, temporização, áudio, saves, controles e
   Vulkan. Nada de projeto separado, recompilação do zero, fork permanente ou branch por edição.
2. **O Recompiler escolhe o perfil de instalação** (a edição) e o grava na instalação.
3. **O perfil Remastered impõe a câmera livre**; as outras preferências continuam configuráveis.
4. **O núcleo de gameplay não conhece detalhes de apresentação** que podem viver em módulos separados (menus,
   HUD moderno, efeitos, gerenciador de saves). Ele expõe eventos e estados; a apresentação os consome.
5. **Recursos audiovisuais são substituíveis sem recompilar** o executável sempre que possível (filmes, músicas,
   dublagens, texturas, shaders, legendas).
6. As ferramentas avançadas de modificação e as APIs de extensão ficam no **N10**.
7. **Nenhuma camada legada removida no N8 volta.**
8. **Saves e configurações sobrevivem às atualizações** (as do jogador nunca são sobrescritas).
9. **Validação separada** para Original e Remastered.
10. **Nenhum arquivo comercial protegido no repositório público** sem autorização.

### 2.2 Camadas

```
            +---------------------------------------------------------------+
 Instalador | N9.1: telas, idioma, edição, CDI, componentes, pasta, progresso |
 (Builder)  | (mecanismo: bs-builder / builder_core, sem mudar o contrato)   |
            +-------------------------------+-------------------------------+
                                            | instalacao.toml [edicao]
            +-------------------------------v-------------------------------+
 Perfil de  | EditionProfile (imutável na execução): original | remastered    |
 edição     | políticas: câmera, legendas padrão, menus, saves, gráficos padrão|
            +-------------------------------+-------------------------------+
                                            | políticas, padrões
            +-------------------------------v-------------------------------+
 Preferên-  | Preferences (graficos/audio/legendas/controles.toml), por jogador |
 cias       | clamp_to(perfil): o perfil limita, as preferências escolhem      |
            +-------------------------------+-------------------------------+
                                            |
 Apresenta- | UI nativa (menu inicial, pausa, configurações, saves, HUD),     |
 ção        | pós-processamento, iluminação, água, texturas HD, widescreen    |
            +-------------------------------+-------------------------------+
                                            | eventos e estados (somente leitura)
 Núcleo     | código gerado + native/ (arquivos, tempo, controles, saves,     |
            | áudio, vídeo, Vulkan) — o MESMO nas duas edições                |
            +---------------------------------------------------------------+
```

- **`EditionProfile`** (planejado; nome provisório, em `native/platform`): carregado uma vez, de
  `instalacao.toml` (`[edicao] perfil = "original" | "remastered"`). Não é uma preferência: o jogador não o troca pelo
  menu, os saves não o carregam e uma atualização não o muda sem o instalador.
- **Preferências** continuam por jogador (os arquivos de hoje). O perfil define os **padrões** da primeira execução e
  as **restrições** (`clamp_to` com o perfil, como hoje com as capacidades do renderizador). Exemplo: na Remastered,
  `camera.mode = Original` num `controles.toml` antigo é ignorado (e registrado no log), sem apagar o arquivo.
- **Perfil ≠ preset gráfico.** O preset gráfico (Original, Remastered padrão, qualidade) é uma preferência dentro do
  perfil; trocar o preset não muda a edição. A apresentação visual Original pode ser escolhida na Remastered quando for
  compatível, sem desligar os recursos obrigatórios da edição (câmera livre e menus modernos).
- **Detalhes de edição no núcleo**: só onde o comportamento do jogo depende da política (por exemplo, a instalação dos
  slots da câmera livre). Cada ponto desses é registrado na documentação e tem teste nas duas edições.

### 2.3 Instalação e dados

- O Builder já gera o executável a partir do CDI do usuário. Com o N9, ele recebe a edição escolhida e a grava em
  `instalacao.toml`. A mesma pasta não tem as duas edições ao mesmo tempo; duas instalações lado a lado são permitidas.
- **Arquivos do jogo** (pasta de instalação: executável, `data\`, `mods\`) ficam separados dos **dados pessoais**
  (saves, preferências, capturas, log), que vão para a pasta do usuário (hoje Documentos\DC-Recomp\Blue Stinger e a
  pasta das preferências; o modo portátil continua existindo).
- Atualização: o instalador detecta a instalação, preserva os dados pessoais, troca só os arquivos do jogo e confere os
  hashes.

---

## 3. Regras obrigatórias da edição Remastered

### 3.1 Câmera

- Câmera livre **ligada permanentemente**; nenhuma opção para desligá-la nem para escolher a Original.
- Analógico direito controla a câmera; o esquerdo acompanha a orientação horizontal da vista (movimento relativo à
  câmera, como no N7c).
- A direção é preservada nas transições entre cenários, no combate, no LOAD e nos cortes automáticos (o defeito de
  transição corrigido no N7 é pré-requisito, com teste de regressão).
- Configuráveis: sensibilidade, inversão de eixos, zona morta, suavização e recentralização.
- Saves antigos não alteram a política da câmera.
- As rotinas originais da câmera continuam no núcleo para os eventos roteirizados e para a edição Original.

### 3.2 Legendas e idioma

- Ativadas por padrão; idioma inicial **Português (Brasil)**; English e Desativadas disponíveis.
- A interface acompanha o idioma das legendas; desativadas mantêm o último idioma (regra já implementada no menu do
  N7c em 2026-10-23).
- Sincronização com o áudio real e separação das falas preservadas; valem também nos filmes.
- Identificação de personagem só com metadados confiáveis (nenhum pacote os tem hoje).
- Atualizações não sobrescrevem as preferências do jogador.

### 3.3 Gráficos

- O preset gráfico Remastered é o padrão da edição; cada efeito e cada nível de qualidade continuam ajustáveis.
- O perfil de edição não se confunde com um preset gráfico (2.2).
- A apresentação Original continua disponível quando for tecnicamente compatível.

---

## 4. Matriz Original × Remastered

| Aspecto | Original | Remastered |
|---|---|---|
| Núcleo (gameplay, tempo, áudio, saves, controles, Vulkan) | o mesmo | o mesmo |
| Câmera | Original ou Livre (escolha do jogador) | Livre, obrigatória |
| Movimento | do console ou relativo à câmera (na Livre) | relativo à câmera |
| Legendas | opcionais (padrão: idioma automático dos pacotes) | ligadas, pt-BR inicial |
| Interface | menu do jogo original + menu interno de configurações | menu inicial, pausa e configurações nativos |
| Saves | tela original (slots/VMU), cartão nativo do N4 | o sistema original: pontos de save e o painel do jogo (com a VMU) para salvar; no título, o LOAD escolhe o save na lista de perfis do N9.2, sem VMU. N9.3 cancelado (seção 15) |
| Gráficos padrão | fiel (modo Original Dreamcast) | preset Remastered (ajustável) |
| Proporção | 4:3 | 16:9 verdadeiro (21:9 avaliado); 4:3 opcional |
| Texturas | originais (HD opcional se instalado) | HD quando o pacote existe |
| Iluminação, água, reflexos | originais | modernizados (ajustáveis) |
| Filmes e áudio | originais (mods opcionais) | remasterizados quando existirem; originais como recuo |
| Acessibilidade | opções do menu interno | conjunto completo (N9.9) |
| Validação | referências do port (estado por passo, quadros fiéis, Flycast) | campanha completa + matriz própria (seção 9) |

---

## 5. Subetapas

Cada subetapa tem requisitos, dependências, critérios de aceitação e prioridade (**E** = essencial, **R** =
recomendada, **O** = opcional) com complexidade (**P**, **M**, **G**, **GG**).

### N9.0 — Definição arquitetural e perfis de edição (E, M)

- `EditionProfile` em `instalacao.toml`, lido uma vez; padrões e restrições aplicados às preferências.
- Pontos do núcleo que dependem da edição listados e testados.
- Os testes de hoje rodam na Original sem diferença; a Remastered tem a sua bateria.
- **Aceitação:** as duas edições do mesmo executável; Original idêntica ao executável anterior no estado por passo
  das sessões gravadas e nos quadros do modo fiel; preferência que viola o perfil é ignorada e registrada; o perfil não
  muda pelo menu, por save ou por atualização sem o instalador.

### N9.1 — Instalador moderno e identidade visual (E, GG)

- Interface nova sobre o Builder atual (o mecanismo não muda): identidade visual própria, logotipo e ícones em várias
  resoluções, imagens de apresentação, tipografia e animações discretas, pt-BR e en-US, mouse e teclado, DPI alto.
- Telas: (1) boas-vindas; (2) escolha da edição, com imagem e descrição; (3) seleção e validação do CDI do usuário;
  (4) componentes opcionais e idiomas (legendas, dublagens, pacotes HD locais); (5) pasta; (6) progresso real de
  extração, preparação e instalação; (7) conclusão, atalhos e "Jogar agora".
- Também: detecção de instalações, atualização sem perder dados pessoais, verificação de arquivos, desinstalador,
  erros compreensíveis, log técnico opcional, cancelamento seguro e recuperação de falha (a troca segura de pastas que o
  Builder já faz), separação entre arquivos do jogo e dados pessoais.
- Arte: origem e direitos documentados para cada imagem; nada do jogo no instalador público (arte do jogo só a partir
  do disco ou dos arquivos do próprio usuário, como o ícone local de 2026-10-23).
- **Aceitação:** instalação limpa, atualização e desinstalação nas duas edições, com os dados pessoais intactos (hash
  dos saves e das preferências antes e depois); cancelamento em cada fase deixa a instalação anterior utilizável;
  progresso monotônico com as fases reais; 100 %/125 %/150 %/200 % de escala sem cortes; navegação completa só pelo
  teclado; textos em pt-BR e en-US sem chave faltando (o teste de catálogo que o Recompiler já tem).
- **Situação (2026-11-04):** implementado; provas em `STATUS.md` (N9.1). Faltam a conferência visual da janela real do
  Windows e o Linux no Bazzite, os dois pelo mantenedor.

### N9.2 — Interface moderna do jogo (E, G)

- Uma interface nativa compartilhada: menu inicial (Novo jogo, Continuar, Carregar, Configurações, Extras, Sair),
  pausa (Continuar, Salvar quando permitido, Carregar, Configurações, Menu principal, Sair) e configurações (vídeo e
  gráficos, áudio, controles, câmera conforme a edição, legendas e idioma, acessibilidade).
- As configurações são a mesma implementação e a mesma persistência no menu inicial e na pausa (evolução do
  `SettingsMenu`).
- Mouse, teclado e gamepad; foco visível; indicador de submenu; tradução completa; confirmação de resolução; retomada
  correta depois de qualquer mudança (regressão `tools/dev/n7_menu_pausa.py`).
- Ações com perda de progresso pedem confirmação.
- "Continuar" carrega o save válido mais recente, com tratamento de erro.
- A interface original do Dreamcast é substituída na Remastered só onde há equivalente nativo, sem quebrar a lógica do
  jogo (as telas originais continuam no núcleo e na Original).
- **Aceitação:** cada item dos três menus nas duas línguas, por mouse, teclado e gamepad; nenhuma mudança deixa o jogo
  pausado; a interface original não aparece na Remastered nos caminhos substituídos (roteiros de gameplay); a Original
  sem mudança.
- **Situação (2026-11-04):** implementado (`docs/N9-2-INTERFACE.md`, `docs/N9-2-PONTOS-DE-ENTRADA.md`); provas no
  `STATUS.md`. Decisões do mantenedor: pontos de entrada nativos, perfis sem VMU, FreeType + Noto nos dois sistemas, título
  original animado com o menu antigo trocado. "Salvar" na pausa fica desativado ("nos pontos de gravação do jogo"): o
  jogo salva só nos pontos de save, como o original (N9.3 cancelado, seção 15).

### N9.3 antigo — Saves nativos de PC — **CANCELADO** (2026-11-05; o número N9.3 passou para o widescreen, seção 17)

Cancelado por decisão do mantenedor em 2026-11-05, para preservar a fidelidade ao jogo original: nada de autosave,
salvamento livre, checkpoints automáticos nem gerenciador de saves. Os pontos de save, as restrições e o fluxo de
SAVE e LOAD do jogo ficam como estão, nas duas edições. Nenhuma etapa depende do N9.3 (seção 15). A pesquisa feita
antes do cancelamento, sem implementação, fica como referência técnica em `docs/N9-3-SAVES.md`. O escopo de antes,
só como histórico:

> - Na Remastered não aparecem os slots 1 e 2 nem os cartões VMU: o jogador escolhe o save numa lista (arquivo, data e
>   hora, tempo de jogo, local quando disponível, prévia quando viável, nome).
> - Criar, carregar, excluir e organizar; "Continuar" pelo mais recente válido; autosave opcional só em pontos
>   comprovadamente seguros; backups e recuperação de corrupção.
> - Dados na pasta do usuário, separados do executável.
> - Saves antigos lidos e migrados com backup, sem modificar os originais automaticamente.
> - A lógica de VMU do jogo continua no núcleo por um adaptador interno até existir uma camada nativa comprovadamente
>   compatível (o cartão nativo do N4 já é esse adaptador). A interface de VMU some só para o jogador da Remastered.
> - Quantidade de saves: só depois de medir os limites reais da lógica de salvamento do jogo (o que o jogo grava, o
>   tamanho, os blocos, o que ele assume de um slot).
> - **Aceitação:** save e LOAD de gameplay real (inclusive num save point) nas duas edições; saves da Original carregam
>   na Remastered e vice-versa onde o formato permitir; corrupção simulada recuperada do backup; nenhum save original
>   alterado pela migração (hash); o oráculo do Flycast continua aceitando os `.vms` exportados.

### N10.0 (antigo N9.4) — Controles e experiência de PC (E, M) — movido para depois da 1.0 (seção 17)

- Remapeamento por ação no menu; teclado, mouse, Xbox e PlayStation, com ícones pelo dispositivo; sensibilidade e
  zonas mortas; inversão; vários monitores; janela, tela cheia e sem bordas; cursor e foco
  corretos (regra de 2026-10-23, `app/cursor_policy.h`); escala da interface em 1080p, 1440p, 4K e ultrawide.
- Conforto não muda velocidade, física nem combate.
- **Vibração fora do escopo (D4, aprovada pelo mantenedor em 2026-11-15):** o `pdVib` está ligado ao executável, mas sem
  chamadores, e nenhuma rota medida pede vibração. A Original não muda. A Remastered pode ganhar a vibração no futuro só com
  uma prova de que o jogo a pede ou com uma nova autorização. Evidência e etapas em `docs/N9-4-A-N9-12-PLANEJAMENTO.md`.
- **Aceitação:** cada ação remapeável e persistida; troca de dispositivo troca os ícones na hora; estado por passo
  igual ao do mapa padrão com o mesmo roteiro lógico; testes em 1 e 2 monitores.

### N9.3 (antigo N9.5) — Widescreen verdadeiro e HUD (E, G)

- 16:9 verdadeiro (21:9 avaliado), sem esticar o 4:3: projeção do SDK (`njSetScreen` ou equivalente) e campo de visão,
  enquadramento da câmera, HUD independente da resolução, legendas e menus em áreas seguras.
- Geometria fora do enquadramento original verificada (paredes faltando, objetos que somem, culling); cenas
  roteirizadas e filmes com tratamento próprio (pilares ou recorte); alternância Original/widescreen.
- Pré-requisitos do N7 (seção 25.2): marca cena/HUD por desenho na IR.
- **Aceitação:** rotas de gameplay e cenas sem buracos visíveis nas bordas (capturas comparadas por área nova), HUD na
  posição certa em 16:9 e 21:9, filmes na proporção original.
- **Situação (2026-11-05):** auditoria e plano em `docs/N9-5-AUDITORIA.md`: a estrutura de tela do Ninja em `0x8C24CCB4`,
  os bloqueadores B1–B6, as fases 0–5 e os critérios. A implementação espera a aprovação do mantenedor.
- **Fase 0 (2026-11-05, autorizada só ela):** a projeção hor+ foi provada no build de validação (seção 11 da auditoria). O
  `njSetScreen` `8C1741D4` usa a cópia `8C2D9C70`; o estado ficou igual nas duas rotas; o pan do som foi corrigido pela
  projeção 4:3; as faíscas do cais seguem em investigação. A fase 1 espera aprovação.
- **Fase 1 (autorizada em 2026-11-05, provas refeitas e fechada tecnicamente em 2026-11-08):** o hor+ por translação da IR
  no Vulkan (escolha do mantenedor): o jogo continua projetando em 4:3, e o Vulkan desenha a mesma IR deslocada num alvo de
  854 colunas. Só na Remastered com o Vulkan; a Original e o software ficam em 4:3. Estado por passo e som idênticos ao
  4:3; a causa das faíscas do cais foi achada (seção 12 da auditoria). O HUD fica centrado no 4:3 virtual até as fases 2
  e 3, e a opção no menu fica para a fase 5. A validação visual na janela real fica com o mantenedor. **Aprovada em
  2026-11-08** (N8.7 10/10, `test_edicao` 11/0, J1–J5; C8 bloqueado por dados) e publicada como `v0.9.5-1`. A fase 2
  (cena 3D × HUD 2D, só metadados e diagnóstico) foi autorizada; as fases 3 a 5 esperam autorização.
- **Fase 2 (2026-11-08, publicada como `v0.9.5-2`):** a marca cena 3D × HUD 2D pela proveniência dos desenhos, só no build de
  validação (seção 13 da auditoria). Contra o oráculo da fase 0, nas seis cenas: 0 desenhos marcados errado, 1111 ambíguos
  (o caminho do DMA com 1/w constante). O produto e a Original não mudam (pré-processador igual; N8.7 10/10). A fase 3 espera
  autorização e a decisão sobre o DMA.
- **Fase 3 (autorizada em 2026-11-08, em duas partes): Parte A (2026-11-09, commit local)** — o caminho do DMA identificado
  pelo escritor do buffer (só validação); tabela medida (entrada na biblioteca, rotina do jogo) → classe e papel do HUD; em
  16 cenas, 0 desenhos errados, 0 desconhecidos e 0 ambíguos (seção 14 da auditoria). Arma, munição, mira de combate e GAME
  OVER sem identificação (nenhuma rota os mostra). A Parte B (reposicionamento) espera a decisão do mantenedor sobre a
  marca leve no produto.
- **Fase 3, Parte B (2026-11-09, commit local):** marca leve A1 (escolha do mantenedor): o gerador marca só cinco pontos de
  chamada medidos; na Remastered 16:9, a moldura do alvo, o nome e a barra de vida ficam na borda esquerda; mensagens, menus
  e cena como na fase 1. Original × N8.7 10/0, H1–H5, R1–R4, J1–J5 sem falhas; o H3 ajustado por decisão do mantenedor
  (seção 14.9 da auditoria). Arma, munição, mira de combate e GAME OVER sem identificação. Publicada como `v0.9.5-3`.
- **Fase 4 (autorizada em 2026-11-09, commit local):** as bordas. O levantamento de cinco salas achou o vazio fora da sala
  só no fim do corredor RCG02; o mantenedor escolheu o pilar dinâmico: na Remastered 16:9, a faixa sem geometria (≥ 80 %
  da grade, por 10 renders) mostra o fundo, com o HUD por cima. Estado do jogo e Original intactos (H1–H6, N8.7 10/0,
  R1–R4, J1–J5; seção 15 da auditoria). O resto do jogo não foi medido (C8 bloqueado).
- **Fase 5 (autorizada em 2026-11-09, commits locais por subfase; seção 16 da auditoria):** 5A o menu e o `graficos.toml`;
  5B as transições de proporção e o limite da resolução interna; 5C a telemetria opt-in do produto (`BS_TELEMETRIA`,
  `docs/TELEMETRIA.md`) e a matriz de desempenho na NVIDIA e na AMD integrada (a AMD não sustenta 1080 na janela); 5D o
  21:9 avaliado e não habilitado (as bandas ficam 20–80 % vazias nas salas medidas). Bateria final de 2026-11-10 sem
  falhas (seção 16.5 da auditoria). A visualização na janela real fica com o mantenedor; C8 continua bloqueado.

### N9.4 (antigo N9.6) — Iluminação, sombras e materiais (R, GG)

- Um pipeline integrado à geometria 3D, não só filtros de imagem: investigar profundidade e normais disponíveis,
  transformações e câmera, materiais e luzes originais; luzes dinâmicas, sombras em tempo real, emissivos, metal,
  vidro, plástico e superfícies molhadas; SSAO só com dados confiáveis (profundidade guardada depois do render pass,
  N7 25.2); compatível com os efeitos do N7.
- Provas técnicas antes de escolher os algoritmos.
- **Aceitação:** prova de cada técnica numa sala de referência com custo medido; nenhuma mudança no estado por passo;
  o preset Original continua idêntico ao modo fiel.
- **Fase 0 (autorizada em 2026-11-10, só investigação; `docs/N9-6-AUDITORIA.md`):** a posição na câmera volta exata da IR
  pela projeção do Ninja (ângulos de 88–92° entre chão, paredes e teto no corredor); a profundidade dos opacos já fica
  guardada no passe A; a geometria é pobre e o detalhe está nas texturas; a luz original é por vértice na CPU (modelos
  chunk com normal, `8C17EC50`, direcionais e pontuais) e não se separa do material pela IR. Escolhas do mantenedor:
  D6-1 C (a IR primeiro), D6-2 i (a luz original fica e as novas somam), D6-4 a + b (volumes suaves e sombras de contato).
- **Fase 1 (2026-11-10, commit local; auditoria seção 7):** oclusão ambiente de tela só na Remastered com o Vulkan,
  desligada por padrão em todos os presets; qualidades alta (o alvo inteiro), média (meia resolução, o padrão quando
  ligada) e baixa; custo medido na RTX 5080 e na AMD integrada (inviável ali em 1080). Decisões de 2026-11-10: a marca de
  cena pela proveniência (rotinas comprovadas, sem instrumentação pesada, partículas/HUD/ambíguos preservados) fica na
  fase 2; os modelos 3D dos menus não recebem AO.
- **Fase 2a (2026-11-10, commit local; auditoria seção 8):** a marca de cena medida antes de implementar: nenhum desenho
  opaco de cena com 1/w constante nas 22 cenas; a falta de AO vem das translúcidas por cima. Decisão do mantenedor: a
  marca não entra no produto, alarme só de validação `tools/dev/n96_cena.py`; as translúcidas vão para a 2b (catálogo).
- **Fase 2b (2026-11-11, commit local; auditoria seção 9):** o catálogo de materiais por `TextureId`
  (`native/render/material_catalog`, um só para o N9.6, o N9.7 e o N9.8) e o primeiro material, o AO sob as translúcidas
  que são decalques (a até 1 % de 1/w do opaco); entrou os racks do quarto, o piso de grade ficou de fora (um fosso).
- **Testes no final (mantenedor, 2026-11-11):** as fases 3–5 levam só o nível 1; a bateria roda uma vez no fim, pela
  lista `docs/N9-6-TESTES-FINAIS.md`, atualizada a cada fase.
- **Fase 3 (2026-11-11, commit local, só nível 1; auditoria seção 10):** a luz das fontes do catálogo (as faixas do
  teto, as placas acesas, a faixa do quarto) somada à cena 3D por um passe de luzes pontuais; `[imagem] iluminacao`.
- **Fase 4 (2026-11-11, commit local, só nível 1; auditoria seção 11):** os volumes originais com a borda suave e as
  sombras de contato da luz das fontes; `[imagem] sombras = "aprimoradas"`.
- **Fase 5 (2026-11-11, commit local, só nível 1; auditoria seção 12):** as entradas do menu (Sombras, Iluminação
  aprimorada, SSAO e a qualidade) e a matriz com os sufixos; a bateria final pela lista dos testes finais.
- **Fechamento técnico (2026-11-11, aprovado pelo mantenedor no `c81e274`):** a bateria final sem falhas (auditoria seção
  13); o visual na janela continua com o mantenedor; o `boot_trace` sem aprovação (sem os snapshots do Flycast).
- **Os presets (mantenedor, 2026-11-11; auditoria seção 14):** as sombras originais também no Alto. SSAO e luz das fontes
  desligados nos três. As sombras aprimoradas, a luz e o SSAO ficam na escolha manual (menu e `graficos.toml`, só na
  Remastered com o Vulkan). Na AMD integrada em 1080, as sombras aprimoradas dobram o custo da GPU.

### N9.5 (antigo N9.7) — Água e reflexos (R, G)

- Ondulação, reflexos em superfícies molhadas, SSR quando viável, alternativa para o que está fora da tela,
  transparência e refração quando apropriadas, qualidade ajustável.
- Só nas superfícies identificadas (material, textura ou malha), nunca reflexo genérico na cena inteira.
- **Aceitação:** lista das superfícies de água e molhadas por área, com a identificação usada; nenhuma superfície
  errada nas rotas de referência; custo dentro do orçamento de quadro do perfil.
- **Situação (2026-11-08): não iniciado oficialmente.** Existe um **protótipo** feito pelo Codex em 2026-11-08 (o mar do
  cais RCG00, uma textura por `TextureId`, ondas de UV, normais, reflexo e refração em espaço de tela). Ele fica **fora dos
  commits**, preservado na árvore de trabalho para avaliação no N9.7, na ordem oficial (depois do N9.6). Avaliação e
  compatibilidade com o N9.5 na seção 12.9 de `docs/N9-5-AUDITORIA.md`.
- **N9.7 autorizado em 2026-11-11** (D7-1 a água original por padrão, D7-2 o catálogo de materiais, D7-3 o shader próprio).
  A0–A7 em commits locais na branch `n9-7` e integrados ao master em 2026-11-11 (`9bd13ac`; `docs/N9-7-AGUA.md`): o mar do cais com os oito quadros da animação, a variante
  `-DWATER`, a imagem da cena sob demanda, `[imagem] agua`, o menu e `--agua`. Bateria final sem falhas, exceto Q4/Q5 do
  `n96_presets` (uma perda do dispositivo antiga na janela com o Alto, também no binário do N9.6); o visual e a integração no
  master com o mantenedor.
- **Preparação (2026-11-11, só análise):** `docs/N9-7-PLANO.md`, com o protótipo analisado (catálogo, descritores, shaders,
  imagens sob demanda, VRAM, widescreen, SSAO, Original), o plano incremental A0–A7 com os gates e as decisões pendentes (os
  padrões da água, a unificação no catálogo, a variante do shader). A implementação oficial espera a autorização.

### N9.6 (antigo N9.8) — Texturas HD, antialiasing e pós-processamento (E para texturas e AA; R para o resto; G)

- Substituição de texturas sem alterar os dados originais: identificação estável por conteúdo (contrato do N7),
  manifestos, pacotes HD opcionais, cache, mipmaps, anisotrópica, UVs e transparência preservados.
- Antialiasing: avaliar MSAA (alvo multiamostrado e resolve, N7 25.2), SMAA, FXAA e TAA pela viabilidade.
- Refinar bloom, tonemapping e nitidez existentes, sem prejudicar a legibilidade do HUD, dos menus e das legendas.
- **Aceitação:** pacote HD de teste carregado, com recuo ao original por textura ausente; uso de VRAM medido por área;
  AA escolhido com comparação de custo e qualidade documentada; HUD e legendas fora dos filtros.

### N10.1 (antigo N9.9) — Cinemáticas, áudio e acessibilidade (E para acessibilidade; R para os recursos; M) — movido para depois da 1.0 (seção 17)

- Filmes substituíveis (upscale) com a mesma duração, proporção, eventos e sincronia de áudio e legendas (contrato do
  N5).
- Músicas e dublagens substituíveis com eventos e sincronia preservados (contrato do N6); volumes separados.
- Acessibilidade: tamanho, contorno, fundo e contraste das legendas; escala do HUD; redução de flashes e efeitos
  intensos; controles e sensibilidade; identificação de falantes só quando comprovada; legibilidade e navegação.
- Tudo respeita o idioma e a edição instalados.
- **Aceitação:** os 17 filmes com a mesma duração e eventos com pacote de teste; música e fala substituídas sem mudar o
  estado por passo; cada opção de acessibilidade persistida e aplicada nos menus, no HUD e nas legendas.

### N10.2 (antigo N9.10) — Refinamentos e recursos de PC (O/R, ver tabela 8) — movido para depois da 1.0 (seção 17)

Inventário moderno, mapa das áreas visitadas, diário opcional de objetivos, tempo de jogo, estatísticas, capturas,
modo foto, conquistas locais, perfis de jogador, detecção de atualização e erros melhores. Inventário, mapa e
objetivos preservam a descoberta e as regras do jogo, sem revelar conteúdo antes da hora.

### N10.3 (antigo N9.11) — Desempenho, compatibilidade e qualidade (E, G) — movido para depois da 1.0 (seção 17)

- Perfis de qualidade; VRAM e recursos Vulkan otimizados; menos esperas entre CPU e GPU; frame time e memória
  monitorados; NVIDIA, AMD e Intel; recuperação segura de falha do dispositivo; 1080p, 1440p e 4K; saves antigos;
  campanha completa, câmera livre, combate, transições, menus, filmes e áudio; determinismo onde exigido; Original
  comparada com as referências validadas.
- Nunca sacrificar a correção do gameplay por ganho gráfico.
- Inclui o diagnóstico do desempenho no Linux relatado pelo mantenedor em 2026-11-08 (P-L1, `docs/N9-L-PLANO.md` seção
  6.5), junto com a L6 do N9-L. Sem números medidos ainda; nada otimizado antes do diagnóstico.
- **Aceitação:** matriz de GPUs com os três fabricantes, em três resoluções, sem falha nem perda do dispositivo nas
  rotas; percentil 99 do tempo de quadro dentro do orçamento do perfil; 0 faltas de áudio no H9 em cada perfil; campanha
  completa nas duas edições, com **uma única gravação** (gate pós-N9, seção 14).

### N9.7 (antigo N9.12) — Estabilização (E, M) — registrada em 2026-11-10

Etapa no final do N9, depois do N9.11 e antes do gate de campanha (seção 14), para tratar a instabilidade acumulada
pelas subetapas (decisão do mantenedor, 2026-11-10). Não começa sem autorização. Inclui:
- **Estabilização do N9.5:** "estabilização do N9.5 para corrigir o cálculo de VRAM, testar a árvore integrada e conferir os
  riscos identificados." Itens conhecidos: a constante de 96 B por pixel do limite da resolução interna (`vk_device.cpp`;
  medido ~268 B/px no 4:3 e 1,53× no 16:9, auditoria 16.3); a árvore principal com o protótipo de água e a fase 5 juntos,
  que não foi compilada; a AMD integrada sem sustentar 1080 na janela; arma, munição, mira e GAME OVER sem identificação
  no HUD; o 21:9 não habilitado (auditoria 16.4); o Linux sem pacote nem bateria do N9.5.
- **Do N9.6 fase 1** (`docs/N9-6-AUDITORIA.md` 7.6): o AO inviável na AMD integrada em 1080; a cobertura da cena (paredes
  de frente para a câmera, translúcidas; 56 % no quarto do VBlank 4640); a distância de projeção fixa em 500; a
  estimativa de VRAM agora 96 + 4 B/px; os artefatos da qualidade baixa.
- **Do N9.6 fases 3–5 e da bateria final** (`docs/N9-6-AUDITORIA.md` 13.5): a estimativa de VRAM sem a máscara das sombras (4
  B/px) nem a imagem do AO das translúcidas (o AO medido em ~8 B/px); as sombras aprimoradas na AMD integrada em 1080 (26,0 →
  53,5 ms de GPU); o espaço de tela da sombra de contato; a penumbra de volumes pequenos; o `boot_trace` sem os snapshots do
  Flycast.
- **Do N9.7 (`docs/N9-7-AGUA.md` seções 5–7, 10 e 11):** **resolvidos na estabilização de 2026-11-12:** a perda do
  dispositivo na janela perto do render 680 (o cache de conjuntos da apresentação não era descartado quando o pós recriava as
  imagens; correção `ab28c5a`, 0 perdas em 30 execuções com pós contra 11 em 30 antes) e a compilação da árvore principal (o
  `};` do `known_versions.h` particular, fora dos commits). **Abertos:** a translúcida por ordem × software numa cena
  sintética (antiga); a estimativa de VRAM agora 96 + 4 + 4 B/px; a proposta do controle virtual (uma mudança de estado por
  botão a cada ciclo, seção 11.3), à espera de decisão.
- O mesmo para os riscos que as subetapas seguintes registrarem.
- **Aceitação:** cada risco registrado resolvido ou aceito pelo mantenedor com evidência; as baterias do N9.5 em diante
  (H, R, P, J, Original × `referencias_n87`) sem falhas na árvore integrada.

### N9.13 — Remasterização dos filmes com IA (R, G) — registrada em 2026-11-13

Pedido do mantenedor (2026-11-13): os filmes em widescreen com IA, e uma segunda versão com o 3D melhorado, movimento mais
moderno e widescreen. Planejamento em `docs/N9-13-FILMES-IA.md`. Não começa sem autorização.
- **Versão A (widescreen):** os 16 filmes (320x240, 30 fps) ampliados e estendidos para 16:9 pelas laterais, com os mesmos
  cortes, duração e áudio.
- **Versão B (modernizada):** sobre a A, o visual do 3D refeito por vídeo para vídeo guiado pela estrutura do original, a 60
  fps com a duração exata; o mesmo roteiro visual.
- **Distribuição:** os filmes gerados são derivados do jogo: nunca no git nem na release. O repositório leva só o processo
  (`tools/filmes-ia/`, fase 13.2), que roda na máquina de quem tem o CDI, com modelos de licença aberta conferida (sem NC,
  sem API paga).
- **No jogo:** a Remastered escolhe Filmes: original / widescreen / modernizados entre os pacotes instalados; o filme 16:9 em
  tela cheia no 16:9; recuo por filme; a Original sempre com os filmes do disco.
- **Aceitação:** por filme e versão, a mesma contagem de quadros, duração e passo lógico do fim (seção 14.2); sincronia de
  áudio e legendas; consistência temporal medida; revisão visual do mantenedor. Decisões D13-1 a D13-6 pendentes.

---

## 6. Requisitos não funcionais

- **Fidelidade da Original:** estado por passo e quadros fiéis iguais às referências do port.
- **Determinismo:** a Remastered não muda o estado lógico por causa de apresentação (mesmo roteiro, mesmo estado por
  passo, salvo o que a câmera livre muda por definição e o que estiver documentado).
- **Desempenho:** orçamento por perfil (por exemplo, 60 campos/s com folga no perfil padrão em GPU de entrada); nenhum
  recurso gráfico pode causar falta de áudio.
- **Robustez:** recurso ausente ou inválido volta ao original (e é registrado); falha do dispositivo recupera.
- **Persistência:** escrita atômica; atualização nunca sobrescreve dados pessoais.
- **Localização:** pt-BR e en-US completos em toda a interface (instalador, menus, mensagens).
- **Direitos:** cada arte, fonte e som do projeto com origem e licença documentadas.

## 7. Ordem de implementação e dependências

Pré-requisito: **N8 encerrado** (executável sem legado, com a regressão integral antes e depois dele).

| Marco | Subetapas | Depende de |
|---|---|---|
| 1 | N9.0 perfis de edição | N8 |
| 2 | N9.1 instalador e identidade visual | 1 |
| 3 | N9.2 interface do jogo | 1 |
| 4 | ~~N9.3 saves modernos~~ — **cancelado** (2026-11-05) | — |
| 5 | N9.4 controles e PC | 3 |
| 6 | N9.5 widescreen e HUD | 1; marca cena/HUD na IR |
| 7 | N9.6 iluminação e materiais, N9.7 água e reflexos | 6 (projeção), profundidade guardada |
| 8 | N9.8 texturas HD e AA | 6 (para o AA com a projeção nova) |
| 9 | N9.9 filmes, áudio e acessibilidade | 3 |
| 10 | N9.10 refinamentos | 3 (o 4 foi cancelado; tempo de jogo e perfis leem o sistema original) |
| 11 | N9.11 otimização e validação final | todos |
| 12 | N9.12 estabilização (registrada em 2026-11-10) | todos; antes do gate de campanha |
| 13 | N9.13 filmes com IA (registrada em 2026-11-13) | 9 (o contrato dos filmes substituíveis), N9.5 (a apresentação 16:9); antes do N9.11 (D13-6) |

Reorganização técnica sugerida: a marca cena/HUD na IR e a profundidade guardada (pré-requisitos do N7) entram no
começo do marco 6, porque servem ao 16:9, ao SSAO e à água. O instalador (marco 2) pode andar em paralelo com os
marcos 3–5, já que só depende do perfil.

## 8. Priorização

| Recurso | Prioridade | Complexidade |
|---|---|---|
| Perfil de edição | E | M |
| Instalador gráfico | E | GG |
| Menus inicial/pausa/configurações | E | G |
| ~~Gerenciador de saves~~ (N9.3 cancelado) | — | — |
| Remapeamento por ação | E | M |
| Widescreen 16:9 e HUD | E | G |
| 21:9 | R | M |
| Texturas HD (carregador e pacotes) | E | G |
| Antialiasing | E | M |
| Iluminação e sombras | R | GG |
| Água e reflexos | R | G |
| SSAO | O | M |
| Filmes e áudio remasterizados (suporte) | R | M |
| Acessibilidade | E | M |
| Inventário moderno | R | G |
| Mapa de áreas visitadas | O | G |
| Diário de objetivos | O | G |
| Tempo de jogo e estatísticas | R | P |
| Capturas de tela | R | P |
| Modo foto | O | M |
| Conquistas locais | O | M |
| Perfis de jogador | O | M |
| Detecção de atualização | R | P |
| Perfis de qualidade e validação multi-GPU | E | G |

## 9. Estratégia de testes

- **Duas baterias**, Original e Remastered, com os mesmos roteiros por passo e as sessões gravadas
  (`tools/dev/gravacoes.py`, `tools/dev/n2_sessoes.py`).
- **Original:** igualdade com as referências do port (estado por passo, saves, quadros do modo fiel, oráculo do
  Flycast onde se aplica).
- **Remastered:** estado lógico igual à Original onde a apresentação não muda o jogo; diferenças da câmera livre
  listadas e medidas; capturas por área (widescreen, iluminação, água); campanha completa.
- **Interface:** testes de janela com o controle virtual (como `n7_menu_pausa.py` e `n7_cursor.py`) para cada menu,
  nas duas línguas e com mouse, teclado e gamepad.
- **Instalador:** instalação, atualização, cancelamento por fase e desinstalação em pastas isoladas, com os hashes dos
  dados pessoais.
- **Saves:** migração com backup, corrupção simulada, ida e volta entre edições, `.vms` no Flycast.
- **Desempenho:** tempo de quadro (p50/p99), VRAM e faltas de áudio por perfil e resolução; NVIDIA, AMD e Intel.
- **Revisão do Codex** em cada subetapa relevante, como nas etapas anteriores.

## 10. Riscos e limitações

| Risco | Mitigação |
|---|---|
| Geometria e culling do jogo pensados para 4:3 | verificação por área; recorte ou pilares nas cenas que não suportam |
| Pouca informação de material e luz nos modelos originais | provas técnicas antes de escolher; identificação por textura ou malha, com tabela por área |
| Saves com formato e limites fixos do jogo | medir os limites; adaptador interno; migração com backup |
| Câmera livre em eventos roteirizados | rotinas originais preservadas nos eventos; testes por cena |
| Arte do instalador e pacotes HD com direitos incertos | origem documentada; arte do jogo só do disco do usuário e só local |
| Custo gráfico causando faltas de áudio | orçamento por perfil; o H9 do N6 como critério |
| GPU AMD integrada (pendência do N7) | recuperação do dispositivo; a matriz do N9.11 inclui AMD |
| Escopo grande | prioridades E/R/O; marcos verificáveis; O só depois dos E |

## 11. Preparação para o N10 (agora N11, mods; seção 17)

- Os contratos de substituição usados no N9 (texturas por conteúdo, filmes por ID, músicas e falas por ID, shaders,
  legendas) são os mesmos que o N10 vai expor aos mods, com manifestos versionados.
- A remasterização oficial fica separada dos mods do usuário: pacotes oficiais têm identificação própria e ordem de
  prioridade definida, e um mod pode substituí-los.
- Os módulos de apresentação do N9 (menus, HUD, saves) nascem com fronteiras claras, para a elevação dos sistemas do
  jogo no N10 não precisar desfazê-los.

## 12. Decisões técnicas em aberto

1. **Fechada em 2026-11-02 (`docs/N9-0-EDICOES.md`):** `instalacao.toml` `[edicao] perfil`. As edições usam os mesmos arquivos de
   preferências, e o perfil limita o valor usado sem reescrever o arquivo.
2. **Fechada em 2026-11-02:** instalador Windows em Win32 + Direct2D.
3. **Fechada em 2026-11-02:** o instalador e a interface do jogo (N9.2) compartilham só a identidade visual, não o motor.
4. ~~Formato dos saves de PC~~: **cancelada com o N9.3** (2026-11-05). Os saves continuam os do jogo, no cartão nativo
   do N4.
5. ~~Pontos seguros de autosave~~: **cancelada com o N9.3** (2026-11-05). Não haverá autosave.
6. Algoritmo de antialiasing (MSAA, SMAA, FXAA ou TAA) depois das provas.
7. Técnica de iluminação e sombras (forward com luzes por objeto, deferred parcial ou só pós-processamento com
   profundidade) depois das provas.
8. 21:9: suporte completo ou só em gameplay.
9. **Fechada em 2026-11-02:** artes próprias, com origem e direitos documentados.
10. Pacotes HD e áudio remasterizado oficiais: quem produz, licença e como se distribuem sem conteúdo comercial.
11. Preset gráfico Remastered padrão por classe de GPU (detecção automática ou escolha no instalador).
12. **Fechada em 2026-11-02:** a edição Original preserva exclusivamente o menu original.

## 13. Atualização do planejamento depois do N8 (2026-10-28)

Revisão do plano com o que o N8 mudou nas premissas. Continua **só planejamento**: nada do N9 é implementado antes do
fechamento do N8 (N8.7 e N8.8) e da autorização do mantenedor.

### 13.1 O que o N8 entrega ao N9

| Entrega do N8 | Efeito no N9 |
|---|---|
| Produto × validação (N8.2, `BS_VALIDACAO`, catraca `n8_produto_papeis`) | as duas edições saem do **produto**; os modelos legados só existem no build de validação. A bateria da Original usa as referências do N8.0 no produto e o legado só na validação. Nenhuma subetapa do N9 pode depender de um objeto do papel de validação: a catraca falha |
| Serviço nativo de syscalls, barramento de periféricos sem dispositivos, área de som nativa (N8.3–N8.6) | menus, saves e controles do N9 (N9.2–N9.4) usam só os serviços nativos. O soft reset (menu do sistema) já encerra a sessão pelo host: o "Menu principal" e o "Sair" do N9.2 partem desse gancho |
| 16 referências do N8.0 e as 179 exceções de SPC | são a definição objetiva de "Original idêntica" (N9.0, aceitação). Nenhuma exceção nova sem investigação |
| IR gráfica nativa do N8.7 (em execução): fog por tabela, bit de sombra, `FPU_SHAD_SCALE`, volumes modificadores, software-IR | ver 13.2 |

### 13.2 Impacto do N8.7 nas subetapas gráficas

- **N9.5 (widescreen e HUD):** a marca cena/HUD por desenho pode vir do produtor nativo da IR (o tipo de lista e os
  desenhos 2D do Kamui) em vez de uma heurística sobre o 1/w. Entra como primeira tarefa do N9.5, sobre a IR do N8.7.
- **N9.6 (iluminação e sombras):** os volumes modificadores do jogo, implementados fielmente no N8.7, são a sombra
  original. A Remastered pode refiná-los (resolução, suavização) sem mudar onde a sombra cai: a regra da seção 16 do N7
  passa a ter uma base concreta. Luzes e sombras novas continuam dependendo das provas técnicas.
- **Fog:** a fog por tabela fiel (N8.7) é parte da edição Original. Na Remastered, a fog volumétrica ou a correção de
  cor da fog são melhorias opcionais sobre os mesmos parâmetros do quadro, desligadas no preset Original.
- **N9.8 (AA, texturas HD):** o software-IR e o Vulkan consomem a mesma IR; o MSAA e as texturas HD só existem no
  Vulkan. O software segue como recuo fiel, sem os recursos da Remastered (registrado no menu, nunca silencioso).

### 13.3 GPU AMD integrada (APU)

A investigação do N8.7 (`docs/N8-7-DIAGNOSTICO.md`, seção 1) mede a perda do dispositivo Vulkan na APU (Ryzen 7 9700X,
Radeon integrada) sob carga da CPU. Para o N9.11:
- a matriz de GPUs inclui uma APU **com a CPU carregada** (o caso que reproduz a falha), além da GPU isolada;
- os efeitos da Remastered não podem aumentar o trabalho da CPU por quadro sem medir o efeito na APU;
- a recuperação do dispositivo continua obrigatória e é coberta por teste (falha injetada e falha real reproduzida).

### 13.4 Pendências herdadas que o N9 não resolve sozinho

- critério do H4 do N6 desatualizado desde o `e13a123` (`docs/N8-6-AUDIO.md` 5.1): decisão do mantenedor antes do
  N9.9 (áudio remasterizado), porque a comparação nativo × legado é a prova de equivalência do áudio;
- N7 em 95% (AMD, fog e volumes contra o Flycast): o N9 não começa a parte gráfica (N9.5–N9.8) com o N7 aberto;
- campanha completa reproduzível (D-N8-4): critério do N8.8, base da validação da Remastered (seção 9). **Atualização de
  2026-11-01:** transferida ao gate pós-N9 (seção 14, `docs/N8-PLANO.md` seção 9.1).

### 13.5 Ordem revista

| Marco | Mudança |
|---|---|
| 0 | **novo:** fechamento do N8 (N8.7 com o corte gráfico ou a decisão explícita; N8.8 com a regressão integral) e N7 fechado ou com as pendências aceitas |
| 1 | N9.0 sem mudança |
| 6 | N9.5 começa pela marca cena/HUD sobre a IR nativa do N8.7 (não mais uma tarefa "do N7") |
| 7 | N9.6 parte dos volumes fiéis do N8.7 |
| 11 | N9.11 inclui a APU com carga da CPU na matriz |

Ver também a seção 15, a revisão de 2026-11-05.

## 14. Gate de campanha completa pós-N9 (D-N8-4 transferida em 2026-11-01)

**Situação: obrigatório, não executado, não aprovado.** É a validação final depois da Remastered e substitui o critério de
encerramento do N8.8 (`docs/N8-PLANO.md` seção 9.1). Esta seção é planejamento: nada do N9 começa sem autorização específica
do mantenedor.

**Ideia:** o mantenedor joga Blue Stinger **uma única vez**, gravando a campanha inteira, e essa gravação valida as duas
edições. A gravação não é refeita para cada edição.

### 14.1 Critério de aprovação

1. Campanha real (não de teste), do NEW GAME com cartão vazio até o fim de um filme dos créditos, em quantas sessões o
   mantenedor quiser.
2. `campanha.py verificar` com o programa em que foi gravada: `CAMPANHA REPRODUZIDA ATE OS CREDITOS`.
3. `campanha.py reproduzir-em` na **outra** edição: cadeia completa, sem divergência de estado lógico, LOAD/SAVE e saves.
4. Exceções só listadas, medidas e aprovadas pelo mantenedor; nenhuma exceção implícita. Reprovar uma edição reprova o gate.
5. O H9 e as referências da Original continuam valendo em separado; este gate não os substitui.

### 14.2 O que o N9 precisa preservar

A gravação é a entrada por passo de jogo, mais o estado lógico por passo e os saves. Para ela ser reutilizável, o N9 não pode
mudar nenhum destes contratos em nenhuma das edições:

| Contrato | Exigência |
|---|---|
| Controles | o roteiro `indice passo` continua significando o mesmo controle do jogo; mapa, mouse e interface novos entram **antes** da entrada efetiva gravada, nunca depois (N9.4) |
| Câmera | a entrada gravada é a **efetiva**, depois da movimentação relativa; a câmera Livre muda só a apresentação e o objeto câmera do SDK, excluído da comparação entre edições |
| Estados | a contagem de passos e o estado lógico por passo (`BS_STATE_PASSO`, com `BS_STATE_PASSO_SEM_CAMERA=1` entre edições) não mudam por causa de apresentação |
| Saves | cartão, envelope e conteúdo compatíveis: o sistema de saves do jogo original não muda (o N9.3, que traria uma camada de cima, foi cancelado em 2026-11-05) |
| Sincronização | a sequência de VBlanks, passos e esperas do jogo fica igual; nenhum efeito gráfico entra nessa sequência |
| Áudio | fins de fala e de filme alimentam o jogo no mesmo passo lógico; áudio remasterizado com outra duração não pode mudar esse passo (ou a diferença é medida e aprovada) |
| Vídeo | os filmes terminam no mesmo passo lógico, mesmo com filme substituído por um mod ou uma versão remasterizada |

**Portão em cada subetapa do N9:** a sessão curta de `tools/dev/test_campanha.py` (C8) reproduzida no programa novo. Uma
divergência é regressão a corrigir, não uma exceção a acrescentar.

### 14.3 Ordem

A gravação só começa depois do fechamento do N9 (N9.11), com a edição que o mantenedor escolher para jogar, porque ela fixa o
programa. Um defeito achado na gravação corrige o programa: as sessões já gravadas continuam válidas se a reprodução seguir
igual, e o relatório diz qual programa foi usado em cada verificação.

## 15. Replanejamento de 2026-11-05: N9.3 cancelado, remasterização gráfica primeiro

Decisões do mantenedor, em 2026-11-05:
- **N9.3 cancelado:** o sistema de saves original fica como está, para preservar a fidelidade. Não haverá autosave,
  salvamento livre, checkpoints nem gerenciador de saves. O código funcional de saves não muda, e os testes e registros
  históricos ficam.
- **A numeração não muda:** nenhum marco é renumerado, e o N9.3 só aparece como cancelado.
- **Ordem nova:** a remasterização gráfica vem primeiro, na ordem N9.5 → N9.6 → N9.7 → N9.8. Depois vêm N9.4 (controles),
  N9.9, N9.10 e N9.11. Os gates e os critérios de aceitação de cada marco não mudam, e nenhum marco começa sem
  autorização.

Dependências revistas:

| Marco | Antes | Agora |
|---|---|---|
| N9.4 controles e PC | depois do N9.3, antes do N9.5 | depois do N9.8; depende do N9.2 (menus) |
| N9.5 widescreen e HUD | depois do N9.4 | o próximo; depende do N9.0 e da marca cena/HUD na IR (seção 13.5) |
| N9.6, N9.7, N9.8 | sem mudança | sem mudança: N9.5 (projeção) e a profundidade guardada; o AA do N9.8 depende do N9.5 |
| N9.10 refinamentos | N9.2 e N9.3 | N9.2. Tempo de jogo, estatísticas e perfis leem o sistema original, sem mudar os saves |
| Gate de campanha (seção 14) | sem mudança | sem mudança: obrigatório depois do N9, uma gravação valida as duas edições |

Na Remastered, ficam do N9.2:
- a lista de perfis do LOAD do título, que só escolhe e carrega um save original, sem VMU;
- o "Salvar" desativado na pausa.

Nos pontos de save, o painel do jogo (com a VMU) continua o original, nas duas edições.

> **Atualização de 2026-11-25 (mantenedor):** na Remastered, os pontos de save passam a abrir a **lista nativa** dos 6 perfis
> no lugar do painel do Dreamcast (`app/remaster/save_nativo.h`, `docs/N9-2-INTERFACE.md` seção 7). O sistema de saves do jogo
> continua o mesmo: a gravação é a rotina do próprio jogo, com o mesmo arquivo. A Original continua com o painel.

## 16. Registro de 2026-11-10: N9.6 autorizado e a etapa de estabilização

Decisões do mantenedor, em 2026-11-10, depois da bateria final do N9.5:
- **N9.6 autorizado** ("Pode continuar para a 9.6"). A ordem N9.6 → N9.7 → N9.8 → N9.4 → N9.9–N9.11 não muda.
- **Uma etapa no final do N9 para a instabilidade:** o N9.12 (seção 5), depois do N9.11 e antes do gate de campanha.
- **Registrado:** "estabilização do N9.5 para corrigir o cálculo de VRAM, testar a árvore integrada e conferir os riscos
  identificados." Fica dentro do N9.12.

## 17. Redução do escopo da 1.0 e nova numeração (2026-11-22)

Decisão do mantenedor, em 2026-11-22: reduzir o escopo do N9. Os itens de controles, acessibilidade, recursos extras e
otimização saem do N9 e vão para o N10, depois da 1.0. O N9 é renumerado sem lacunas, e os mods passam para o N11.
Os documentos, commits e versões anteriores (por exemplo `docs/N9-5-AUDITORIA.md` e as versões v0.9.5-x) mantêm os
números antigos; esta tabela faz a equivalência.

| Número novo | Número antigo | Subetapa | Fase |
|---|---|---|---|
| N9.0 | N9.0 | Edições e perfis | 1.0 |
| N9.1 | N9.1 | Instalador | 1.0 |
| N9.2 | N9.2 | Interface da Remastered | 1.0 |
| — | N9.3 | Saves de PC (cancelado em 2026-11-05) | — |
| N9.3 | N9.5 | Widescreen e HUD, incluindo os filmes widescreen | 1.0 |
| N9.4 | N9.6 | Iluminação, sombras e materiais | 1.0 |
| N9.5 | N9.7 | Água e reflexos | 1.0 |
| N9.6 | N9.8 | Texturas HD, antialiasing e pós-processamento | 1.0 |
| N9.7 | N9.12 | Estabilização | 1.0 |
| N10.0 | N9.4 | Controles e experiência de PC | depois da 1.0 |
| N10.1 | N9.9 | Cinemáticas, áudio e acessibilidade | depois da 1.0 |
| N10.2 | N9.10 | Refinamentos e recursos de PC | depois da 1.0 |
| N10.3 | N9.11 | Desempenho, compatibilidade e qualidade | depois da 1.0 |
| N11 | N10 | Mods e elevação dos sistemas do jogo | depois da 1.0 |

Consequências:
- **Ordem da 1.0:** N9.3 → N9.4 → N9.5 → N9.6 → N9.7 (estabilização) → gate de campanha (seção 14) → 1.0. A
  estabilização vem logo depois do N9.6, sem esperar os itens movidos.
- **Gate de campanha:** continua obrigatório antes da 1.0, nas duas edições, com uma única gravação. Ele saiu do critério
  de aceitação do antigo N9.11 (agora N10.3) e fica só na seção 14.
- **H9 (faltas de áudio):** continua pendente para a 1.0, tratado no N9.7.
- **N10.3:** leva o diagnóstico do desempenho no Linux (P-L1) e a L6 do N9-L. O N9-L L0–L5 segue como está.
- Nas seções anteriores a esta, os números são os antigos.

## 18. Registro de 2026-11-13: N9.13, a remasterização dos filmes com IA (números antigos; na numeração da seção 17 os filmes widescreen fazem parte do N9.3)

Pedido do mantenedor, em 2026-11-13: "Adiciona e planeja uma etapa para fazer a remasterização dos vídeos. Quero
transformar eles em widescreen usando IA e outra versão melhorando a qualidade do 3D do vídeo, deixando uma movimentação mais
moderna e gráfica, e widescreen."
- **Registrado** como N9.13 (seção 5), com o plano em `docs/N9-13-FILMES-IA.md`: fases 13.0 (investigação, modelos e
  licenças, medida local), 13.1 (o contrato no jogo e o 16:9 em tela cheia), 13.2 (versão A), 13.3 (versão B) e 13.4
  (bateria).
- **A numeração não muda** (seção 15). A ordem recomendada põe o N9.13 depois do N9.9 e antes do N9.11 (D13-6); a decisão é do
  mantenedor.
- **Restrições que já valem:** os filmes gerados não são distribuídos (seção 1.2); só modelos e ferramentas sem custo nem
  licença restritiva (regra de 2026-11-03); a sincronia e o passo lógico do fim dos filmes (seção 14.2).

## 19. Requisito de 60 FPS nas duas edições (2026-12-24)

Decisão do mantenedor, em 2026-12-24: "Todos devem rodar com 60FPS" e "Permite ligar nas duas". Passa a ser critério da
1.0, antes do gate de campanha (seção 14), dentro do N9.7.

*Maintainer decision, 2026-12-24: every edition must run at 60 FPS, and it can be turned on in both. It becomes a 1.0 criterion, before the playthrough gate (section 14), within N9.7.*

**O que conta:** 60 imagens diferentes por segundo na tela, na velocidade correta do jogo. Repetir quadro, mudar o contador
ou acelerar o jogo não conta. Os filmes ficam na taxa original. Acima de 60 (120 a 240) fica fora por enquanto.

*What counts: 60 different images per second on screen, at the correct game speed. Repeating frames, changing the counter or speeding up the game does not count. Movies keep their original rate. Above 60 (120 to 240) is out of scope for now.*

**Hoje:** o jogo desenha 30 imagens por segundo, uma a cada dois campos, e a janela apresenta 60 repetindo cada uma (medidas
no `STATUS.md`, 2026-12-24).

*Today: the game draws 30 images per second, one every two fields, and the window presents 60 by repeating each one (measurements in `STATUS.md`, 2026-12-24).*

| Item | Regra / Rule |
|---|---|
| Opção / Option | nos menus das duas edições; ligada por padrão na Remastered, desligada na Original / in the menus of both editions; on by default in the Remastered, off in the Original |
| Onde / Where | quadros intermediários só na apresentação; lógica, física, tempo, som, saves e a gravação da campanha (14.2) não mudam / in-between frames in presentation only; logic, physics, timing, sound, saves and the campaign recording (14.2) do not change |
| Imagem deformada / Distorted image | corte de câmera, teletransporte, interface, partículas, transparência ou peça sem par: na dúvida, o quadro original / camera cut, teleport, HUD, particles, translucency or unpaired piece: when in doubt, the original frame |

Ordem / Order:

| Passo / Step | Entrega / Deliverable | Prova / Proof |
|---|---|---|
| F1 | a thread do jogo deixa de esperar a GPU / the game thread stops waiting for the GPU | imagens e estado final idênticos; tempo por quadro / identical images and final state; frame time |
| F2 | captura de desenhos consecutivos e taxa de peças que casam entre eles; escolha entre mover as peças e interpolar a imagem / capture of consecutive draws and piece pairing rate; choice between moving pieces and interpolating the image | taxa por cena, leve e pesada / rate per scene, light and heavy |
| F3 | o quadro intermediário na apresentação, com os recuos da tabela acima / the in-between frame in presentation, with the fallbacks above | capturas de cortes, interface, partículas e transparências / captures of cuts, HUD, particles and translucency |
| F4 | opção nos menus e bateria nas duas edições / menu option and battery in both editions | mediana, 95% e 99% do tempo por quadro; imagens distintas por segundo; duração igual com 30 e 60; estado final idêntico com a opção ligada e desligada; atraso extra do controle; placa e resolução / median, 95% and 99% frame time; distinct images per second; same duration at 30 and 60; identical final state with the option on and off; added input delay; GPU and resolution |

**F1 feito em 2026-12-29:** o jogo envia o desenho e segue; antes de usar o resultado, espera só o que falta. As provas e o que
não foi medido estão no `STATUS.md`. `BS_TELEMETRIA` mostra a espera e o custo de cada efeito.

*F1 done on 2026-12-29: the game sends the draw and carries on; before using the result, it waits only for what is left. The proofs and what was not measured are in `STATUS.md`. `BS_TELEMETRIA` shows the wait and the cost of each effect.*

**Riscos:** o desenho chega à IR já projetado e sem identidade dos objetos; o quadro intermediário exige esperar o desenho
seguinte (cerca de 33 ms de atraso, estimado); o custo de GPU pode dobrar. A configuração mínima sai das medições: nada é
prometido para um PC não medido.

*Risks: draws reach the IR already projected and without object identity; an in-between frame requires waiting for the next draw (about 33 ms of delay, estimated); GPU cost may double. The minimum configuration comes from measurements: nothing is promised for a PC that was not measured.*
