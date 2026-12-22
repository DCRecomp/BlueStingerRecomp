// O registro de lentidao (app/lentidao.h): quando grava, quando fica quieto e os custos do trecho.
#include "test.h"

#include "lentidao.h"

#include <cmath>

namespace {
constexpr double kNtsc = 60000.0 / 1001.0;

struct Run {
    bs::SlowDetector d;
    bs::SlowSample   s;
    double           now = 100, fields = 0;
    bs::SlowDetector::Slow last;
    // `seconds` de janela a 60 voltas por segundo, com o jogo a `rate` campos por segundo; devolve quantas linhas sairam
    int play(double seconds, double rate, bool paused = false) {
        int lines = 0;
        for (int i = 0; i < int(seconds * 60); ++i) {
            now += 1.0 / 60;
            if (!paused) {
                const uint64_t before = s.vblank;
                fields += rate / 60, s.vblank = uint64_t(fields);
                const double n = double(s.vblank - before);
                s.workMs += 25 * n, s.gpuMs += 9 * n, s.renders += s.vblank - before, s.overBudget += s.vblank - before;
            }
            s.presentMs += 2, ++s.shown;
            if (const auto r = d.update(s, paused, kNtsc, now); r.found) last = r, ++lines;
        }
        return lines;
    }
};
}  // namespace

BS_TEST(lentidao_ritmo_do_console_fica_quieto) {
    Run r;
    BS_CHECK(r.play(120, kNtsc) == 0);
    BS_CHECK(r.play(120, 58) == 0);  // 97%: dentro da folga
}

BS_TEST(lentidao_grava_o_ritmo_e_os_custos_do_trecho) {
    Run r;
    r.play(30, kNtsc);
    BS_CHECK(r.play(25, 30) == 1);
    BS_CHECK(r.last.rate > 28 && r.last.rate < 56);
    BS_CHECK(r.play(60, 30) == 1);
    BS_CHECK(std::fabs(r.last.rate - 30) < 0.5);
    BS_CHECK(std::fabs(r.last.d.workMs / double(r.last.d.vblank) - 25) < 0.01);
    BS_CHECK(std::fabs(r.last.d.gpuMs / double(r.last.d.renders) - 9) < 0.01);
    BS_CHECK(std::fabs(r.last.d.presentMs / double(r.last.d.shown) - 2) < 0.01);
    BS_CHECK(r.last.d.overBudget == r.last.d.vblank);
}

BS_TEST(lentidao_pausa_janela_parada_e_jogo_parado_nao_contam) {
    Run r;
    r.play(5, kNtsc);
    BS_CHECK(r.play(60, 0, true) == 0);   // pausado
    BS_CHECK(r.play(9, 30) == 0);         // lento por menos que o trecho, contado do fim da pausa
    r.now += 30;                          // a janela ficou minimizada
    BS_CHECK(r.play(9, 30) == 0);
    r.play(1, 0, true);
    BS_CHECK(r.play(60, 0) == 0);         // travado: outro registro
}

BS_TEST(lentidao_limita_as_linhas_e_aceita_o_jogo_recomecar) {
    Run r;
    BS_CHECK(r.play(3600, 20) == bs::SlowDetector::kMax);
    Run n;
    n.play(15, kNtsc);
    n.s = {}, n.fields = 0;  // novo jogo pelo menu: os totais voltam a zero
    BS_CHECK(n.play(30, kNtsc) == 0);
}
