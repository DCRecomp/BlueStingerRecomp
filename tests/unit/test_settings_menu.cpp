// N7c: modelo do menu interno de configuracoes (app/settings_menu): navegacao, opcoes indisponiveis, aplicacao,
// confirmacao com reversao automatica, restaurar padroes e o pedido dos controles. Sem janela nem desenho.
#include "test.h"

#include "cursor_policy.h"
#include "settings_menu.h"

#include <cmath>
#include <string>

namespace st = bs::native::settings;
using bs::MenuAction;

namespace {
int find(const bs::MenuView& v, const std::string& label) {
    for (size_t i = 0; i < v.items.size(); ++i)
        if (v.items[i].label == label) return int(i);
    return -1;
}
// a interface acompanha o idioma das legendas: os testes de navegacao usam os rotulos em portugues
bs::Preferences pt() {
    bs::Preferences p;
    p.subtitles.language = "pt-BR";
    return p;
}
// leva a selecao ate o item (para baixo)
void go(bs::SettingsMenu& m, const std::string& label, double t = 0) {
    for (int i = 0; i < 40 && m.view().items[size_t(m.view().selected)].label != label; ++i) m.input(MenuAction::Down, t);
}
} // namespace

BS_TEST(settings_menu_navigation_and_unavailable_options) {
    st::Capabilities caps;
    caps.vulkan = true, caps.max_msaa = 8, caps.max_anisotropy = 16, caps.max_height = 2160;  // so o modo fiel existe
    bs::SettingsMenu m(pt(), caps, {"en-US", "pt-BR"});
    BS_CHECK(!m.is_open());
    m.open();
    BS_CHECK(m.is_open() && m.page() == bs::SettingsMenu::Page::Main);
    const auto main = m.view();
    for (const char* l : {"Gr\u00e1ficos", "\u00c1udio", "Legendas", "Controles", "Restaurar padr\u00f5es", "Voltar ao jogo"})
        BS_CHECK(find(main, l) >= 0);
    go(m, "Gr\u00e1ficos");
    m.input(MenuAction::Confirm, 0);
    BS_CHECK(m.page() == bs::SettingsMenu::Page::Graphics);
    const auto g = m.view();
    // nada implementado alem do fiel: as opcoes de melhoria aparecem indisponiveis ("em breve") e nao mudam
    for (const char* l : {"Resolu\u00e7\u00e3o interna", "Antialiasing", "Efeitos de imagem"}) {
        const int i = find(g, l);
        BS_CHECK(i >= 0 && !g.items[size_t(i)].enabled && g.items[size_t(i)].value.find("em breve") != std::string::npos);
    }
    BS_CHECK(find(g, "Predefini\u00e7\u00e3o") < 0);  // retirada (2026-10-23): so mostrava "Personalizado"
    go(m, "Antialiasing");
    m.input(MenuAction::Right, 0);
    BS_CHECK(m.prefs().graphics.antialiasing == st::Antialiasing::Original);
    bs::Preferences out;
    BS_CHECK(!m.take_changes(out));
    m.input(MenuAction::Back, 0);
    BS_CHECK(m.page() == bs::SettingsMenu::Page::Main);
    m.input(MenuAction::Back, 0);
    BS_CHECK(!m.is_open());
}

BS_TEST(settings_menu_audio_subtitles_and_changes) {
    bs::SettingsMenu m(pt(), {}, {"en-US", "pt-BR"});
    m.open();
    go(m, "\u00c1udio");
    m.input(MenuAction::Confirm, 0);
    go(m, "M\u00fasica");
    m.input(MenuAction::Left, 0), m.input(MenuAction::Left, 0);
    bs::Preferences out;
    BS_CHECK(m.take_changes(out) && out.audio.music == 90 && out.audio.master == 100);
    BS_CHECK(!m.take_changes(out));  // so uma vez
    m.input(MenuAction::Back, 0);
    go(m, "Legendas");
    m.input(MenuAction::Confirm, 0);
    BS_CHECK(m.prefs().subtitles.enabled && m.prefs().subtitles.language == "pt-BR");
    auto v = m.view();
    BS_CHECK(v.items[size_t(find(v, "Idioma"))].value == "Português (Brasil)");
    go(m, "Tamanho do texto");
    m.input(MenuAction::Right, 0);
    BS_CHECK(m.prefs().subtitles.size_pct == 110);
    // identificacao do personagem: indisponivel sem pacote que diga quem fala; com ele, liga e desliga
    BS_CHECK(!m.view().items[size_t(find(m.view(), "Identifica\u00e7\u00e3o do personagem"))].enabled);
    m.set_speakers_available(true);
    go(m, "Identifica\u00e7\u00e3o do personagem");
    m.input(MenuAction::Confirm, 0);
    BS_CHECK(m.prefs().subtitles.speaker);
    m.input(MenuAction::Confirm, 0);
    BS_CHECK(!m.prefs().subtitles.speaker);
    go(m, "Contorno");
    m.input(MenuAction::Confirm, 0);  // sem contorno: o fundo liga (um dos dois sempre)
    BS_CHECK(!m.prefs().subtitles.outline && m.prefs().subtitles.box);
    go(m, "Idioma");
    m.input(MenuAction::Right, 0);  // depois do ultimo idioma: desativadas (a interface fica em portugues)
    BS_CHECK(!m.prefs().subtitles.enabled && m.prefs().subtitles.effective_language().empty());
    BS_CHECK(m.view().items[size_t(find(m.view(), "Idioma"))].value == "Desativadas");
    BS_CHECK(!m.view().items[size_t(find(m.view(), "Tamanho do texto"))].enabled);
    BS_CHECK(m.take_changes(out) && !out.subtitles.enabled);
    m.input(MenuAction::Right, 0);  // e volta ao primeiro, ligadas: ingles, e a interface muda junto
    BS_CHECK(m.prefs().subtitles.enabled && m.prefs().subtitles.language == "en-US");
    BS_CHECK(m.english() && find(m.view(), "Language") >= 0 && m.view().items[size_t(find(m.view(), "Language"))].value == "English");
    // partindo do pt-BR automatico (a dist), com Confirmar como no controle: pt-BR -> Desativadas -> English
    bs::Preferences pt;
    pt.subtitles.language = "pt-BR";
    bs::SettingsMenu q(pt, {}, {"en-US", "pt-BR"});
    q.open();
    go(q, "Legendas");
    q.input(MenuAction::Confirm, 0);
    go(q, "Idioma");
    q.input(MenuAction::Confirm, 0);
    BS_CHECK(!q.prefs().subtitles.enabled);
    q.input(MenuAction::Confirm, 0);
    BS_CHECK(q.prefs().subtitles.enabled && q.prefs().subtitles.language == "en-US");
}

BS_TEST(settings_menu_display_confirmation_and_revert) {
    st::Capabilities caps;
    caps.vulkan = true, caps.max_msaa = 8, caps.max_anisotropy = 16, caps.max_height = 2160, caps.features.window_modes = true;
    bs::SettingsMenu m(pt(), caps, {"en-US"});
    m.open();
    go(m, "Gr\u00e1ficos");
    m.input(MenuAction::Confirm, 0);
    go(m, "Modo de tela");
    m.input(MenuAction::Right, 1.0);  // tela cheia: aplica e pede confirmacao
    BS_CHECK(m.prefs().graphics.window == st::WindowMode::Fullscreen && !m.view().prompt.empty());
    m.tick(1.0 + st::kConfirmSeconds - 0.1);
    BS_CHECK(m.prefs().graphics.window == st::WindowMode::Fullscreen);
    m.tick(1.0 + st::kConfirmSeconds + 0.1);  // sem resposta: volta sozinho
    BS_CHECK(m.prefs().graphics.window == st::WindowMode::Windowed && m.view().prompt.empty());
    m.input(MenuAction::Right, 30.0);
    m.input(MenuAction::Confirm, 31.0);  // confirmado: fica
    m.tick(100.0);
    BS_CHECK(m.prefs().graphics.window == st::WindowMode::Fullscreen);
    m.input(MenuAction::Right, 101.0);  // sem bordas, e Voltar desfaz
    BS_CHECK(m.prefs().graphics.window == st::WindowMode::Borderless);
    m.input(MenuAction::Back, 102.0);
    BS_CHECK(m.prefs().graphics.window == st::WindowMode::Fullscreen);
    m.input(MenuAction::Right, 103.0);  // fechar o menu sem confirmar tambem desfaz
    m.close();
    BS_CHECK(m.prefs().graphics.window == st::WindowMode::Fullscreen);
}

// N9.5 fase 5A (D5-1, D5-2, D5-4): a proporcao no menu. Remastered com o quadro largo: so 4:3 e 16:9, na hora (sem a
// confirmacao); software: 4:3 em uso e o 16:9 guardado; sem o quadro largo (recuo para o SDL): indisponivel; Original: fixa.
BS_TEST(settings_menu_aspect_fase5) {
    namespace ed = bs::native::edition;
    st::Capabilities caps;
    caps.vulkan = true, caps.max_height = 2160, caps.wide_frame = true, caps.features.aspect_wide = true;
    auto value = [](const bs::SettingsMenu& m, bool* enabled = nullptr) {
        const auto v = m.view();
        const int  i = find(v, "Propor\u00e7\u00e3o");
        if (i < 0) return std::string("?");
        if (enabled) *enabled = v.items[size_t(i)].enabled;
        return v.items[size_t(i)].value;
    };
    bs::SettingsMenu m(pt(), caps, {"en-US"}, ed::profile_for(ed::Edition::Remastered));
    m.open();
    go(m, "Gr\u00e1ficos");
    m.input(MenuAction::Confirm, 0);
    bool on = false;
    BS_CHECK(value(m, &on) == "4:3" && on);
    go(m, "Propor\u00e7\u00e3o");
    m.input(MenuAction::Right, 1.0);
    BS_CHECK(m.prefs().graphics.aspect == st::Aspect::Wide16x9 && value(m) == "16:9" && m.view().prompt.empty() && !m.display_pending());
    bs::Preferences out;
    BS_CHECK(m.take_changes(out) && out.graphics.aspect == st::Aspect::Wide16x9);
    m.input(MenuAction::Right, 2.0);  // so dois valores: volta ao 4:3 (o automatico saiu)
    BS_CHECK(m.prefs().graphics.aspect == st::Aspect::Original4x3);
    m.input(MenuAction::Left, 3.0);
    BS_CHECK(m.prefs().graphics.aspect == st::Aspect::Wide16x9);
    m.tick(3.0 + st::kConfirmSeconds + 1);  // nada a reverter
    BS_CHECK(m.prefs().graphics.aspect == st::Aspect::Wide16x9);
    // software: a imagem em 4:3, o 16:9 guardado, a linha indisponivel
    go(m, "Renderizador");
    m.input(MenuAction::Right, 20.0);
    BS_CHECK(!m.prefs().graphics.vulkan && m.prefs().graphics.aspect == st::Aspect::Wide16x9);
    BS_CHECK(value(m, &on) == "4:3 (16:9 s\u00f3 com Vulkan)" && !on);
    m.input(MenuAction::Right, 21.0);  // de volta ao Vulkan: o 16:9 volta
    BS_CHECK(value(m) == "16:9");
    // N9.5 fase 5B: no 16:9 com a GPU no limite, a resolucao escolhida fica e a altura em uso aparece
    {
        st::Capabilities lim = caps;
        lim.features.scaling = true, lim.max_height = 2160, lim.max_height_wide = 1618;
        bs::Preferences q = pt();
        q.graphics.resolution = st::Resolution::P2160, q.graphics.aspect = st::Aspect::Wide16x9;
        bs::SettingsMenu r(q, lim, {"en-US"}, ed::profile_for(ed::Edition::Remastered));
        r.open();
        go(r, "Gráficos");
        r.input(MenuAction::Confirm, 0);
        const auto  v  = r.view();
        const int   ri = find(v, "Resolução interna");
        BS_CHECK(ri >= 0 && v.items[size_t(ri)].value == "4K (16:9: em uso 1440p)" && r.prefs().graphics.resolution == st::Resolution::P2160);
        go(r, "Proporção");
        r.input(MenuAction::Right, 1.0);  // 4:3: a escolha inteira vale
        BS_CHECK(r.view().items[size_t(ri)].value == "4K");
    }
    {  // revisao Codex 20261110-011045: o CRT pela altura em uso (1080p escolhido, 720p em uso no 16:9)
        st::Capabilities lim = caps;
        lim.features.scaling = lim.features.crt = true, lim.max_height = 2160, lim.max_height_wide = 1000;
        bs::Preferences q = pt();
        q.graphics.resolution = st::Resolution::P1080, q.graphics.aspect = st::Aspect::Wide16x9;
        bs::SettingsMenu r(q, lim, {"en-US"}, ed::profile_for(ed::Edition::Remastered));
        r.open();
        go(r, "Gráficos");
        r.input(MenuAction::Confirm, 0);
        go(r, "Efeitos de imagem");
        r.input(MenuAction::Confirm, 0);
        const auto v = r.view();
        const int  c = find(v, "Filtro CRT");
        BS_CHECK(c >= 0 && !v.items[size_t(c)].enabled && v.items[size_t(c)].value.find("1080p") != std::string::npos);
    }
    // a apresentacao recuou para o SDL
    m.set_wide_frame_available(false);
    BS_CHECK(value(m, &on) == "4:3 (16:9 indispon\u00edvel)" && !on && m.prefs().graphics.aspect == st::Aspect::Wide16x9);
    // a Original: 4:3 fixo, sem mudanca
    bs::Preferences p = pt();
    p.graphics.aspect = st::Aspect::Wide16x9;
    bs::SettingsMenu o(p, caps, {"en-US"}, ed::profile_for(ed::Edition::Original));
    o.open();
    go(o, "Gr\u00e1ficos");
    o.input(MenuAction::Confirm, 0);
    BS_CHECK(value(o, &on) == "4:3 (original)" && !on);
    go(o, "Propor\u00e7\u00e3o");
    o.input(MenuAction::Right, 1.0);
    BS_CHECK(!o.take_changes(out));
}

// Fechamento do N7: o Vulkan e o padrao do menu. Simplificacao (2026-10-23): sem "Predefinicao"; "Efeitos de imagem" e
// um submenu (sem valor de opcao), como as paginas da principal e a Camera; as opcoes individuais continuam.
BS_TEST(settings_menu_renderer_default_and_submenus) {
    st::Capabilities caps;
    caps.vulkan = true, caps.max_msaa = 8, caps.max_anisotropy = 16, caps.max_height = 2160;
    caps.features.scaling = caps.features.filtering = caps.features.antialiasing = caps.features.color = true;
    bs::SettingsMenu m(pt(), caps, {"en-US", "pt-BR"});
    BS_CHECK(m.prefs().graphics.vulkan);
    m.open();
    auto v = m.view();
    for (const char* l : {"Gráficos", "Áudio", "Legendas", "Controles"}) BS_CHECK(v.items[size_t(find(v, l))].submenu);
    for (const char* l : {"Restaurar padrões", "Voltar ao jogo"}) BS_CHECK(!v.items[size_t(find(v, l))].submenu);
    go(m, "Gráficos"), m.input(MenuAction::Confirm, 0);
    v = m.view();
    BS_CHECK(v.items[size_t(find(v, "Renderizador"))].value == "Vulkan" && !v.items[size_t(find(v, "Renderizador"))].submenu);
    BS_CHECK(find(v, "Predefinição") < 0);
    const int fx = find(v, "Efeitos de imagem");
    BS_CHECK(fx >= 0 && v.items[size_t(fx)].submenu && v.items[size_t(fx)].enabled && v.items[size_t(fx)].value.empty());
    go(m, "Resolução interna"), m.input(MenuAction::Right, 0);  // as opcoes individuais continuam
    BS_CHECK(m.prefs().graphics.resolution == st::Resolution::P720 && !m.view().prompt.empty());
    m.input(MenuAction::Confirm, 0);  // a resolucao pede confirmacao (como a tela)
    go(m, "Antialiasing"), m.input(MenuAction::Right, 0);  // N9.8 fase 8.3: a linha do MSAA virou a do antialiasing
    BS_CHECK(m.prefs().graphics.antialiasing == st::Antialiasing::Area);
    go(m, "Renderizador"), m.input(MenuAction::Confirm, 0);
    BS_CHECK(!m.prefs().graphics.vulkan);
    go(m, "Efeitos de imagem"), m.input(MenuAction::Right, 0);  // submenu: Direita nao muda nada, Confirmar abre
    BS_CHECK(m.page() == bs::SettingsMenu::Page::Graphics);
    m.input(MenuAction::Confirm, 0);
    BS_CHECK(m.page() == bs::SettingsMenu::Page::Effects);
    m.input(MenuAction::Back, 0), m.input(MenuAction::Back, 0);
    go(m, "Controles"), m.input(MenuAction::Confirm, 0);
    v = m.view();
    BS_CHECK(v.items[size_t(find(v, "Câmera"))].submenu && v.items[size_t(find(v, "Câmera"))].value == "Original Dreamcast");
}

// Idioma da interface: acompanha o das legendas (pt-BR = portugues; English = ingles), na hora, inclusive titulos, valores,
// ajuda e confirmacoes; com as legendas desativadas fica o ultimo idioma. Reinicio: o idioma vem de legendas.toml.
BS_TEST(settings_menu_interface_language) {
    bs::SettingsMenu m({}, {}, {"en-US", "pt-BR"});  // padrao: en-US
    BS_CHECK(m.english());
    m.open();
    auto v = m.view();
    BS_CHECK(v.title == "Settings" && v.help.find("navigate") != std::string::npos);
    for (const char* l : {"Graphics", "Audio", "Subtitles", "Controls", "Restore defaults", "Return to game"}) BS_CHECK(find(v, l) >= 0);
    go(m, "Graphics"), m.input(MenuAction::Confirm, 0);
    v = m.view();
    BS_CHECK(v.title == "Settings \u203a Graphics" && find(v, "Renderer") >= 0 && find(v, "Image effects") >= 0);
    BS_CHECK(v.items[size_t(find(v, "Internal resolution"))].value.find("coming soon") != std::string::npos);
    m.input(MenuAction::Back, 0);
    go(m, "Subtitles"), m.input(MenuAction::Confirm, 0);
    go(m, "Language"), m.input(MenuAction::Right, 0);  // en-US -> pt-BR: a interface muda na hora, na mesma pagina
    v = m.view();
    BS_CHECK(!m.english() && v.title == "Configura\u00e7\u00f5es \u203a Legendas" && v.items[size_t(find(v, "Idioma"))].value == "Português (Brasil)");
    BS_CHECK(v.items[size_t(find(v, "Contorno"))].value == "ligado" && v.help.find("navegar") != std::string::npos);
    go(m, "Idioma"), m.input(MenuAction::Right, 0);  // desativadas: continua em portugues
    v = m.view();
    BS_CHECK(!m.prefs().subtitles.enabled && !m.english() && v.items[size_t(find(v, "Idioma"))].value == "Desativadas");
    bs::Preferences saved;
    BS_CHECK(m.take_changes(saved) && saved.subtitles.language == "pt-BR" && !saved.subtitles.enabled);
    // reinicio com as legendas desativadas (o que legendas.toml guarda): a interface volta em portugues
    bs::SettingsMenu r(saved, {}, {"en-US", "pt-BR"});
    BS_CHECK(!r.english());
    r.open();
    BS_CHECK(r.view().title == "Configura\u00e7\u00f5es");
    go(r, "Restaurar padr\u00f5es"), r.input(MenuAction::Confirm, 0);
    BS_CHECK(r.view().prompt.find("Restaurar") == 0);
    r.input(MenuAction::Confirm, 0);  // restaurar mantem o idioma escolhido (e liga as legendas)
    BS_CHECK(r.prefs().subtitles.enabled && r.prefs().subtitles.language == "pt-BR" && !r.english());
    // confirmacao de tela em ingles
    st::Capabilities caps;
    caps.vulkan = true, caps.max_height = 2160, caps.features.window_modes = true;
    bs::SettingsMenu e({}, caps, {"en-US"});
    e.open();
    go(e, "Graphics"), e.input(MenuAction::Confirm, 0);
    go(e, "Display mode"), e.input(MenuAction::Right, 1.0);
    BS_CHECK(e.view().prompt.find("Keep this display setting?") == 0);
    BS_CHECK(e.view().items[size_t(find(e.view(), "Display mode"))].value == "fullscreen");
}

BS_TEST(settings_menu_restore_defaults_and_controls) {
    bs::Preferences p;
    p.audio.master = 40, p.subtitles.enabled = false, p.subtitles.size_pct = 180, p.subtitles.language = "pt-BR";
    bs::SettingsMenu m(p, {}, {"en-US"});
    m.open();
    go(m, "Restaurar padr\u00f5es");
    m.input(MenuAction::Confirm, 0);
    BS_CHECK(!m.view().prompt.empty() && m.prefs().audio.master == 40);  // ainda pergunta
    m.input(MenuAction::Back, 0);
    BS_CHECK(m.prefs().audio.master == 40 && m.view().prompt.empty());  // cancelado
    m.input(MenuAction::Confirm, 0);
    m.input(MenuAction::Confirm, 0);
    bs::Preferences def;
    def.graphics.vulkan = false;  // sem Vulkan (caps vazias) o padrao recua para o software
    def.subtitles.language = "pt-BR";  // restaurar mantem o idioma escolhido
    BS_CHECK(m.prefs() == def);
    go(m, "Controles");
    m.input(MenuAction::Confirm, 0);
    const auto c = m.view();
    for (const char* l : {"C\u00e2mera", "Teclado", "Controle"})
        BS_CHECK(find(c, l) >= 0 && c.items[size_t(find(c, l))].enabled && c.items[size_t(find(c, l))].submenu);
}

// Issue 12: remapear pelo menu. O modelo mostra o mapa, espera a tecla ou o botao e devolve um pedido; nada muda sozinho.
BS_TEST(settings_menu_remap) {
    using Info = bs::ControlsInfo;
    using Kind = bs::MenuRequest::Kind;
    using Cap  = bs::SettingsMenu::Capture;
    using Page = bs::SettingsMenu::Page;
    Info info;
    info.keyboard = {{"A", {"Z", "SPACE"}}, {"UP", {"UP"}}, {"X", {}}};
    info.gamepad  = {{"A", {"a"}}, {"LT", {"lefttrigger"}}, {"CAMERA_CENTRALIZAR", {"rightstick"}}};
    bs::SettingsMenu m(pt(), {}, {"en-US"});
    m.set_controls_info(info);
    m.open();
    go(m, "Controles"), m.input(MenuAction::Confirm, 0);
    go(m, "Teclado"), m.input(MenuAction::Confirm, 0);
    BS_CHECK(m.page() == Page::Keyboard);
    auto v     = m.view();
    auto value = [&](const char* l) { return v.items[size_t(find(v, l))].value; };
    BS_CHECK(value("A") == "Z, Espa\u00e7o" && value("Direcional: cima") == "Seta cima" && value("X") == "-");
    // esperar uma tecla: navegar nao mexe em nada, Voltar desiste, o prazo tambem
    m.input(MenuAction::Confirm, 100);
    BS_CHECK(m.capturing() == Cap::Keyboard && m.view().prompt.find("10 s") != std::string::npos);
    m.input(MenuAction::Down, 101), m.input(MenuAction::Confirm, 101);
    BS_CHECK(m.capturing() == Cap::Keyboard && m.view().selected == 0);
    m.input(MenuAction::Back, 102);
    BS_CHECK(m.capturing() == Cap::None && m.page() == Page::Keyboard && !m.take_request());
    m.input(MenuAction::Confirm, 103), m.tick(112.9);
    BS_CHECK(m.capturing() == Cap::Keyboard);
    m.tick(113);
    BS_CHECK(m.capturing() == Cap::None && m.view().prompt.empty() && !m.take_request());
    m.capture("K");  // fora da espera nao vale
    BS_CHECK(!m.take_request());
    m.input(MenuAction::Confirm, 120), m.capture("K");
    auto q = m.take_request();
    BS_CHECK(q && q->kind == Kind::Bind && !q->gamepad && q->action == "A" && q->control == "K" && !m.take_request());
    BS_CHECK(m.capturing() == Cap::None && value("A") == "Z, Espa\u00e7o");  // so muda quando quem grava devolver o mapa
    bs::Preferences p;
    BS_CHECK(!m.take_changes(p));
    // a falha vira um aviso que espera a confirmacao
    m.notice("Falhou.", "Failed.");
    BS_CHECK(m.view().prompt == "Falhou.");
    m.input(MenuAction::Down, 121);
    BS_CHECK(m.view().prompt == "Falhou.");
    m.input(MenuAction::Confirm, 121);
    BS_CHECK(m.view().prompt.empty() && !m.take_request());
    m.input(MenuAction::Back, 121);
    BS_CHECK(m.page() == Page::Controls);
    // controle: centralizar so com a camera livre; os analogicos trocam com Direita ou Confirmar
    go(m, "Controle"), m.input(MenuAction::Confirm, 122);
    v = m.view();
    BS_CHECK(m.page() == Page::Gamepad && value("Gatilho esquerdo") == "LT" && !v.items[size_t(find(v, "Centralizar c\u00e2mera"))].enabled);
    m.input(MenuAction::Confirm, 122);
    BS_CHECK(m.capturing() == Cap::Gamepad);
    m.capture("righttrigger");
    q = m.take_request();
    BS_CHECK(q && q->gamepad && q->control == "righttrigger");
    go(m, "Anal\u00f3gicos"), m.input(MenuAction::Right, 123);
    q = m.take_request();
    BS_CHECK(q && q->kind == Kind::Sticks && q->swapped);
    info.sticks = Info::Sticks::Swapped, m.set_controls_info(info);
    m.input(MenuAction::Confirm, 123);
    q = m.take_request();
    BS_CHECK(q && q->kind == Kind::Sticks && !q->swapped);
    m.input(MenuAction::Back, 124);
    // restaurar so os controles, com pergunta
    go(m, "Restaurar controles"), m.input(MenuAction::Confirm, 125);
    BS_CHECK(!m.view().prompt.empty() && !m.take_request());
    m.input(MenuAction::Back, 125);
    BS_CHECK(!m.take_request() && m.page() == Page::Controls);
    m.input(MenuAction::Confirm, 126), m.input(MenuAction::Confirm, 126);
    q = m.take_request();
    BS_CHECK(q && q->kind == Kind::DefaultControls && !m.take_changes(p));
    // o que nao da para remapear nesta execucao diz por que
    info.keyboardLock = Info::Lock::LegacyMap, info.gamepadLock = Info::Lock::XInput;
    m.set_controls_info(info);
    v = m.view();
    BS_CHECK(!v.items[size_t(find(v, "Teclado"))].enabled && value("Teclado").find("--map") != std::string::npos);
    BS_CHECK(!v.items[size_t(find(v, "Controle"))].enabled && !v.items[size_t(find(v, "Restaurar controles"))].enabled);
    go(m, "Teclado"), m.input(MenuAction::Confirm, 127);
    BS_CHECK(m.page() == Page::Controls);
    // fechar com a espera aberta nao deixa pedido
    info.keyboardLock = Info::Lock::None, m.set_controls_info(info);
    m.input(MenuAction::Confirm, 128), m.input(MenuAction::Confirm, 128);
    BS_CHECK(m.capturing() == Cap::Keyboard);
    m.close();
    BS_CHECK(m.capturing() == Cap::None && !m.take_request());
}

// Issue 12: "Sair do jogo" so onde quem tem o menu o oferece, sempre com pergunta.
BS_TEST(settings_menu_quit) {
    bs::SettingsMenu m({}, {}, {"en-US"});
    m.open();
    BS_CHECK(find(m.view(), "Quit game") < 0);
    m.set_quit_available(true);
    go(m, "Quit game"), m.input(MenuAction::Confirm, 0);
    BS_CHECK(m.view().prompt.find("Unsaved progress") != std::string::npos && !m.take_request());
    m.input(MenuAction::Back, 0);
    BS_CHECK(m.is_open() && m.view().prompt.empty() && !m.take_request());
    m.input(MenuAction::Confirm, 0), m.input(MenuAction::Confirm, 0);
    const auto q = m.take_request();
    BS_CHECK(q && q->kind == bs::MenuRequest::Kind::Quit);
}

// N7c (secao 21): a pagina Efeitos de imagem. Liga a correcao de cor (os ajustes so valem com ela), escolhe o shader de
// mod valido (o invalido nao entra no ciclo) e muda um parametro dele dentro da faixa do manifesto.
BS_TEST(settings_menu_effects_page) {
    st::Capabilities caps;
    caps.vulkan = true, caps.max_height = 2160;
    caps.features.color = caps.features.shaders = true;
    bs::SettingsMenu m(pt(), caps, {"en-US"});
    bs::ShaderChoice ok, bad;
    ok.name = "cor-quente", ok.params = {{"temperatura", "Temperatura", -1, 1, 0.5f, 0.1f}};
    bad.name = "quebrado", bad.error = "shader invalido";
    m.set_shaders({ok, bad});
    m.open();
    go(m, "Gr\u00e1ficos"), m.input(MenuAction::Confirm, 0);
    go(m, "Efeitos de imagem"), m.input(MenuAction::Confirm, 0);
    BS_CHECK(m.page() == bs::SettingsMenu::Page::Effects);
    bs::MenuView v = m.view();
    BS_CHECK(!v.items[size_t(find(v, "Brilho"))].enabled);  // so com a correcao ligada
    BS_CHECK(find(v, "Shaders inv\u00e1lidos") >= 0);
    go(m, "Corre\u00e7\u00e3o de cor"), m.input(MenuAction::Confirm, 0);
    bs::Preferences p;
    BS_CHECK(m.take_changes(p) && p.graphics.color);
    go(m, "Brilho"), m.input(MenuAction::Right, 0), m.input(MenuAction::Right, 0);
    BS_CHECK(m.take_changes(p) && std::abs(p.graphics.brightness - 0.10f) < 1e-4f);
    go(m, "Shader de mod"), m.input(MenuAction::Right, 0);
    BS_CHECK(m.take_changes(p) && p.graphics.shader == "cor-quente");
    m.input(MenuAction::Right, 0);  // o invalido nao entra: volta para nenhum
    BS_CHECK(m.take_changes(p) && p.graphics.shader.empty());
    m.input(MenuAction::Right, 0);
    BS_CHECK(m.take_changes(p) && p.graphics.shader == "cor-quente");
    v = m.view();
    BS_CHECK(find(v, "  Temperatura") >= 0);
    go(m, "  Temperatura");
    for (int i = 0; i < 20; ++i) m.input(MenuAction::Right, 0);
    BS_CHECK(m.take_changes(p) && p.graphics.shader_params["temperatura"] == 1.0f);  // limitado ao maximo
    // o driver recusou: desativado, o shader sai das preferencias
    m.mark_shader_invalid("cor-quente", "pipeline recusado");
    BS_CHECK(m.take_changes(p) && p.graphics.shader.empty());
    m.input(MenuAction::Back, 0);
    BS_CHECK(m.page() == bs::SettingsMenu::Page::Graphics);
}

// N9.6 fase 5: as opcoes de iluminacao da Remastered no menu: Sombras e Iluminacao aprimorada (Graficos), SSAO e a qualidade
// dele (Efeitos de imagem), cada uma so com o seu recurso; sem ele, "em breve" e indisponivel (a Original e o software)
BS_TEST(settings_menu_lighting_options) {
    for (const bool have : {false, true}) {
        st::Capabilities caps;
        caps.vulkan = true, caps.max_height = 2160;
        caps.features.shadows = caps.features.lighting = caps.features.ssao = have;
        bs::SettingsMenu m(pt(), caps, {"en-US"});
        m.open();
        go(m, "Gráficos"), m.input(MenuAction::Confirm, 0);
        bs::MenuView v = m.view();
        for (const char* l : {"Sombras", "Iluminação aprimorada"}) {
            const int i = find(v, l);
            BS_CHECK(i >= 0 && v.items[size_t(i)].enabled == have);
            BS_CHECK((v.items[size_t(i)].value.find("em breve") != std::string::npos) == !have);
        }
        const int fx = find(v, "Efeitos de imagem");
        BS_CHECK(fx >= 0 && v.items[size_t(fx)].enabled == have);  // so o SSAO entre os efeitos
        if (!have) {
            // revisao Codex 20261111-014426: cada entrada so com o SEU recurso (um ligado por vez)
            for (int only = 0; only < 3; ++only) {
                st::Capabilities c1;
                c1.vulkan = true, c1.max_height = 2160;
                c1.features.shadows = only == 0, c1.features.lighting = only == 1, c1.features.ssao = only == 2;
                bs::SettingsMenu m1(pt(), c1, {"en-US"});
                m1.open();
                go(m1, "Gráficos"), m1.input(MenuAction::Confirm, 0);
                const bs::MenuView v1 = m1.view();
                BS_CHECK(v1.items[size_t(find(v1, "Sombras"))].enabled == (only == 0));
                BS_CHECK(v1.items[size_t(find(v1, "Iluminação aprimorada"))].enabled == (only == 1));
                BS_CHECK(v1.items[size_t(find(v1, "Efeitos de imagem"))].enabled == (only == 2));
                if (only == 2) {
                    go(m1, "Efeitos de imagem"), m1.input(MenuAction::Confirm, 0);
                    const bs::MenuView e1 = m1.view();
                    BS_CHECK(e1.items[size_t(find(e1, "SSAO"))].enabled);
                }
            }
            continue;
        }
        bs::Preferences p;
        go(m, "Sombras"), m.input(MenuAction::Right, 0);
        BS_CHECK(m.take_changes(p) && p.graphics.shadows == st::Shadows::Enhanced);
        go(m, "Iluminação aprimorada"), m.input(MenuAction::Confirm, 0);
        BS_CHECK(m.take_changes(p) && p.graphics.lighting);
        go(m, "Efeitos de imagem"), m.input(MenuAction::Confirm, 0);
        v = m.view();
        BS_CHECK(!v.items[size_t(find(v, "  Qualidade"))].enabled);  // so com o SSAO ligado
        go(m, "SSAO"), m.input(MenuAction::Confirm, 0);
        BS_CHECK(m.take_changes(p) && p.graphics.ssao && p.graphics.ssao_quality == st::SsaoQuality::Medium);
        v = m.view();
        BS_CHECK(v.items[size_t(find(v, "  Qualidade"))].enabled && v.items[size_t(find(v, "  Qualidade"))].value == "média");
        go(m, "  Qualidade"), m.input(MenuAction::Right, 0);
        BS_CHECK(m.take_changes(p) && p.graphics.ssao_quality == st::SsaoQuality::High);
    }
}

// N9.6 (mantenedor, 2026-11-11): o Alto com as sombras originais no menu; as aprimoradas, a luz e o SSAO ligados a mao
// sobre ele (personalizado) e desligados de novo (o Alto); na Original (sem os recursos) as linhas ficam inativas e nada
// muda.
BS_TEST(settings_menu_high_preset_manual_effects) {
    for (const bool remaster : {true, false}) {
        st::Capabilities caps;
        caps.vulkan = true, caps.max_height = 2160, caps.max_msaa = 8, caps.max_anisotropy = 16;
        caps.features = st::Features::all();
        caps.features.shadows = caps.features.lighting = caps.features.ssao = remaster;
        bs::Preferences start = pt();
        start.graphics        = st::preset(st::Preset::High);
        bs::SettingsMenu m(start, caps, {"en-US"});
        m.open();
        go(m, "Gráficos"), m.input(MenuAction::Confirm, 0);
        bs::MenuView v = m.view();
        BS_CHECK(v.items[size_t(find(v, "Sombras"))].value.rfind("original", 0) == 0);  // o Alto: as originais
        bs::Preferences p;
        go(m, "Sombras"), m.input(MenuAction::Right, 0);
        go(m, "Iluminação aprimorada"), m.input(MenuAction::Confirm, 0);
        go(m, "Efeitos de imagem"), m.input(MenuAction::Confirm, 0);
        if (remaster) go(m, "SSAO"), m.input(MenuAction::Confirm, 0);
        if (!remaster) {
            BS_CHECK(!m.take_changes(p));  // nada mudou
            continue;
        }
        BS_CHECK(m.take_changes(p) && p.graphics.shadows == st::Shadows::Enhanced && p.graphics.lighting && p.graphics.ssao);
        BS_CHECK(st::classify(p.graphics) == st::Preset::Custom);
        BS_CHECK(p.graphics.resolution == st::Resolution::P1440 && p.graphics.msaa == 4);  // o resto do Alto fica
        m.input(MenuAction::Confirm, 0);  // o SSAO de novo: desligado
        go(m, "Voltar"), m.input(MenuAction::Confirm, 0);
        go(m, "Sombras"), m.input(MenuAction::Left, 0);
        go(m, "Iluminação aprimorada"), m.input(MenuAction::Confirm, 0);
        BS_CHECK(m.take_changes(p) && st::classify(p.graphics) == st::Preset::High);
    }
}

// N9.7 (D7-1): a agua no menu. A Remastered com o recurso: a linha "Água" comeca original no Alto, vai a aprimorada e a
// alta (personalizado, com o resto do Alto) e volta (o Alto). A Original (sem o recurso e com o perfil dela): a linha
// inativa, nada muda, e mesmo uma preferencia com agua vinda de fora volta a original no commit do menu.
BS_TEST(settings_menu_water_option) {
    namespace ed = bs::native::edition;
    for (const bool remaster : {true, false}) {
        st::Capabilities caps;
        caps.vulkan = true, caps.max_height = 2160, caps.max_msaa = 8, caps.max_anisotropy = 16;
        caps.features = st::Features::all();
        caps.features.water = remaster;
        bs::Preferences start = pt();
        start.graphics        = st::preset(st::Preset::High);
        bs::SettingsMenu m(start, caps, {"en-US"}, ed::profile_for(remaster ? ed::Edition::Remastered : ed::Edition::Original));
        m.open();
        go(m, "Gráficos"), m.input(MenuAction::Confirm, 0);
        bs::MenuView v = m.view();
        const int    i = find(v, "Água");
        BS_CHECK(i >= 0 && v.items[size_t(i)].enabled == remaster && v.items[size_t(i)].value.rfind("original", 0) == 0);
        bs::Preferences p;
        go(m, "Água"), m.input(MenuAction::Right, 0);
        if (!remaster) {
            BS_CHECK(!m.take_changes(p));
            continue;
        }
        BS_CHECK(m.take_changes(p) && p.graphics.water == st::Water::Enhanced && st::classify(p.graphics) == st::Preset::Custom);
        BS_CHECK(m.view().items[size_t(i)].value == "aprimorada");
        m.input(MenuAction::Right, 0);
        BS_CHECK(m.take_changes(p) && p.graphics.water == st::Water::High && p.graphics.resolution == st::Resolution::P1440);
        BS_CHECK(m.view().items[size_t(i)].value == "alta");
        m.input(MenuAction::Right, 0);  // de volta a original: o Alto
        BS_CHECK(m.take_changes(p) && p.graphics.water == st::Water::Original && st::classify(p.graphics) == st::Preset::High);
    }
}

// N7c (secao 23): Configuracoes > Controles > Camera. Original deixa as opcoes inativas; Voltar volta a Controles.
BS_TEST(settings_menu_camera_page) {
    bs::SettingsMenu m(pt(), {}, {"en-US"});
    m.open();
    go(m, "Controles");
    m.input(MenuAction::Confirm, 0);
    BS_CHECK(m.page() == bs::SettingsMenu::Page::Controls && m.view().items[0].value == "Original Dreamcast");
    go(m, "C\u00e2mera");
    m.input(MenuAction::Confirm, 0);
    BS_CHECK(m.page() == bs::SettingsMenu::Page::Camera);
    auto v = m.view();
    for (const char* l : {"Sensibilidade horizontal", "Zona morta", "Inverter eixo Y", "Limite para cima",
                          "Movimenta\u00e7\u00e3o"})
        BS_CHECK(find(v, l) >= 0 && !v.items[size_t(find(v, l))].enabled);
    BS_CHECK(v.items[size_t(find(v, "Movimenta\u00e7\u00e3o"))].value == "Original");  // no Original, o do console
    bs::Preferences p;
    BS_CHECK(!m.take_changes(p));
    go(m, "Modo");
    m.input(MenuAction::Right, 0);  // Camera Livre (o modo Hibrido foi retirado: so dois)
    BS_CHECK(m.take_changes(p) && p.camera.mode == st::CameraMode::Free);
    v = m.view();
    BS_CHECK(find(v, "Retorno autom\u00e1tico") < 0 && v.items[size_t(find(v, "Zona morta"))].enabled);
    BS_CHECK(v.items[size_t(find(v, "Modo"))].value == "C\u00e2mera Livre");
    // movimentacao: relativa a camera por padrao na Livre; muda na hora
    const int mov = find(v, "Movimenta\u00e7\u00e3o");
    BS_CHECK(mov >= 0 && v.items[size_t(mov)].enabled && v.items[size_t(mov)].value == "Relativa \u00e0 c\u00e2mera");
    go(m, "Movimenta\u00e7\u00e3o");
    m.input(MenuAction::Confirm, 0);
    BS_CHECK(m.take_changes(p) && p.camera.movement == st::MoveMode::Original && m.view().items[size_t(mov)].value == "Original");
    m.input(MenuAction::Confirm, 0);
    BS_CHECK(m.take_changes(p) && p.camera.movement == st::MoveMode::Camera);
    go(m, "Sensibilidade horizontal");
    m.input(MenuAction::Right, 0);
    BS_CHECK(m.take_changes(p) && p.camera.sens_x == 130);
    go(m, "Inverter eixo Y");
    m.input(MenuAction::Confirm, 0);
    BS_CHECK(m.take_changes(p) && p.camera.invert_y);
    go(m, "Modo");
    m.input(MenuAction::Right, 0);  // volta ao Original
    BS_CHECK(m.take_changes(p) && p.camera.mode == st::CameraMode::Original && p.camera.sens_x == 130);
    m.input(MenuAction::Back, 0);
    BS_CHECK(m.page() == bs::SettingsMenu::Page::Controls);
}

// Cursor do mouse (app/cursor_policy.h): escondido no gameplay com foco, na janela e (desde 2026-11-25) em tela cheia; o menu e a perda de foco o
// mostram.
BS_TEST(cursor_policy_windowed_only) {
    using bs::CursorWhy;
    BS_CHECK(bs::cursor_state(false, true, false) == CursorWhy::Gameplay && bs::cursor_hidden(CursorWhy::Gameplay));
    BS_CHECK(bs::cursor_state(false, true, true) == CursorWhy::Menu && !bs::cursor_hidden(CursorWhy::Menu));
    BS_CHECK(bs::cursor_state(false, false, false) == CursorWhy::NoFocus && !bs::cursor_hidden(CursorWhy::NoFocus));
    BS_CHECK(bs::cursor_state(false, false, true) == CursorWhy::NoFocus);
    for (bool focus : {false, true})
        for (bool menu : {false, true})  // 2026-11-25: tela cheia segue a regra da janela (oculto so no gameplay com foco)
            BS_CHECK(bs::cursor_hidden(bs::cursor_state(true, focus, menu)) == (focus && !menu));
}
// Relato 227097: no software as opcoes que so valem com o Vulkan aparecem assim e nao mudam; "Graficos leves" resolve num passo
BS_TEST(settings_menu_software_and_light_graphics) {
    st::Capabilities caps;
    caps.vulkan = true, caps.max_height = 2160, caps.max_anisotropy = 16;
    auto& f = caps.features;
    f.scaling = f.shadows = f.lighting = f.ssao = f.water = f.filtering = f.antialiasing = f.hd_textures = true;
    bs::native::edition::EditionProfile profile;
    profile.enhanced_water = true;
    bs::Preferences p = pt();
    p.graphics        = st::remastered_best(p.graphics);
    p.graphics.vulkan = false;
    const char* light = "Gráficos leves (mais velocidade)";
    bs::SettingsMenu m(p, caps, {"en-US"}, profile);
    m.open();
    go(m, "Gráficos"), m.input(MenuAction::Confirm, 0);
    bs::MenuView v = m.view();
    BS_CHECK(v.items[size_t(find(v, "Renderizador"))].value.find("mais lento") != std::string::npos);
    const char* rows[] = {"Resolução interna", "Filtragem de texturas", "Antialiasing", "Sombras", "Iluminação aprimorada", "Água", "Texturas HD"};
    for (const char* l : rows) {
        const auto& i = v.items[size_t(find(v, l))];
        BS_CHECK(!i.enabled && i.value.find("só com Vulkan") != std::string::npos);
    }
    go(m, light), m.input(MenuAction::Confirm, 0);
    bs::Preferences got;
    BS_CHECK(m.take_changes(got) && !m.display_pending() && m.view().prompt.empty());
    BS_CHECK(got.graphics.vulkan && st::internal_height(got.graphics) == 720 && !got.graphics.ssao);
    BS_CHECK(got.graphics.shadows == st::Shadows::Enhanced && got.graphics.water == st::Water::High);
    v = m.view();
    BS_CHECK(!v.items[size_t(find(v, light))].enabled);  // ja esta leve
    for (const char* l : rows) BS_CHECK(v.items[size_t(find(v, l))].enabled);
    // a Original (sem os efeitos) nao tem a linha
    f.ssao = false;
    bs::SettingsMenu o(pt(), caps, {"en-US"});
    o.open(), go(o, "Gráficos"), o.input(MenuAction::Confirm, 0);
    BS_CHECK(find(o.view(), light) < 0);
}

// Gravar problema pelo controle: o item some sem a gravacao, fecha o menu, pede Record e troca de nome; o atalho e uma opcao
BS_TEST(settings_menu_gravar_problema) {
    bs::SettingsMenu m(pt(), {}, {"en-US"});
    m.open();
    BS_CHECK(find(m.view(), "Gravar problema") < 0);
    m.set_recording(true, false);
    go(m, "Gravar problema"), m.input(MenuAction::Confirm, 0);
    auto q = m.take_request();
    BS_CHECK(!m.is_open() && q && q->kind == bs::MenuRequest::Kind::Record && !m.take_request());
    m.set_recording(true, true);
    m.open();
    BS_CHECK(find(m.view(), "Gravar problema") < 0);
    go(m, "Parar e salvar gravação"), m.input(MenuAction::Confirm, 0);
    q = m.take_request();
    BS_CHECK(!m.is_open() && q && q->kind == bs::MenuRequest::Kind::Record);

    const char* row = "Gravar problema: segurar LB + RB";
    m.open(), go(m, "Controles"), m.input(MenuAction::Confirm, 0);
    auto item = [&] { const auto v = m.view(); return v.items[size_t(find(v, row))]; };
    BS_CHECK(item().value == "ligado");  // ligado por padrao
    bs::ControlsInfo info;
    info.gamepad = {{"A", {"a", "rightshoulder"}}};
    m.set_controls_info(info);
    BS_CHECK(item().value == "LB/RB em uso no jogo");
    go(m, row), m.input(MenuAction::Confirm, 0);
    bs::Preferences got;
    BS_CHECK(m.take_changes(got) && !got.recording.pad_shortcut && item().value == "desligado");

    std::string warn;
    BS_CHECK(st::recording_from_toml(st::to_toml(got.recording), &warn) == got.recording && warn.empty());
    BS_CHECK(st::recording_from_toml("").pad_shortcut);
    BS_CHECK(st::recording_from_toml("atalho_controle = [", &warn).pad_shortcut && !warn.empty());
}
