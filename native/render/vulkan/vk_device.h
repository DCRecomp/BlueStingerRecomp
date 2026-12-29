#pragma once
// N7b: backend Vulkan do IRenderDevice (render.h). Renderiza a CommandList num alvo OFFSCREEN e devolve a imagem na
// resolucao do jogo (read_frame), que vai para o framebuffer emulado. As regras do PVR2 seguem o rasterizador de
// referencia em software (frame_prep na CPU; pvr.frag e resolve.comp na GPU).
// O Vulkan e carregado em tempo de execucao (vulkan-1.dll / libvulkan.so.1): sem SDK nem biblioteca de importacao.
// Sem GPU ou sem os recursos exigidos (depthClamp, fragmentStoresAndAtomics), create() falha com o motivo e o jogo
// continua no software.
//
// N7c: resolucao interna e apresentacao direta.
//   - set_scale: a geometria e desenhada num alvo maior (as contas do modo fiel em cada pixel do alvo). A imagem maior
//     fica na GPU, num anel de "slots" apresentaveis (last_slot); so a reducao para a resolucao do jogo (calculada na
//     GPU) volta para a CPU, para o framebuffer emulado continuar coerente.
//   - present_*: o MESMO dispositivo desenha na janela (swapchain propria): a imagem do jogo (um slot, sem passar pela
//     CPU, ou uma imagem da CPU: software, filmes) na area 4:3 e as camadas nativas (menu, legendas) na resolucao da
//     janela. O renderizador roda na thread do jogo e a apresentacao na da janela: a fila e compartilhada com trava.
#include "render/post_shader.h"
#include "render/render.h"
#include "render/water.h"

#include <cstdint>
#include <memory>
#include <string>
#include <vector>

namespace bs::native::render {

struct VulkanStats {
    std::string device;
    bool        integrated = false;  // GPU integrada ao processador (memoria e energia divididas com ele)
    uint64_t    frames = 0, triangles = 0, culled = 0, nonfinite_depth = 0, batches = 0, pipelines = 0;
    uint64_t    fragments = 0, fragment_retries = 0, uploads = 0;
    // N8.7: realocacoes do buffer de triangulos e regravacoes dos descritores do quadro (cada realocacao regrava: o
    // handle novo pode ser igual ao liberado)
    uint64_t    tri_reallocs = 0, frame_set_writes = 0;
    // N8.7: quadros com volumes modificadores aplicados (volumes.comp) e os triangulos deles; volumes da lista 3 ignorados
    uint64_t    volume_frames = 0, volume_triangles = 0, translucent_volumes_ignored = 0;
    uint64_t    ao_frames = 0;  // N9.6 fase 1: renders com a oclusao ambiente aplicada
    uint64_t    ao_half_frames = 0;  // N9.6 fase 1: deles, os em meia resolucao (qualidades media e baixa)
    // as imagens do AO vivas agora (pixels x bytes do formato; 0 = nenhuma): rgba8 no alvo na alta, rgba32f em meia
    // resolucao (arredondada para cima) na media e na baixa; o AO desligado devolve a memoria no proximo submit
    uint64_t    ao_image_bytes = 0;
    uint64_t    ao_surface_frames = 0;  // N9.6 fase 2b: renders com o AO escrito para as translucidas do catalogo
    uint64_t    light_frames = 0;       // N9.6 fase 3: renders com a luz das fontes do catalogo aplicada
    uint32_t    lights_max = 0;         // o maior numero de luzes num render
    uint64_t    soft_shadow_frames = 0;  // N9.6 fase 4: renders com a borda suave dos volumes
    // N9.7: renders com a agua aprimorada aplicada (a copia da cena feita e ao menos um desenho de agua pela variante
    // -DWATER), os desenhos de agua desenhados por ela, e a imagem da cena para a agua viva agora (bytes; 0 = nenhuma)
    uint64_t    water_frames = 0, water_draws = 0;
    uint64_t    water_scene_bytes = 0;
    // N9.8 fase 8.1: a filtragem da Remastered. mipmaps = o formato das texturas aceita a geracao dos niveis pela GPU (blit
    // linear); max_anisotropy = o maior nivel da anisotropica (1 = sem o recurso); filtered_draws = desenhos pela variante
    // -DFILTERED; mip_textures = as texturas vivas com a cadeia de mipmaps; mip_promotions = as que ganharam a cadeia ao
    // ligar a filtragem (o envio delas foi antes)
    bool        mipmaps = false;
    uint32_t    max_anisotropy = 1;
    uint64_t    filtered_draws = 0, mip_textures = 0, mip_promotions = 0;
    // N9.8 fase 8.3 (A2): renders com o antialiasing das bordas da cena 3D aplicado (aa.comp) e a imagem de saida dele viva
    // agora (bytes; 0 = nenhuma: sai com o antialiasing desligado)
    uint64_t    aa_frames = 0, aa_image_bytes = 0;
    // N9.8 fase 8.4: slots com a mascara do HUD no alfa (hudmask.comp) e os blocos de 8x8 marcados como HUD no ultimo deles
    uint64_t    hud_mask_frames = 0, hud_mask_tiles = 0;
    uint64_t    negative_depth_frames = 0;  // quadros com 1/w negativo (profundidade deslocada, ver frame_prep)
    // garantias do modo fiel (igualdade bit a bit com o software): ambiente FP do software nos shaders
    // (VK_KHR_shader_float_controls) e profundidade crua (VK_EXT_depth_range_unrestricted)
    bool        float_controls = false, denorm_preserve = false, raw_depth = false;
    std::string last_error;  // motivo da ultima falha de um quadro (vazio = nenhuma)
    double      gpu_ms_total = 0, gpu_ms_max = 0;  // tempo de GPU de cada quadro (timestamps; sem eles, do envio ate o fim visto)
    double      wait_ms_total = 0;                 // a thread do jogo parada esperando a GPU terminar o quadro
    uint64_t    max_layers = 0;                    // maior lista de fragmentos translucidos num pixel
    uint64_t    readback_bytes = 0;                // bytes lidos de volta pela CPU (todos os quadros)
    uint64_t    slots_written = 0, slots_skipped = 0;  // imagens maiores guardadas / sem slot livre
    bool        timestamps = false;                    // a fila mede tempo de GPU (post_timings)
    // N7c: a maior altura interna (4:3) que o dispositivo comporta: o lado maximo das imagens e ~1/4 da maior memoria
    // local da GPU para os alvos (cor, profundidade, listas por pixel, slots: ~96 bytes por pixel do alvo)
    uint32_t    max_internal_height = 480;
};

// Camada nativa sobre a saida inteira (ARGB pre-multiplicado, width x height = o tamanho da janela).
struct PresentLayer {
    const uint32_t* argb = nullptr;
    uint32_t        width = 0, height = 0;
    uint64_t        version = 0;  // muda quando o conteudo muda: so entao a camada vai para a GPU
};

// N7c (secao 21): um passe da cadeia de pos-processamento: o shader (post_builtin_color ou um carregado por post_load)
// e os 16 parametros dele (o bloco `Post` dos shaders de passe).
struct PostPass {
    int   shader = -1;
    float params[kPostParams] = {};
    // binding 1 do passe: -1 = a imagem original do jogo (antes da cadeia); k = a ENTRADA do passe k, que so pode ser o
    // imediatamente anterior (o bloom compoe o borrado sobre a imagem de antes dele)
    int   original = -1;
    // N9.8 fase 8.4: o passe interno no modo da mascara do HUD (o alfa da imagem e a mascara de hudmask.comp: a nitidez e
    // o bloom so na cena 3D, os outros repassam o alfa). A apresentacao so o mantem quando a fonte e um slot com a mascara
    // (VulkanDevice::set_hud_mask); senao o passe roda como antes. Os shaders de mod nao o usam
    bool  hud_mask = false;
};

// Passes internos (secao 21), na interface dos de mods. Os ainda nao implementados devolvem -1 em post_builtin.
// N9.6 fase 1: a qualidade da oclusao ambiente (VulkanDevice::set_ambient_occlusion_quality)
enum class AoQuality : uint8_t { Low, Medium, High };

enum class PostBuiltin : uint8_t { Color, Tonemap, Sharpen, BloomBlurH, BloomBlurV, Crt, Count };

// a diferenca entre dois timestamps com `bits` validos (o contador volta a zero em 2^bits)
inline uint64_t timestamp_delta(uint64_t start, uint64_t end, uint32_t bits) {
    const uint64_t d = end - start;
    return bits >= 64 ? d : d & ((uint64_t(1) << bits) - 1);
}

struct PostTiming {  // tempo de GPU de um shader da cadeia (consultas de timestamp)
    int      shader = -1;
    uint64_t passes = 0;
    double   ms_total = 0;
};

inline constexpr uint32_t kMaxPresentLayers = 3;  // legendas, menu, aviso (app/window_present.h)

struct PresentRequest {
    uint32_t        out_w = 0, out_h = 0;  // tamanho da janela em pixels
    bool            vsync = true;
    bool            recreate_swapchain = false;
    float           area[4] = {};          // area do jogo em pixels da saida (x, y, largura, altura)
    // N9.5 fase 1: a area da imagem da CPU quando ela difere da do slot (o quadro largo: o slot no 16:9, a imagem da CPU
    // de 640 x 480 no 4:3 central, sem esticar). Largura 0 = a mesma `area`.
    float           cpu_area[4] = {};
    // a imagem do jogo: um slot (render na resolucao interna; slot_seq != 0) ou a da CPU (argb)
    uint64_t        slot_seq = 0;
    uint32_t        slot_y0 = 0, slot_rows = 0;  // as linhas do slot que correspondem ao exibido
    const uint32_t* argb = nullptr;              // ARGB8888, width x height
    uint32_t        width = 0, height = 0;
    uint64_t        argb_version = 0;            // muda a cada quadro novo
    bool            linear = true;               // filtragem ao ampliar (a imagem da CPU na resolucao do jogo)
    // N9.8 fase 8.3 (A1): a reducao por area na imagem do jogo quando ela e mais de 2x maior que a area na janela (so com
    // `linear`); ate 2:1 o bilinear de sempre
    bool            area_filter = false;
    // pos-processamento: so na imagem do jogo, antes das camadas (texto nitido); vazio = a imagem como esta
    const PostPass* post = nullptr;
    uint32_t        post_count = 0;
    PresentLayer    layers[kMaxPresentLayers];
    uint32_t        layer_count = 0;
    std::vector<uint32_t>* capture = nullptr;    // != nullptr: a imagem apresentada (ARGB, out_w x out_h)
};

struct PresentStats {
    uint64_t frames = 0, slot_frames = 0, cpu_frames = 0, recreated = 0;  // quadros; com slot; com imagem da CPU
    uint64_t post_frames = 0;                                             // quadros com pos-processamento
    uint64_t upload_bytes = 0;                                            // imagens da CPU e camadas enviadas
    double   cpu_ms_total = 0, cpu_ms_max = 0;  // trabalho da CPU por quadro: gravar, enviar, submeter (sem as esperas)
    double   wait_ms_total = 0;                 // esperas: quadro anterior, imagem da swapchain e vkQueuePresentKHR (V-Sync)
};

class VulkanDevice : public IRenderDevice {
public:
    // instance_extensions: as da superficie da janela (SDL_Vulkan_GetInstanceExtensions); vazias = so offscreen
    static std::unique_ptr<VulkanDevice> create(std::string* error, const std::vector<std::string>& instance_extensions = {});
    // A imagem do ultimo submit/present_image na resolucao do jogo: ARGB8888, width x height, de cima para baixo.
    virtual Result<void>       read_frame(std::vector<uint32_t>& argb, uint32_t& width, uint32_t& height) = 0;
    virtual const VulkanStats& stats() const = 0;
    // 60 FPS, passo F1 (docs/N9-PLANO.md secao 19): o submit em duas metades. submit_begin grava e envia o quadro e volta
    // sem esperar a GPU; submit_finish espera, confere e completa o quadro (refaz se as listas por pixel nao couberam).
    // submit = as duas seguidas. `cl` tem de continuar viva e igual ate o submit_finish. As chamadas que usam a GPU na
    // thread do jogo (outro submit, read_slot, texturas) completam antes o quadro em voo; um submit_finish sem quadro em
    // voo devolve o resultado do ultimo.
    virtual Result<void> submit_begin(const CommandList& cl) = 0;
    virtual Result<void> submit_finish() = 0;
    // N7c: resolucao interna (1 = a do jogo: modo fiel, bit a bit igual ao software). Com escala, cada submit guarda a
    // imagem maior num slot (last_slot) e read_frame devolve a reducao dela.
    virtual void     set_scale(float scale) = 0;
    virtual float    scale() const          = 0;
    // N9.5 fase 1: o slot tambem na escala 1 (o quadro largo da Remastered: a apresentacao desenha o slot, e read_frame
    // devolve o quadro inteiro, do qual a CPU tira o recorte do jogo). Desligado = so com escala, como no N7c.
    virtual void     set_always_slot(bool on) = 0;
    // N9.6 fase 1: oclusao ambiente no proximo submit (so a Remastered liga; desligada = a imagem de antes do N9.6). So
    // age no render do framebuffer (altura 480, largura >= 640) e nos pixels da cena 3D.
    virtual void     set_ambient_occlusion(bool on) = 0;
    // N9.6 fase 3: a luz das fontes do catalogo (kMaterialEmissive) no proximo submit: cada desenho delas vira uma luz
    // pontual somada a cena 3D (so no render do framebuffer). Desligada = a imagem de antes
    virtual void     set_lighting(bool on) = 0;
    // N9.6 fase 4: as sombras aprimoradas no proximo submit: os volumes originais com a borda suave e as sombras de
    // contato da luz das fontes (so no render do framebuffer). Desligadas = a imagem de antes
    virtual void     set_shadows(bool on) = 0;
    // N9.7: a agua aprimorada no proximo submit (Original = desligada, a imagem de antes) e a fase das ondas (o numero do
    // render, water.h). So os desenhos translucidos com kMaterialWater no catalogo, so no render do framebuffer. A imagem
    // da cena para a agua nasce no primeiro quadro que tiver um desses desenhos e sai com a agua desligada.
    virtual void     set_water(WaterQuality q, uint64_t render) = 0;
    // N9.8 fase 8.1: a filtragem das texturas no proximo submit (0 = a do fiel, so o maior nivel; 1 = trilinear; 2 =
    // trilinear com a anisotropica de `anisotropy`, limitada a stats().max_anisotropy). Ligada, as texturas ganham a cadeia
    // de mipmaps (as ja enviadas, de uma vez, no submit seguinte) e os desenhos bilineares vao pela variante -DFILTERED. O
    // ponto, a agua e a filtragem desligada ficam como o fiel. Sem stats().mipmaps, nada muda.
    virtual void     set_filtering(uint32_t mode, uint32_t anisotropy) = 0;
    // N9.8 fase 8.3 (A2): o antialiasing das bordas da cena 3D no proximo submit (aa.comp, depois dos volumes e antes das
    // translucidas; so os pixels com o bit 1 do anexo de sombra mudam). So no render do framebuffer. Desligado = a imagem de
    // antes
    virtual void     set_edge_antialiasing(bool on) = 0;
    // N9.8 fase 8.4: a mascara do HUD no alfa de cada slot escrito daqui em diante (hudmask.comp: 1 na cena 3D fora dos
    // desenhos translucidos 2D, 0 no resto). O RGB do slot, o alvo e a imagem que volta para a CPU nao mudam. Desligada, o
    // slot fica como antes (sem o compute)
    virtual void     set_hud_mask(bool on) = 0;
    // N9.6 fase 1: a qualidade do AO (alta: o alvo inteiro, 8 direcoes x 4 passos, a primeira versao e o padrao do
    // dispositivo; media: meia resolucao com a reconstrucao pela profundidade, 8 x 4; baixa: meia resolucao, 4 x 3)
    virtual void     set_ambient_occlusion_quality(AoQuality q) = 0;
    virtual uint64_t last_slot(uint32_t& width, uint32_t& height) const = 0;  // 0 = o ultimo submit nao tem slot
    // Le de volta as linhas [y0, y0 + rows) de um slot (capturas e testes; nao no caminho normal). false = o slot ja foi
    // reaproveitado.
    virtual bool     read_slot(uint64_t seq, uint32_t y0, uint32_t rows, std::vector<uint32_t>& argb, uint32_t& width) = 0;

    // Apresentacao direta (thread da janela).
    virtual uint64_t     instance_handle() const = 0;  // VkInstance, para criar a superficie (SDL_Vulkan_CreateSurface)
    virtual bool         present_attach(uint64_t surface, std::string* error) = 0;  // VkSurfaceKHR (o chamador e dono)
    virtual void         present_detach() = 0;  // antes de destruir a superficie
    virtual Result<void> present(const PresentRequest& r) = 0;
    virtual const PresentStats& present_stats() const = 0;

    // Pos-processamento (secao 21). post_load cria o modulo e o pipeline de um shader de passe JA validado
    // (validate_post_spirv); -1 com o motivo se o driver o recusar. post_builtin_color: o passe interno de correcao de
    // cor (p[0] = brilho, contraste, gamma, saturacao); -1 sem a cadeia. post_run: a cadeia sobre uma imagem da CPU,
    // fora da janela (testes); sem passes, a propria imagem.
    virtual int          post_load(std::span<const uint32_t> spirv, std::string* error) = 0;
    virtual int          post_builtin_color() = 0;
    virtual int          post_builtin(PostBuiltin which) = 0;
    // tempo de GPU medido por shader desde o inicio (vazio sem timestamps no dispositivo)
    virtual std::vector<PostTiming> post_timings() = 0;
    virtual Result<void> post_run(std::span<const uint32_t> argb, uint32_t width, uint32_t height, std::span<const PostPass> passes,
                                  std::vector<uint32_t>& out) = 0;
};

int vulkan_live_objects();  // objetos Vulkan criados e nao destruidos (0 depois de destruir o dispositivo; sem a instancia, que e do processo)

// Um dispositivo por processo, compartilhado pelo renderizador (thread do jogo) e pela apresentacao (janela): a imagem
// na resolucao interna nunca sai da GPU. vulkan_shared_configure antes do primeiro vulkan_shared (as extensoes da
// superficie); vulkan_shared_lost(d) depois de uma perda do dispositivo: o proximo vulkan_shared cria outro (quem
// guarda o antigo o solta, e a geracao muda).
void                          vulkan_shared_configure(std::vector<std::string> instance_extensions);
std::shared_ptr<VulkanDevice> vulkan_shared(std::string* error);
void                          vulkan_shared_lost(const VulkanDevice* lost);
uint64_t                      vulkan_shared_generation();

} // namespace bs::native::render
