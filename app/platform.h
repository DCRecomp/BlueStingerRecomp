#pragma once
// N9-L: o que o executavel pede ao sistema (argumentos, pastas, mensagens, log). Windows: platform_win.cpp. Linux: platform_posix.cpp.
// Os argumentos e nomes continuam em wstring nos dois sistemas: o codigo que os interpreta e um so.
#include <cstdint>
#include <cstdio>
#include <filesystem>
#include <optional>
#include <string>
#include <vector>

namespace bs::platform {

std::vector<std::wstring> command_line();  // sem o nome do programa
std::string               to_utf8(const std::wstring& w);
std::wstring              from_utf8(const std::string& s);

enum class BoxKind : uint8_t { Error, Warning, Info };
void message_box(const std::string& title, const std::string& text, BoxKind kind);  // nativa: funciona antes do SDL

std::filesystem::path exe_dir();
std::filesystem::path user_data_dir();    // arquivos do usuario quando a pasta do executavel nao aceita escrita
std::filesystem::path default_saves_dir();  // vazio: a pasta padrao nao existe nesta maquina
uint32_t              process_id();
std::string           system_description();  // sistema e processador, para o relatorio do F5

std::optional<std::wstring> env(const wchar_t* name);
std::FILE*                  open_for_write(const std::filesystem::path& p);

// stdout e stderr vao para `log`, a nao ser que quem abriu o jogo ja os tenha redirecionado. O log da execucao anterior vira
// `<nome>-anterior.log`: reabrir o jogo depois de uma falha nao apaga o registro dela.
// Verdadeiro se `log` passou a receber a saida.
bool redirect_output(const std::filesystem::path& log);
// Falhas que encerram o processo sem mensagem passam pelo log: parametro invalido do CRT, abort() e, no Windows, excecao nao
// tratada em qualquer thread (codigo, modulo+deslocamento e pilha).
void log_runtime_failures();
// O ultimo VBlank apresentado, para o registro de uma falha.
void set_failure_vblank(uint64_t vblank);
// Travamento (app/travamento.h): a thread do jogo se registra no comeco; outra thread grava no log onde ela esta, em tres
// amostras (o mesmo lugar nas tres: uma espera; lugares diferentes: um laco). Sem efeito fora do Windows.
// A da janela se registra a parte: ela tambem pode ficar presa (apresentacao, driver de video).
enum class Watched : uint8_t { Game, Window };
void watch_this_thread(Watched who = Watched::Game);
void log_watched_thread(Watched who = Watched::Game);
std::string dump_watched_thread(Watched who = Watched::Game);  // mesma pilha, em texto (para travamento-*/pilha.txt)
// Encerra o processo com `code`, so no fim do main. Os atexit e os destrutores estaticos rodam e a saida e esvaziada, como no
// retorno do main. No Windows, o desligamento das DLLs do sistema fica de fora: ele trava para sempre em cerca de 1 a cada
// 1000 encerramentos (STATUS.md, 2026-12-24). Fora do Windows, volta sem fazer nada.
void finish_process(int code);

} // namespace bs::platform
