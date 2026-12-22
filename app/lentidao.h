#pragma once
// Lentidao na maquina do jogador (issue #7: o log nao dizia o ritmo nem quem gasta o tempo). A thread da janela chama
// update() a cada volta; um trecho de kSeconds seguidos de jogo abaixo de kMinimum do ritmo do console vira uma linha no log,
// com os custos medidos no mesmo trecho. So observa: nenhuma opcao muda sozinha.
#include <cstdint>

namespace bs {

// Totais desde o inicio; a linha do log usa a diferenca entre as pontas do trecho.
struct SlowSample {
    uint64_t vblank = 0, overBudget = 0, renders = 0, shown = 0;
    double   workMs = 0, gpuMs = 0, presentMs = 0;
};

class SlowDetector {
public:
    static constexpr double kSeconds = 10.0;  // uma carga ou um shader novo nao enche o trecho
    static constexpr double kMinimum = 0.95;  // do ritmo do console: abaixo disso o som ja falha
    static constexpr double kGap     = 2.0;   // a janela parou (minimizada, PC suspenso, caixa de mensagem): recomeca
    static constexpr double kRepeat  = 60.0;  // entre uma linha e a seguinte
    static constexpr int    kMax     = 10;    // linhas por execucao

    struct Slow {
        bool       found   = false;
        double     seconds = 0, rate = 0;  // rate: campos por segundo no trecho
        SlowSample d;                      // o que aconteceu no trecho
    };

    Slow update(const SlowSample& s, bool paused, double nominal, double now) {
        const bool gap = now - last_ > kGap;
        last_          = now;
        // vblank 0: ainda sem jogo; para tras: o jogo recomecou pelo menu
        if (!started_ || paused || gap || !s.vblank || s.vblank < from_.vblank) {
            started_ = s.vblank && !paused;
            from_ = s, since_ = now;
            return {};
        }
        if (now - since_ < kSeconds) return {};
        Slow r;
        r.seconds = now - since_;
        r.d = {s.vblank - from_.vblank, s.overBudget - from_.overBudget, s.renders - from_.renders, s.shown - from_.shown,
               s.workMs - from_.workMs, s.gpuMs - from_.gpuMs, s.presentMs - from_.presentMs};
        r.rate = double(r.d.vblank) / r.seconds;
        from_ = s, since_ = now;
        // sem VBlank nenhum nao e lentidao: o jogo parou
        if (!r.d.vblank || r.rate >= nominal * kMinimum || count_ >= kMax || (count_ && now - logged_ < kRepeat)) return {};
        r.found = true, logged_ = now, ++count_;
        return r;
    }

private:
    SlowSample from_;
    double     since_ = 0, last_ = 0, logged_ = 0;
    bool       started_ = false;
    int        count_ = 0;
};

} // namespace bs
