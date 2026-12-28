# Noto Sans JP e SC, só os caracteres usados (terceiros, SIL OFL 1.1)

Japonês e chinês simplificado do menu (Remastered e Linux) e das legendas do Linux, embutidos no executável junto da Noto Sans.
São versões alteradas: peso fixo (400 e 600), sem hinting nem tabelas de layout e só com os caracteres de `app/ui_text.cpp`,
`app/settings_menu.cpp` e dos pacotes `legendas-ja` e `legendas-zh-cn`. Por isso têm nome próprio ("BS Menu JP" e "BS Menu SC").

*Japanese and Simplified Chinese for the menu (Remastered and Linux) and the Linux subtitles, embedded next to Noto Sans. These
are modified versions: fixed weights (400 and 600), no hinting or layout tables, and only the characters used by the menu texts
and the project's own subtitle packs. That is why they carry their own name ("BS Menu JP" and "BS Menu SC").*

- Origem / *Source*: https://github.com/google/fonts, `ofl/notosansjp` e `ofl/notosanssc` (`NotoSansJP[wght].ttf`, `NotoSansSC[wght].ttf`)
- SHA-256 das originais / *of the originals*:
  - `NotoSansJP[wght].ttf`: `c2f3b4d463500a2ddcd3849cded1fceeb9fd6d1c32e6cbecd568453ba50fc68f`
  - `NotoSansSC[wght].ttf`: `a3041811a78c361b1de50f953c805e0244951c21c5bd412f7232ef0d899af0da`
- Licença / *License*: SIL Open Font License 1.1 (`OFL.txt`), nome reservado "Source", não usado aqui / *reserved name "Source", not used here*
- Para refazer / *To rebuild*: `python -P tools/dev/fontes_cjk.py <NotoSansJP[wght].ttf> <NotoSansSC[wght].ttf> <pasta dos pacotes>`

Uma legenda de mod com um ideograma fora dessa lista aparece no Linux com o quadrado de caractere ausente; no Windows as legendas
usam as fontes do sistema.

*A mod subtitle with an ideograph outside this list shows the missing-character box on Linux; on Windows subtitles use the system
fonts.*
