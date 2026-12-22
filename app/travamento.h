#pragma once
// Travamento do jogo com a janela viva (relato de 2026-12: a imagem parou, o menu de pausa abria e fechava e o VBlank era
// sempre o mesmo). A thread da janela chama update() a cada volta; o primeiro intervalo de kSeconds sem VBlank novo, fora da
// pausa, vira um registro no log. So observa: nada aqui muda o jogo.
#include <cstdint>

namespace bs {

class StallDetector {
public:
    enum class Event { None, Stalled, Recovered };
    static constexpr double kSeconds = 5.0;  // uma carga ou um shader novo leva menos que isso
    static constexpr double kGap     = 1.0;  // a propria janela parou (PC suspenso, caixa de mensagem): a contagem recomeca
    static constexpr int    kMax     = 3;    // registros por execucao

    Event update(uint64_t vblank, bool paused, double now) {
        const bool gap = now - last_ > kGap;
        last_          = now;
        if (vblank != vblank_) {
            vblank_ = vblank, since_ = now;
            if (!stalled_) return Event::None;
            stalled_ = false;
            return Event::Recovered;
        }
        if (stalled_) return Event::None;
        // 0: o jogo ainda nao comecou (ou reiniciou pelo menu)
        if (paused || gap || !vblank) since_ = now;
        if (now - since_ < kSeconds || count_ >= kMax) return Event::None;
        stalled_ = true, ++count_;
        return Event::Stalled;
    }

private:
    uint64_t vblank_ = 0;
    double   since_ = 0, last_ = 0;
    bool     stalled_ = false;
    int      count_ = 0;
};

// A janela presa com o jogo andando (a imagem para e o som continua: apresentacao ou driver de video). `beat` e a hora da
// ultima volta do laco da janela; `excused`: parada esperada (o relatorio do F5 aberto). O limite e maior porque segurar a
// barra de titulo tambem para o laco.
class WindowStall {
public:
    static constexpr double kSeconds = 15.0;
    bool update(double beat, bool excused, double now) {
        const bool gap = now - last_ > StallDetector::kGap;
        last_          = now;
        if (excused || gap || beat != beat_) beat_ = beat, since_ = now;
        if (done_ || now - since_ < kSeconds) return false;
        return done_ = true;  // um por execucao
    }

private:
    double beat_ = 0, since_ = 0, last_ = 0;
    bool   done_ = false;
};

} // namespace bs
