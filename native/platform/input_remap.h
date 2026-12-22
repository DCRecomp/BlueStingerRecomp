#pragma once
// Remapeamento pelo menu (issue 12): da escolha do jogador a uma mudanca minima no controles.toml. O arquivo continua sendo
// a unica fonte do mapa: o texto e editado no lugar (comentarios, [opcoes], [camera] e o que nao mudou ficam byte a byte) e o
// mapa novo e o que ActionMap::parse le do resultado. Uma edicao que nao da exatamente o mapa pedido e recusada, sem gravar.
#include "platform/input.h"

#include <span>
#include <string>
#include <string_view>
#include <vector>

namespace bs::native::input {

enum class Device : uint8_t { Keyboard, Gamepad };

// Uma acao com a lista nova de teclas ou botoes (vazia = sem ligacao). `guid` vazio = [teclado] ou [controle]; senao, o
// perfil do controle ([perfis."<guid>"]).
struct RemapEdit {
    Device                   device = Device::Keyboard;
    std::string              guid;
    std::string              action;
    std::vector<std::string> controls;
};

// As acoes que o menu oferece para cada dispositivo, na ordem em que aparecem.
std::span<const char* const> remap_actions(Device d);

// O que aciona a acao hoje (eixo invertido com "-"). `guid`: o do controle; sem perfil dele, o [controle].
std::vector<std::string> controls_of(const ActionMap& m, Device d, std::string_view guid, std::string_view action);

// true = o menu pode ligar `control` a `action` (Esc, F5, F11 e F12 sao do programa; back e guide, do menu e do sistema).
bool can_bind(Device d, std::string_view action, std::string_view control);

// `control` passa a acionar `action`. Se outra acao o usava, ela o perde; se ficaria sem nenhum, recebe os que `action` tinha
// (troca). Vazio = nada a fazer (ligacao recusada ou igual a de hoje).
std::vector<RemapEdit> remap_edits(const ActionMap& m, Device d, std::string_view guid, std::string_view action, std::string_view control);

// Volta teclado e controle ao padrao; o perfil do controle em uso (`guid`), se existir, tambem.
std::vector<RemapEdit> default_edits(const ActionMap& m, std::string_view guid);

// Analogicos: o esquerdo anda e o direito gira a camera, ou o contrario.
enum class Sticks : uint8_t { Default, Swapped, Custom };
Sticks                 sticks_of(const ActionMap& m, std::string_view guid);
std::vector<RemapEdit> sticks_edits(const ActionMap& m, std::string_view guid, Sticks s);

// Aplica as edicoes ao texto. false = o texto tem erro ou nao da para edita-lo com seguranca (`error` diz o motivo).
bool apply_edits(const std::string& text, const std::vector<RemapEdit>& edits, std::string& out, ActionMap& map, std::string* error);

} // namespace bs::native::input
