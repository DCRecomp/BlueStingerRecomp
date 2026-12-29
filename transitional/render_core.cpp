// N8.7 5a (docs/N8-7-KAMUI.md): o renderizador sobre a IR, nos dois builds: o dispositivo (Vulkan ou software), o cache
// das texturas, a resolucao interna, as estatisticas e o resumo. No produto ele desenha a IR que o ListSink decodificou
// (PvrListRenderer); na validacao o adaptador do decodificador do legado (render_capture.cpp) monta a IR e o chama.
#include "render_core.h"
#include "render/wide_frame.h"
#include "render/material_catalog.h"
#include "render/water.h"
#include "platform/telemetry.h"  // N9.5 fase 5C

#include "debug/gfx_probe.h"
#include "pvr/pvr_regs.h"
#include "pvr/pvr_texture.h"
#include "pvr/ta.h"
#include "memory/sh4_dmac.h"
#include "pvr/holly_intc.h"
#include "pvr/holly_sb.h"
#include "pvr/pvr_video.h"
#include "system/graphics_ports.h"
#include "pvr/vram.h"
#include "render/render_ir.h"
#include "render/texture_convert.h"
#include "render/png_write.h"  // N9.8 fase 8.2: a exportacao das texturas originais (so validacao)
#if BS_VALIDACAO
#include "kamui/draw_class.h"  // N9.5 fase 2: a marca cena/HUD no TSV da proveniencia
#endif

#include <atomic>
#include <chrono>
#include <cmath>
#include <cstdio>
#include <cstdlib>
#include <cstring>
#include <filesystem>
#include <fstream>
#include <utility>

namespace bs::transitional::render_capture {
namespace {

nr::ITextureReplacements* g_replacements = nullptr;  // texturas HD (set_texture_replacements)
Fault                     g_fault        = Fault::None;     // testes do recuo (inject_fault)
float                     g_scale        = 1.f;             // resolucao interna (set_scale)
std::atomic<bool>         g_vkGaveUp{false};              // N9.5 fase 5B: vulkan_gave_up
uint32_t                  g_wide         = 0;               // N9.5 fase 1: largura do quadro largo (set_wide; 0 = 4:3)
bool                      g_ao           = false;           // N9.6 fase 1: oclusao ambiente (set_ambient_occlusion)
nr::AoQuality             g_aoQuality    = nr::AoQuality::Medium;  // a qualidade dela (set_ambient_occlusion_quality)
bool                      g_materials    = false;  // N9.6 fase 2b: o catalogo de materiais (set_materials; so a Remastered)
bool                      g_lighting     = false;  // N9.6 fase 3: a luz das fontes do catalogo (set_lighting)
bool                      g_shadows      = false;  // N9.6 fase 4: as sombras aprimoradas (set_shadows)
nr::WaterQuality          g_water        = nr::WaterQuality::Original;  // N9.7: a agua aprimorada (set_water)
uint32_t                  g_filter       = 0, g_aniso = 16;  // N9.8 fase 8.1: a filtragem das texturas (set_filtering)
bool                      g_edgeAa       = false;  // N9.8 fase 8.3: o antialiasing das bordas (set_edge_antialiasing)
bool                      g_hudMaskDiag  = false;  // N9.8 fase 8.4: so validacao (hud_mask_diagnostic)

std::unique_ptr<Renderer> g_core;

} // namespace

Renderer::~Renderer() { drop_vk(false); }

bool Renderer::draw(uint32_t w, uint32_t h, std::vector<uint32_t>& image, bool* pending) {
    // <render>:<arquivo> guarda um render; N9.7 (o inventario da agua): <inicio>-<fim>/<passo>:<prefixo> guarda os renders
    // do intervalo, de passo em passo, em <prefixo>.<render>.ir
    struct DumpAt {
        uint64_t    first = 0, last = 0, step = 1;
        std::string path;
        bool        range = false;
    };
    static const DumpAt dumpAt = [] {
        DumpAt      d;
        const char* v = std::getenv("BS_RENDER_IR_GUARDAR");
        if (!v || !std::strchr(v, ':')) return d;
        unsigned long long a = 0, b = 0, s = 0;
        if (std::sscanf(v, "%llu-%llu/%llu:", &a, &b, &s) == 3 && a && b >= a && s) d.first = a, d.last = b, d.step = s, d.range = true;
        else d.first = d.last = std::strtoull(v, nullptr, 10);
        d.path = std::strchr(v, ':') + 1;
        return d;
    }();
    const uint64_t rn = st.renders + 1;
    if (dumpAt.first && rn >= dumpAt.first && rn <= dumpAt.last && (rn - dumpAt.first) % dumpAt.step == 0) {
        const std::string path = dumpAt.range ? dumpAt.path + "." + std::to_string(rn) + ".ir" : dumpAt.path;
        std::fprintf(stderr, "[render] IR do render %llu em %s: %s\n", static_cast<unsigned long long>(rn), path.c_str(),
                     save_frame_dump(path, frame) ? "ok" : "FALHOU");
    }
#if BS_VALIDACAO
    if (dumpAt.first && !dumpAt.range && rn == dumpAt.first)  // N9.5 fase 2: a proveniencia ao lado (<arquivo>.origem.tsv)
        std::fprintf(stderr, "[render] proveniencia do render %llu: %s\n", static_cast<unsigned long long>(dumpAt.first),
                     save_frame_origins(dumpAt.path + ".origem.tsv", frame) ? "ok" : "sem origens");
#endif
    // N8.7: o renderizador em software desenha a IR (soft_device), tambem como recuo do Vulkan (o motivo da queda ja
    // foi registrado por vk_render)
    if (g_gfx_probe)  // N8.7 fase 0: render para textura
        for (const TextureKey& k : frame.textures) gfx_probe_texture(k.tcw, k.width, k.height);
    if (mode == Mode::Software) return soft_render(w, h, image);
    if (mode != Mode::Native && mode != Mode::Compare) return false;
    if (pending && mode == Mode::Native) {  // 60 FPS, passo F1
        std::string why;
        if (vk_begin(w, h, &why)) return *pending = true;
        vkOk_ = vk_recover(w, h, image, std::move(why));
        return vkOk_ || soft_render(w, h, image);
    }
    vkOk_ = vk_render(w, h, mode == Mode::Native ? image : vkImage_);
    if (mode == Mode::Native && !vkOk_) return soft_render(w, h, image);
    return mode == Mode::Native && vkOk_;
}

// N8.7 (produto): a IR do ListSink (as listas do Kamui decodificadas direto) substitui a montagem pelos retornos do
// decodificador do legado; o resto (dispositivo, texturas, estatisticas) e o mesmo
bool Renderer::render_list(const bs::kamui::ListFrame& lf, uint32_t w, uint32_t h,
                           std::vector<uint32_t>& image) {
    bool       pending = false;
    const bool ok      = render_begin(lf, w, h, image, pending);
    return pending ? render_finish(w, h, image) : ok;
}

// 60 FPS, passo F1 (docs/N9-PLANO.md secao 19): completa o render de render_begin. Se a GPU falhou, a recuperacao e a de
// sempre, com o numero daquele render (a agua e o pilar dependem dele); as texturas sao relidas da memoria de agora
bool Renderer::render_finish(uint32_t w, uint32_t h, std::vector<uint32_t>& image) {
    --st.renders;
    std::string why;
    vkOk_         = vk_finish(w, h, image, &why) || vk_recover(w, h, image, std::move(why));
    const bool ok = vkOk_ || soft_render(w, h, image);
    ++st.renders;
    return ok;
}

bool Renderer::render_begin(const bs::kamui::ListFrame& lf, uint32_t w, uint32_t h, std::vector<uint32_t>& image,
                            bool& pending) {
    pending = false;
    frame                   = {};
    frame.cl                = lf.cl;
    frame.textures          = lf.textures;
    frame.texture_stride    = lf.texture_stride;
    frame.modifier_params   = lf.modifier_params, frame.modifier_volumes = lf.modifier_volumes;
    frame.modifier_unclosed = lf.modifier_unclosed, frame.skipped_params = lf.skipped_params;
    frame.sprites           = lf.sprites;
    frame.roles             = lf.roles;  // N9.5 fase 3B
    // o que os retornos global/modifier contavam durante a decodificacao
    st.two_volume += lf.global_two_volume, st.volume_bad_instruction += lf.volume_bad_instruction;
    st.volume_mixed_cull += lf.volume_mixed_cull, st.volume_inclusion += lf.volume_inclusion;
    st.volume_exclusion += lf.volume_exclusion, st.volume_or += lf.volume_or;
    const bool ok = draw(w, h, image, &pending);
    st.modifier_unclosed += frame.modifier_unclosed;
    ++st.renders;
    account();
    return ok;
}

// as estatisticas de cada render (desenhos, fog, sombra, volumes)
void Renderer::account() {
    st.draws += frame.cl.draws.size(), st.vertices += frame.cl.vertices.size(), st.sprites += frame.sprites;
    st.modifier_params += frame.modifier_params, st.modifier_volumes += frame.modifier_volumes;
    st.skipped_params += frame.skipped_params;
    const nr::FrameParams& fp = frame.cl.frame;
    for (const nr::Draw& d : frame.cl.draws) {
        const size_t fog = size_t(d.state.fog);
        if (fog < st.fog_draws.size()) {
            ++st.fog_draws[fog];
            if (!st.fog_first_render[fog]) {
                st.fog_first_render[fog] = st.renders;
                if (d.state.fog == nr::Fog::Table) {
                    st.fog_density_first = fp.fog_density, st.fog_color_first = fp.fog_color;
                    for (const uint16_t e : fp.fog_table)
                        st.fog_table_nonzero_first += e != 0,
                            st.fog_table_max_first = std::max<uint32_t>({st.fog_table_max_first, uint32_t(e >> 8), uint32_t(e & 0xFF)});
                }
            }
        }
        if (d.state.shadow) {
            ++st.shadow_draws;
            if (!st.shadow_first_render) st.shadow_first_render = st.renders, st.shadow_scale_first = fp.shadow_scale;
        }
    }
    for (const nr::ModifierVolume& m : frame.cl.modifiers) st.translucent_volumes += m.list == nr::ListType::TranslucentModifier;
    if (!frame.cl.modifiers.empty() && !st.modifier_first_render) st.modifier_first_render = st.renders;
}

HiresImage Renderer::hires_for(std::span<const uint32_t> shown, uint32_t w, uint32_t h) {
    if (hires_.empty()) return {};
    if (g_scale == 1.f && !g_wide) {
        hires_.clear();
        return {};
    }
    // o video pode mostrar so parte das linhas do render (entrelacado: 640 x 476 de um render de 640 x 480): procura a
    // linha do render em que a imagem exibida comeca (ate 8 de deslocamento). N9.5 fase 1: entre os renders aceitaveis,
    // o que MELHOR confere (menos amostras fora; empate: a menor soma das diferencas). Numa cena quase parada o render
    // vizinho tambem passa na tolerancia, e o primeiro aceitavel podia ser ele (o personagem um quadro adiante).
    const Hires* best = nullptr;
    uint32_t     bestDy = 0;
    uint64_t     bestBad = ~0ull, bestSum = ~0ull;
    for (const Hires& e : hires_) {
        if (e.w != w || h > e.h || shown.size() != size_t(w) * h) continue;
        for (uint32_t dy = 0; dy <= std::min<uint32_t>(8, e.h - h); ++dy) {
            // amostra de 1 pixel em 4 nas duas direcoes; diferenca por canal <= 16 (565/555/4444 perdem ate 4 bits)
            uint64_t n = 0, bad = 0, sum = 0;
            for (uint32_t y = 1; y < h && bad * 1000 <= n + 1000; y += 4)
                for (uint32_t x = 1; x < w; x += 4, ++n) {
                    const uint32_t a = shown[size_t(y) * w + x], b = e.down[size_t(y + dy) * w + x];
                    bool           off = false;
                    for (int s = 0; s < 24; s += 8) {
                        const int d = std::abs(int((a >> s) & 0xFF) - int((b >> s) & 0xFF));
                        // o desempate sem os bits que o framebuffer 565 perde: com eles, o render exibido nunca dava 0 e um
                        // vizinho quase igual ganhava pelo arredondamento (o personagem um quadro atras ou adiante)
                        sum += uint64_t(std::abs(int((a >> s) & 0xF8) - int((b >> s) & 0xF8))), off = off || d > 16;
                    }
                    bad += off;
                }
            // ate 0,1 % fora (bordas de recorte do framebuffer)
            if (n && bad * 1000 <= n && (bad < bestBad || (bad == bestBad && sum < bestSum)))
                best = &e, bestDy = dy, bestBad = bad, bestSum = sum;
            // sem o quadro largo, o primeiro aceitavel (o N7c como era: a Original nao muda; o achado do render vizinho
            // fica para o mantenedor decidir, docs/N9-5-AUDITORIA.md secao 12)
            if (best && !g_wide) break;
        }
        if (best && !g_wide) break;
    }
    if (best) {
        ++st.hires_shown;
        HiresImage r{best->seq, best->iw, best->ih};
        // as linhas da imagem maior que correspondem as exibidas
        r.y0   = uint32_t(std::lround(double(bestDy) * best->ih / best->h));
        r.rows = uint32_t(std::lround(double(h) * best->ih / best->h));
        r.rows = std::min(r.rows, best->ih - r.y0);
        return r;
    }
    ++st.hires_missed;
    return {};
}

bool Renderer::read_hires(const HiresImage& h, std::vector<uint32_t>& argb, uint32_t& w) {
    return vk_ && h.seq && vk_->read_slot(h.seq, h.y0, h.rows, argb, w);
}

bool Renderer::ensure_vk() {
    if (vk_) return true;
    if (vkTried_) return false;
    vkTried_ = true;
    vk_      = nr::vulkan_shared(&st.vk_error);
    if (!vk_) {
        std::fprintf(stderr, "[render] Vulkan indisponivel (%s): renderizador em software\n", st.vk_error.c_str());
        return false;
    }
    st.vk_device = vk_->stats().device;
    if (g_hudMaskDiag) vk_->set_hud_mask(true);  // N9.8 fase 8.4: so validacao (sem janela; a janela pede a sua)
    const auto& vs = vk_->stats();
    // garantido bit a bit com arredondamento ao par (RTE) e profundidade crua; os subnormais (abaixo de 1,2e-38) ficam
    // no padrao do dispositivo quando ele nao garante preserva-los
    std::fprintf(stderr,
                 "[render] Vulkan: %s (modo fiel bit a bit %s: arredondamento ao par %s, subnormais preservados %s, "
                 "profundidade crua %s)\n",
                 st.vk_device.c_str(), vs.float_controls && vs.raw_depth ? "garantido" : "NAO garantido",
                 vs.float_controls ? "sim" : "nao", vs.denorm_preserve ? "sim" : "padrao do dispositivo",
                 vs.raw_depth ? "sim" : "nao");
    return true;
}

// handle do dispositivo para a textura: refeita quando os bytes da VRAM (ou a paleta) mudam. hd: as substituicoes HD
// valem (so no Vulkan; o software amostra o original)
bool Renderer::texture_handle(nr::IRenderDevice& dev, TexCache& cache, bool hd, const TextureKey& k,
                              nr::TextureHandle& out) {
    if (g_fault == Fault::Texture) {
        g_fault = Fault::None;
        return false;
    }
    VkTex& e = cache[{k.tcw, k.width, k.height, k.stride}];
    e.used   = st.renders;
    nr::ITextureReplacements* repl = hd ? g_replacements : nullptr;
    // N8.7 3b (docs/N8-7-KAMUI.md): a memoria das texturas diz se os bytes da textura (ou a paleta) mudaram desde a
    // ultima leitura, sem reler; na validacao os bytes ainda sao relidos e uma textura velha e contada (tem de ser 0)
    const uint64_t gen = texture_generation(k), pal = texture_palette(k) ? pvr_palette_generation() : 0;
    // N9.8 fase 8.2: uma substituicao adiada pelo limite do quadro e pedida de novo (o original fica ate ela chegar)
    const bool retry = e.waiting && repl;
    if (e.handle && e.gen == gen && e.pal == pal && e.provider == repl && !retry) {
#if BS_VALIDACAO
        texture_source(k, raw_);
        if (raw_ != e.raw) {
            ++st.tex_stale;
            if (st.tex_stale_error.empty())
                st.tex_stale_error = "render " + std::to_string(st.renders + 1) + ": TCW " + std::to_string(k.tcw);
        }
#endif
        out = e.handle;
        return true;
    }
    texture_source(k, raw_);
#if BS_VALIDACAO
    // negativo (BS_TEXTURE_CACHE_MUTACAO=antecipa): a geracao confirmada antes do envio, como antes da correcao
    static const bool early = [] {
        const char* v = std::getenv("BS_TEXTURE_CACHE_MUTACAO");
        return v && std::string(v) == "antecipa";
    }();
    if (early) e.gen = gen, e.pal = pal;
#endif
    if (e.handle && e.raw == raw_ && e.provider == repl && !retry) {  // os bytes nao mudaram: a geracao nova vale para o handle
        e.gen = gen, e.pal = pal;
        out = e.handle;
        return true;
    }
    bool legacy = false;
    if (!texture_argb(k, argb_, legacy)) return false;
    st.tex_legacy += legacy;
    // a identidade pelo conteudo, so quando alguem a usa (HD ou o catalogo da Remastered): calculada uma vez por envio
    const bool          mats = g_materials && hd;  // N9.6 fase 2b: o catalogo so no Vulkan (o software e a referencia)
#if BS_VALIDACAO
    // N9.8 fase 8.2: BS_TEXTURAS_EXPORTAR=<pasta> grava cada textura original enviada ao Vulkan como <TextureId>.png (a base
    // local de um pacote HD; arte do jogo, nunca publicada). So na validacao
    static const std::filesystem::path exportDir = [] {
        const char* v = std::getenv("BS_TEXTURAS_EXPORTAR");
        return v && *v ? std::filesystem::path(v) : std::filesystem::path();
    }();
    const bool exporting = hd && !exportDir.empty();
#else
    constexpr bool exporting = false;
#endif
    const nr::TextureId id   = repl || mats || exporting ? nr::texture_id(k.width, k.height, argb_) : nr::TextureId{};
#if BS_VALIDACAO
    if (exporting) {
        std::error_code       ec;
        const std::filesystem::path f = exportDir / (id.text() + ".png");
        if (!std::filesystem::exists(f, ec)) {
            std::filesystem::create_directories(exportDir, ec);
            const std::string png = nr::encode_png(k.width, k.height, argb_);
            std::ofstream(f, std::ios::binary).write(png.data(), std::streamsize(png.size()));
            ++st.tex_exported;
        }
    }
#endif
    const uint32_t      mat  = mats ? nr::material_flags(id) : 0;
    st.tex_materials += mat != 0;
    // substituicao HD pelo conteudo (nunca pelo endereco): compativel ou o original
    const std::vector<uint32_t>* texels = &argb_;
    uint32_t                     tw = k.width, th = k.height;
    bool waiting = false;
    if (repl) {
        if (const nr::ReplacementTexture* r = repl->find(id)) {
            if (nr::replacement_compatible(id, *r)) texels = &r->argb, tw = r->width, th = r->height, ++st.tex_replaced;
            else ++st.tex_replace_rejected;
        } else {
            waiting = repl->deferred(id);
            st.tex_replace_deferred += waiting;
        }
    }
    const auto bytes = std::as_bytes(std::span<const uint32_t>(*texels));
    if (e.handle && (e.w != tw || e.h != th)) dev.destroy_texture(e.handle), e.handle = {};
    if (g_fault == Fault::TextureUpload) {  // testes: o envio falha depois da leitura dos bytes
        g_fault = Fault::None;
        return false;
    }
    if (e.handle) {
        if (!dev.update_texture(e.handle, bytes)) return false;
    } else {
        nr::TextureDesc d;
        d.width = tw, d.height = th;
        auto r = dev.create_texture(d, bytes);
        if (!r) return false;
        e.handle = r.value();
    }
    e.w = tw, e.h = th, e.provider = repl, e.waiting = waiting;
    if (mats || e.material) dev.set_texture_material(e.handle, mat), e.material = mat;  // N9.6 fase 2b
    if (mat & nr::kMaterialEmissive) dev.set_texture_light(e.handle, nr::emissive_color(argb_));  // N9.6 fase 3
    // revisao Codex 20261029-013355: os bytes e as geracoes so valem depois do envio que deu certo
    e.raw = raw_, e.gen = gen, e.pal = pal;
    ++st.tex_uploads;
    out = e.handle;
    return true;
}

// texturas sem uso ha 600 renders saem do dispositivo
void Renderer::evict(nr::IRenderDevice& dev, TexCache& cache) {
    for (auto it = cache.begin(); it != cache.end();)
        if (st.renders - it->second.used > 600) {
            if (it->second.handle) dev.destroy_texture(it->second.handle);
            it = cache.erase(it), ++st.tex_evicted;
        } else {
            ++it;
        }
}

// N8.7: o renderizador em software sobre a IR (o recuo permanente do Vulkan): as texturas do quadro convertidas (sem as
// substituicoes HD) e a IR com os handles dele. Falha = erro registrado (nunca um quadro sem textura).
bool Renderer::soft_render(uint32_t w, uint32_t h, std::vector<uint32_t>& out) {
    if (!soft_) soft_ = std::make_unique<soft::SoftwareDevice>();
    if (st.renders % 300 == 0) evict(*soft_, softTex_);
    std::vector<nr::TextureHandle> handles(frame.textures.size());
    for (size_t i = 0; i < frame.textures.size(); ++i)
        if (!texture_handle(*soft_, softTex_, false, frame.textures[i], handles[i])) return soft_fail("textura");
    const std::vector<nr::Draw> saved = frame.cl.draws;
    for (nr::Draw& d : frame.cl.draws)
        if (d.state.texture) d.state.texture = handles[d.state.texture.value - 1];
    const auto r  = soft_->submit(frame.cl);
    frame.cl.draws = saved;
    uint32_t rw = 0, rh = 0;
    if (!r) return soft_fail(std::string("quadro (") + native::error_name(r.error()) + ")");
    if (!soft_->read_frame(out, rw, rh) || rw != w || rh != h) return soft_fail("tamanho da imagem");
    ++st.soft_frames;
    return true;
}
bool Renderer::soft_fail(const std::string& why) {
    ++st.soft_failures;
    if (st.soft_error.empty()) {
        st.soft_error = "render " + std::to_string(st.renders + 1) + ": " + why;
        std::fprintf(stderr, "[render] software sobre a IR: falha no %s\n", st.soft_error.c_str());
    }
    return false;
}

// Perda do dispositivo (VK_ERROR_DEVICE_LOST e falhas do quadro): o dispositivo e recriado a partir dos dados da
// CPU (as texturas voltam do cache da VRAM) e o MESMO render e refeito; ate kRecoveries por sessao. Falhou de novo:
// software ate o fim da sessao (docs/N7-PLANO.md secao 3).
bool Renderer::vk_render(uint32_t w, uint32_t h, std::vector<uint32_t>& out) {
    std::string why;
    return vk_attempt(w, h, out, &why) || vk_recover(w, h, out, std::move(why));
}

// a primeira tentativa falhou com `why`
bool Renderer::vk_recover(uint32_t w, uint32_t h, std::vector<uint32_t>& out, std::string why) {
    if (!vk_ && vkTried_ && why.empty()) return false;  // sem Vulkan desde o inicio
    ++st.vk_failures;
    if (why == "textura") return false;  // so este render no software (o dispositivo continua)
    if (st.vk_recoveries < kRecoveries) {
        ++st.vk_recoveries;
        std::fprintf(stderr, "[render] Vulkan: falha no render %llu (%s); recriando o dispositivo (%u de %u)\n",
                     static_cast<unsigned long long>(st.renders + 1), why.c_str(), unsigned(st.vk_recoveries), kRecoveries);
        drop_vk(true);
        vkTried_ = false;  // ensure_vk cria de novo
        std::string again;
        if (vk_attempt(w, h, out, &again)) return true;
        ++st.vk_failures;
        why = again.empty() ? "recriacao" : again;
    }
    st.vk_error = "falha do dispositivo Vulkan no render " + std::to_string(st.renders + 1) + " (" + why +
                  "): renderizador em software ate o fim da sessao";
    g_vkGaveUp.store(true);  // N9.5 fase 5B: a janela tira o quadro largo (vulkan_gave_up)
    std::fprintf(stderr, "[render] %s\n", st.vk_error.c_str());
    drop_vk(true);
    vkTried_ = true;  // nao tenta mais
    return false;
}

// lost = o dispositivo se perdeu: o compartilhado e descartado (o proximo e outro); senao as texturas deste uso saem
// dele (a apresentacao pode continuar com ele)
void Renderer::drop_vk(bool lost) {
    if (vk_ && !lost) {
        vk_->set_scale(1.f);
        for (auto& [k, t] : vkTex_)
            if (t.handle) vk_->destroy_texture(t.handle);
    }
    if (vk_ && lost) nr::vulkan_shared_lost(vk_.get());
    vkTex_.clear();
    hires_.clear();
    vk_.reset();
}

bool Renderer::vk_attempt(uint32_t w, uint32_t h, std::vector<uint32_t>& out, std::string* why) {
    return vk_begin(w, h, why) && vk_finish(w, h, out, why);
}

// prepara e envia o render; a falha do envio aparece no vk_finish, como a da GPU
bool Renderer::vk_begin(uint32_t w, uint32_t h, std::string* why) {
    if (!ensure_vk()) return false;
    if (st.renders % 300 == 0) evict(*vk_, vkTex_);
    if (g_replacements) g_replacements->begin_frame();  // N9.8 fase 8.2: o limite de carregamento recomeca
    std::vector<nr::TextureHandle> handles(frame.textures.size());
    for (size_t i = 0; i < frame.textures.size(); ++i)
        if (!texture_handle(*vk_, vkTex_, true, frame.textures[i], handles[i])) {
            // sem a textura o quadro sairia errado: este render fica no software (nunca um desenho sem textura)
            if (st.vk_error.empty()) st.vk_error = "textura nao enviada ao Vulkan (render no software)";
            *why = "textura";
            return false;
        }
    savedDraws_ = frame.cl.draws;  // a IR do quadro volta aos handles do quadro no vk_finish
    for (nr::Draw& d : frame.cl.draws)
        if (d.state.texture) d.state.texture = handles[d.state.texture.value - 1];
    // N7c: a escala so no nativo (o modo comparar compara na resolucao do jogo)
    const float    sc = mode == Mode::Native ? g_scale : 1.f;
    // N9.5 fase 1: o quadro largo so no nativo e so no render do framebuffer 640x480 (a IR do jogo deslocada; o jogo e o
    // framebuffer continuam em 4:3). Um render de outro tamanho (desenho em textura, 8C063400: 256x256) fica como esta.
    const uint32_t wideW = mode == Mode::Native && g_wide > w && w == 640 && h == 480 ? g_wide : 0;
    vk_->set_scale(sc);
    vk_->set_always_slot(wideW != 0);
    // N9.6 fase 1: o AO so no nativo e no render do framebuffer (o desenho em textura fica como esta)
    vk_->set_ambient_occlusion(mode == Mode::Native && g_ao && w == 640 && h == 480);
    vk_->set_ambient_occlusion_quality(g_aoQuality);
    vk_->set_lighting(mode == Mode::Native && g_lighting && w == 640 && h == 480);  // N9.6 fase 3
    vk_->set_shadows(mode == Mode::Native && g_shadows && w == 640 && h == 480);    // N9.6 fase 4
    // N9.7: a agua so no nativo e no render do framebuffer; a fase e o numero deste render (a contagem do Renderer, que
    // fica igual se o dispositivo Vulkan for recriado: as ondas continuam de onde estavam)
    vk_->set_water(mode == Mode::Native && w == 640 && h == 480 ? g_water : nr::WaterQuality::Original, st.renders);
    // N9.8 fase 8.1: a filtragem em todo render do nativo (o desenho em textura tambem amostra texturas); o modo comparar
    // fica com a do fiel
    vk_->set_filtering(mode == Mode::Native ? g_filter : 0u, g_aniso);
    // N9.8 fase 8.3: as bordas so no nativo e no render do framebuffer (o desenho em textura fica como esta)
    vk_->set_edge_antialiasing(mode == Mode::Native && g_edgeAa && w == 640 && h == 480);
    bs::native::telemetry::set_image(uint32_t(480 * sc + 0.5f), wideW != 0);  // N9.5 fase 5C (so le um bool sem a telemetria)
    if (sc == 1.f && !wideW) hires_.clear();
    const nr::CommandList* cl = &frame.cl;
    if (wideW) {
        wideCl_ = frame.cl;
        nr::widen(wideCl_, wideW, frame.roles);  // N9.5 fase 3B: o HUD do canto na borda esquerda
        // N9.5 fase 4 (decisao do mantenedor): o pilar dinamico. Onde a IR nao cobre uma faixa nova (o vazio fora da sala),
        // a faixa vira pilar (os desenhos da cena ficam fora dela; o HUD continua), com a histerese de PillarState
        const uint32_t off = nr::wide_offset(w, wideW);
        if (pillarAt_ != st.renders && (pillarAt_ = st.renders, pillar_.update(nr::band_uncovered(wideCl_, off, frame.roles))))
            std::fprintf(stderr, "[render] pilar: esquerda %s, direita %s (render %llu)\n", pillar_.left() ? "ligado" : "desligado",
                         pillar_.right() ? "ligado" : "desligado", static_cast<unsigned long long>(st.renders));
        nr::pillar_bands(wideCl_, off, pillar_.left(), pillar_.right(), frame.roles);
        // Diagnostico (N9.5 fase 3B, criterio H3 de tools/dev/n95_headless.py): BS_HUD_ANCORAS_LOG=<arquivo> grava, a cada
        // render com desenhos ancorados, o retangulo deles nas coordenadas do 4:3 (da IR, antes do deslocamento)
        static std::FILE* ancoras = [] {
            const char* v = std::getenv("BS_HUD_ANCORAS_LOG");
            return v ? std::fopen(v, "w") : nullptr;
        }();
        if (ancoras && frame.roles.size() == frame.cl.draws.size()) {
            float    x0 = 1e9f, y0 = 1e9f, x1 = -1e9f, y1 = -1e9f;
            uint32_t n  = 0;
            for (size_t i = 0; i < frame.cl.draws.size(); ++i) {
                if (frame.roles[i] != nr::kAnchorLeft) continue;
                const nr::Draw& d = frame.cl.draws[i];
                for (uint32_t k = 0; k < d.vertex_count && d.first_vertex + k < frame.cl.vertices.size(); ++k) {
                    const nr::Vertex& v = frame.cl.vertices[d.first_vertex + k];
                    x0 = v.x < x0 ? v.x : x0, x1 = v.x > x1 ? v.x : x1, y0 = v.y < y0 ? v.y : y0, y1 = v.y > y1 ? v.y : y1;
                }
                ++n;
            }
            if (n) {
                std::fprintf(ancoras, "%llu\t%u\t%.1f\t%.1f\t%.1f\t%.1f\n", static_cast<unsigned long long>(st.renders), n, x0, y0, x1, y1);
                std::fflush(ancoras);
            }
        }
        cl = &wideCl_;
    } else if (!g_wide) {
        // N9.5 fase 5B: a troca para o 4:3 com um pilar ligado fica no log (H7)
        if (pillar_.left() || pillar_.right())
            std::fprintf(stderr, "[render] pilar: desligado com o 4:3 (render %llu)\n", static_cast<unsigned long long>(st.renders));
        pillar_.reset();  // sem o quadro largo, o pilar recomeca desligado (um render de outro tamanho nao conta)
    }
    // testes: Device falha esta tentativa e a da recuperacao; DeviceOnce so esta
    const bool injected = g_fault == Fault::Device || g_fault == Fault::DeviceOnce || g_fault == Fault::DeviceAgain;
    if (g_fault == Fault::Device) g_fault = Fault::DeviceAgain;
    else if (injected) g_fault = Fault::None;
    sentScale_ = sc, sentWide_ = wideW, sentInjected_ = injected;
    // o dispositivo e o mesmo entre renderizadores: so a diferenca e deste. Lida antes do envio, porque a apresentacao
    // pode completar o quadro (settle) antes de vk_finish
    sentGpu0_ = vk_->stats().gpu_ms_total, sentWait0_ = vk_->stats().wait_ms_total;
    if (!injected) (void)vk_->submit_begin(*cl);
    return true;
}

bool Renderer::vk_finish(uint32_t w, uint32_t h, std::vector<uint32_t>& out, std::string* why) {
    const float    sc       = sentScale_;
    const uint32_t wideW    = sentWide_;
    const bool     injected = sentInjected_;
    uint32_t       rw = 0, rh = 0;
    const double   gpu0 = sentGpu0_, wait0 = sentWait0_;
    const bool submitted = !injected && vk_->submit_finish().ok();
    const auto t1        = std::chrono::steady_clock::now();
    // a leitura de volta e sempre na resolucao do jogo (com a escala, a reducao feita na GPU); no quadro largo, o
    // quadro inteiro volta e o framebuffer recebe o recorte central (o 4:3 do jogo)
    const uint32_t ew = wideW ? wideW : w;
    bool           ok = submitted && vk_->read_frame(wideW ? wideImg_ : out, rw, rh).ok() && rw == ew && rh == h;
    if (ok && wideW) {
        out.resize(size_t(w) * h);
        nr::crop_center(wideImg_.data(), wideW, h, out.data(), w);
    }
    frame.cl.draws.swap(savedDraws_);
    uint32_t       iw = 0, ih = 0;
    const uint64_t seq = ok && (sc != 1.f || wideW) ? vk_->last_slot(iw, ih) : 0;
    if (ok && (sc != 1.f || wideW)) {
        ++st.hires_renders, st.hires_w = iw, st.hires_h = ih;
        st.hires_cpu_ms_total += std::chrono::duration<double, std::milli>(std::chrono::steady_clock::now() - t1).count();
    }
    if (seq) {  // a imagem maior ficou num slot da GPU (para a apresentacao direta)
        Hires e;
        e.down = out, e.seq = seq, e.w = w, e.h = h, e.iw = iw, e.ih = ih;
        hires_.push_front(std::move(e));
        if (hires_.size() > 3) hires_.pop_back();
    }
    if (ok) {
        ++st.vk_frames;
        st.vk_fragment_retries = vk_->stats().fragment_retries, st.vk_negative_depth = vk_->stats().negative_depth_frames;
        st.vk_wait_ms_total += vk_->stats().wait_ms_total - wait0;
        st.vk_gpu_ms_total += vk_->stats().gpu_ms_total - gpu0;
        st.vk_gpu_ms_max = std::max(st.vk_gpu_ms_max, vk_->stats().gpu_ms_total - gpu0);
        st.vk_max_layers   = vk_->stats().max_layers;
        st.vk_ao_frames    = vk_->stats().ao_frames;  // N9.6 fase 1
        st.vk_ao_half_frames = vk_->stats().ao_half_frames;
        st.vk_ao_surface_frames = vk_->stats().ao_surface_frames;  // N9.6 fase 2b
        st.vk_light_frames = vk_->stats().light_frames, st.vk_lights_max = vk_->stats().lights_max;  // N9.6 fase 3
        st.vk_soft_shadow_frames = vk_->stats().soft_shadow_frames;  // N9.6 fase 4
        st.vk_water_frames = vk_->stats().water_frames, st.vk_water_draws = vk_->stats().water_draws;  // N9.7
        st.vk_filtered_draws = vk_->stats().filtered_draws, st.vk_mip_promotions = vk_->stats().mip_promotions;  // N9.8 fase 8.1
        st.vk_mip_textures_max = std::max(st.vk_mip_textures_max, vk_->stats().mip_textures);
        st.vk_aa_frames = vk_->stats().aa_frames;  // N9.8 fase 8.3
        st.vk_hud_mask_frames = vk_->stats().hud_mask_frames;  // N9.8 fase 8.4
        st.vk_water_scene_bytes_max = std::max(st.vk_water_scene_bytes_max, vk_->stats().water_scene_bytes);
        return true;
    }
    *why = injected                           ? std::string("falha injetada")
           : !vk_->stats().last_error.empty() ? vk_->stats().last_error
           : (rw != ew || rh != h)            ? "tamanho " + std::to_string(rw) + "x" + std::to_string(rh) + " em vez de " +
                                                    std::to_string(ew) + "x" + std::to_string(h)
                                              : std::string("leitura do quadro");
    return false;
}

void Renderer::compare(std::span<const uint32_t> sw, uint32_t w, uint32_t h) {
    if (vkImage_.size() != sw.size()) return;
    uint64_t diff = 0, diff8 = 0;
    uint32_t mx   = 0;
    double   se   = 0;  // erro quadratico (RGB) para o PSNR
    for (size_t i = 0; i < sw.size(); ++i) {
        if (sw[i] == vkImage_[i]) continue;
        ++diff;
        uint32_t m = 0;
        for (int sh = 0; sh < 32; sh += 8) {
            const int d = int((sw[i] >> sh) & 0xFF) - int((vkImage_[i] >> sh) & 0xFF);
            m = std::max<uint32_t>(m, uint32_t(std::abs(d)));
            if (sh < 24) se += double(d) * d;
        }
        diff8 += m > 8, mx = std::max(mx, m);
    }
    const double mse  = se / (3.0 * double(sw.size()));
    const double psnr = mse > 0 ? 10.0 * std::log10(255.0 * 255.0 / mse) : 99.0;
    st.cmp_min_psnr   = st.cmp_frames ? std::min(st.cmp_min_psnr, psnr) : psnr;
    st.cmp_psnr_sum += psnr, st.cmp_below40 += psnr < 40.0;
    ++st.cmp_frames, st.cmp_pixels += sw.size(), st.cmp_diff += diff, st.cmp_diff8 += diff8;
    st.cmp_max = std::max(st.cmp_max, mx);
    const double frac = double(diff8) / double(sw.size());
    if (frac > st.cmp_worst_fraction) st.cmp_worst_fraction = frac, st.cmp_worst_render = st.renders;
    static const bool anyDiff = std::getenv("BS_RENDER_IR_BMP_DIFF") != nullptr;  // qualquer pixel diferente
    if (!dumpDir.empty() && (st.renders % dumpEvery == 0 || frac > 0.01 || psnr < 40.0 || (anyDiff && diff)))
        dump(sw, w, h, frac);
}

void Renderer::dump(std::span<const uint32_t> sw, uint32_t w, uint32_t h, double frac) {
    if (dumped_ >= 200) return;  // limite de arquivos
    ++dumped_;
    char name[96];
    std::snprintf(name, sizeof name, "render_%06llu_%05.2f.bmp", static_cast<unsigned long long>(st.renders), frac * 100);
    const uint32_t W = w * 3, row = (W * 3 + 3) & ~3u;
    std::vector<uint8_t> px(size_t(row) * h);
    for (uint32_t y = 0; y < h; ++y)
        for (uint32_t x = 0; x < w; ++x) {
            const uint32_t a = sw[size_t(y) * w + x], b = vkImage_[size_t(y) * w + x];
            uint8_t* r = px.data() + size_t(h - 1 - y) * row;
            for (int c = 0; c < 3; ++c) {
                const int sh = 8 * c;  // B, G, R
                r[(x) * 3 + c]         = uint8_t((a >> sh) & 0xFF);
                r[(w + x) * 3 + c]     = uint8_t((b >> sh) & 0xFF);
                r[(2 * w + x) * 3 + c] = uint8_t(std::min(255, 8 * std::abs(int((a >> sh) & 0xFF) - int((b >> sh) & 0xFF))));
            }
        }
    std::filesystem::create_directories(dumpDir);
    std::ofstream f(std::filesystem::path(dumpDir) / name, std::ios::binary);
    auto u32 = [&](uint32_t v) { f.write(reinterpret_cast<const char*>(&v), 4); };
    auto u16 = [&](uint16_t v) { f.write(reinterpret_cast<const char*>(&v), 2); };
    f.write("BM", 2), u32(54 + uint32_t(px.size())), u32(0), u32(54);
    u32(40), u32(W), u32(h), u16(1), u16(24), u32(0), u32(uint32_t(px.size())), u32(2835), u32(2835), u32(0), u32(0);
    f.write(reinterpret_cast<const char*>(px.data()), std::streamsize(px.size()));
}

nr::DrawState draw_state(const PvrTri& t, uint32_t texture_handle) {
    return bs::kamui::draw_state(t, texture_handle);  // N8.7: as regras ficam no ListSink
}

PvrTri pvr_state(const nr::DrawState& s, const TextureKey* tex) {  // a mesma conversao do renderizador em software
    return soft::tri_state(s, tex ? tex->tcw : 0, tex ? tex->width : 0, tex ? tex->height : 0);
}

nr::Vertex vertex(const PvrVertex& v) { return bs::kamui::ir_vertex(v); }

PvrVertex pvr_vertex(const nr::Vertex& v) { return soft::tri_vertex(v); }

nr::FrameParams frame_params(uint32_t width, uint32_t height) { return pvr_frame_params(width, height); }

PvrFrame pvr_frame(const Frame& f) { return soft::tri_frame(f.cl.frame, f.texture_stride); }

bool valid(const Frame& f, std::string* error) {
    if (!nr::validate(f.cl, error)) return false;
    for (size_t i = 0; i < f.cl.draws.size(); ++i)
        if (f.cl.draws[i].state.texture.value > f.textures.size()) {
            if (error) *error = "desenho " + std::to_string(i) + ": textura fora da tabela do quadro";
            return false;
        }
    return true;
}

std::vector<PvrTri> triangles(const Frame& f) {
    std::vector<PvrTri> out;
    for (const nr::Draw& d : f.cl.draws) {
        const TextureKey* tex = d.state.texture ? &f.textures[d.state.texture.value - 1] : nullptr;
        const PvrTri      base = pvr_state(d.state, tex);
        for (uint32_t k = 0; k + 3 <= d.vertex_count; ++k) {
            PvrTri t = base;
            for (uint32_t i = 0; i < 3; ++i) t.v[i] = pvr_vertex(f.cl.vertices[d.first_vertex + k + i]);
            if (k & 1) std::swap(t.v[0], t.v[1]);  // strip: os triangulos alternam o sentido
            out.push_back(t);
        }
    }
    return out;
}

bool convert_texture(const TextureKey& k, std::vector<uint32_t>& argb) {
    const uint32_t fmt = (k.tcw >> 27) & 7, base = (k.tcw & 0x1FFFFF) << 3;
    const bool     mip = k.tcw >> 31, vq = (k.tcw >> 30) & 1, linear = (k.tcw >> 26) & 1, strideSel = (k.tcw >> 25) & 1;
    const uint32_t w = k.width, h = k.height;
    auto           read = [&](uint32_t n) {
        std::vector<uint8_t> b(n);
        pvr_texture_read(base, b.data(), n);
        return b;
    };
    if (fmt <= 2) {
        const auto f = nr::Texel16(fmt);
        if (vq) {
            const auto d = read(2048 + (mip ? pvr_mip_offset(fmt, true, w) : 0) + (w / 2) * (h / 2));
            return nr::convert_vq(d, w, h, f, mip, 256, argb);
        }
        if (mip) {
            const auto                  d = read(pvr_mip_offset(fmt, false, w) + 2 * w * w);
            std::vector<nr::MipLevel>   levels;
            if (!nr::convert16_mips(d, w, f, levels) || levels.empty()) return false;
            argb = std::move(levels[0].argb);
            return true;
        }
        const uint32_t rowW = linear && strideSel && k.stride ? k.stride : w;  // linear com stride select
        const auto     d    = read(2 * (linear ? rowW * h : w * h));
        std::vector<uint16_t> px(size_t(w) * h);
        for (uint32_t y = 0; y < h; ++y)
            for (uint32_t x = 0; x < w; ++x) {
                const size_t from = linear ? size_t(y) * rowW + x : size_t(y) * w + x;  // twiddled: o vetor inteiro
                std::memcpy(&px[size_t(y) * w + x], d.data() + 2 * from, 2);
            }
        return nr::convert16(px, w, h, f, !linear, argb);
    }
    if (fmt == 5 && !mip) {  // paleta de 4 bits: o banco do seletor (TCW bits 26-21)
        std::vector<uint32_t> pal(16);
        const uint32_t        sel = (k.tcw >> 21) & 0x3F;
        for (uint32_t i = 0; i < 16; ++i) pal[i] = pvr_pal_entry(sel * 16 + i);
        return nr::convert_pal4(read(w * h / 2), w, h, pal, argb);
    }
    if (fmt == 6) {  // N8.7: paleta de 8 bits: o banco dos bits 26-25 do TCW; com mipmap, o maior nivel
        std::vector<uint32_t> pal(256);
        const uint32_t        bank = (k.tcw >> 25) & 3;
        for (uint32_t i = 0; i < 256; ++i) pal[i] = pvr_pal_entry(bank * 256 + i);
        const uint32_t off = mip ? pvr_mip_offset(6, false, w) : 0;
        const auto     d   = read(off + w * h);
        return nr::convert_pal8(std::span<const uint8_t>(d).subspan(off), w, h, pal, argb);
    }
    return false;  // YUV (o conversor saiu do produto no N8.5), bump e paleta de 4 bits com mipmap: sem conversao nativa
}

// N8.7 3b: o intervalo do caminho de 64 bits que a textura ocupa (o mesmo que texture_source le)
void texture_span(const TextureKey& k, uint32_t& base, uint32_t& n) {
    const uint32_t fmt = (k.tcw >> 27) & 7;
    const bool     mip = k.tcw >> 31, vq = (k.tcw >> 30) & 1, linear = (k.tcw >> 26) & 1, strideSel = (k.tcw >> 25) & 1;
    const uint32_t w = k.width, h = k.height;
    const uint32_t bits = fmt == 5 ? 4 : (fmt == 6 ? 8 : 16);
    base = (k.tcw & 0x1FFFFF) << 3;
    if (vq) n = 2048 + (mip ? pvr_mip_offset(fmt, true, w) : 0) + (w / 2) * (h / 2);
    else if (linear && strideSel && k.stride) n = 2 * k.stride * h;
    else if (mip) n = pvr_mip_offset(fmt, false, w) + bits * w * w / 8;
    else n = bits * w * h / 8;
}

uint64_t texture_generation(const TextureKey& k) {
    uint32_t base = 0, n = 0;
    texture_span(k, base, n);
    return vram_generation64(base, n);
}

bool texture_palette(const TextureKey& k) {
    const uint32_t fmt = (k.tcw >> 27) & 7;
    return fmt == 5 || fmt == 6;
}

void texture_source(const TextureKey& k, std::vector<uint8_t>& raw) {
    const uint32_t fmt  = (k.tcw >> 27) & 7;
    uint32_t       base = 0, n = 0;
    texture_span(k, base, n);  // N8.7 3b: o mesmo intervalo da geracao
    raw.resize(n);
    pvr_texture_read(base, raw.data(), n);
    if (fmt == 5 || fmt == 6) {  // o banco de paleta que o seletor escolhe
        const uint32_t first = fmt == 5 ? ((k.tcw >> 21) & 0x3F) * 16 : ((k.tcw >> 25) & 3) * 256, count = fmt == 5 ? 16 : 256;
        for (uint32_t i = 0; i < count; ++i) {
            const uint32_t e = pvr_pal_entry(first + i);
            raw.insert(raw.end(), reinterpret_cast<const uint8_t*>(&e), reinterpret_cast<const uint8_t*>(&e) + 4);
        }
    }
}

bool texture_argb(const TextureKey& k, std::vector<uint32_t>& argb, bool& legacy) {
    legacy = false;
    if (convert_texture(k, argb)) return true;
#if !BS_VALIDACAO
    // N8.7: o produto nao decodifica texels da VRAM: sem conversao nativa, o render falha com o motivo (nunca um
    // desenho sem textura nem um recuo silencioso)
    return false;
#else
    // sem conversao nativa (paleta de 8 bits, YUV, bump): o decodificador do legado, o mesmo que o software amostra
    // (so chegam aqui formatos que ele aceita: os outros nem viram desenho)
    const TexInfo t{k.tcw, k.width, k.height, k.stride};
    argb.resize(size_t(k.width) * k.height);
    for (uint32_t y = 0; y < k.height; ++y)
        for (uint32_t x = 0; x < k.width; ++x) argb[size_t(y) * k.width + x] = pvr_texel(t, x, y);
    legacy = true;
    return true;
#endif
}

bool content_id(const TextureKey& k, nr::TextureId& id) {
    std::vector<uint32_t> argb;
    if (!convert_texture(k, argb)) return false;
    id = nr::texture_id(k.width, k.height, argb);
    return true;
}

void set_texture_replacements(nr::ITextureReplacements* provider) { g_replacements = provider; }

void  set_scale(float s) { g_scale = s > 0 ? s : 1.f; }
float scale() { return g_scale; }

void     set_wide(uint32_t width) { g_wide = width; }
void     set_ambient_occlusion(bool on) { g_ao = on; }
void     set_materials(bool on) { g_materials = on; }
void     set_lighting(bool on) { g_lighting = on; }
void     set_shadows(bool on) { g_shadows = on; }
void     set_water(uint32_t quality) {  // N9.7
    g_water = nr::WaterQuality(std::min<uint32_t>(quality, uint32_t(nr::WaterQuality::High)));
}
uint32_t water() { return uint32_t(g_water); }
void     set_filtering(uint32_t mode, uint32_t anisotropy) {  // N9.8 fase 8.1
    g_filter = std::min(mode, 2u), g_aniso = std::clamp(anisotropy, 1u, 16u);
}
uint32_t filtering() { return g_filter; }
uint32_t filtering_anisotropy() { return g_aniso; }
void     set_edge_antialiasing(bool on) { g_edgeAa = on; }  // N9.8 fase 8.3
bool     edge_antialiasing() { return g_edgeAa; }
void     set_hud_mask_diagnostic() { g_hudMaskDiag = true; }  // N9.8 fase 8.4
bool     shadows() { return g_shadows; }
bool     lighting() { return g_lighting; }
bool     materials() { return g_materials; }
void     set_ambient_occlusion_quality(uint32_t q) {
    g_aoQuality = nr::AoQuality(std::min<uint32_t>(q, uint32_t(nr::AoQuality::High)));
}
uint32_t ambient_occlusion_quality() { return uint32_t(g_aoQuality); }
bool     ambient_occlusion() { return g_ao; }
uint32_t wide() { return g_wide; }
bool        vulkan_gave_up() { return g_vkGaveUp.load(); }
PillarSides pillar_sides() { return g_core ? PillarSides{g_core->pillar().left(), g_core->pillar().right()} : PillarSides{}; }

HiresImage hires_for(std::span<const uint32_t> shown, uint32_t width, uint32_t height) {
    return g_core ? g_core->hires_for(shown, width, height) : HiresImage{};
}

bool read_hires(const HiresImage& h, std::vector<uint32_t>& argb) {
    uint32_t w = 0;
    return g_core && g_core->read_hires(h, argb, w) && w == h.width;
}

namespace {
constexpr char kDumpMagic[8] = {'B', 'S', 'I', 'R', '2', 0, 0, 0};  // 2: N8.7 (ModifierVolume e DrawState novos)
template <class T> void put(std::ofstream& o, const T& v) { o.write(reinterpret_cast<const char*>(&v), sizeof v); }
template <class T> void put_vec(std::ofstream& o, const std::vector<T>& v) {
    put(o, uint32_t(v.size()));
    if (!v.empty()) o.write(reinterpret_cast<const char*>(v.data()), std::streamsize(v.size() * sizeof(T)));
}
template <class T> bool get(std::ifstream& i, T& v) { return bool(i.read(reinterpret_cast<char*>(&v), sizeof v)); }
template <class T> bool get_vec(std::ifstream& i, std::vector<T>& v) {
    uint32_t n = 0;
    if (!get(i, n) || n > (1u << 28)) return false;
    v.resize(n);
    return n == 0 || bool(i.read(reinterpret_cast<char*>(v.data()), std::streamsize(size_t(n) * sizeof(T))));
}
} // namespace

bool save_frame_dump(const std::string& path, const Frame& f) {
    std::ofstream o(std::filesystem::path(path), std::ios::binary | std::ios::trunc);
    if (!o) return false;
    o.write(kDumpMagic, 8);
    put(o, f.cl.frame);
    put_vec(o, f.cl.vertices), put_vec(o, f.cl.draws), put_vec(o, f.cl.modifiers);
    put(o, uint32_t(f.textures.size()));
    for (const TextureKey& k : f.textures) {
        std::vector<uint32_t> argb;
        bool                  legacy = false;
        if (!texture_argb(k, argb, legacy)) argb.assign(size_t(k.width) * k.height, 0xFFFF00FFu);
        put(o, k.width), put(o, k.height), put_vec(o, argb);
    }
    return bool(o);
}

bool load_frame_dump(const std::string& path, nr::CommandList& cl, std::vector<DumpTexture>& textures) {
    std::ifstream i(std::filesystem::path(path), std::ios::binary);
    char          magic[8];
    if (!i.read(magic, 8) || std::memcmp(magic, kDumpMagic, 8) != 0) return false;
    if (!get(i, cl.frame) || !get_vec(i, cl.vertices) || !get_vec(i, cl.draws) || !get_vec(i, cl.modifiers)) return false;
    uint32_t n = 0;
    if (!get(i, n) || n > 65536) return false;
    textures.resize(n);
    for (DumpTexture& t : textures) {
        if (!get(i, t.desc.width) || !get(i, t.desc.height) || !get_vec(i, t.argb)) return false;
        t.desc.format = nr::PixelFormat::ARGB8888;
    }
    return true;
}
#if BS_VALIDACAO
bool save_frame_origins(const std::string& path, const Frame& f) {
    if (f.origins.empty() || f.origins.size() != f.cl.draws.size()) return false;
    std::ofstream o(std::filesystem::path(path), std::ios::trunc);
    if (!o) return false;
    auto chain = [](const bs::kamui::ParamOrigin& p) {
        std::string s;
        char        b[12];
        for (uint32_t fn : p.fn) {
            if (!fn) break;
            std::snprintf(b, sizeof b, "%s%08X", s.empty() ? "" : ">", fn);
            s += b;
        }
        return s.empty() ? std::string("-") : s;
    };
    static const char* kKind[] = {"strip", "strip_tri", "sprite"};
    // a semantica do desenho ao lado (para as regras da secao 13): vertices, 1/w minimo e maximo, teste e escrita de
    // profundidade, textura, blend de origem e de destino
    o << "desenho\tlista\ttipo\tparam\tglobal\tdma\tcadeia\tcadeia_global\tvertices\tinvw_min\tinvw_max\tprofundidade"
         "\tescreve_z\ttextura\tsrc\tdst\tmarca\tescritor_dma\tpapel_tabela\tpapel_produto"
         "\tsitio\tx0\tx1\ty0\ty1\n";
    for (size_t i = 0; i < f.origins.size(); ++i) {
        const bs::kamui::DrawOrigin& d = f.origins[i];
        const nr::Draw&              w = f.cl.draws[i];
        // N9.5 fase 3B: o papel pela tabela medida (a cadeia da validacao) e o da marca leve do produto (Frame::roles; vazio
        // com a marca desligada): os dois tem de bater
        const bs::kamui::HudEntry* he =
            d.vertex.split ? nullptr : bs::kamui::hud_lookup(bs::kamui::library_entry(d.vertex), bs::kamui::game_routine(d.vertex),
                                                  bs::kamui::game_site(d.vertex));
        const int role_table = he ? int(he->role) : -1, role_product = i < f.roles.size() ? int(f.roles[i]) : -1;
        float                        lo = 0, hi = 0, x0 = 0, x1 = 0, y0 = 0, y1 = 0;
        for (uint32_t k = 0; k < w.vertex_count && w.first_vertex + k < f.cl.vertices.size(); ++k) {
            const nr::Vertex& vx = f.cl.vertices[w.first_vertex + k];
            const float       iw = vx.inv_w;
            if (!k || iw < lo) lo = iw;
            if (!k || iw > hi) hi = iw;
            if (!k || vx.x < x0) x0 = vx.x;
            if (!k || vx.x > x1) x1 = vx.x;
            if (!k || vx.y < y0) y0 = vx.y;
            if (!k || vx.y > y1) y1 = vx.y;
        }
        char pos[96];
        std::snprintf(pos, sizeof pos, "%08X\t%.1f\t%.1f\t%.1f\t%.1f", bs::kamui::game_site(d.vertex), x0, x1, y0, y1);
        char sem[160];
        std::snprintf(sem, sizeof sem, "%u\t%.9g\t%.9g\t%d\t%d\t%u\t%d\t%d", w.vertex_count, lo, hi, int(w.state.depth),
                      int(w.state.depth_write), w.state.texture.value, int(w.state.src), int(w.state.dst));
        o << i << '\t' << int(w.state.list) << '\t' << kKind[int(d.kind)] << '\t' << d.param << '\t' << d.global_param << '\t'
          << (d.vertex.dma ? 1 : 0) << '\t' << chain(d.vertex) << '\t' << chain(d.global) << '\t' << sem << '\t'
          << bs::kamui::draw_class_name(bs::kamui::classify(d, w, f.cl)) << '\t' << (d.vertex.dma_writer ? 1 : 0) << '\t'
          << role_table << '\t' << role_product << '\t' << pos << '\n';
    }
    return bool(o);
}
#endif
void inject_fault(Fault f) { g_fault = f; }

void set_compare_dump(const std::string& dir, uint32_t every) {
    if (!g_core) g_core = std::make_unique<Renderer>();
    g_core->dumpDir = dir, g_core->dumpEvery = every ? every : 300;
}

// N8.7 5a: o produto entrega a IR do ListSink direto ao renderizador (system/render_bus); a validacao monta a IR pelos
// retornos do decodificador do legado (o adaptador de render_capture.cpp, o unico que conhece o PvrCaptureSink)
namespace {
void connect(Renderer* r) {
#if BS_VALIDACAO
    connect_legacy_decoder(r);
#else
    pvr_render_set_renderer(r);
#endif
}
} // namespace

void install(Mode m, uint32_t every) {
    if (m == Mode::Off) {  // desinstala e descarta (estatisticas, quadro, dispositivo Vulkan)
        connect(nullptr);
        g_core.reset();
        return;
    }
    g_vkGaveUp.store(false);  // N9.5 fase 5B: um renderizador novo tenta o Vulkan de novo
    auto next       = std::make_unique<Renderer>();  // estatisticas, quadro e conjuntos de ids recomecam
    next->dumpDir   = g_core ? g_core->dumpDir : std::string();
    next->dumpEvery = g_core ? g_core->dumpEvery : 300;
    next->mode      = m;
    next->every     = every ? every : 1;
    connect(next.get());  // o novo antes de o anterior sair
    g_core = std::move(next);
}

const Frame& last_frame() {
    static const Frame empty;
#if !BS_VALIDACAO
    render_flush();  // 60 FPS, passo F1: com o render em voo, os desenhos ainda estao com os handles do Vulkan
#endif
    return g_core ? g_core->frame : empty;
}

const Stats& stats() {
    static const Stats empty;
    return g_core ? g_core->st : empty;
}

std::string summary() {
    if (!g_core) return {};
    const Stats& s = g_core->st;
    char         b[1400];
    std::snprintf(b, sizeof b,
                  "[render-ir] renders %llu (conferidos %llu): desenhos %llu, vertices %llu, triangulos %llu, sprites %llu; "
                  "IR invalida %llu, triangulos divergentes %llu, imagens divergentes %llu; texturas conferidas %llu "
                  "(divergentes %llu, sem conversao nativa %llu; chaves distintas %llu, conteudos distintos %llu); quadros "
                  "divergentes %llu; volumes modificadores %llu (%llu triangulos, sem fechamento %llu), parametros "
                  "omitidos %llu; fog desenhos tabela/vertice/nenhum/tabela2 %llu/%llu/%llu/%llu (primeiro render "
                  "%llu/%llu/%llu/%llu), primeiro volume render %llu%s%s\n",
                  (unsigned long long)s.renders, (unsigned long long)s.checked, (unsigned long long)s.draws,
                  (unsigned long long)s.vertices, (unsigned long long)s.triangles, (unsigned long long)s.sprites,
                  (unsigned long long)s.invalid, (unsigned long long)s.triangle_mismatch, (unsigned long long)s.image_mismatch,
                  (unsigned long long)s.textures_checked, (unsigned long long)s.texture_mismatch,
                  (unsigned long long)s.textures_without_native, (unsigned long long)s.distinct_texture_keys,
                  (unsigned long long)s.distinct_texture_ids, (unsigned long long)s.frame_mismatch,
                  (unsigned long long)s.modifier_volumes, (unsigned long long)s.modifier_params,
                  (unsigned long long)s.modifier_unclosed, (unsigned long long)s.skipped_params,
                  (unsigned long long)s.fog_draws[0], (unsigned long long)s.fog_draws[1],
                  (unsigned long long)s.fog_draws[2], (unsigned long long)s.fog_draws[3],
                  (unsigned long long)s.fog_first_render[0], (unsigned long long)s.fog_first_render[1],
                  (unsigned long long)s.fog_first_render[2], (unsigned long long)s.fog_first_render[3],
                  (unsigned long long)s.modifier_first_render,
                  s.first_error.empty() ? "" : "; primeira: ", s.first_error.c_str());
    std::string out = b;
    std::snprintf(b, sizeof b,
                  "[render-ir] sombra: desenhos %llu (primeiro render %llu, FPU_SHAD_SCALE %03X); volumes sobre translucidos "
                  "%llu; inclusao %llu, exclusao %llu, com OU %llu, descarte misturado %llu, instrucao invalida %llu; dois volumes %llu; fog no primeiro render com tabela: FOG_DENSITY %04X, FOG_COL_RAM %06X, entradas "
                  "nao nulas %u de 128, maior valor %u\n",
                  (unsigned long long)s.shadow_draws, (unsigned long long)s.shadow_first_render, s.shadow_scale_first,
                  (unsigned long long)s.translucent_volumes, (unsigned long long)s.volume_inclusion,
                  (unsigned long long)s.volume_exclusion, (unsigned long long)s.volume_or, (unsigned long long)s.volume_mixed_cull,
                  (unsigned long long)s.volume_bad_instruction, (unsigned long long)s.two_volume, s.fog_density_first,
                  s.fog_color_first & 0xFFFFFF, s.fog_table_nonzero_first, s.fog_table_max_first);
    out += b;
    if (s.soft_frames || s.soft_failures || s.soft_image_mismatch) {
        std::snprintf(b, sizeof b, "[render-soft] quadros %llu, falhas %llu, imagens diferentes do caminho do TA %llu%s%s\n",
                      (unsigned long long)s.soft_frames, (unsigned long long)s.soft_failures,
                      (unsigned long long)s.soft_image_mismatch, s.soft_error.empty() ? "" : "; primeira: ", s.soft_error.c_str());
        out += b;
    }
    if (!s.vk_device.empty() || !s.vk_error.empty()) {
        char v[1800];
        std::snprintf(v, sizeof v,
                      "[render-vk] %s: quadros %llu, falhas %llu; texturas enviadas %llu (pelo decodificador do legado %llu, "
                      "descartadas do cache %llu, HD %llu, HD incompativeis %llu, HD adiadas %llu, exportadas %llu); dispositivo recriado %llu vez(es); comparados %llu: pixels diferentes %.4f%% (> 8 niveis %.4f%%), maior "
                      "diferenca %u, pior render %llu (%.3f%%); PSNR minimo %.1f dB, medio %.1f dB, quadros abaixo de 40 dB %llu; GPU por "
                      "quadro: media %.2f ms, pior %.1f ms; camadas translucidas por pixel ate %llu; AO em %llu renders (meia resolucao %llu); catalogo de materiais: %llu "
                      "envios, AO nas translucidas em %llu renders; luz das fontes em %llu renders (ate %u luzes); borda suave dos volumes em %llu renders; agua em %llu renders (%llu desenhos, imagem da cena ate %llu KiB); filtragem: %llu desenhos, texturas com mipmaps ate %llu (%llu promovidas); antialiasing das bordas em %llu renders; mascara do HUD em %llu slots%s%s\n",
                      s.vk_device.empty() ? "indisponivel" : s.vk_device.c_str(), (unsigned long long)s.vk_frames,
                      (unsigned long long)s.vk_failures, (unsigned long long)s.tex_uploads, (unsigned long long)s.tex_legacy,
                      (unsigned long long)s.tex_evicted, (unsigned long long)s.tex_replaced,
                      (unsigned long long)s.tex_replace_rejected, (unsigned long long)s.tex_replace_deferred,
                      (unsigned long long)s.tex_exported, (unsigned long long)s.vk_recoveries,
                      (unsigned long long)s.cmp_frames,
                      s.cmp_pixels ? 100.0 * double(s.cmp_diff) / double(s.cmp_pixels) : 0.0,
                      s.cmp_pixels ? 100.0 * double(s.cmp_diff8) / double(s.cmp_pixels) : 0.0, s.cmp_max,
                      (unsigned long long)s.cmp_worst_render, 100.0 * s.cmp_worst_fraction, s.cmp_frames ? s.cmp_min_psnr : 0.0,
                      s.cmp_frames ? s.cmp_psnr_sum / double(s.cmp_frames) : 0.0, (unsigned long long)s.cmp_below40,
                      s.vk_frames ? s.vk_gpu_ms_total / double(s.vk_frames) : 0.0, s.vk_gpu_ms_max,
                      (unsigned long long)s.vk_max_layers, (unsigned long long)s.vk_ao_frames,
                      (unsigned long long)s.vk_ao_half_frames, (unsigned long long)s.tex_materials,
                      (unsigned long long)s.vk_ao_surface_frames, (unsigned long long)s.vk_light_frames, s.vk_lights_max,
                      (unsigned long long)s.vk_soft_shadow_frames, (unsigned long long)s.vk_water_frames,
                      (unsigned long long)s.vk_water_draws, (unsigned long long)(s.vk_water_scene_bytes_max / 1024),
                      (unsigned long long)s.vk_filtered_draws, (unsigned long long)s.vk_mip_textures_max,
                      (unsigned long long)s.vk_mip_promotions, (unsigned long long)s.vk_aa_frames,
                      (unsigned long long)s.vk_hud_mask_frames,
                      s.vk_error.empty() ? "" : "; ",
                      s.vk_error.c_str());
        out += v;
    }
    if (s.list_checked) {  // N8.7: o ListSink nativo contra a captura
        std::snprintf(b, sizeof b,
                      "[lista-nativa] renders conferidos %llu, IR diferentes %llu, fins de lista diferentes %llu; volumes "
                      "inclusao %llu (captura %llu), "
                      "exclusao %llu (%llu), com OU %llu (%llu)%s%s\n",
                      (unsigned long long)s.list_checked, (unsigned long long)s.list_mismatch,
                      (unsigned long long)ta_list_end_mismatches(),
                      (unsigned long long)s.list_volume_inclusion, (unsigned long long)s.volume_inclusion,
                      (unsigned long long)s.list_volume_exclusion, (unsigned long long)s.volume_exclusion,
                      (unsigned long long)s.list_volume_or, (unsigned long long)s.volume_or,
                      s.list_error.empty() ? "" : "; primeira: ", s.list_error.c_str());
        out += b;
    }
    out += pvr_frame_state_summary();  // N8.7 3a (validacao): o FrameState em sombra contra o banco do legado
    out += vram_heap_summary();        // N8.7 3b (validacao): a memoria das texturas em sombra contra o modelo da VRAM
    out += pvr_display_summary();      // N8.7 3c (validacao): o servico de exibicao em sombra contra a saida do legado
    out += holly_event_status_summary();  // N8.7 4a (validacao): o banco de status em sombra contra o controlador
    out += sh4_dmac_ch2_summary();        // N8.7 4b (validacao): a copia do canal 2 em sombra contra o DMAC
    out += ta_area4_summary();            // N8.7 4c (validacao): a entrada da area 4 em sombra contra o TA
    out += pvr_render_pass_summary();     // N8.7 4d (validacao): a passagem de render em sombra contra a referencia
    out += holly_sb_summary();            // N8.7 5b (validacao): o system block nativo em sombra contra o legado
#if BS_VALIDACAO
    out += "[texture-cache] texturas velhas pela geracao " + std::to_string(s.tex_stale) +
           (s.tex_stale_error.empty() ? std::string() : "; primeira: " + s.tex_stale_error) + "\n";
#endif
    if (s.hires_renders) {  // N7c: resolucao interna
        char r[300];
        std::snprintf(r, sizeof r,
                      "[render-escala] alvo %ux%u: renders %llu; VBlanks com a imagem maior %llu, sem %llu; leitura de volta "
                      "(so a reduzida, feita na GPU): media %.2f ms por render\n",
                      s.hires_w, s.hires_h, (unsigned long long)s.hires_renders, (unsigned long long)s.hires_shown,
                      (unsigned long long)s.hires_missed, s.hires_cpu_ms_total / double(s.hires_renders));
        out += r;
    }
    return out;
}

} // namespace bs::transitional::render_capture
