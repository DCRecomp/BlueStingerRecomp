// N8 (E7): negativo da store queue. Nas rotas do jogo nenhuma passada do servidor do CRI tem efeito so pela store
// queue, e o negativo pular6s do test_efeito saia como "nao exercitado". Aqui a passada e montada de proposito, com a
// store queue de verdade: outra passada encheu a fila, e esta so descarrega, regravando na RAM o valor que ja estava la.
// Encher a fila passa por hwWrite, entao uma passada que enche e descarrega e vista ate pelo detector cego: por isso a
// situacao nao aparece no jogo.
// N8 (E7): store queue negative. No pass on the game's routes has an effect through the store queue alone, so the
// pular6s negative was reported as "not exercised". Here such a pass is built on purpose with the real store queue: an
// earlier pass filled it and this one only flushes. Filling goes through hwWrite, so a pass that fills and flushes is
// seen even by the blind detector, which is why this does not happen in the game.
#include "test.h"

#include "cpu/sh4_mem.h"
#include "cpu/sh4_runtime.h"
#include "cpu/write_watch.h"
#include "cri_idle.h"
#include "memory/effect_counters.h"
#include "memory/pass_effect.h"
#include "memory/sh4_sq.h"

#include <cstring>
#include <vector>

using namespace bs;
namespace cri = bs::transitional::cri;

namespace {

constexpr size_t kBytes = 16u << 20;

struct Pass {
    uint8_t*   ram = cri::alloc_watched_ram(kBytes);
    Sh4Context c;
    Pass() {
        c.ram   = ram;
        c.r[15] = 0x8CF00000;
        sh4_sq_reset();
        sh4_write32(&c, 0xFF000038, 0x0C);  // QACR0: area 3 (RAM)
        for (uint32_t i = 0; i < 8; ++i) sh4_write32(&c, 0x8CE48D00 + 4 * i, i + 1);
    }
    ~Pass() {
        sh4_sq_reset();
        cri::free_watched_ram(ram);
    }
    void fill(uint32_t first) {  // enche a store queue com first..first+7 (cada escrita conta como hwWrite)
        for (uint32_t i = 0; i < 8; ++i) sh4_write32(&c, 0xE0E48D00 + 4 * i, first + i);
    }
    void flush() { sh4_sq_flush(&c, 0xE0E48D00); }
};

} // namespace

BS_TEST(e7_descarga_de_sq_e_o_unico_efeito_da_passada) {
    Pass p;
    p.fill(1);
    const std::vector<uint8_t> before(p.ram, p.ram + kBytes);
    const EffectCounters e0 = g_effects;
    g_ww    = WriteWatch{};
    g_ww.on = true;
    p.flush();
    g_ww.on = false;
    PassEffect e;
    e.netRam     = std::memcmp(before.data(), p.ram, kBytes) != 0;
    e.hwWrites   = g_effects.hwWrites - e0.hwWrites;
    e.hostWrites = g_effects.hostWrites - e0.hostWrites;
    e.sqFlushes  = g_effects.sqFlushes - e0.sqFlushes;
    BS_CHECK(e.netRam == 0 && e.hwWrites == 0 && e.hostWrites == 0 && e.sqFlushes == 1);
    if (kWriteWatchBuilt)  // no build de investigacao, a sonda do proprio cri_diag ve o mesmo
        BS_CHECK(g_ww.sqFlushes == 1 && g_ww.ramWrites == 8 && ww_net_changes(p.ram) == 0 && g_ww.hwWrites == 0);
    g_ww = WriteWatch{};
    // o completo ve o efeito; o cego a store queue (pular6s) deixa passar; o cego a RAM (pular6r) ainda ve
    BS_CHECK(pass_has_effect(e));
    BS_CHECK(!pass_has_effect(e, EffectBlind::StoreQueue));
    BS_CHECK(pass_has_effect(e, EffectBlind::Ram));
    BS_CHECK(pass_effect_sq_only(e));
}

BS_TEST(e7_regra_do_efeito_por_fonte) {
    BS_CHECK(!pass_has_effect({}) && !pass_effect_sq_only({}));
    PassEffect ram{.netRam = 1}, hw{.hwWrites = 1}, host{.hostWrites = 1}, disc{.disc = true}, tmu{.tmu = true};
    for (const PassEffect& e : {ram, hw, host, disc, tmu}) {
        BS_CHECK(pass_has_effect(e) && pass_has_effect(e, EffectBlind::StoreQueue) && !pass_effect_sq_only(e));
        PassEffect both = e;
        both.sqFlushes  = 1;
        BS_CHECK(!pass_effect_sq_only(both));
    }
    BS_CHECK(!pass_has_effect(ram, EffectBlind::Ram));
}

// O detector que o produto usa para bloquear a thread 3: a mesma passada nao pode contar como ociosa.
BS_TEST(e7_detector_do_produto_ve_a_store_queue) {
    Pass p;
    cri::IdleDetector d(p.ram, kBytes, false);
    p.fill(1);
    BS_CHECK(!d.idle(&p.c));  // linha de base
    BS_CHECK(d.idle(&p.c));   // nada aconteceu: ociosa
    p.flush();
    BS_CHECK(!d.idle(&p.c));  // so a descarga
    BS_CHECK(d.stats().effectOther == 1 && d.stats().effectRam == 0 && d.stats().eventDuring == 0);
    BS_CHECK(d.idle(&p.c));
    p.fill(9);
    p.flush();                // agora a descarga muda a RAM
    BS_CHECK(!d.idle(&p.c) && d.stats().effectRam == 1);
}
