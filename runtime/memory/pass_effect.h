#pragma once
// N8 (E7): a regra que decide se um trecho do guest (uma passada do servidor do CRI) teve efeito. Fica fora de
// runtime/debug/cri_diag.cpp para que o negativo da store queue seja provado por teste unitario
// (tests/unit/test_efeito_sq.cpp): nas rotas do jogo nenhuma passada tem efeito so pela store queue, e o modo
// pular6s nunca chegava a ser exercitado.
// N8 (E7): the rule that decides whether a guest section (one pass of the CRI server) had an effect. It lives outside
// cri_diag.cpp so that the store queue negative can be proven by a unit test: on the game's routes no pass has an
// effect through the store queue alone, so the pular6s mode was never exercised.
#include <cstdint>

namespace bs {

struct PassEffect {
    uint64_t netRam = 0;      // palavras da RAM com valor final diferente do inicial
    uint64_t hwWrites = 0;    // MMIO, VRAM, AICA
    uint64_t hostWrites = 0;  // provedores nativos na RAM do guest
    uint64_t sqFlushes = 0;   // descargas de store queue
    bool     disc = false;    // mudou o estado do GD-ROM
    bool     tmu = false;     // mudou o estado do TMU
};

// Negativos: detectores errados de proposito, cegos a uma das fontes.
enum class EffectBlind { None, Ram, StoreQueue };

constexpr bool pass_has_effect(const PassEffect& e, EffectBlind blind = EffectBlind::None) {
    return (blind != EffectBlind::Ram && e.netRam) || e.hwWrites || e.hostWrites ||
           (blind != EffectBlind::StoreQueue && e.sqFlushes) || e.disc || e.tmu;
}

// Efeito so pela store queue: a unica situacao que distingue o detector completo do cego a ela.
constexpr bool pass_effect_sq_only(const PassEffect& e) {
    return pass_has_effect(e) && !pass_has_effect(e, EffectBlind::StoreQueue);
}

} // namespace bs
