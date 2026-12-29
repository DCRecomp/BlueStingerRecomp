#pragma once
// Quanto falta para o proximo campo de video. A conta do ritmo usa inteiros sem sinal (o periodo e o numero do VBlank).
// Se o sistema interrompe a thread entre ver que falta tempo e calcular a espera, o alvo ja passou e "alvo - agora" da a
// volta: vira a maior espera possivel, e o Sleep do Windows (32 bits de ms) dorme 24 dias. Foi o travamento da v0.9.7-18 na
// tela de titulo: o jogo parado e a janela presa no fechamento, esperando essa thread. Aqui a conta tem sinal: alvo
// passado da zero.
#include <chrono>

namespace bs {

template <class Target>
std::chrono::nanoseconds field_wait(const Target& target, std::chrono::steady_clock::time_point now) {
    using Ns      = std::chrono::nanoseconds;  // com sinal
    const auto ns = std::chrono::duration_cast<Ns>(target.time_since_epoch()) - std::chrono::duration_cast<Ns>(now.time_since_epoch());
    return ns > Ns::zero() ? ns : Ns::zero();
}

} // namespace bs
