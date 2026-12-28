// Os textos proprios do port nos sete idiomas (ui_text.h): nenhuma frase do codigo sem traducao, nenhum caractere sem desenho na
// fonte, e nada cortado no menu da Original, nos avisos do alto da tela e na janela do F5. As telas da Remastered ficam em
// test_remaster.cpp. BS_IDIOMAS_CAPTURAS=<pasta> guarda as imagens (BMP).
#include "test.h"

#include "bug_prompt.h"
#include "core/utf8.h"
#include "menu_overlay.h"
#include "settings_menu.h"
#include "subtitle_overlay.h"
#include "text/text_engine.h"
#include "ui_text.h"

#include <algorithm>
#include <filesystem>
#include <fstream>
#include <functional>
#include <iterator>
#include <optional>
#include <set>
#include <string>
#include <vector>

namespace st = bs::native::settings;
namespace tx = bs::native::text;
using bs::MenuAction;
using bs::UiLang;

namespace {

struct Pair {
    std::string pt, en, where;
};

// Um literal ("a" "b") a partir de `i`, com os escapes resolvidos; nada = nao ha literal ali
std::optional<std::string> literal(const std::string& s, size_t& i) {
    std::optional<std::string> out;
    for (;;) {
        size_t j = i;
        while (j < s.size() && std::isspace(static_cast<unsigned char>(s[j]))) ++j;
        if (j >= s.size() || s[j] != '"') return out;
        if (!out) out.emplace();
        for (++j; j < s.size() && s[j] != '"'; ++j) {
            if (s[j] != '\\') {
                *out += s[j];
                continue;
            }
            const char c = s[++j];
            if (c == 'x') {
                const size_t end = s.find_first_not_of("0123456789abcdefABCDEF", j + 1);
                *out += char(std::stoi(s.substr(j + 1, end - j - 1), nullptr, 16)), j = end - 1;
            } else *out += c == 'n' ? '\n' : c;
        }
        i = j + 1;
    }
}

// Os textos {pt, en} escritos no codigo: as chamadas abaixo com dois literais seguidos e as tabelas {"ID", "pt", "en"}
std::vector<Pair> source_pairs() {
    std::vector<Pair> out;
    const std::filesystem::path app = BS_APP_DIR;
    for (const char* f : {"settings_menu.cpp", "main_sdl.cpp", "bug_prompt.cpp", "remaster/interface.cpp", "remaster/desenho.cpp"}) {
        std::ifstream     in(app / f, std::ios::binary);
        const std::string s{std::istreambuf_iterator<char>(in), {}};
        BS_CHECK(!s.empty());
        for (size_t i = 0; i < s.size(); ++i) {
            const bool word = i && (std::isalnum(static_cast<unsigned char>(s[i - 1])) || s[i - 1] == '_');
            for (const char* call : {"L(", "T(", "toast(", "notice(", "set_return_label(", "ui_text(", "ui_both(", "destrutivo(", "{\""}) {
                const std::string c = call;
                if (word || s.compare(i, c.size(), c) != 0) continue;
                size_t j = i + c.size();
                if (c == "{\"") {
                    --j;
                    const auto id = literal(s, j);
                    if (j >= s.size() || s[j] != ',') continue;
                    ++j;
                } else {  // os argumentos antes do primeiro texto (o idioma, a acao)
                    size_t k = j;
                    for (int depth = 0; k < s.size() && s[k] != '"' && depth >= 0 && s[k] != ';'; ++k) {
                        depth += s[k] == '(' || s[k] == '{', depth -= s[k] == ')' || s[k] == '}';
                        if (s[k] == ',' && !depth) j = k + 1;
                    }
                }
                const auto pt = literal(s, j);
                if (!pt || j >= s.size() || s[j] != ',') continue;
                ++j;
                if (const auto en = literal(s, j)) {
                    if (c == "{\"" && s[j] != '}') continue;  // outra tabela
                    out.push_back({*pt, *en, f});
                }
            }
        }
    }
    return out;
}

size_t count(const std::string& s, const char* what) {
    size_t n = 0;
    for (size_t p = 0; (p = s.find(what, p)) != std::string::npos; ++p) ++n;
    return n;
}

void save_bmp(const std::string& name, const std::vector<uint32_t>& px, uint32_t w, uint32_t h) {
    const char* dir = std::getenv("BS_IDIOMAS_CAPTURAS");
    if (!dir || !*dir) return;
    std::filesystem::create_directories(dir);
    std::ofstream o(std::filesystem::path(dir) / (name + ".bmp"), std::ios::binary);
    uint8_t       head[54] = {'B', 'M'};
    auto          put      = [&](int at, uint32_t v) { for (int i = 0; i < 4; ++i) head[at + i] = uint8_t(v >> (8 * i)); };
    put(2, 54 + w * h * 4), put(10, 54), put(14, 40), put(18, w), put(22, uint32_t(-int32_t(h))), head[26] = 1, head[28] = 32;
    o.write(reinterpret_cast<const char*>(head), 54);
    o.write(reinterpret_cast<const char*>(px.data()), std::streamsize(px.size() * 4));
}

struct Page {
    std::string  name;
    bs::MenuView view;
};

// Todas as paginas do menu da Original, com as confirmacoes e a espera da tecla; `full` = todos os recursos e valores ligados
std::vector<Page> all_pages(UiLang lang, bool full) {
    std::vector<Page> out;
    bs::ControlsInfo  ci;
    for (const char* a : {"ANALOG_UP", "ANALOG_DOWN", "ANALOG_LEFT", "ANALOG_RIGHT", "A", "B", "X", "Y", "START", "LT", "RT", "UP", "DOWN", "LEFT", "RIGHT"})
        ci.keyboard.push_back({a, {"RIGHT", "BACKSPACE"}});
    for (const char* a : {"A", "B", "X", "Y", "START", "LT", "RT", "UP", "DOWN", "LEFT", "RIGHT", "CAMERA_CENTRALIZAR"})
        ci.gamepad.push_back({a, {"dpleft", "rightshoulder"}});
    ci.sticks = full ? bs::ControlsInfo::Sticks::Custom : bs::ControlsInfo::Sticks::Default;
    auto make = [&](const std::vector<int>& path) {
        bs::Preferences p;
        p.subtitles.language = bs::ui_lang_code(lang);
        st::Capabilities caps;
        caps.vulkan = true, caps.max_msaa = 8, caps.max_anisotropy = 16, caps.max_height = 2160;
        p.graphics.vulkan = true;
        if (full) {
            caps.features = st::Features::all(), caps.wide_frame = true;
            p.graphics.resolution = st::Resolution::P1080, p.camera.mode = st::CameraMode::Free;
        }
        auto m = std::make_unique<bs::SettingsMenu>(p, caps, std::vector<std::string>{"en-US", "pt-BR", "es-ES", "fr-FR", "ru-RU", "ja-JP", "zh-CN"});
        m->set_controls_info(ci), m->set_quit_available(true), m->set_recording(true, full);
        m->open();
        for (const int at : path) {
            for (int k = 0; k < 64 && m->view().selected != at; ++k) m->input(MenuAction::Down, 0);
            m->input(MenuAction::Confirm, 0);
        }
        return m;
    };
    std::set<std::string>                        seen;
    std::function<void(const std::vector<int>&)> walk = [&](const std::vector<int>& path) {
        const bs::MenuView v = make(path)->view();
        std::string        name = full ? "completo" : "padrao";
        for (const int i : path) name += "-" + std::to_string(i);
        if (!seen.insert(v.title + "\x1f" + v.prompt).second) return;
        out.push_back({name, v});
        if (!v.prompt.empty() || path.size() > 3) return;
        for (int i = 0; i < int(v.items.size()); ++i)
            if (v.items[size_t(i)].enabled && (v.items[size_t(i)].submenu || v.items[size_t(i)].value.empty() || v.title.find("›") != v.title.rfind("›"))) {
                auto next = path;
                next.push_back(i), walk(next);
            }
    };
    walk({});
    // o aviso e os motivos da trava dos controles
    using Lock = bs::ControlsInfo::Lock;
    for (const auto& [kb, gp] : {std::pair{Lock::BadFile, Lock::BadFile}, {Lock::LegacyMap, Lock::XInput}}) {
        ci.keyboardLock = kb, ci.gamepadLock = gp;
        const auto   m = make({});
        const auto   v = m->view();
        for (int i = 0; i < int(v.items.size()); ++i)
            if (v.items[size_t(i)].label == bs::ui_text(lang, "Controles", "Controls")) out.push_back({"travado-" + std::to_string(int(gp)), make({i})->view()});
    }
    return out;
}

// linhas com tinta (alfa) da camada: a primeira e a ultima
std::pair<int, int> ink_rows(const std::vector<uint32_t>& px, uint32_t w, uint32_t h) {
    int a = -1, b = -1;
    for (uint32_t y = 0; y < h; ++y)
        if (std::any_of(px.begin() + ptrdiff_t(size_t(y) * w), px.begin() + ptrdiff_t(size_t(y + 1) * w), [](uint32_t p) { return (p >> 24) > 8; }))
            a = a < 0 ? int(y) : a, b = int(y);
    return {a, b};
}

} // namespace

BS_TEST(idiomas_toda_frase_do_codigo_tem_traducao) {
    const auto            pairs = source_pairs();
    const auto            keys  = bs::ui_keys();
    std::set<std::string> table(keys.begin(), keys.end()), used;
    BS_CHECK(table.size() == keys.size());  // nenhuma chave repetida
    size_t missing = 0;
    for (const Pair& p : pairs) {
        used.insert(p.en);
        if (p.pt == p.en || table.count(p.en)) continue;
        ++missing, std::fprintf(stderr, "  sem traducao (%s): \"%s\"\n", p.where.c_str(), p.en.c_str());
    }
    size_t unused = 0;
    for (const auto& k : keys)
        if (!used.count(k)) ++unused, std::fprintf(stderr, "  na tabela e fora do codigo: \"%s\"\n", k.c_str());
    std::fprintf(stderr, "  %zu textos no codigo, %zu frases na tabela\n", pairs.size(), keys.size());
    BS_CHECK(pairs.size() > 180 && missing == 0 && unused == 0);
}

BS_TEST(idiomas_tabela_completa_e_com_desenho_na_fonte) {
    auto&  e   = tx::TextEngine::shared();
    size_t bad = 0;
    for (const auto& k : bs::ui_keys())
        for (const UiLang l : bs::kUiLangs) {
            if (l == UiLang::Pt || l == UiLang::En) continue;
            const std::string t    = bs::ui_text(l, "", k.c_str());
            auto              fail = [&](const char* why) { ++bad, std::fprintf(stderr, "  %s, %s: \"%s\" -> \"%s\"\n", bs::ui_lang_code(l), why, k.c_str(), t.c_str()); };
            if (t.empty()) fail("vazio");
            if (count(k, "{0}") != count(t, "{0}") || count(k, "{1}") != count(t, "{1}")) fail("os valores {0} e {1}");
            if (count(k, "\n") != count(t, "\n")) fail("as quebras de linha");
            if (k.starts_with("  ") != t.starts_with("  ")) fail("o recuo");
            for (const char32_t c : tx::from_utf8(t))
                if (c != U'\n' && c != U'◀' && c != U'▶' && (!e.has_glyph(c, tx::Weight::Normal) || !e.has_glyph(c, tx::Weight::SemiBold))) fail("caractere sem desenho");
        }
    BS_CHECK(bad == 0);
}

BS_TEST(idiomas_portugues_e_ingles_como_no_codigo) {
    for (const Pair& p : source_pairs()) {
        BS_CHECK(p.pt == bs::ui_text(UiLang::Pt, p.pt.c_str(), p.en.c_str()));
        BS_CHECK(p.en == bs::ui_text(UiLang::En, p.pt.c_str(), p.en.c_str()));
    }
    BS_CHECK(bs::ui_both(UiLang::Pt, "sim", "yes", " / ") == "sim / yes" && bs::ui_both(UiLang::En, "sim", "yes", " / ") == "sim / yes");
}

BS_TEST(idiomas_menu_da_original_sem_cortes) {
    bs::MenuOverlay o;
    if (!o.ok()) BS_SKIP("Direct2D/DirectWrite");
    size_t images = 0, cut = 0;
    for (const UiLang l : bs::kUiLangs)
        for (const bool full : {false, true})
            for (const Page& p : all_pages(l, full))
                for (const auto& [w, h] : {std::pair<uint32_t, uint32_t>{640, 480}, {1280, 720}}) {
                    bs::MenuView v = p.view;
                    for (int at = 0; at < int(v.items.size()); at += 10) {  // a lista rola
                        v.selected     = v.prompt.empty() ? at : v.selected;
                        const auto& px = o.layer(v, w, h, (float(w) - float(h) * 4 / 3) / 2, 0, float(h) * 4 / 3, float(h));
                        for (const auto& s : o.clipped())
                            ++cut, std::fprintf(stderr, "  corte %s %s %ux%u: \"%s\"\n", bs::ui_lang_code(l), p.name.c_str(), w, h, s.c_str());
                        ++images;
                        if (h == 720) save_bmp(std::string(bs::ui_lang_code(l)) + "-" + p.name + "-" + std::to_string(at), px, w, h);
                        if (!v.prompt.empty()) break;
                    }
                }
    std::fprintf(stderr, "  %zu imagens, %zu cortes\n", images, cut);
    for (const auto& s : bs::ui_missing()) std::fprintf(stderr, "  sem traducao: \"%s\"\n", s.c_str());
    BS_CHECK(images > 300 && cut == 0 && bs::ui_missing().empty());
}

BS_TEST(idiomas_avisos_e_janela_do_f5_cabem) {
    bs::SubtitleOverlay toast(bs::toast_style());
    if (!toast.ok()) BS_SKIP("Direct2D/DirectWrite");
    size_t toasts = 0;
    for (const UiLang l : bs::kUiLangs) {
        const std::string code = bs::ui_lang_code(l);
        for (const Pair& p : source_pairs()) {
            if (p.en.find("ecording") == std::string::npos && p.en.find("Could not save.") == std::string::npos) continue;
            const std::string text = std::string(bs::ui_text(l, p.pt.c_str(), p.en.c_str())) + (p.en.back() == '\n' ? "bug-1798400000000" : "");
            for (const auto& [w, h] : {std::pair<uint32_t, uint32_t>{640, 480}, {1280, 720}}) {
                const float cw = float(h) * 4 / 3, band = float(h) * bs::kToastBand;
                const auto* px = toast.layer(bs::native::utf8_to_wide(text), w, h, (float(w) - cw) / 2, 0, cw, band);
                BS_CHECK(px);
                const auto [a, b] = ink_rows(*px, w, h);
                if (a <= 0 || b >= int(band)) std::fprintf(stderr, "  aviso fora da faixa (%s, %ux%u): %s\n", code.c_str(), w, h, text.c_str());
                BS_CHECK(a > 0 && b < int(band));
                ++toasts;
            }
        }
        // a janela do F5: as instrucoes inteiras acima da linha, e o texto digitado em qualquer alfabeto
        bs::BugPrompt     prompt(l);
        const auto        empty = prompt.image("");
        const std::string typed = "Ação, não abre / Дверь не открывается / ドアが開きません / 门打不开";
        const auto        full  = prompt.image(typed);
        save_bmp("f5-" + code, full, prompt.kWidth, prompt.kHeight);
        const uint32_t w = prompt.kWidth, bg = empty[0];
        auto blank = [&](uint32_t y0, uint32_t y1) { return std::all_of(empty.begin() + ptrdiff_t(y0 * w), empty.begin() + ptrdiff_t(y1 * w), [&](uint32_t p) { return p == bg; }); };
        BS_CHECK(blank(0, 4) && !blank(4, prompt.kIntro - 1) && blank(prompt.kIntro, prompt.kHeight));
        BS_CHECK(empty != full && std::equal(empty.begin(), empty.begin() + ptrdiff_t(prompt.kIntro * w), full.begin()));
        std::string much;
        for (int i = 0; i < 20; ++i) much += typed;  // comprido demais: as instrucoes continuam inteiras
        const auto& long_ = prompt.image(much.substr(0, 1600));
        BS_CHECK(std::equal(empty.begin(), empty.begin() + ptrdiff_t(prompt.kIntro * w), long_.begin()));
    }
    std::fprintf(stderr, "  %zu avisos\n", toasts);
    BS_CHECK(toasts >= 7 * 5 * 2);
}
