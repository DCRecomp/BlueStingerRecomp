#pragma once
// O atalho do controle para a gravacao de problema: segurar LB e RB juntos, no mesmo controle, por kHold segundos. So
// observa os botoes (nada e tirado do jogo) e dispara uma vez por aperto: para repetir, e preciso soltar. Sem SDL nem
// relogio proprio (testes: tests/unit/test_atalho_gravacao.cpp).
#include <cstdint>
#include <map>
#include <optional>

namespace bs {

class RecordShortcut {
public:
    static constexpr double kHold = 1.5;  // segundos: longo o bastante para nao sair num aperto casual

    void button(uint32_t pad, bool left, bool down, double now) {
        State& s = pads_[pad];
        (left ? s.l : s.r) = down;
        if (s.l && s.r) {
            if (s.since < 0) s.since = now;
        } else {
            s.since = -1, s.spent = false;
        }
    }
    void removed(uint32_t pad) { pads_.erase(pad); }

    // A cada volta do laco, depois dos eventos. allowed = false (desligado, ou um menu usa os botoes) gasta o aperto em
    // curso: sair do menu ainda segurando nao dispara. Devolve o controle que disparou.
    std::optional<uint32_t> tick(double now, bool allowed) {
        std::optional<uint32_t> fired;
        for (auto& [id, s] : pads_) {
            if (s.since < 0 || s.spent) continue;
            if (!allowed) s.spent = true;
            else if (now - s.since >= kHold) s.spent = true, fired = id;
        }
        return fired;
    }

private:
    struct State {
        bool   l = false, r = false, spent = false;
        double since = -1;  // quando os dois ficaram apertados
    };
    std::map<uint32_t, State> pads_;
};

} // namespace bs
