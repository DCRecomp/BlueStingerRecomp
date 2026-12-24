#pragma once
// Velocidade aproximada do processador, medida uma vez por segundo na thread da janela (relato 227097: o mesmo jogo, com as
// mesmas opcoes, ficou varias vezes mais lento no meio da sessao, e o log nao dizia se o PC tinha reduzido a velocidade por
// energia ou temperatura). Uma cadeia de multiplicar e somar, em que cada passo espera o anterior, custa 4 ciclos por passo
// nos processadores x86-64 atuais: o tempo dela da a frequencia do nucleo. So diagnostico: nada no jogo depende disto.
#include <algorithm>
#include <chrono>
#include <cstdint>

namespace bs {

// ~0,1 ms; a melhor de tres, porque o sistema pode interromper uma delas
inline double measure_cpu_ghz() {
    constexpr uint32_t       kSteps = 30000;
    static volatile uint64_t seed   = 1;
    // lidos na hora: com constantes, o compilador junta varios passos num so e a conta dos ciclos sai errada
    static volatile uint64_t mul = 6364136223846793005ull, add = 1442695040888963407ull;
    const uint64_t           m = mul, a = add;
    double                   best   = 0;
    for (int k = 0; k < 3; ++k) {
        uint64_t   x  = seed;
        const auto t0 = std::chrono::steady_clock::now();
        for (uint32_t i = 0; i < kSteps; ++i) x = x * m + a;
        const double ns = std::chrono::duration<double, std::nano>(std::chrono::steady_clock::now() - t0).count();
        seed            = x;
        if (ns > 0) best = std::max(best, 4.0 * kSteps / ns);
    }
    return best;
}

} // namespace bs
