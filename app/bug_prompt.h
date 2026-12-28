#pragma once
// A janela "descreva o problema" do F5: a imagem (instrucoes no idioma da interface e o texto digitado). O desenho e o das
// legendas (subtitle_overlay.h), que no Windows acha em qualquer fonte do sistema o caractere que o jogador digitar.
// The F5 "describe the problem" window, as an image: instructions in the interface language plus the typed text.
#include "subtitle_overlay.h"
#include "ui_text.h"

#include <cstdint>
#include <string>
#include <vector>

namespace bs {

class BugPrompt {
public:
    static constexpr uint32_t kWidth = 680, kHeight = 310, kIntro = 96;  // kIntro: a altura das instrucoes, no alto

    explicit BugPrompt(UiLang lang) : lang_(lang) {}
    static std::string title(UiLang l);
    static std::string intro(UiLang l);  // uma frase por linha
    // ARGB opaco, kWidth x kHeight. O texto digitado fica embaixo; comprido demais, some o comeco dele.
    const std::vector<uint32_t>& image(const std::string& typed);

private:
    UiLang                lang_;
    SubtitleOverlay       intro_{style(kIntro, 15)}, typed_{style(kHeight - kIntro, 18)};
    std::vector<uint32_t> out_;

    static native::video::OverlayStyle style(uint32_t area, float px);
};

} // namespace bs
