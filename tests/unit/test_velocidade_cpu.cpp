// app/velocidade_cpu.h: a medida e barata, plausivel e estavel (so diagnostico do log e do F5)
#include "test.h"

#include "velocidade_cpu.h"

#include <cstdio>

BS_TEST(velocidade_cpu_plausivel) {
    const auto   t0  = std::chrono::steady_clock::now();
    const double ghz = bs::measure_cpu_ghz();
    const double ms  = std::chrono::duration<double, std::milli>(std::chrono::steady_clock::now() - t0).count();
    std::printf("  processador ~%.2f GHz, medida de %.2f ms\n", ghz, ms);
    BS_CHECK(ghz > 0.05 && ghz < 12);  // o compilador nao resolveu a cadeia (daria um numero absurdo)
    BS_CHECK(ms < 100);
}
