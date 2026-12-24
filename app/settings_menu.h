#pragma once
// N7c (docs/N7-PLANO.md secoes 17 e 19): o MODELO do menu interno de configuracoes. Estado e navegacao, sem desenho
// nem janela: quem desenha le view() (camada nativa, por cima do jogo, na resolucao de saida) e quem le a entrada
// traduz controle Xbox, teclado e mouse em MenuAction. As preferencias sao as de native/platform (graficas, audio,
// legendas); o mapa dos controles continua sendo o do N3 (controles.toml): o menu mostra e PEDE a mudanca (take_request),
// quem a faz e grava e native/platform/input_remap.
//
// Regras:
//   - opcao que o renderizador ainda nao implementa (Capabilities/Features) aparece desativada ("em breve");
//   - mudanca aplicavel na hora vira pendente de aplicacao (take_changes) imediatamente;
//   - mudanca de tamanho/modo de tela (requires_confirmation) aplica e pede confirmacao: sem ela em 15 s (ou com
//     Voltar), a configuracao anterior volta sozinha;
//   - "Restaurar padroes" pede confirmacao e volta tudo ao padrao (Original Dreamcast, volumes 100, legendas ligadas),
//     mantendo o idioma escolhido;
//   - o idioma da interface acompanha o das legendas (ui_text.h; sem traducao = ingles); com as legendas
//     desativadas fica o ultimo escolhido (o idioma continua gravado em legendas.toml). Vale na hora e no reinicio.
#include "ui_text.h"
#include "platform/camera_settings.h"
#include "platform/edition.h"
#include "platform/graphics_settings.h"
#include "platform/user_settings.h"

#include <cstdint>
#include <optional>
#include <string>
#include <vector>

namespace bs {

struct Preferences {
    native::settings::GraphicsSettings graphics;
    native::settings::AudioSettings    audio;
    native::settings::SubtitleSettings subtitles;
    native::settings::CameraSettings   camera;  // N7c: camera livre ([camera] do controles.toml)
    native::settings::RecordingSettings recording;  // o atalho do controle para gravar um problema
    bool                               operator==(const Preferences&) const = default;
};

enum class MenuAction : uint8_t { Up, Down, Left, Right, Confirm, Back };

struct MenuItem {
    std::string label, value;
    bool        enabled = true;   // false: indisponivel (mostrado, nao alteravel)
    bool        submenu = false;  // abre outra pagina (o desenho mostra ">" e nao as setas de valor)
};

// N7c (secao 21): um shader de pos-processamento de mod encontrado (mods\shaders), com os parametros do manifesto;
// error nao vazio = invalido (o menu o mostra, mas nao deixa escolher).
struct ShaderChoice {
    struct Param {
        std::string name, label;
        float       min = 0, max = 1, def = 0, step = 0.05f;
    };
    std::string        name, description, error;
    std::vector<Param> params;
};

// Issue 12: o mapa de controles em uso, para as paginas Teclado e Controle. As acoes e os controles tem os nomes do
// controles.toml; o menu os mostra por extenso.
struct ControlsInfo {
    struct Row {
        std::string              action;
        std::vector<std::string> controls;
    };
    enum class Sticks : uint8_t { Default, Swapped, Custom };
    // por que nao da para remapear nesta execucao (o arquivo tem erro, --map no teclado, controles pelo XInput)
    enum class Lock : uint8_t { None, BadFile, LegacyMap, XInput };
    std::vector<Row> keyboard, gamepad;
    Sticks           sticks       = Sticks::Default;
    Lock             keyboardLock = Lock::None, gamepadLock = Lock::None;
};

// O que o jogador pediu e nao e uma preferencia: quem tem o menu executa e devolve o resultado (set_controls_info, notice).
struct MenuRequest {
    enum class Kind : uint8_t { Bind, Sticks, DefaultControls, Quit, Record };
    Kind        kind    = Kind::Quit;
    bool        gamepad = false;     // Bind: do controle (senao, do teclado)
    bool        swapped = false;     // Sticks: trocados
    std::string action, control;     // Bind
};

struct MenuView {
    std::string           title;
    std::vector<MenuItem> items;
    int                   selected = 0;
    std::string           prompt;  // confirmacao em curso ("Manter esta configuracao? 12 s") ou vazio
    std::string           help;    // a linha de ajuda do rodape (no idioma da interface)
    std::string           locale;  // o idioma dos textos (a forma dos ideogramas muda entre japones e chines)
};

class SettingsMenu {
public:
    SettingsMenu(Preferences prefs, native::settings::Capabilities caps, std::vector<std::string> languages,
                 native::edition::EditionProfile profile = {});

    void open();
    void close();
    bool is_open() const { return open_; }

    void input(MenuAction a, double now_seconds);
    void tick(double now_seconds);  // a reversao automatica da confirmacao
    // mouse: leva a selecao a um item (sem efeito com uma pergunta aberta) e muda o valor dele (-1 / +1)
    void select(int index);
    void adjust(int index, int dir, double now_seconds);

    MenuView           view() const;
    const Preferences& prefs() const { return prefs_; }
    // O que mudou desde a ultima chamada (para aplicar e gravar); false se nada.
    bool take_changes(Preferences& out);
    // O mapa em uso (paginas Teclado e Controle); quem tem o menu o troca depois de cada pedido atendido.
    void set_controls_info(ControlsInfo info) { controls_ = std::move(info); }
    // Remapear: com uma acao escolhida, o menu espera a tecla ou o botao novo. Enquanto espera, quem le a entrada nao navega:
    // entrega o que foi apertado a capture(), ou cancel_capture() (Esc). Sem nada em kCaptureSeconds, desiste sozinho.
    static constexpr double kCaptureSeconds = 10;
    enum class Capture : uint8_t { None, Keyboard, Gamepad };
    Capture capturing() const;
    void    capture(const std::string& control);
    void    cancel_capture();
    std::optional<MenuRequest> take_request();
    // um aviso que fica ate o jogador confirmar (o pedido falhou)
    void notice(std::string pt, std::string en);
    // "Sair do jogo" na pagina principal (a Original; o menu da Remastered ja tem o dela)
    void set_quit_available(bool on) { quit_ = on; }
    // "Gravar problema" na pagina principal (a Original; a pausa da Remastered tem o dela): fecha o menu e pede Record.
    void set_recording(bool available, bool active) { record_ = available, recording_ = active; }
    // Os shaders de mod encontrados (pagina Efeitos); mark_shader_invalid: um que falhou ao carregar na GPU.
    void set_shaders(std::vector<ShaderChoice> s) { shaders_ = std::move(s); }
    // algum pacote de legendas instalado diz quem fala (campo "personagem"): a opcao de identificacao fica disponivel
    void set_speakers_available(bool on) { speakers_ = on; }
    // N9.5 fase 5: o quadro largo deixou de existir nesta execucao (a apresentacao recuou para o SDL): a proporcao em
    // uso passa a 4:3 e a opcao fica indisponivel
    void set_wide_frame_available(bool on) { caps_.wide_frame = on; }
    const native::settings::Capabilities& capabilities() const { return caps_; }
    // N9.2: o rotulo do ultimo item da pagina principal ("Voltar ao jogo" por padrao; a Remastered usa "Voltar" quando o
    // menu foi aberto do menu inicial, sem partida). Vazio = o padrao.
    void set_return_label(std::string pt, std::string en) { returnPt_ = std::move(pt), returnEn_ = std::move(en); }
    void mark_shader_invalid(const std::string& name, const std::string& why);
    const std::vector<ShaderChoice>& shaders() const { return shaders_; }

    // Confirmacao de tela em curso (a mudanca ja aplicada, ainda nao aceita) e o desfazer dela quando quem aplica falha.
    bool display_pending() const { return pending_ == Pending::Display; }
    void cancel_display();

    enum class Page : uint8_t { Main, Graphics, Audio, Subtitles, Controls, Effects, Camera, Keyboard, Gamepad };
    Page page() const { return page_; }
    bool   english() const { return lang() != UiLang::Pt; }
    UiLang lang() const;  // o idioma da interface (pelo idioma das legendas)

private:
    struct Entry;
    std::vector<Entry> entries() const;
    void               change(int dir, double now);
    void               commit(const Preferences& next, double now);
    const char*        L(const char* pt, const char* en) const { return ui_text(lang(), pt, en); }

    Preferences                      prefs_, defaults_;
    native::settings::Capabilities   caps_;
    native::edition::EditionProfile  profile_;
    std::vector<std::string>         languages_;
    bool                             speakers_ = false;
    std::string                      returnPt_, returnEn_;
    bool                             open_ = false, dirty_ = false;
    ControlsInfo                     controls_;
    std::optional<MenuRequest>       request_;
    MenuRequest                      wanted_;      // a acao que espera a tecla ou o botao
    std::string                      noticePt_, noticeEn_;
    bool                             quit_ = false, record_ = false, recording_ = false;
    std::vector<ShaderChoice>        shaders_;
    Page                             page_ = Page::Main;
    int                              sel_  = 0;
    // confirmacao: de tamanho/modo de tela (reverte para `before_`), de restaurar padroes (tudo ou so os controles) ou de
    // sair; Capture espera uma tecla ou um botao, Notice e um aviso
    enum class Pending : uint8_t { None, Display, Restore, Controls, Quit, Capture, Notice } pending_ = Pending::None;
    Preferences                      before_;
    double                           deadline_ = 0, now_ = 0;  // now_: o ultimo instante visto (contagem)
};

} // namespace bs
