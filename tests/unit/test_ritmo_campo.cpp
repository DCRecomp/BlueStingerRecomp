// app/ritmo_campo.h: a espera do campo nunca da a volta quando o alvo passa entre as duas leituras do relogio
#include "test.h"

#include "ritmo_campo.h"

#include <cstdint>

BS_TEST(ritmo_campo_alvo_que_acabou_de_passar) {
    using Clock = std::chrono::steady_clock;
    using Ns    = std::chrono::nanoseconds;
    // o mesmo tipo do alvo em GameHost::vblank: inicio + periodo x VBlank (uint64_t)
    constexpr auto          kField = Ns(1000000000ull * 1001 / 60000);
    const Clock::time_point epoch{std::chrono::duration_cast<Clock::duration>(std::chrono::seconds(460000))};
    const uint64_t          n      = 11537;
    const auto              target = epoch + kField * n;
    const auto              at     = [&](int64_t offsetNs) {
        return Clock::time_point(std::chrono::duration_cast<Clock::duration>(
            epoch.time_since_epoch() + Ns(kField.count() * int64_t(n)) + Ns(offsetNs)));
    };
    // negativo: a conta direta, com o alvo 1 us atras, passa de 200 anos (a causa do travamento)
    const auto direct = target - at(1000);
    BS_CHECK(direct > std::chrono::hours(24 * 365 * 200));
    BS_CHECK(bs::field_wait(target, at(1000)) == Ns::zero());
    BS_CHECK(bs::field_wait(target, at(0)) == Ns::zero());
    BS_CHECK(bs::field_wait(target, at(300000000)) == Ns::zero());
    // e o ritmo normal nao muda
    BS_CHECK(bs::field_wait(target, at(-1000)) == Ns(1000));
    BS_CHECK(bs::field_wait(target, at(-16683333)) == Ns(16683333));
}
