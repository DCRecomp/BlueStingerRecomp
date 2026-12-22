// Issue 12: remapear pelo menu (native/platform/input_remap.h): as trocas, a edicao do controles.toml no lugar e o mapa novo
// valendo no InputSystem.
#include "test.h"
#include "platform/input_remap.h"

#include <set>

namespace ni = bs::native::input;
using Dev  = ni::Device;
using List = std::vector<std::string>;

namespace {
const char* kGuid = "030000005e0400008e02000000007200";
ni::ActionMap parsed(const std::string& t) {
    std::string err;
    auto        m = ni::ActionMap::parse(t, &err);
    if (!m) throw std::runtime_error("parse: " + err);
    return m.value();
}
// a ida e volta que o menu faz
ni::ActionMap edit(std::string& text, const std::vector<ni::RemapEdit>& e) {
    std::string   out, err;
    ni::ActionMap m;
    if (!ni::apply_edits(text, e, out, m, &err)) throw std::runtime_error("apply_edits: " + err);
    text = out;
    return m;
}
} // namespace

BS_TEST(input_remap_swaps) {
    const auto d = ni::ActionMap::defaults();
    BS_CHECK(ni::controls_of(d, Dev::Keyboard, {}, "A") == List{"Z"} && ni::controls_of(d, Dev::Gamepad, {}, "LT") == List{"lefttrigger"});
    // tecla livre: so a acao muda
    auto e = ni::remap_edits(d, Dev::Keyboard, {}, "A", "SPACE");
    BS_CHECK(e.size() == 1 && e[0].action == "A" && e[0].controls == List{"SPACE"});
    // tecla de outra acao: as duas trocam, nenhuma fica sem tecla
    e = ni::remap_edits(d, Dev::Keyboard, {}, "A", "X");
    BS_CHECK(e.size() == 2 && e[1].action == "B" && e[1].controls == List{"Z"});
    // a outra ainda tem uma: so perde
    const auto two = parsed("[teclado]\nB = [\"X\", \"C\"]\n");
    e              = ni::remap_edits(two, Dev::Keyboard, {}, "A", "X");
    BS_CHECK(e.size() == 2 && e[1].controls == List{"C"});
    // a mesma de hoje, tecla reservada ou inexistente: nada
    BS_CHECK(ni::remap_edits(d, Dev::Keyboard, {}, "A", "Z").empty());
    for (const char* k : {"ESC", "F5", "F11", "F12", "", "F13", "leftx"}) BS_CHECK(ni::remap_edits(d, Dev::Keyboard, {}, "A", k).empty());
    for (const char* k : {"back", "guide", "leftx", "Z", ""}) BS_CHECK(ni::remap_edits(d, Dev::Gamepad, {}, "A", k).empty());
    // gatilho num botao, e o botao no gatilho
    e = ni::remap_edits(d, Dev::Gamepad, {}, "A", "lefttrigger");
    BS_CHECK(e.size() == 2 && e[1].action == "LT" && e[1].controls == List{"a"});
}

BS_TEST(input_remap_every_pair_keeps_every_action) {
    for (const Dev d : {Dev::Keyboard, Dev::Gamepad})
        for (const char* a : ni::remap_actions(d))
            for (const char* b : ni::remap_actions(d)) {
                std::string text = ni::ActionMap::default_text();
                const auto  m0   = parsed(text);
                const auto  want = ni::controls_of(m0, d, {}, b);
                const auto  m    = edit(text, ni::remap_edits(m0, d, {}, a, want.at(0)));
                BS_CHECK(ni::controls_of(m, d, {}, a) == want && ni::controls_of(m, d, {}, b) == ni::controls_of(m0, d, {}, a));
                std::set<std::string> used;
                for (const char* x : ni::remap_actions(d))
                    for (const auto& c : ni::controls_of(m, d, {}, x)) BS_CHECK(used.insert(c).second);
                BS_CHECK(used.size() == ni::remap_actions(d).size());
            }
}

BS_TEST(input_remap_edits_only_the_values) {
    // comentarios, acentos, ordem, espacos, CRLF, BOM e as outras secoes ficam
    std::string t = "\xEF\xBB\xBF# meu mapa: a\xC3\xA7\xC3\xA3o\r\nversao = 1\r\n[teclado]\r\n  A   = [\"Z\",\r\n   \"SPACE\"] # pulo \xC3\xA9 aqui\r\n"
                    "[camera]\r\nmodo = \"livre\"\r\n[opcoes]\r\nzona_morta = 0.1";
    auto m = edit(t, ni::remap_edits(parsed(t), Dev::Keyboard, {}, "A", "K"));
    BS_CHECK(t == "\xEF\xBB\xBF# meu mapa: a\xC3\xA7\xC3\xA3o\r\nversao = 1\r\n[teclado]\r\nANALOG_DOWN = [\"Z\", \"SPACE\"]\r\n  A   = \"K\" # pulo \xC3\xA9 aqui\r\n"
                  "[camera]\r\nmodo = \"livre\"\r\n[opcoes]\r\nzona_morta = 0.1");
    BS_CHECK(ni::controls_of(m, Dev::Keyboard, {}, "ANALOG_DOWN") == (List{"Z", "SPACE"}));
    // sem a secao: entra no fim, tambem sem quebra de linha no fim do arquivo
    m = edit(t, ni::remap_edits(m, Dev::Gamepad, {}, "A", "leftshoulder"));
    BS_CHECK(t.ends_with("zona_morta = 0.1\r\n\r\n[controle]\r\nA = \"leftshoulder\"\r\n"));
    std::string empty;
    BS_CHECK(ni::controls_of(edit(empty, ni::remap_edits(ni::ActionMap::defaults(), Dev::Keyboard, {}, "A", "SPACE")), Dev::Keyboard, {}, "A") ==
             List{"SPACE"});
    std::string header = "[teclado]";  // o cabecalho e a ultima linha
    edit(header, ni::remap_edits(parsed(header), Dev::Keyboard, {}, "A", "SPACE"));
    BS_CHECK(header == "[teclado]\nA = \"SPACE\"\n");
    // aspas simples e acao em minusculas (o arquivo aceita as duas)
    std::string low = "[teclado]\na = 'Z'\n";
    edit(low, ni::remap_edits(parsed(low), Dev::Keyboard, {}, "A", "SPACE"));
    BS_CHECK(low == "[teclado]\na = \"SPACE\"\n");
}

BS_TEST(input_remap_refuses_what_it_cannot_do) {
    std::string   out = "intacto", err;
    ni::ActionMap m;
    BS_CHECK(!ni::apply_edits("[teclado]\nA = \n", {{Dev::Keyboard, "", "A", {"K"}}}, out, m, &err) && err.find("linha 2") != std::string::npos);
    // secao numa linha so: a acao que falta nao tem onde entrar
    err.clear();
    BS_CHECK(!ni::apply_edits("teclado = { A = \"Z\" }\n", {{Dev::Keyboard, "", "B", {"K"}}}, out, m, &err) && !err.empty());
    BS_CHECK(!ni::apply_edits("", {{Dev::Gamepad, kGuid, "A", {"b"}}}, out, m, &err));  // o perfil saiu do arquivo
    BS_CHECK(out == "intacto");
}

BS_TEST(input_remap_profile_and_defaults) {
    std::string t = "[controle]\nX = \"y\"\nY = \"x\"\nANALOG_Y = \"-lefty\"\n[perfis.\"030000005E0400008E02000000007200\"]\nnome = \"meu\"\nSTART = \"back\"\n[teclado]\nA = \"SPACE\"\n";
    auto        m = parsed(t);
    BS_CHECK(ni::sticks_of(m, kGuid) == ni::Sticks::Custom);
    // o controle com perfil muda o perfil; os outros continuam com o [controle]
    m = edit(t, ni::remap_edits(m, Dev::Gamepad, kGuid, "A", "b"));
    BS_CHECK(ni::controls_of(m, Dev::Gamepad, kGuid, "A") == List{"b"} && ni::controls_of(m, Dev::Gamepad, kGuid, "B") == List{"a"});
    BS_CHECK(ni::controls_of(m, Dev::Gamepad, "outro", "A") == List{"a"} && ni::controls_of(m, Dev::Gamepad, kGuid, "START") == List{"back"});
    m = edit(t, ni::sticks_edits(m, kGuid, ni::Sticks::Swapped));
    BS_CHECK(ni::sticks_of(m, kGuid) == ni::Sticks::Swapped && ni::sticks_of(m, "outro") == ni::Sticks::Custom);
    // padrao: teclado, [controle] e o perfil em uso
    m              = edit(t, ni::default_edits(m, kGuid));
    const auto def = ni::ActionMap::defaults();
    for (const char* guid : {kGuid, "outro"}) {
        BS_CHECK(ni::sticks_of(m, guid) == ni::Sticks::Default);
        for (const char* a : ni::remap_actions(Dev::Gamepad))
            BS_CHECK(ni::controls_of(m, Dev::Gamepad, guid, a) == ni::controls_of(def, Dev::Gamepad, {}, a));
    }
    for (const char* a : ni::remap_actions(Dev::Keyboard))
        BS_CHECK(ni::controls_of(m, Dev::Keyboard, {}, a) == ni::controls_of(def, Dev::Keyboard, {}, a));
    BS_CHECK(m.profile_for(kGuid)->name == "meu" && ni::default_edits(m, kGuid).empty());
}

BS_TEST(input_remap_live) {
    ni::InputSystem s;
    s.gamepad_added(7, "pad", kGuid);
    ni::SampleContext c;
    auto              sample = [&] { ++c.sample; return s.latch(c); };
    std::string       t      = "[controle]\nA = \"lefttrigger\"\nLT = \"a\"\n[teclado]\nA = \"K\"\n";
    s.key("K", true);
    BS_CHECK(!(sample().buttons & ni::A));
    s.set_map(parsed(t));  // vale na proxima amostra, com a tecla que ja estava apertada
    BS_CHECK(sample().buttons & ni::A);
    s.key("K", false);
    BS_CHECK(!(sample().buttons & ni::A));
    s.gamepad_axis(7, "lefttrigger", 0.49f);
    BS_CHECK(!(sample().buttons & ni::A));
    s.gamepad_axis(7, "lefttrigger", 0.5f);
    BS_CHECK((sample().buttons & ni::A) && sample().axis(ni::Axis::TriggerL) == 0);
    s.gamepad_axis(7, "lefttrigger", 0), s.gamepad_button(7, "a", true);
    BS_CHECK(!(sample().buttons & ni::A) && sample().axis(ni::Axis::TriggerL) == 1);
    BS_CHECK(s.active_guid() == kGuid);
}
