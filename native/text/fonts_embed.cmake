# N9.2 (Windows): as fontes do texto (Noto Sans, OFL 1.1) como vetores C++, para o MSVC, que nao monta o .incbin do
# fonts_embed.S.in do Linux. Chamado na compilacao (native/CMakeLists.txt):
#   cmake -DREGULAR=<ttf> -DSEMIBOLD=<ttf> -DJP_REGULAR=... -DSC_SEMIBOLD=<ttf> -DOUT=<fonts_embed.cpp> -P fonts_embed.cmake
function(bs_font_array var path out)
  file(READ "${path}" hex HEX)
  string(LENGTH "${hex}" n)
  math(EXPR bytes "${n} / 2")
  # 0xNN, por byte; uma quebra de linha a cada 32 bytes (o MSVC aceita linhas longas, mas o arquivo fica legivel)
  string(REGEX REPLACE "([0-9a-f][0-9a-f])" "0x\\1," body "${hex}")
  string(REGEX REPLACE "((0x[0-9a-f][0-9a-f],){32})" "\\1\n" body "${body}")
  set(${out} "alignas(16) const unsigned char ${var}[${bytes}] = {\n${body}\n};\nconst std::size_t ${var}_size = ${bytes};\n" PARENT_SCOPE)
endfunction()

set(arrays "")
set(cases "")
set(i 0)
foreach(font REGULAR SEMIBOLD JP_REGULAR JP_SEMIBOLD SC_REGULAR SC_SEMIBOLD)  # a ordem de fonts_embed.h
  bs_font_array(bs_font_${font} "${${font}}" one)
  string(APPEND arrays "${one}")
  string(APPEND cases "    if (i == ${i}) return {bs_font_${font}, bs_font_${font}_size};\n")
  math(EXPR i "${i} + 1")
endforeach()
file(WRITE "${OUT}.tmp" "// Gerado por native/text/fonts_embed.cmake a partir de third_party/fonts (OFL 1.1). Nao editar.\n"
  "#include \"text/fonts_embed.h\"\n\n#include <cstddef>\n\nnamespace {\n${arrays}}\n\n"
  "namespace bs::native::text {\nFontBlob embedded_font(int i) {\n"
  "${cases}"
  "    return {};\n}\n}\n")
file(RENAME "${OUT}.tmp" "${OUT}")
