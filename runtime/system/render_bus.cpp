// N8.7 (docs/N8-7-KAMUI.md, incremento 4d): no produto, o render pedido por STARTRENDER (pvr/pvr_render.h) e a passagem
// nativa (runtime/kamui/render_pass) sobre o estado do quadro (pvr_reg, o FrameState do 3a) e a memoria das
// texturas (texture_memory/vram_touch, a TextureHeap do 3b): tamanho, fundo, parametros do quadro, Region Array, as
// listas do Kamui pelo ListSink para a IR, o desenho pela IR (o PvrListRenderer, transitional/render_core) e a gravacao
// no framebuffer. O rasterizador de referencia (pvr/pvr_render.cpp, com o caminho do TA) fica na validacao.
#include "cpu/hud_scope.h"
#include "pvr/pvr_render.h"

#include "cpu/sh4_runtime.h"
#include "pvr/pvr_regs.h"
#include "pvr/ta.h"
#include "pvr/vram.h"
#include "kamui/render_pass.h"
#include "render/soft/soft_raster.h"
#include "system/graphics_ports.h"

#include <chrono>
#include <cstdio>
#include <cstdlib>
#include <vector>

namespace bs {
namespace {

using kamui::RenderPass;

PvrListRenderer* g_renderer = nullptr;

// 60 FPS, passo F1: o render em voo; os registradores da gravacao no framebuffer sao os do STARTRENDER dele
struct InFlight {
    uint32_t              w = 0, h = 0;
    std::vector<uint32_t> color;
    uint32_t              ctrl = 0, stride = 0, sof = 0, xclip = 0, yclip = 0;
    Sh4Context*           c = nullptr;
} g_flight;

uint32_t flight_reg(void*, uint32_t p) {
    switch (p) {
    case 0x005F8048: return g_flight.ctrl;
    case 0x005F804C: return g_flight.stride;
    case 0x005F8060: return g_flight.sof;
    case 0x005F8068: return g_flight.xclip;
    default: return g_flight.yclip;  // 0x005F806C
    }
}

[[noreturn]] void not_drawn(Sh4Context* c) {
    sh4_fatal(c, "render sem o renderizador sobre a IR (o caminho do TA saiu do produto no N8.7)", c ? c->pc : 0, 0);
}

uint32_t reg(void*, uint32_t p) { return pvr_reg(p); }
void     touch(void*, uint32_t off, uint32_t n) { vram_touch(off, n); }

void note(const char* what) {
    static std::vector<const char*> seen;
    for (const char* s : seen)
        if (s == what) return;
    seen.push_back(what);
    std::fprintf(stderr, "[render] ainda nao suportado: %s (omitido)\n", what);
}

uint32_t background() {
    const RenderPass::Background b = RenderPass::background(reg, nullptr, texture_memory());
    if (b.textured) note("fundo com textura");
    return b.color;
}

} // namespace

RenderPending g_render_pending;

void render_flush() {
    if (!g_render_pending.active) return;
    g_render_pending.active = false;  // antes: o que vem abaixo le e grava a memoria
    const native::render::soft::FpEnv fpEnv;
    if (!g_renderer || !g_renderer->render_finish(g_flight.w, g_flight.h, g_flight.color)) not_drawn(g_flight.c);
    RenderPass::write_back(flight_reg, nullptr, g_flight.color, g_flight.w, g_flight.h, texture_memory_raw(), touch);
}

void pvr_render_set_renderer(PvrListRenderer* renderer) {
    render_flush();  // com o renderizador que o comecou
    g_renderer = renderer;
}
uint32_t pvr_background_color() { return background(); }

native::render::FrameParams pvr_frame_params(uint32_t width, uint32_t height) {
    return RenderPass::frame_params(reg, nullptr, width, height, background());
}

std::string pvr_render_pass_summary() { return {}; }  // a comparacao com o rasterizador de referencia so na validacao

RenderStats render_pass_run(Sh4Context* c) {
    render_flush();     // um render em voo por vez
    hud_render_tick();  // N9.5 fase 3B: a idade das marcas de HUD
    const native::render::soft::FpEnv fpEnv;  // ambiente fixo nesta thread (os workers instalam o seu)
    RenderStats                       st;
    const RenderPass::Size            sz = RenderPass::size(reg, nullptr);
    st.width = sz.width, st.height = sz.height;
    // o fundo pelo plano de ISP_BACKGND_T (o alfa e sempre 0xFF), antes do Region Array, como antes
    const uint32_t bg = background() & 0xFFFFFF;
    // ISP_FEED_CFG (0x098) bit 0: 1 = pre-sort (translucidos na ordem de submissao), 0 = autosort por pixel
    const bool autosort = !(pvr_reg(0x005F8098) & 1);
    if (RenderPass::region_sort_mismatch(reg, nullptr, texture_memory(), autosort))
        note("Region Array com modo de ordenacao por tile diferente do global");
    std::vector<uint32_t> color(size_t(st.width) * st.height, 0xFF000000 | bg);
    // as listas do Kamui direto para a IR (ListSink); os parametros do quadro vem dos registradores
    kamui::ListFrame lf;
    ta_list_sink().build(pvr_frame_params(st.width, st.height), (pvr_reg(0x005F80E4) & 0x1F) * 32, lf);
    st.triangles = lf.triangles, st.sprites = lf.sprites, st.skipped = lf.skipped, st.unsupported = lf.unsupported;
    st.two_volume = lf.two_volume;
    // Diagnostico: BS_RENDER_PROFILE=1 mede as fases (ms); no produto so a decodificacao (o desenho e da IR)
    static const bool prof = std::getenv("BS_RENDER_PROFILE") != nullptr;
    using Clock            = std::chrono::steady_clock;
    auto   tp              = Clock::now();
    double ms[5]           = {};
    ms[0] += std::chrono::duration<double, std::milli>(Clock::now() - tp).count();
    // o produto desenha so pela IR (render_core, Software ou Native). Um render que a IR nao desenhou e erro
    // explicito (nunca um recuo silencioso)
    // 60 FPS, passo F1: a thread do jogo so espera a GPU quando a imagem faz falta (render_flush). Diagnostico:
    // BS_RENDER_ESPERAR=1 espera em cada render, como antes
    static const bool wait    = std::getenv("BS_RENDER_ESPERAR") != nullptr;
    bool              pending = false;
    if (!g_renderer || !(wait ? g_renderer->render_list(lf, st.width, st.height, color)
                              : g_renderer->render_begin(lf, st.width, st.height, color, pending)))
        not_drawn(c);
    // revisao Codex 20261028-115305: um poligono que o PVR desenharia mas a IR nao representa (bump, YUV twiddled,
    // paleta de 4 bits com mipmap, dois volumes) e erro explicito no produto, nunca um quadro publicado sem ele
    if (st.unsupported) {
        static char msg[160];
        std::snprintf(msg, sizeof msg, "render com %u vertices de estados que a IR nao representa (textura bump, YUV twiddled, "
                                       "paleta de 4 bits com mipmap ou dois volumes)", st.unsupported);
        sh4_fatal(c, msg, c ? c->pc : 0, st.unsupported);
    }
    if (pending) {
        g_flight.w = st.width, g_flight.h = st.height, g_flight.c = c;
        g_flight.color.swap(color);
        g_flight.ctrl = pvr_reg(0x005F8048), g_flight.stride = pvr_reg(0x005F804C), g_flight.sof = pvr_reg(0x005F8060);
        g_flight.xclip = pvr_reg(0x005F8068), g_flight.yclip = pvr_reg(0x005F806C);
        RenderPending p;
        p.active = true, p.all = !RenderPass::write_span(flight_reg, nullptr, st.width, st.height, p.off, p.n);
        g_render_pending = p;
        return st;
    }
    RenderPass::write_back(reg, nullptr, color, st.width, st.height, texture_memory(), touch);
    if (prof)
        std::fprintf(stderr, "[perfil] parse %.2f opaca %.2f pt %.2f transl %.2f resolve %.2f ms; fragmentos %zu\n",
                     ms[0], ms[1], ms[2], ms[3], ms[4], size_t(0));
    return st;
}

bool pvr_render_take_fp_violation() { return native::render::soft::take_fp_violation(); }

} // namespace bs
