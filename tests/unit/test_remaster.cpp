// N9.2 (docs/N9-2-INTERFACE.md): a interface nativa da Remastered sem janela nem jogo. O modelo (navegacao, confirmacoes,
// perfis, Continuar) e o desenho (todas as telas e as paginas das configuracoes, nos dois idiomas, de 800 x 600 a 3840 x 2160,
// sem texto cortado). BS_REMASTER_CAPTURAS=<pasta> grava as imagens (BMP) para conferencia.
#include "test.h"

#include "remaster/desenho.h"
#include "remaster/entrada_titulo.h"
#include "remaster/interface.h"
#include "settings_menu.h"
#include "text/text_engine.h"

#include <algorithm>
#include <chrono>
#include <cmath>
#include <cstdio>
#include <cstdlib>
#include <filesystem>
#include <fstream>
#include <random>
#include <string>
#include <vector>

namespace rm = bs::remaster;
using bs::MenuAction;

namespace {

std::vector<rm::Perfil> dois_perfis() {
    return {{0, 1700000000, true}, {2, 1700005000, true}, {4, 1700009000, false}};  // o 4 e o mais novo, mas danificado
}
int achar(const rm::Vista& v, const std::string& r) {
    for (size_t i = 0; i < v.itens.size(); ++i)
        if (v.itens[i].rotulo == r) return int(i);
    return -1;
}
void ate(rm::Interface& ui, const std::string& r) {
    for (int i = 0; i < 20 && ui.vista().itens[size_t(ui.vista().selecionado)].rotulo != r; ++i) ui.input(MenuAction::Down);
}

void gravar_bmp(const std::filesystem::path& p, const std::vector<uint32_t>& px, uint32_t w, uint32_t h) {
    std::ofstream f(p, std::ios::binary);
    const uint32_t tam = 54 + w * h * 4;
    auto u32 = [&](uint32_t v) { f.write(reinterpret_cast<const char*>(&v), 4); };
    auto u16 = [&](uint16_t v) { f.write(reinterpret_cast<const char*>(&v), 2); };
    f.write("BM", 2), u32(tam), u32(0), u32(54), u32(40), u32(w), u32(uint32_t(-int32_t(h))), u16(1), u16(32), u32(0), u32(w * h * 4),
        u32(2835), u32(2835), u32(0), u32(0);
    // a camada e pre-multiplicada sobre transparente: para ver, sobre um cinza medio (o "jogo")
    for (uint32_t v : px) {
        const uint32_t a = v >> 24, inv = 255 - a, fundo = 0x50;
        const uint8_t  b[4] = {uint8_t((v & 0xFF) + fundo * inv / 255), uint8_t(((v >> 8) & 0xFF) + fundo * inv / 255),
                              uint8_t(((v >> 16) & 0xFF) + fundo * inv / 255), 255};
        f.write(reinterpret_cast<const char*>(b), 4);
    }
}

} // namespace

BS_TEST(remaster_menu_inicial_itens_e_continuar) {
    rm::Interface ui;
    ui.abrir_inicial({});
    auto v = ui.vista();
    BS_CHECK(v.sobreTitulo && v.tela == rm::Tela::Inicial);
    for (const char* r : {"Novo jogo", "Continuar", "Carregar", "Configurações", "Extras", "Sair"}) BS_CHECK(achar(v, r) >= 0);
    // sem perfil: Continuar e Carregar desativados, a selecao comeca em Novo jogo e pula os desativados
    BS_CHECK(!v.itens[size_t(achar(v, "Continuar"))].ativo && !v.itens[size_t(achar(v, "Carregar"))].ativo);
    BS_CHECK(v.selecionado == 0);
    ui.input(MenuAction::Down);
    BS_CHECK(ui.vista().itens[size_t(ui.vista().selecionado)].rotulo == "Configurações");
    ui.input(MenuAction::Back);  // o menu inicial nao fecha
    BS_CHECK(ui.aberta() && !ui.tomar());
    // com perfis: Continuar selecionado e leva o valido mais recente (o 2; o 4 esta danificado)
    ui.abrir_inicial(dois_perfis());
    v = ui.vista();
    BS_CHECK(v.itens[size_t(v.selecionado)].rotulo == "Continuar" && v.itens[size_t(v.selecionado)].detalhe.find("Perfil 3") == 0);
    ui.input(MenuAction::Confirm);
    auto s = ui.tomar();
    BS_CHECK(s && s->pedido == rm::Pedido::Carregar && s->arquivo == 2);
    BS_CHECK(!ui.tomar());  // uma vez so
    ate(ui, "Novo jogo");
    ui.input(MenuAction::Confirm);
    s = ui.tomar();
    BS_CHECK(s && s->pedido == rm::Pedido::NovoJogo);
}

BS_TEST(remaster_perfis_sem_vmu_e_confirmacao_na_pausa) {
    rm::Interface ui;
    ui.abrir_inicial(dois_perfis());
    ate(ui, "Carregar");
    ui.input(MenuAction::Confirm);
    auto v = ui.vista();
    BS_CHECK(v.tela == rm::Tela::Perfis && v.itens.size() == 4);  // tres perfis e Voltar
    for (const auto& i : v.itens) BS_CHECK(i.rotulo.find("VMU") == std::string::npos && i.rotulo.find("Slot") == std::string::npos);
    BS_CHECK(!v.itens[2].ativo && v.itens[2].detalhe == "Arquivo danificado");
    ui.input(MenuAction::Down);  // Perfil 3
    ui.input(MenuAction::Confirm);
    auto s = ui.tomar();  // no menu inicial nao ha partida a perder: sem confirmacao
    BS_CHECK(s && s->pedido == rm::Pedido::Carregar && s->arquivo == 2);
    // Voltar das telas de dentro restaura a anterior e a selecao
    ui.abrir_inicial(dois_perfis());
    ate(ui, "Carregar");
    ui.input(MenuAction::Confirm);
    ui.input(MenuAction::Back);
    BS_CHECK(ui.tela() == rm::Tela::Inicial && ui.vista().itens[size_t(ui.vista().selecionado)].rotulo == "Carregar");
    // na pausa: carregar pede confirmacao (perde o progresso); Cancelar volta aos perfis
    ui.abrir_pausa(dois_perfis());
    v = ui.vista();
    BS_CHECK(!v.sobreTitulo && !v.itens[size_t(achar(v, "Salvar"))].ativo);  // Salvar: N9.3
    ate(ui, "Carregar");
    ui.input(MenuAction::Confirm);
    ui.input(MenuAction::Confirm);  // Perfil 1
    BS_CHECK(ui.tela() == rm::Tela::Confirmar && !ui.tomar());
    BS_CHECK(ui.vista().texto.find("progresso") != std::string::npos);
    ui.input(MenuAction::Down), ui.input(MenuAction::Confirm);  // Cancelar
    BS_CHECK(ui.tela() == rm::Tela::Perfis && !ui.tomar());
    ui.input(MenuAction::Confirm);  // Perfil 1 de novo, agora Sim
    ui.input(MenuAction::Confirm);
    s = ui.tomar();
    BS_CHECK(s && s->pedido == rm::Pedido::Carregar && s->arquivo == 0);
    // Menu principal e Sair tambem confirmam; Voltar na pausa retoma
    ui.abrir_pausa({});
    ate(ui, "Menu principal");
    ui.input(MenuAction::Confirm);
    BS_CHECK(ui.tela() == rm::Tela::Confirmar);
    ui.input(MenuAction::Confirm);
    s = ui.tomar();
    BS_CHECK(s && s->pedido == rm::Pedido::MenuPrincipal);
    ui.abrir_pausa({});
    ui.input(MenuAction::Back);
    s = ui.tomar();
    BS_CHECK(s && s->pedido == rm::Pedido::Retomar);
    // a espera ignora a entrada; o erro volta a origem
    ui.abrir_inicial({});
    ui.aguardar("Carregando");
    ui.input(MenuAction::Confirm);
    BS_CHECK(ui.tela() == rm::Tela::Aguarde && !ui.tomar());
    ui.erro("falhou");
    ui.input(MenuAction::Confirm);
    BS_CHECK(ui.tela() == rm::Tela::Inicial);
}

// Gravar problema na pausa: so com a gravacao disponivel; o nome acompanha o estado
BS_TEST(remaster_gravar_problema_na_pausa) {
    rm::Interface ui;
    ui.abrir_pausa({});
    BS_CHECK(achar(ui.vista(), "Gravar problema") < 0);
    ui.set_gravacao(true, false);
    ate(ui, "Gravar problema"), ui.input(MenuAction::Confirm);
    auto s = ui.tomar();
    BS_CHECK(s && s->pedido == rm::Pedido::Gravacao);
    ui.set_gravacao(true, true);
    ui.abrir_pausa({});
    ate(ui, "Parar e salvar grava\xC3\xA7\xC3\xA3o"), ui.input(MenuAction::Confirm);
    s = ui.tomar();
    BS_CHECK(s && s->pedido == rm::Pedido::Gravacao && achar(ui.vista(), "Gravar problema") < 0);
}

BS_TEST(remaster_ingles_e_acoes) {
    rm::Interface ui(bs::UiLang::En);
    ui.abrir_pausa(dois_perfis());
    const auto v = ui.vista();
    for (const char* r : {"Resume", "Save", "Load", "Settings", "Main menu", "Quit game"}) BS_CHECK(achar(v, r) >= 0);
    BS_CHECK(rm::Interface::data_texto(0, bs::UiLang::En) == "date unknown");
    rm::Acao a;
    BS_CHECK(rm::acao_de_nome("carregar", a) && a == rm::Acao::Carregar && !rm::acao_de_nome("x", a));
    BS_CHECK(std::string(rm::acao_nome(rm::Acao::NovoJogo)) == "novojogo");
}

BS_TEST(remaster_desenho_sem_cortes_em_resolucoes_e_idiomas) {
    rm::Desenho d;
    BS_CHECK(d.texto_ok());  // as fontes vem embutidas nos dois sistemas: sem elas e falha (revisao Codex 20261104-222855)
    if (!d.texto_ok()) return;
    const char* dir = std::getenv("BS_REMASTER_CAPTURAS");
    const std::pair<uint32_t, uint32_t> tamanhos[] = {{800, 600}, {1024, 768}, {1280, 720}, {1366, 768}, {1920, 1080},
                                                      {2560, 1080}, {2560, 1440}, {3840, 2160}};
    size_t imagens = 0, cortes = 0;
    for (const bs::UiLang lang : bs::kUiLangs) {
        auto              T  = [&](const char* pt, const char* en) { return bs::ui_text(lang, pt, en); };
        const std::string id = std::string(bs::ui_lang_code(lang)).substr(0, 2);
        rm::Interface ui(lang);
        ui.set_versao("v0.9.0-teste");
        // as telas da Remastered
        std::vector<std::pair<std::string, rm::Vista>> telas;
        ui.abrir_inicial(dois_perfis()), telas.push_back({"inicial", ui.vista()});
        ui.abrir_inicial({}), telas.push_back({"inicial-vazio", ui.vista()});
        ui.abrir_inicial(dois_perfis()), ate(ui, T("Carregar", "Load")), ui.input(MenuAction::Confirm), telas.push_back({"perfis", ui.vista()});
        ui.abrir_inicial({}), ate(ui, T("Extras", "Extras")), ui.input(MenuAction::Confirm), telas.push_back({"extras", ui.vista()});
        ui.abrir_inicial({}), ui.aguardar(bs::ui_fill(T("Carregando o perfil {0}...", "Loading profile {0}..."), "1")), telas.push_back({"aguarde", ui.vista()});
        ui.abrir_inicial({}), ui.erro(T("Não foi possível carregar este perfil. O arquivo pode estar danificado ou não ser deste jogo.",
                                          "This profile could not be loaded. The file may be damaged or not belong to this game.")),
            telas.push_back({"erro", ui.vista()});
        ui.set_gravacao(true, true);  // o item mais longo
        ui.abrir_pausa(dois_perfis()), telas.push_back({"pausa", ui.vista()});
        ui.abrir_pausa(dois_perfis()), ate(ui, T("Menu principal", "Main menu")), ui.input(MenuAction::Confirm), telas.push_back({"confirmar", ui.vista()});
        // as paginas das configuracoes (o mesmo modelo do menu interno)
        bs::Preferences p;
        p.subtitles.language = bs::ui_lang_code(lang);
        bs::native::settings::Capabilities caps;
        caps.vulkan = true, caps.max_msaa = 8, caps.max_anisotropy = 16, caps.max_height = 2160;
        bs::SettingsMenu cfg(p, caps, {"en-US", "pt-BR", "es-ES", "fr-FR", "ru-RU", "ja-JP", "zh-CN"}, bs::native::edition::profile_for(bs::native::edition::Edition::Remastered));
        std::vector<std::pair<std::string, bs::MenuView>> paginas;
        cfg.open();
        const size_t principais = cfg.view().items.size();
        paginas.push_back({"config", cfg.view()});
        for (size_t k = 0; k + 1 < principais; ++k) {
            cfg.open();
            for (size_t j = 0; j < k; ++j) cfg.input(MenuAction::Down, 0);
            if (!cfg.view().items[k].submenu) continue;
            cfg.input(MenuAction::Confirm, 0);
            paginas.push_back({"config-" + std::to_string(k), cfg.view()});
        }
        {  // issue 12: as paginas de remapear, cheias, e a espera da tecla
            bs::ControlsInfo ci;
            for (const char* a : {"ANALOG_UP", "ANALOG_DOWN", "ANALOG_LEFT", "ANALOG_RIGHT", "A", "B", "X", "Y", "START", "LT", "RT", "UP",
                                  "DOWN", "LEFT", "RIGHT"})
                ci.keyboard.push_back({a, {"RIGHT", "BACKSPACE"}});
            for (const char* a : {"A", "B", "X", "Y", "START", "LT", "RT", "UP", "DOWN", "LEFT", "RIGHT", "CAMERA_CENTRALIZAR"})
                ci.gamepad.push_back({a, {"dpleft", "rightshoulder"}});
            ci.sticks = bs::ControlsInfo::Sticks::Custom;
            cfg.set_controls_info(ci);
            cfg.open();
            for (int j = 0; j < 3; ++j) cfg.input(MenuAction::Down, 0);
            cfg.input(MenuAction::Confirm, 0);
            for (const char* nome : {"config-teclado", "config-controle"}) {
                cfg.input(MenuAction::Down, 0);
                if (std::string(nome) == "config-controle") cfg.input(MenuAction::Down, 0);
                cfg.input(MenuAction::Confirm, 0);
                paginas.push_back({nome, cfg.view()});
                cfg.input(MenuAction::Confirm, 0);
                paginas.push_back({std::string(nome) + "-espera", cfg.view()});
                BS_CHECK(!cfg.view().prompt.empty());
                cfg.cancel_capture(), cfg.input(MenuAction::Back, 0);
            }
            ci.keyboardLock = bs::ControlsInfo::Lock::BadFile, ci.gamepadLock = bs::ControlsInfo::Lock::XInput;
            cfg.set_controls_info(ci);
            paginas.push_back({"config-controles-travados", cfg.view()});
        }
        // os graficos com todos os recursos ligados, linha a linha (a lista rola): os valores mais compridos, em duas telas
        for (const auto res : {bs::native::settings::Resolution::Original, bs::native::settings::Resolution::P1080}) {
            bs::Preferences q = p;
            q.graphics.resolution = res;
            caps.features = bs::native::settings::Features::all(), caps.wide_frame = true;
            bs::SettingsMenu todos(q, caps, {bs::ui_lang_code(lang)}, bs::native::edition::profile_for(bs::native::edition::Edition::Remastered));
            todos.open(), todos.input(MenuAction::Confirm, 0);
            const size_t linhas = todos.view().items.size();
            for (size_t k = 0; k < linhas; k += 6) {
                for (const auto& [w, h] : {std::pair<uint32_t, uint32_t>{800, 600}, {1280, 720}}) {
                    d.camada_config(todos.view(), w, h, false, rm::area_4x3(w, h));
                    for (const auto& c : d.cortes())
                        std::fprintf(stderr, "  corte %s graficos %ux%u: \"%s\" precisa %.0f, cabe %.0f\n", id.c_str(), w, h, c.texto.c_str(), c.precisa, c.cabe);
                    cortes += d.cortes().size(), ++imagens;
                }
                for (int j = 0; j < 6; ++j) todos.input(MenuAction::Down, 0);
            }
        }
        for (const auto& [w, h] : tamanhos) {
            // pt e en em todos os tamanhos; os outros idiomas num de cada formato (4:3, 16:9 e 21:9), o mais apertado
            if (lang != bs::UiLang::Pt && lang != bs::UiLang::En && !(h == 600 || h == 720 || (w == 2560 && h == 1080))) continue;
            for (const auto& [nome, v] : telas) {
                const auto& px = d.camada(v, w, h, rm::area_4x3(w, h));
                for (const auto& c : d.cortes())
                    std::fprintf(stderr, "  corte %s %s %ux%u: \"%s\" precisa %.0f, cabe %.0f\n", id.c_str(), nome.c_str(), w, h,
                                 c.texto.c_str(), c.precisa, c.cabe);
                cortes += d.cortes().size(), ++imagens;
                if (dir) gravar_bmp(std::filesystem::path(dir) / (nome + "-" + id + "-" + std::to_string(w) + "x" + std::to_string(h) + ".bmp"), px, w, h);
            }
            for (const auto& [nome, v] : paginas) {
                const auto& px = d.camada_config(v, w, h, w % 2 == 0, rm::area_4x3(w, h));
                for (const auto& c : d.cortes())
                    std::fprintf(stderr, "  corte %s %s %ux%u: \"%s\" precisa %.0f, cabe %.0f\n", id.c_str(), nome.c_str(), w, h,
                                 c.texto.c_str(), c.precisa, c.cabe);
                cortes += d.cortes().size(), ++imagens;
                if (dir) gravar_bmp(std::filesystem::path(dir) / (nome + "-" + id + "-" + std::to_string(w) + "x" + std::to_string(h) + ".bmp"), px, w, h);
            }
        }
    }
    std::fprintf(stderr, "  %zu imagens, %zu cortes\n", imagens, cortes);
    for (const std::string& s : bs::ui_missing()) std::fprintf(stderr, "  sem traducao: \"%s\"\n", s.c_str());
    BS_CHECK(bs::ui_missing().empty());
    BS_CHECK(imagens > 100 && cortes == 0);
}

// Issue 12: a linha que abre outra pagina mostra o valor dela (a tecla de cada acao, o motivo de estar indisponivel)
BS_TEST(remaster_desenho_valor_de_submenu) {
    rm::Desenho d;
    BS_CHECK(d.texto_ok());
    for (const bool ativo : {true, false}) {
        bs::MenuView v;
        v.title = "T";
        v.items.push_back({"A", "", ativo, true});
        const auto vazio = d.camada_config(v, 1280, 720, false, rm::area_4x3(1280, 720));
        v.items[0].value = "Enter";
        const auto enter = d.camada_config(v, 1280, 720, false, rm::area_4x3(1280, 720));
        v.items[0].value = "Backspace";
        BS_CHECK(vazio != enter && enter != d.camada_config(v, 1280, 720, false, rm::area_4x3(1280, 720)));
        BS_CHECK(d.cortes().empty());
    }
}

BS_TEST(remaster_desenho_mouse) {
    rm::Desenho d;
    BS_CHECK(d.texto_ok());
    rm::Interface ui;
    ui.abrir_pausa({});
    d.camada(ui.vista(), 1280, 720, rm::area_4x3(1280, 720));
    // o centro do cartao cai numa linha; o canto, em nenhuma
    bool alguma = false;
    for (float y = 0; y < 720; y += 4)
        if (d.item_em(640, y)) alguma = true;
    BS_CHECK(alguma && !d.item_em(2, 2));
}

// 2026-11-25: o save nativo dos pontos de save (app/remaster/save_nativo.h): os 6 perfis, vazio grava direto, ocupado pede
// confirmacao, Voltar cancela; o perfil mais recente valido vem selecionado
BS_TEST(remaster_salvar_lista_nativa) {
    rm::Interface ui;
    ui.abrir_salvar(dois_perfis());
    rm::Vista v = ui.vista();
    BS_CHECK(ui.tela() == rm::Tela::Salvar && v.itens.size() == 7);  // 6 perfis + Cancelar
    BS_CHECK(v.titulo == "Salvar" && v.itens[1].detalhe == "Vazio" && v.itens[0].detalhe != "Vazio");
    BS_CHECK(v.itens[4].detalhe == "Arquivo danificado" && v.itens[4].ativo);  // da para gravar por cima de um danificado
    BS_CHECK(v.selecionado == 2);  // o 4 e mais novo, mas danificado: o 2 e o mais recente valido
    // vazio: grava direto
    ui.input(MenuAction::Up);  // Perfil 2 (arquivo 1, vazio)
    ui.input(MenuAction::Confirm);
    auto s = ui.tomar();
    BS_CHECK(s && s->pedido == rm::Pedido::Salvar && s->arquivo == 1);
    // ocupado: confirma; Cancelar volta a lista; Sim grava
    ui.abrir_salvar(dois_perfis());
    ui.input(MenuAction::Confirm);  // Perfil 3 (arquivo 2)
    BS_CHECK(ui.tela() == rm::Tela::Confirmar && !ui.tomar());
    BS_CHECK(ui.vista().texto.find("Perfil 3") != std::string::npos && ui.vista().itens[0].rotulo == "Sim, gravar");
    ui.input(MenuAction::Down), ui.input(MenuAction::Confirm);
    BS_CHECK(ui.tela() == rm::Tela::Salvar && !ui.tomar());
    ui.input(MenuAction::Confirm), ui.input(MenuAction::Confirm);
    s = ui.tomar();
    BS_CHECK(s && s->pedido == rm::Pedido::Salvar && s->arquivo == 2);
    // Voltar (Esc/B) e o item Cancelar: o jogo volta sem gravar
    ui.abrir_salvar({});
    BS_CHECK(ui.vista().selecionado == 0);
    ui.input(MenuAction::Back);
    s = ui.tomar();
    BS_CHECK(s && s->pedido == rm::Pedido::CancelarSave);
    ui.abrir_salvar({});
    ate(ui, "Cancelar");
    ui.input(MenuAction::Confirm);
    s = ui.tomar();
    BS_CHECK(s && s->pedido == rm::Pedido::CancelarSave);
    // as acoes novas tem nome no arquivo de eventos
    rm::Acao a;
    BS_CHECK(rm::acao_de_nome("salvar", a) && a == rm::Acao::Salvar && rm::acao_de_nome("cancelarsave", a) && a == rm::Acao::CancelarSave);
}

// Issue #3 (menu da pausa a 1 quadro por segundo): o preenchimento por trechos tem de dar a MESMA imagem do calculo pixel a
// pixel (a referencia abaixo, a formula original), em caixas inteiras, fracionarias, fora da tela, pequenas e com raio grande.
namespace {
namespace tx = bs::native::text;

float dist_ref(float px, float py, const tx::Box& r, float radius) {
    const float cx = (r.l + r.r) * 0.5f, cy = (r.t + r.b) * 0.5f, hx = (r.r - r.l) * 0.5f, hy = (r.b - r.t) * 0.5f;
    radius         = std::min({radius, hx, hy});
    const float qx = std::fabs(px - cx) - (hx - radius), qy = std::fabs(py - cy) - (hy - radius);
    const float ox = std::max(qx, 0.0f), oy = std::max(qy, 0.0f);
    return std::sqrt(ox * ox + oy * oy) + std::min(std::max(qx, qy), 0.0f) - radius;
}
} // namespace

BS_TEST(remaster_canvas_trechos_iguais_ao_pixel_a_pixel) {
    constexpr int W = 97, H = 61;
    std::mt19937  g(20261221);
    auto          f = [&](float a, float b) { return std::uniform_real_distribution<float>(a, b)(g); };
    int           diferentes = 0;
    for (int caso = 0; caso < 6000; ++caso) {
        std::vector<uint32_t> novo(W * H), ref;
        for (int y = 0; y < H; ++y)
            for (int x = 0; x < W; ++x) {  // fundo pre-multiplicado, com trechos iguais e pixels soltos
                const uint32_t a = caso % 3 ? 200 : uint32_t(g() & 0xFF);
                novo[size_t(y) * W + x] = a << 24 | (a / 2) << 16 | (a / 3) << 8 | a / 5;
            }
        ref = novo;
        tx::Canvas  c(novo, W, H), r(ref, W, H);
        tx::Box     b{f(-20, 80), f(-20, 50), 0, 0};
        b.r = b.l + f(0.2f, 110), b.b = b.t + f(0.2f, 80);
        if (caso % 2) b = {std::floor(b.l), std::floor(b.t), std::ceil(b.r), std::ceil(b.b)};
        const float     raio = caso % 7 == 0 ? f(0.01f, 1.5f) : f(1, 40), traco = f(0.5f, 6);
        const tx::Color cor{f(0, 1), f(0, 1), f(0, 1), caso % 5 ? f(0, 1) : 1.0f};
        const int       tipo = caso % 3;
        if (tipo == 0) c.fill_rect(b, cor);
        else if (tipo == 1) c.fill_round_rect(b, raio, cor);
        else c.stroke_round_rect(b, raio, traco, cor);
        const float e  = tipo == 2 ? traco * 0.5f + 1.0f : 0.0f;
        const int   x0 = std::max(0, int(std::floor(b.l - e))), x1 = std::min(W, int(std::ceil(b.r + e)));
        const int   y0 = std::max(0, int(std::floor(b.t - e))), y1 = std::min(H, int(std::ceil(b.b + e)));
        for (int y = y0; y < y1; ++y)
            for (int x = x0; x < x1; ++x) {
                float cob;
                if (tipo == 0) cob = (std::min(b.b, float(y + 1)) - std::max(b.t, float(y))) * (std::min(b.r, float(x + 1)) - std::max(b.l, float(x)));
                else {
                    const float d = dist_ref(float(x) + 0.5f, float(y) + 0.5f, b, raio);
                    cob           = std::clamp(0.5f - (tipo == 1 ? d : std::fabs(d) - traco * 0.5f), 0.0f, 1.0f);
                }
                r.blend(x, y, cob, cor);
            }
        if (novo != ref) ++diferentes;
    }
    BS_CHECK(diferentes == 0);
}

// Medida (so com BS_MEDIR_MENU=1; sem limite de tempo, que depende da maquina): o custo de refazer a pausa e as configuracoes
BS_TEST(remaster_custo_do_desenho) {
    if (!std::getenv("BS_MEDIR_MENU")) return;
    rm::Interface ui;
    ui.abrir_pausa(dois_perfis());
    bs::MenuView cfg;
    cfg.title = "Configurações", cfg.help = "Ajuda";
    for (int i = 0; i < 14; ++i) cfg.items.push_back({"Opção " + std::to_string(i), "Valor", true});
    for (const auto& [w, h] : {std::pair{1920u, 1080u}, std::pair{2560u, 1440u}, std::pair{3840u, 2160u}}) {
        rm::Desenho d;
        const auto  area = rm::area_4x3(w, h);
        const auto  ms   = [&](auto&& fn) {
            fn(0);  // as fontes e o cache de glifos
            double menor = 1e9;
            for (int i = 1; i <= 8; ++i) {
                const auto t = std::chrono::steady_clock::now();
                fn(i);
                menor = std::min(menor, std::chrono::duration<double, std::milli>(std::chrono::steady_clock::now() - t).count());
            }
            return menor;
        };
        const double pausa = ms([&](int i) { d.camada(ui.vista(), w, h, area, 0.5f + float(i) / 64); });
        const double conf  = ms([&](int i) { cfg.selected = i; d.camada_config(cfg, w, h, false, area, 1); });
        std::printf("[medida] %ux%u: pausa (fade) %.2f ms, configuracoes %.2f ms por desenho\n", w, h, pausa, conf);
    }
}
