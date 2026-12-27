#pragma once
// Tempo de cada etapa do encerramento, no log do jogo. Cada linha sai quando a etapa acaba e vai na hora para o log: se o jogo
// demorar ou ficar preso ao fechar, a etapa que falta (ou a mais longa) mostra onde. O que vem depois de "fim do programa" e do
// Windows e do driver de video, e so se mede de fora (STATUS.md, 2026-12-27).
// *Time of each shutdown stage, in the game log. Each line is written when the stage ends: if closing is slow or hangs, the
// missing or longest stage shows where. What comes after "fim do programa" belongs to Windows and the video driver.*
#include <chrono>
#include <cstdio>

namespace bs::platform {

struct ExitClock {
    using Clock = std::chrono::steady_clock;
    bool              on = false;  // so depois do pedido de saida: --version e outros usos curtos nao escrevem nada
    Clock::time_point start, last;
};
inline ExitClock g_exit_clock;  // constante e sem destrutor: vale tambem durante o _cexit

inline void exit_begin() {
    if (g_exit_clock.on) return;
    g_exit_clock.on = true;
    g_exit_clock.start = g_exit_clock.last = ExitClock::Clock::now();
    std::fprintf(stderr, "[encerramento] inicio\n");
    std::fflush(stderr);
}

inline void exit_stage(const char* name) {
    if (!g_exit_clock.on) return;
    const auto now = ExitClock::Clock::now();
    const auto ms  = [](auto d) { return static_cast<long long>(std::chrono::duration_cast<std::chrono::milliseconds>(d).count()); };
    std::fprintf(stderr, "[encerramento] %s: %lld ms (total %lld ms)\n", name, ms(now - g_exit_clock.last), ms(now - g_exit_clock.start));
    std::fflush(stderr);
    g_exit_clock.last = now;
}

} // namespace bs::platform