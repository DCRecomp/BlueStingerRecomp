#pragma once
// O idioma da interface (menu interno e telas da Remastered). Os textos ficam no codigo em portugues e ingles, no lugar de
// uso; os outros idiomas vem da tabela de ui_text.cpp, pela frase em ingles. Frase sem traducao aparece em ingles.
// The interface language: Portuguese and English live where they are used, the others come from the table in ui_text.cpp.
#include <string>
#include <string_view>
#include <vector>

namespace bs {

enum class UiLang { Pt, En, Es, Fr, Ru, Ja, Zh };
inline constexpr UiLang kUiLangs[] = {UiLang::Pt, UiLang::En, UiLang::Es, UiLang::Fr, UiLang::Ru, UiLang::Ja, UiLang::Zh};

UiLang      ui_lang(std::string_view bcp47);  // pelo idioma principal ("es-MX" = es); desconhecido = ingles
const char* ui_lang_code(UiLang l);           // "pt-BR", "en-US", "es-ES"... (o pacote de legendas e o locale da fonte)
const char* ui_text(UiLang l, const char* pt, const char* en);
// Os textos que saem em portugues e ingles juntos (a janela e as mensagens do F5): nos outros idiomas, so a traducao
std::string              ui_both(UiLang l, const char* pt, const char* en, const char* between);
std::vector<std::string> ui_keys();     // as frases em ingles da tabela (testes)
std::vector<std::string> ui_missing();  // as frases pedidas e que nao estao na tabela (testes)
// "{0}" e "{1}" do modelo trocados pelos valores (a ordem das palavras muda de idioma para idioma)
std::string ui_fill(std::string_view model, std::string_view a, std::string_view b = {});

} // namespace bs
