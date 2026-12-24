#pragma once
// As fontes do texto embutidas no executavel (OFL 1.1, third_party/fonts): Noto Sans Regular = 0 e SemiBold = 1;
// so com os caracteres usados pelo menu e pelas legendas, japones = 2 e 3, chines simplificado = 4 e 5 (noto-sans-cjk).
// Linux: fonts_embed.S.in (.incbin) e fonts_embed_posix.cpp; Windows (N9.2): vetores gerados por fonts_embed.cmake.
#include <cstddef>

namespace bs::native::text {

struct FontBlob {
    const unsigned char* data = nullptr;
    std::size_t          size = 0;
};

inline constexpr int kEmbeddedFonts = 6;
FontBlob embedded_font(int index);

} // namespace bs::native::text
