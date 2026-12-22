#include "platform/input_remap.h"

#include <toml++/toml.hpp>

#include <algorithm>
#include <cctype>
#include <optional>

namespace bs::native::input {
namespace {

constexpr const char* kKeyboardActions[] = {"ANALOG_UP", "ANALOG_DOWN", "ANALOG_LEFT", "ANALOG_RIGHT", "A", "B", "X", "Y",
                                            "START", "LT", "RT", "UP", "DOWN", "LEFT", "RIGHT"};
constexpr const char* kGamepadActions[]  = {"A", "B", "X", "Y", "START", "LT", "RT", "UP", "DOWN", "LEFT", "RIGHT",
                                            "CAMERA_CENTRALIZAR"};
constexpr const char* kStickActions[]    = {"ANALOG_X", "ANALOG_Y", "CAMERA_X", "CAMERA_Y"};
constexpr const char* kStickDefault[]    = {"leftx", "lefty", "rightx", "righty"};
constexpr const char* kStickSwapped[]    = {"rightx", "righty", "leftx", "lefty"};

std::string fold(std::string_view s, int (*f)(int)) {
    std::string out(s);
    for (char& ch : out) ch = char(f(static_cast<unsigned char>(ch)));
    return out;
}
bool same(std::string_view a, std::string_view b) { return fold(a, std::toupper) == fold(b, std::toupper); }

const std::vector<Binding>& bindings(const ActionMap& m, Device d, std::string_view guid) {
    if (d == Device::Keyboard) return m.keyboard;
    const Profile* p = m.profile_for(guid);
    return p ? p->gamepad : m.gamepad;
}
// a secao em que se escreve: a do perfil so quando ele existe
std::string owner(const ActionMap& m, Device d, std::string_view guid) {
    const Profile* p = d == Device::Gamepad ? m.profile_for(guid) : nullptr;
    return p ? p->guid : std::string();
}

std::string toml_value(const std::vector<std::string>& c) {
    if (c.size() == 1) return "\"" + c[0] + "\"";
    std::string s = "[";
    for (const auto& x : c) s += (s.size() > 1 ? ", \"" : "\"") + x + "\"";
    return s + "]";
}

// posicao do toml++ (linha e coluna a partir de 1, a coluna em caracteres) em indice de byte
std::optional<size_t> offset(const std::string& t, toml::source_position p) {
    size_t i = t.starts_with("\xEF\xBB\xBF") ? 3 : 0;
    for (uint32_t line = 1; line < p.line; ++line) {
        i = t.find('\n', i);
        if (i == std::string::npos) return std::nullopt;
        ++i;
    }
    for (uint32_t col = 1; col < p.column; ++col) {
        if (i >= t.size()) return std::nullopt;
        ++i;
        while (i < t.size() && (static_cast<unsigned char>(t[i]) & 0xC0) == 0x80) ++i;
    }
    return i;
}

bool fail(std::string* error, std::string msg) {
    if (error) *error = std::move(msg);
    return false;
}

bool edit_one(std::string& text, const RemapEdit& e, std::string* error) {
    toml::table doc;
    try {
        doc = toml::parse(text);
    } catch (const toml::parse_error& x) {
        return fail(error, "linha " + std::to_string(x.source().begin.line) + ": " + std::string(x.description()));
    }
    const std::string  name = e.device == Device::Keyboard ? "teclado" : "controle";
    const toml::table* sec  = nullptr;
    if (e.guid.empty()) sec = doc[name].as_table();
    else if (const toml::table* all = doc["perfis"].as_table())
        for (const auto& [k, n] : *all)
            if (same(k.str(), e.guid)) sec = n.as_table();
    const std::string nl    = text.find("\r\n") != std::string::npos ? "\r\n" : "\n";
    const std::string value = toml_value(e.controls);
    if (sec) {
        for (const auto& [k, n] : *sec)
            if (same(k.str(), e.action)) {
                const auto b = offset(text, n.source().begin), f = offset(text, n.source().end);
                if (!b || !f || *f <= *b) return fail(error, "posicao de " + e.action + " desconhecida");
                text.replace(*b, *f - *b, value);
                return true;
            }
        const auto at = offset(text, sec->source().begin);  // a acao nao esta no arquivo: logo depois do cabecalho
        if (!at) return fail(error, "secao [" + name + "] sem posicao");
        const size_t eol = text.find('\n', *at);
        if (eol == std::string::npos) text += nl + e.action + " = " + value + nl;
        else text.insert(eol + 1, e.action + " = " + value + nl);
        return true;
    }
    if (!e.guid.empty()) return fail(error, "o perfil " + e.guid + " saiu do arquivo");
    if (!text.empty() && text.back() != '\n') text += nl;
    text += nl + "[" + name + "]" + nl + e.action + " = " + value + nl;
    return true;
}

} // namespace

std::span<const char* const> remap_actions(Device d) {
    if (d == Device::Keyboard) return kKeyboardActions;
    return kGamepadActions;
}

std::vector<std::string> controls_of(const ActionMap& m, Device d, std::string_view guid, std::string_view action) {
    std::vector<std::string> r;
    const auto               want = action_target(action, d == Device::Gamepad);
    if (!want) return r;
    for (const Binding& b : bindings(m, d, guid))
        if (same_action(b.target, *want))
            r.push_back((b.target.kind == Target::Kind::AxisFull && b.target.sign < 0 ? "-" : "") + b.control);
    return r;
}

bool can_bind(Device d, std::string_view action, std::string_view control) {
    static constexpr std::string_view reserved[] = {"ESC", "F5", "F11", "F12", "back", "guide"};
    if (std::find(std::begin(reserved), std::end(reserved), control) != std::end(reserved)) return false;
    return !control.empty() && valid_control(action, d == Device::Gamepad, control);
}

std::vector<RemapEdit> remap_edits(const ActionMap& m, Device d, std::string_view guid, std::string_view action, std::string_view control) {
    std::vector<RemapEdit> r;
    if (!can_bind(d, action, control)) return r;
    const std::string sec = owner(m, d, guid), c(control);
    const auto        old = controls_of(m, d, guid, action);
    if (old.size() == 1 && old[0] == c) return r;
    r.push_back({d, sec, std::string(action), {c}});
    for (const char* other : remap_actions(d)) {
        if (same(other, action)) continue;
        auto have = controls_of(m, d, guid, other);
        if (!std::erase(have, c)) continue;
        if (have.empty())
            for (const auto& o : old)
                if (o != c && valid_control(other, d == Device::Gamepad, o)) have.push_back(o);
        r.push_back({d, sec, other, have});
    }
    return r;
}

std::vector<RemapEdit> default_edits(const ActionMap& m, std::string_view guid) {
    const ActionMap        def = ActionMap::defaults();
    std::vector<RemapEdit> r;
    auto                   reset = [&](Device d, const std::string& sec, const char* action) {
        const auto want = controls_of(def, d, {}, action);
        if (controls_of(m, d, sec, action) != want) r.push_back({d, sec, action, want});
    };
    for (const char* a : kKeyboardActions) reset(Device::Keyboard, {}, a);
    for (const char* a : kGamepadActions) reset(Device::Gamepad, {}, a);
    for (const char* a : kStickActions) reset(Device::Gamepad, {}, a);
    if (const std::string sec = owner(m, Device::Gamepad, guid); !sec.empty()) {
        // o que o perfil herda muda junto com o [controle]; escrever o padrao nele da o mesmo resultado
        for (const char* a : kGamepadActions) reset(Device::Gamepad, sec, a);
        for (const char* a : kStickActions) reset(Device::Gamepad, sec, a);
    }
    return r;
}

Sticks sticks_of(const ActionMap& m, std::string_view guid) {
    bool def = true, swapped = true;
    for (size_t i = 0; i < std::size(kStickActions); ++i) {
        const auto c = controls_of(m, Device::Gamepad, guid, kStickActions[i]);
        def          = def && c == std::vector<std::string>{kStickDefault[i]};
        swapped      = swapped && c == std::vector<std::string>{kStickSwapped[i]};
    }
    return def ? Sticks::Default : swapped ? Sticks::Swapped : Sticks::Custom;
}

std::vector<RemapEdit> sticks_edits(const ActionMap& m, std::string_view guid, Sticks s) {
    std::vector<RemapEdit> r;
    if (s == Sticks::Custom) return r;
    for (size_t i = 0; i < std::size(kStickActions); ++i)
        r.push_back({Device::Gamepad, owner(m, Device::Gamepad, guid), kStickActions[i],
                     {s == Sticks::Swapped ? kStickSwapped[i] : kStickDefault[i]}});
    return r;
}

bool apply_edits(const std::string& text, const std::vector<RemapEdit>& edits, std::string& out, ActionMap& map, std::string* error) {
    if (auto before = ActionMap::parse(text, error); !before) return false;
    std::string t = text;
    for (const RemapEdit& e : edits)
        if (!edit_one(t, e, error)) return false;
    auto after = ActionMap::parse(t, error);
    if (!after) return false;
    for (const RemapEdit& e : edits)
        if (controls_of(after.value(), e.device, e.guid, e.action) != e.controls)
            return fail(error, "o formato do arquivo nao permite mudar " + e.action + " pelo menu");
    out = std::move(t), map = std::move(after.value());
    return true;
}

} // namespace bs::native::input
