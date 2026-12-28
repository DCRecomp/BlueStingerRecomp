// O atalho LB + RB da gravacao de problema (app/atalho_gravacao.h): quando dispara e, principalmente, quando nao.
#include "test.h"

#include "atalho_gravacao.h"

using bs::RecordShortcut;

BS_TEST(atalho_gravacao_dispara_uma_vez_por_aperto) {
    RecordShortcut s;
    s.button(7, true, true, 10.0);
    s.button(7, false, true, 10.4);
    BS_CHECK(!s.tick(11.8, true));  // conta desde o segundo botao
    const auto id = s.tick(11.9, true);
    BS_CHECK(id && *id == 7);
    BS_CHECK(!s.tick(12.0, true) && !s.tick(60.0, true));  // continua segurando
    s.button(7, true, false, 60.0), s.button(7, true, true, 60.1);  // soltar um ja rearma
    BS_CHECK(!s.tick(61.5, true) && s.tick(61.7, true));
}

BS_TEST(atalho_gravacao_nao_dispara_sem_querer) {
    RecordShortcut s;
    s.button(1, true, true, 0);
    BS_CHECK(!s.tick(30, true));  // um botao so
    s.button(1, false, true, 30), s.button(1, false, false, 31.4);
    BS_CHECK(!s.tick(40, true));  // os dois, por pouco tempo
    s.button(2, false, true, 40);
    BS_CHECK(!s.tick(50, true));  // LB num controle e RB no outro
    s.button(1, false, true, 50);
    s.removed(1);
    BS_CHECK(!s.tick(60, true));  // o controle saiu
    // apertar os dois entre duas voltas lentas nao conta o tempo parado se ja foram soltos
    s.button(3, true, true, 60), s.button(3, false, true, 60), s.button(3, true, false, 60);
    BS_CHECK(!s.tick(70, true));
}

BS_TEST(atalho_gravacao_bloqueado_gasta_o_aperto) {
    RecordShortcut s;
    s.button(1, true, true, 0), s.button(1, false, true, 0);
    BS_CHECK(!s.tick(0.5, false));  // no menu de configuracoes, ou desligado
    BS_CHECK(!s.tick(9, true));     // saiu do menu ainda segurando
    s.button(1, true, false, 9), s.button(1, true, true, 9);
    BS_CHECK(s.tick(10.5, true));
}
