// Linux: as fontes vem do fonts_embed.S (gerado de fonts_embed.S.in, .incbin).
#include "text/fonts_embed.h"

extern "C" {
extern const unsigned char bs_font_noto_regular[], bs_font_noto_regular_end[];
extern const unsigned char bs_font_noto_semibold[], bs_font_noto_semibold_end[];
extern const unsigned char bs_font_jp_regular[], bs_font_jp_regular_end[];
extern const unsigned char bs_font_jp_semibold[], bs_font_jp_semibold_end[];
extern const unsigned char bs_font_sc_regular[], bs_font_sc_regular_end[];
extern const unsigned char bs_font_sc_semibold[], bs_font_sc_semibold_end[];
}

namespace bs::native::text {

FontBlob embedded_font(int i) {
    static const unsigned char* const fonts[kEmbeddedFonts][2] = {
        {bs_font_noto_regular, bs_font_noto_regular_end},
        {bs_font_noto_semibold, bs_font_noto_semibold_end},
        {bs_font_jp_regular, bs_font_jp_regular_end},
        {bs_font_jp_semibold, bs_font_jp_semibold_end},
        {bs_font_sc_regular, bs_font_sc_regular_end},
        {bs_font_sc_semibold, bs_font_sc_semibold_end},
    };
    if (i < 0 || i >= kEmbeddedFonts) return {};
    return {fonts[i][0], std::size_t(fonts[i][1] - fonts[i][0])};
}

} // namespace bs::native::text
