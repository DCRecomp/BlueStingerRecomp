#include "bug_prompt.h"

#include "core/utf8.h"

#include <algorithm>

namespace bs {

native::video::OverlayStyle BugPrompt::style(uint32_t area, float px) {
    native::video::OverlayStyle s;
    s.heightFraction = px / float(area), s.safeMargin = 8.0f / float(area), s.outline = false;
    return s;
}

std::string BugPrompt::title(UiLang l) { return ui_both(l, "Descreva o problema", "Describe the problem", " / "); }

std::string BugPrompt::intro(UiLang l) {
    return ui_both(l, "Descreva o que aconteceu e onde. Enter salva. Esc cancela.",
                   "Describe what happened and where. Enter saves. Esc cancels.", "\n") +
           "\n" + ui_both(l, "Os dados ficam so neste computador.", "The data stays on this computer.", " / ");
}

const std::vector<uint32_t>& BugPrompt::image(const std::string& typed) {
    const size_t split = size_t(kWidth) * kIntro;
    out_.assign(size_t(kWidth) * kHeight, 0xFF171C24u);
    if (const auto* l = intro_.layer(native::utf8_to_wide(intro(lang_)), kWidth, kIntro, 0, 0, kWidth, kIntro)) blend_premultiplied(out_, *l);
    std::fill(out_.begin() + ptrdiff_t(split - kWidth), out_.begin() + ptrdiff_t(split), 0xFF55606Fu);  // a linha que separa
    if (const auto* l = typed_.layer(native::utf8_to_wide(typed), kWidth, kHeight - kIntro, 0, 0, kWidth, kHeight - kIntro)) {
        std::vector<uint32_t> below(out_.begin() + ptrdiff_t(split), out_.end());
        blend_premultiplied(below, *l);
        std::copy(below.begin(), below.end(), out_.begin() + ptrdiff_t(split));
    }
    return out_;
}

} // namespace bs
