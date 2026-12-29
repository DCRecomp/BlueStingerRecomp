add_executable(bs_unit_tests
  unit/main.cpp
  unit/test_skeleton.cpp
  unit/test_call_chain.cpp
  unit/test_hud_scope.cpp
  unit/test_lentidao.cpp
  unit/test_atalho_gravacao.cpp
  unit/test_velocidade_cpu.cpp
  unit/test_ritmo_campo.cpp
  unit/test_relatorio.cpp
  unit/test_disc.cpp
  unit/test_disc_formats.cpp
  unit/test_disc_chd.cpp
  unit/test_decoder.cpp
  unit/test_ops.cpp
  unit/test_analysis.cpp
  unit/test_port.cpp
  unit/test_vram.cpp
  unit/test_intc.cpp
  unit/test_analysis_m4.cpp
  unit/test_m4_hw.cpp
  unit/test_threads.cpp
  unit/test_render.cpp
  unit/test_render_formats.cpp
  unit/test_render_capture.cpp
  unit/test_graphics_settings.cpp
  unit/test_subtitle_overlay.cpp
  unit/test_settings_menu.cpp
  unit/test_menu_overlay.cpp
  unit/test_maple.cpp
  unit/test_longjmp.cpp
  unit/test_tmu.cpp
  unit/test_input.cpp
  unit/test_app.cpp
  unit/test_runtime_data.cpp
  unit/test_mods.cpp
  unit/test_n0.cpp
  unit/test_transitional.cpp
  unit/test_n2.cpp
  unit/test_pad_contract.cpp
  unit/test_input_native.cpp
  unit/test_input_remap.cpp  # issue 12: remapear pelo menu
  unit/test_camera.cpp   # N7c: camera livre
  unit/test_edition.cpp  # N9.0: perfil de edicao
  unit/test_camera_slots.cpp
  unit/test_saves_native.cpp
  unit/test_bu_machine.cpp
  unit/test_pad_adapter.cpp
  unit/test_n83_sistema.cpp   # N8.3: servico nativo das syscalls do sistema
  unit/test_n84_perifericos.cpp   # N8.4: barramento de perifericos sem dispositivos
  unit/test_n85_filmes.cpp   # N8.5: filme legado e conversor YUV fora do produto
  unit/test_n86_som.cpp   # N8.6: area de som sem AICA
  unit/test_text_geometry.cpp   # N9-L (L4): as mesmas regras de texto no Windows e no Linux
  unit/test_mods_case.cpp       # N9-L (L4, A11): mods com nomes em outra caixa
  unit/test_efeito_sq.cpp       # N8 (E7): negativo da store queue
)
target_link_libraries(bs_unit_tests PRIVATE bs_translator bs_runtime bs_disc bs_app_core bs_hwscan bs_transitional miniz)
target_compile_definitions(bs_unit_tests PRIVATE BS_TEST_DATA_DIR="${CMAKE_CURRENT_SOURCE_DIR}/data")
if(WIN32)
  enable_language(ASM_MASM)
  target_sources(bs_unit_tests PRIVATE unit/test_builder.cpp unit/test_n1.cpp unit/test_filmes_widescreen.cpp unit/test_directors_cut.cpp
                 unit/test_compilador_portatil.cpp
                 unit/xmm_probe.asm)   # XMM6-XMM15 atraves de trocas de fibra (MASM)
  target_link_libraries(bs_unit_tests PRIVATE bs_builder_core)
endif()

# N5: unitarios dos filmes (so native/video e a conversao; build leve, sem o runtime)
if(WIN32)
add_executable(bs_video_tests unit/main.cpp unit/test_video_native.cpp unit/test_video_audio.cpp unit/test_video_subs.cpp unit/test_video_mw.cpp unit/test_video_fixes.cpp unit/test_video_adapter.cpp unit/test_video_build.cpp unit/test_video_mods.cpp unit/test_video_slot.cpp unit/test_video_decoder.cpp
               unit/test_movie_manifest.cpp)  # N9-L (L5): o manifesto dos filmes do disco, igual nos dois sistemas
target_include_directories(bs_video_tests PRIVATE ${CMAKE_CURRENT_SOURCE_DIR}/unit)
target_compile_definitions(bs_video_tests PRIVATE BS_TEST_DATA_DIR="${CMAKE_CURRENT_SOURCE_DIR}/data")
target_link_libraries(bs_video_tests PRIVATE bs_native_video bs_native_audio bs_video_convert bs_video_mw bs_video_adapter tomlplusplus::tomlplusplus)
add_test(NAME video COMMAND bs_video_tests)
else()
# N9-L (L4): filmes (SFD pelo pl_mpeg, MP4 de mod pelo ffmpeg) e texto (FreeType) do Linux, sem dados do jogo
add_executable(bs_video_linux_tests unit/main.cpp unit/test_video_linux.cpp unit/test_text.cpp
               unit/test_movie_manifest.cpp)  # N9-L (L5): o manifesto dos filmes do disco, igual nos dois sistemas
target_include_directories(bs_video_linux_tests PRIVATE ${CMAKE_CURRENT_SOURCE_DIR}/unit)
target_compile_definitions(bs_video_linux_tests PRIVATE BS_TEST_DATA_DIR="${CMAKE_CURRENT_SOURCE_DIR}/data")
target_link_libraries(bs_video_linux_tests PRIVATE bs_native_video bs_video_convert tomlplusplus::tomlplusplus)
add_test(NAME video_linux COMMAND bs_video_linux_tests)
set_tests_properties(video_linux PROPERTIES TIMEOUT 300)
# os 16 filmes do disco do usuario contra o manifesto do Builder; SKIP sem BS_DATA_DIR
add_executable(bs_sfd_disc_test data/test_sfd_disc.cpp)
target_link_libraries(bs_sfd_disc_test PRIVATE bs_native_video bs_disc_data tomlplusplus::tomlplusplus)
add_test(NAME sfd_disc COMMAND bs_sfd_disc_test)
# imagem e audio identicos aos do Windows; SKIP sem BS_SFD_REF (tools/dev/sfd_referencia_windows.ps1)
add_test(NAME sfd_disc_conteudo COMMAND bs_sfd_disc_test --conteudo)
set_tests_properties(sfd_disc sfd_disc_conteudo PROPERTIES SKIP_RETURN_CODE 77 TIMEOUT 900)
endif()

# N6: audio de gameplay portavel, sem o jogo nem dispositivo de audio
add_executable(bs_audio_tests unit/main.cpp unit/test_audio_native.cpp unit/test_audio_sd.cpp unit/test_audio_sosb.cpp
                              unit/test_audio_voice.cpp unit/test_audio_flac.cpp unit/test_audio_ogg.cpp unit/test_audio_manatee.cpp unit/test_audio_manatee_seq.cpp unit/test_audio_manatee_synth.cpp unit/test_audio_manatee_player.cpp unit/test_audio_voice_glue.cpp unit/test_audio_dsp.cpp
                              ${PROJECT_SOURCE_DIR}/transitional/voice_mw_glue.cpp)  # a cola das falas e portavel (sem runtime)
target_include_directories(bs_audio_tests PRIVATE ${CMAKE_CURRENT_SOURCE_DIR}/unit ${PROJECT_SOURCE_DIR}/transitional)
target_link_libraries(bs_audio_tests PRIVATE bs_native_audio_core)
add_test(NAME audio COMMAND bs_audio_tests)

# N8.8: diagnostico BS_TRAVAS (configuracao e caminho desligado)
# PAL P2: enderecos do jogo por versao (versao/enderecos.h). O mesmo teste nas duas versoes, em executaveis separados
# (bs::jogo muda de definicao com BS_VERSAO_JOGO).
add_executable(bs_versao_us_tests unit/main.cpp unit/test_versao.cpp)
target_include_directories(bs_versao_us_tests PRIVATE ${CMAKE_CURRENT_SOURCE_DIR}/unit ${PROJECT_SOURCE_DIR}/runtime)
add_test(NAME versao_us COMMAND bs_versao_us_tests)
add_executable(bs_versao_pal_tests unit/main.cpp unit/test_versao.cpp)
target_include_directories(bs_versao_pal_tests PRIVATE ${CMAKE_CURRENT_SOURCE_DIR}/unit ${PROJECT_SOURCE_DIR}/runtime)
target_compile_definitions(bs_versao_pal_tests PRIVATE BS_VERSAO_JOGO=1)
add_test(NAME versao_pal COMMAND bs_versao_pal_tests)
# PAL ingles (T13001D-05; docs/DIRECTORS-CUT-ANALISE.md, secao 6)
add_executable(bs_versao_pal_en_tests unit/main.cpp unit/test_versao.cpp)
target_include_directories(bs_versao_pal_en_tests PRIVATE ${CMAKE_CURRENT_SOURCE_DIR}/unit ${PROJECT_SOURCE_DIR}/runtime)
target_compile_definitions(bs_versao_pal_en_tests PRIVATE BS_VERSAO_JOGO=2)
add_test(NAME versao_pal_en COMMAND bs_versao_pal_en_tests)
# japones v1.006 (HDR-0003; a base do Director's Cut)
add_executable(bs_versao_jp_tests unit/main.cpp unit/test_versao.cpp)
target_include_directories(bs_versao_jp_tests PRIVATE ${CMAKE_CURRENT_SOURCE_DIR}/unit ${PROJECT_SOURCE_DIR}/runtime)
target_compile_definitions(bs_versao_jp_tests PRIVATE BS_VERSAO_JOGO=3)
add_test(NAME versao_jp COMMAND bs_versao_jp_tests)
# Director's Cut EN (o executavel japones com o patch; a mesma tabela do japones)
add_executable(bs_versao_dc_tests unit/main.cpp unit/test_versao.cpp)
target_include_directories(bs_versao_dc_tests PRIVATE ${CMAKE_CURRENT_SOURCE_DIR}/unit ${PROJECT_SOURCE_DIR}/runtime)
target_compile_definitions(bs_versao_dc_tests PRIVATE BS_VERSAO_JOGO=4)
add_test(NAME versao_dc COMMAND bs_versao_dc_tests)
# PAL frances (T13001D 09)
add_executable(bs_versao_pal_fr_tests unit/main.cpp unit/test_versao.cpp)
target_include_directories(bs_versao_pal_fr_tests PRIVATE ${CMAKE_CURRENT_SOURCE_DIR}/unit ${PROJECT_SOURCE_DIR}/runtime)
target_compile_definitions(bs_versao_pal_fr_tests PRIVATE BS_VERSAO_JOGO=6)
add_test(NAME versao_pal_fr COMMAND bs_versao_pal_fr_tests)
# Director's Cut FR (a mesma tabela do japones)
add_executable(bs_versao_dc_fr_tests unit/main.cpp unit/test_versao.cpp)
target_include_directories(bs_versao_dc_fr_tests PRIVATE ${CMAKE_CURRENT_SOURCE_DIR}/unit ${PROJECT_SOURCE_DIR}/runtime)
target_compile_definitions(bs_versao_dc_fr_tests PRIVATE BS_VERSAO_JOGO=5)
add_test(NAME versao_dc_fr COMMAND bs_versao_dc_fr_tests)

add_executable(bs_diag_tests unit/main.cpp unit/test_stall_trace.cpp)
target_include_directories(bs_diag_tests PRIVATE ${CMAKE_CURRENT_SOURCE_DIR}/unit)
target_link_libraries(bs_diag_tests PRIVATE bs_native)
add_test(NAME diag COMMAND bs_diag_tests)

# Localizacao: contratos (idiomas, pacotes de mods, textos, legendas novas, layout), so com dados sinteticos
add_executable(bs_localization_tests unit/main.cpp unit/test_localization.cpp)
target_include_directories(bs_localization_tests PRIVATE ${CMAKE_CURRENT_SOURCE_DIR}/unit)
target_link_libraries(bs_localization_tests PRIVATE bs_native_localization)
add_test(NAME localization COMMAND bs_localization_tests)

# N7 (preparacao): regras portaveis da renderizacao nativa, sem GPU
add_executable(bs_render_tests unit/main.cpp unit/test_render_native.cpp unit/test_render_textures.cpp unit/test_render_fidelity.cpp unit/test_render_replacement.cpp
               unit/test_render_frame_prep.cpp unit/test_render_vulkan.cpp unit/test_render_post.cpp
               unit/test_render_kamui.cpp unit/test_render_frame_state.cpp
               unit/test_render_texture_heap.cpp
               unit/test_render_display_service.cpp unit/test_render_event_status.cpp
               unit/test_render_channel_dma.cpp unit/test_render_area4_entry.cpp
               unit/test_render_pass.cpp unit/test_render_system_block.cpp unit/test_render_parallel.cpp
               unit/test_widescreen.cpp unit/test_water.cpp  # N9.5 quadro largo; N9.7 agua identificada
               unit/test_texture_packs.cpp)  # N9.8 fase 8.2: o provedor das texturas HD
target_include_directories(bs_render_tests PRIVATE ${CMAKE_CURRENT_SOURCE_DIR}/unit)
target_link_libraries(bs_render_tests PRIVATE bs_native_render bs_native_render_vk bs_kamui bs_native)
add_test(NAME render COMMAND bs_render_tests)
if(TARGET bs_audio_sdl_tests)  # N9-L: saida de audio do Linux; o alvo fica em app/, onde o SDL3 e permitido (preset linux-sdl)
  add_test(NAME audio_sdl COMMAND bs_audio_sdl_tests)
endif()
add_test(NAME unit COMMAND bs_unit_tests)
if(BS_VALIDACAO)
  # N8.7 3c: negativo do servico de exibicao em sombra (revisao Codex 20261029-071855): com os campos trocados na
  # sombra, a comparacao tem de acusar e o caso falhar
  add_test(NAME n87_display_mutacao COMMAND bs_unit_tests)
  set_tests_properties(n87_display_mutacao PROPERTIES
    ENVIRONMENT "BS_DISPLAY_MUTACAO=campo;BS_TEST_FILTRO=video_frame_native_display_shadow_agrees"
    PASS_REGULAR_EXPRESSION "FAIL. video_frame_native_display_shadow_agrees")
  # N8.7 4a: negativo do banco de status em sombra: sem a limpeza do bit 19 na sombra, a comparacao tem de acusar
  add_test(NAME n87_event_status_mutacao COMMAND bs_unit_tests)
  set_tests_properties(n87_event_status_mutacao PROPERTIES
    ENVIRONMENT "BS_EVENT_STATUS_MUTACAO=limpa;BS_TEST_FILTRO=intc_native_event_status_shadow_agrees"
    PASS_REGULAR_EXPRESSION "FAIL. intc_native_event_status_shadow_agrees")
  # N8.7 4b: negativo da copia do canal 2 em sombra: com a origem um bloco adiante na sombra, a comparacao tem de acusar
  add_test(NAME n87_canal2_mutacao COMMAND bs_unit_tests)
  set_tests_properties(n87_canal2_mutacao PROPERTIES
    ENVIRONMENT "BS_DMA_CANAL2_MUTACAO=origem;BS_TEST_FILTRO=dmac_channel2_native_shadow_agrees"
    PASS_REGULAR_EXPRESSION "FAIL. dmac_channel2_native_shadow_agrees")
  # N8.7 4c: negativo da entrada da area 4 em sombra: com o banco da primeira palavra trocado na sombra, tem de acusar
  add_test(NAME n87_area4_mutacao COMMAND bs_unit_tests)
  set_tests_properties(n87_area4_mutacao PROPERTIES
    ENVIRONMENT "BS_AREA4_MUTACAO=banco;BS_TEST_FILTRO=ta_native_area4_shadow_agrees"
    PASS_REGULAR_EXPRESSION "FAIL. ta_native_area4_shadow_agrees")
  # N8.7 4d: negativo da passagem de render em sombra: com o formato do framebuffer trocado na sombra, tem de acusar
  add_test(NAME n87_render_pass_mutacao COMMAND bs_unit_tests)
  set_tests_properties(n87_render_pass_mutacao PROPERTIES
    ENVIRONMENT "BS_RENDER_PASSO_MUTACAO=formato;BS_TEST_FILTRO=render_native_pass_shadow_agrees"
    PASS_REGULAR_EXPRESSION "FAIL. render_native_pass_shadow_agrees")
  # N8.7 5b: negativo do system block em sombra: com o bit 0 do valor guardado trocado na sombra, tem de acusar
  add_test(NAME n87_system_block_mutacao COMMAND bs_unit_tests)
  set_tests_properties(n87_system_block_mutacao PROPERTIES
    ENVIRONMENT "BS_SYSTEM_BLOCK_MUTACAO=valor;BS_TEST_FILTRO=sb_native_system_block_shadow_agrees"
    PASS_REGULAR_EXPRESSION "FAIL. sb_native_system_block_shadow_agrees")
  add_test(NAME n87_system_block_g2 COMMAND bs_unit_tests)
  set_tests_properties(n87_system_block_g2 PROPERTIES
    ENVIRONMENT "BS_SYSTEM_BLOCK_MUTACAO=g2;BS_TEST_FILTRO=sb_native_system_block_shadow_agrees"
    PASS_REGULAR_EXPRESSION "primeira: partida do G2 em 005F7818")
endif()

# Interface do recompilador (catalogo de textos, configuracao da instalacao, troca da instalacao)
if(WIN32)
add_executable(bs_ui_tests unit/main.cpp unit/test_ui.cpp unit/test_builder.cpp unit/test_dev_inspect.cpp)
target_include_directories(bs_ui_tests PRIVATE ${CMAKE_CURRENT_SOURCE_DIR}/unit)
target_link_libraries(bs_ui_tests PRIVATE bs_builder_core bs_builder_ui bs_native tomlplusplus::tomlplusplus)
add_test(NAME ui COMMAND bs_ui_tests)
endif()

# N9.1: o nucleo do instalador (lista, verificacao, desinstalacao, fases, integracao desviada), nos dois sistemas
add_executable(bs_instalador_tests unit/main.cpp unit/test_instalador.cpp)
target_include_directories(bs_instalador_tests PRIVATE ${CMAKE_CURRENT_SOURCE_DIR}/unit)
target_link_libraries(bs_instalador_tests PRIVATE bs_instalador_core bs_builder_ui bs_disc_data tomlplusplus::tomlplusplus)
add_test(NAME instalador COMMAND bs_instalador_tests)

# N9.2: a interface nativa da Remastered (modelo e desenho), sem janela nem jogo
add_executable(bs_remaster_tests unit/main.cpp unit/test_remaster.cpp)
target_include_directories(bs_remaster_tests PRIVATE ${CMAKE_CURRENT_SOURCE_DIR}/unit)
target_link_libraries(bs_remaster_tests PRIVATE bs_app_core)
add_test(NAME remaster COMMAND bs_remaster_tests)

# Os textos da interface nos sete idiomas: tabela completa, fonte, menu da Original, avisos e a janela do F5
add_executable(bs_idiomas_tests unit/main.cpp unit/test_idiomas.cpp)
target_include_directories(bs_idiomas_tests PRIVATE ${CMAKE_CURRENT_SOURCE_DIR}/unit)
target_compile_definitions(bs_idiomas_tests PRIVATE BS_APP_DIR="${PROJECT_SOURCE_DIR}/app")
target_link_libraries(bs_idiomas_tests PRIVATE bs_app_core)
add_test(NAME idiomas COMMAND bs_idiomas_tests)

# Usa a imagem do usuario se BS_DISC_IMAGE estiver definido; senao, SKIP.
add_executable(bs_real_disc_test data/test_real_disc.cpp)
target_link_libraries(bs_real_disc_test PRIVATE bs_disc)
# Raiz do repositorio: BS_DISC_IMAGE relativo (ex.: "ISO/Blue Stinger.cdi") funciona.
add_test(NAME real_disc COMMAND bs_real_disc_test WORKING_DIRECTORY ${PROJECT_SOURCE_DIR})
set_tests_properties(real_disc PROPERTIES SKIP_RETURN_CODE 77)

# Dados de execucao (o jogo sem o CDI) a partir da imagem real; SKIP sem BS_DISC_IMAGE.
add_executable(bs_runtime_data_test data/test_runtime_data_disc.cpp)
target_link_libraries(bs_runtime_data_test PRIVATE bs_runtime bs_runtime_cdi)
add_test(NAME runtime_data COMMAND bs_runtime_data_test WORKING_DIRECTORY ${PROJECT_SOURCE_DIR})
set_tests_properties(runtime_data PROPERTIES SKIP_RETURN_CODE 77)

# Analise do executavel real (regressao do NEW GAME); SKIP sem BS_DISC_IMAGE.
add_executable(bs_analysis_real_test data/test_analysis_real.cpp)
target_link_libraries(bs_analysis_real_test PRIVATE bs_recomp_lib bs_runtime bs_runtime_cdi)
add_test(NAME analysis_real COMMAND bs_analysis_real_test WORKING_DIRECTORY ${PROJECT_SOURCE_DIR})
set_tests_properties(analysis_real PROPERTIES SKIP_RETURN_CODE 77)

# N9-L (L5): o manifesto dos filmes do Linux contra o do Windows, com os dados do usuario; SKIP sem BS_DATA_DIR
add_executable(bs_movie_manifest_test data/test_movie_manifest_disc.cpp)
target_link_libraries(bs_movie_manifest_test PRIVATE bs_video_convert tomlplusplus::tomlplusplus)
target_compile_definitions(bs_movie_manifest_test PRIVATE $<$<CXX_COMPILER_ID:MSVC>:_CRT_SECURE_NO_WARNINGS>)
add_test(NAME movie_manifest COMMAND bs_movie_manifest_test)
set_tests_properties(movie_manifest PROPERTIES SKIP_RETURN_CODE 77 TIMEOUT 900)

# N9-L (L5): o Builder no Linux (processos sem shell, troca da instalacao, trava, compilador, entradas ruins), sem o jogo
if(NOT WIN32)
  add_executable(bs_builder_linux_tests unit/main.cpp unit/test_builder_posix.cpp)
  target_include_directories(bs_builder_linux_tests PRIVATE ${CMAKE_CURRENT_SOURCE_DIR}/unit)
  target_link_libraries(bs_builder_linux_tests PRIVATE bs_builder_core)
  add_test(NAME builder_linux COMMAND bs_builder_linux_tests)
  set_tests_properties(builder_linux PROPERTIES TIMEOUT 300)
endif()

# Pipeline completo sobre o programa sintetico: analise -> C++ -> compila -> executa.
# Duas variantes: constantes do pool inline (1) e lidas da RAM (0).
add_executable(bs_fixture_gen codegen/fixture_gen.cpp)
target_link_libraries(bs_fixture_gen PRIVATE bs_translator)
foreach(inline 0 1)
  set(gen_dir "${CMAKE_CURRENT_BINARY_DIR}/fixture_gen_${inline}")
  add_custom_command(
    OUTPUT "${gen_dir}/funcs_000.cpp" "${gen_dir}/dispatch.cpp" "${gen_dir}/funcs.h"
    COMMAND bs_fixture_gen "${gen_dir}" ${inline}
    DEPENDS bs_fixture_gen
    COMMENT "Gerando C++ do programa sintetico (inline_pool=${inline})")
  add_executable(bs_codegen_exec_${inline} codegen/test_exec.cpp "${gen_dir}/funcs_000.cpp" "${gen_dir}/dispatch.cpp")
  target_include_directories(bs_codegen_exec_${inline} PRIVATE "${gen_dir}")
  target_link_libraries(bs_codegen_exec_${inline} PRIVATE bs_runtime)
  add_test(NAME codegen_exec_${inline} COMMAND bs_codegen_exec_${inline})
endforeach()

# N0: interfaces nativas compilam sozinhas e nao dependem do Dreamcast.
add_test(NAME n0_native_api COMMAND bs_native_api_check)
add_test(NAME n0_native_limpo COMMAND ${CMAKE_COMMAND} -DROOT=${PROJECT_SOURCE_DIR} -P ${CMAKE_CURRENT_SOURCE_DIR}/n0/check_native_clean.cmake)

# N0: fechamento da fronteira declarada e catraca das metricas sobre o 1ST_READ.BIN real
# (game-data/, de bs-extract); SKIP sem ele. Falha se o jogo passar a chamar o SDK fora de
# config/fronteiras_us.toml, acessar hardware, ou se uma metrica de dependencia piorar.
add_test(NAME n0_fechamento
         COMMAND ${CMAKE_COMMAND} -DHWSCAN=$<TARGET_FILE:bs-hwscan> -DROOT=${PROJECT_SOURCE_DIR}
                 -DOUT=${CMAKE_CURRENT_BINARY_DIR}/n0_hwscan -P ${CMAKE_CURRENT_SOURCE_DIR}/n0/run_fechamento.cmake)
set_tests_properties(n0_fechamento PROPERTIES SKIP_REGULAR_EXPRESSION "SKIP:")

# Registro de falhas do executavel: cada modo derruba um processo e o log tem de dizer onde (codigo, VBlank e pilha)
if(WIN32)
  add_executable(bs_falhas_test unit/test_falhas.cpp ${PROJECT_SOURCE_DIR}/app/platform_win.cpp)
  target_compile_features(bs_falhas_test PRIVATE cxx_std_20)
  target_link_libraries(bs_falhas_test PRIVATE shell32 ole32)
  foreach(caso "leitura|0xC0000005 nao tratada.*leitura do endereco 0x10" "salto|0xC0000005 nao tratada.*execucao do endereco 0x0"
               "pilha|0xC00000FD nao tratada" "excecao|(teste de falha|0xE06D7363|0x20474343)" "fibra|0xC0000005 nao tratada")
    string(REGEX REPLACE "^([a-z]+)\\|.*$" "\\1" modo "${caso}")
    string(REGEX REPLACE "^[a-z]+\\|" "" esperado "${caso}")
    add_test(NAME falha_${modo} COMMAND bs_falhas_test ${modo})
    set_tests_properties(falha_${modo} PROPERTIES TIMEOUT 60
      PASS_REGULAR_EXPRESSION "ERRO FATAL.*${esperado}.*VBlank apresentado 1234.*em bs_falhas_test.exe\\+0x")
  endforeach()
  add_test(NAME falha_travado COMMAND bs_falhas_test travado)
  set_tests_properties(falha_travado PROPERTIES TIMEOUT 60
    PASS_REGULAR_EXPRESSION "amostra 1.*em bs_falhas_test.exe\\+0x.*amostra 2.*amostra 3.*em bs_falhas_test.exe\\+0x")
  # a etapa dos destrutores espera o atexit de 60 ms: dois digitos no minimo, comecando em 5 ou mais, ou tres digitos
  add_test(NAME encerramento_etapas COMMAND bs_falhas_test encerramento)
  set_tests_properties(encerramento_etapas PROPERTIES TIMEOUT 60 FAIL_REGULAR_EXPRESSION "antes do pedido"
    PASS_REGULAR_EXPRESSION "encerramento. inicio.*primeira: [0-9]+ ms.*atexit.*destrutores e dispositivo de video: ([5-9][0-9]|[0-9][0-9][0-9]+) ms.*fim do programa")
  add_test(NAME falha_travado_regras COMMAND bs_falhas_test regras)
  add_test(NAME falha_log_anterior COMMAND bs_falhas_test rotacao ${CMAKE_CURRENT_BINARY_DIR}/falha_log)
endif()

# N2 (D6): dependencias de cabecalho registradas e build incremental que recompila (MSVC + Ninja).
if(MSVC AND CMAKE_GENERATOR MATCHES "Ninja")
  add_test(NAME n2_build_incremental
           COMMAND ${CMAKE_COMMAND} -DNINJA=${CMAKE_MAKE_PROGRAM} -DBIN=${PROJECT_BINARY_DIR}
                   -DCXX=${CMAKE_CXX_COMPILER} -DWORK=${CMAKE_CURRENT_BINARY_DIR}/n2_incremental
                   -DSRCDEPS=${PROJECT_SOURCE_DIR}/tools/build/msvc_srcdeps.cmake
                   -P ${CMAKE_CURRENT_SOURCE_DIR}/n2/check_build_incremental.cmake)
  set_tests_properties(n2_build_incremental PROPERTIES SKIP_REGULAR_EXPRESSION "SKIP:")
endif()

# N0: a leitura de CDI fica fora do produto (alvo bs_runtime_cdi); conferido no mapa do linker.
if(TARGET bluestinger AND MSVC)
  add_test(NAME n0_produto_sem_cdi
           COMMAND ${CMAKE_COMMAND} -DMAP=$<TARGET_FILE_DIR:bluestinger>/bluestinger.map
                   -P ${CMAKE_CURRENT_SOURCE_DIR}/n0/check_product_map.cmake)
endif()

# N8.2: papeis do runtime, objetos no mapa do linker e recusa das variaveis de validacao no produto
if(TARGET bluestinger AND MSVC)
  if(BS_VALIDACAO)
    set(_bs_validacao ON)
  else()
    set(_bs_validacao OFF)
  endif()
  add_test(NAME n8_produto_papeis
           COMMAND ${CMAKE_COMMAND} -DPAPEIS=${CMAKE_BINARY_DIR}/runtime_papeis.txt -DMANIFESTO=${CMAKE_BINARY_DIR}/runtime_manifesto.tsv
                   -DMAP=$<TARGET_FILE_DIR:bluestinger>/bluestinger.map -DEXE=$<TARGET_FILE:bluestinger>
                   -DVALIDACAO=${_bs_validacao} -P ${CMAKE_CURRENT_SOURCE_DIR}/n8/check_papeis.cmake)
  set_tests_properties(n8_produto_papeis PROPERTIES TIMEOUT 120)
endif()

# Sem janelas modais (assert do CRT de Debug, abort, falha de acesso): o teste falha no stderr em vez de
# esperar um clique e prender o ctest/regressao (tests/sem_dialogos.cpp).
set(_bs_dialogos bs_unit_tests bs_instalador_tests bs_audio_tests bs_localization_tests bs_real_disc_test bs_runtime_data_test bs_analysis_real_test
          bs_fixture_gen bs_codegen_exec_0 bs_codegen_exec_1 bs_render_tests)
if(WIN32)
  list(APPEND _bs_dialogos bs_video_tests bs_ui_tests)
endif()
foreach(t ${_bs_dialogos})
  target_sources(${t} PRIVATE sem_dialogos.cpp)
endforeach()
# A prova: falha de proposito (assert do vetor no Debug, abort no Release); passa so se a mensagem chegar a saida
# dentro do limite (com a janela modal, estouraria o tempo)
if(WIN32)
add_executable(bs_sem_dialogos_prova sem_dialogos_prova.cpp sem_dialogos.cpp)
add_test(NAME sem_dialogos COMMAND bs_sem_dialogos_prova)
set_tests_properties(sem_dialogos PROPERTIES TIMEOUT 60
                     PASS_REGULAR_EXPRESSION "vector subscript out of range|sem_dialogos: abort \\(Release\\)")
endif()

# Limite de tempo por teste (s), pela duracao medida em 2026-10-20 (com disco; entre parenteses) com folga larga:
# so pega travamento. O preset do ctest da 900 s aos testes sem limite proprio.
set_tests_properties(unit PROPERTIES TIMEOUT 300)
if(WIN32)
  set_tests_properties(video ui PROPERTIES TIMEOUT 300)
endif()
#                   # (6,7 s / 2,7 s / 5,2 s)
set_tests_properties(audio localization PROPERTIES TIMEOUT 300)                         # (< 1 s)
set_tests_properties(render PROPERTIES TIMEOUT 300)                          # (4,4 s no Debug, 2026-10-25)
set_tests_properties(real_disc codegen_exec_0 codegen_exec_1 n0_native_api n0_native_limpo PROPERTIES TIMEOUT 120)  # (< 0,2 s)
set_tests_properties(analysis_real PROPERTIES TIMEOUT 300)                   # (2,9 s)
set_tests_properties(runtime_data n0_fechamento PROPERTIES TIMEOUT 600)      # (23,8 s / 20,0 s)
if(TEST n2_build_incremental)
  set_tests_properties(n2_build_incremental PROPERTIES TIMEOUT 900)          # (6,2 s; compila: folga para cache frio)
endif()
if(TEST n0_produto_sem_cdi)
  set_tests_properties(n0_produto_sem_cdi PROPERTIES TIMEOUT 120)            # (0,2 s)
endif()
