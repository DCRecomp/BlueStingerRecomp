// Registro de falhas do executavel (app/platform_win.cpp): cada modo derruba o processo de um jeito; o ctest confere o log.
#include "../../app/encerramento.h"
#include "../../app/platform.h"
#include "../../app/travamento.h"

#define WIN32_LEAN_AND_MEAN
#include <windows.h>

#include <atomic>
#include <cstdlib>
#include <cstring>
#include <fstream>
#include <iterator>
#include <stdexcept>
#include <string>
#include <thread>

namespace {
volatile int g_sink = 0;

void read_null() { g_sink = *reinterpret_cast<volatile int*>(uintptr_t(0x10)); }
void call_null() {
    void (*volatile f)() = nullptr;
    f();
}
#pragma warning(disable : 4717)  // recursao sem fim: de proposito
int overflow(int n) {
    volatile char pad[4096];
    pad[n & 4095] = char(n);
    return overflow(n + 1) + pad[0];
}
void WINAPI in_fiber(void*) { read_null(); }

int log_rotation(const std::filesystem::path& dir) {
    std::filesystem::remove_all(dir);
    std::filesystem::create_directories(dir);
    std::ofstream(dir / "jogo.log") << "falha antiga";
    SetStdHandle(STD_ERROR_HANDLE, nullptr);  // como no subsistema grafico: sem saida herdada
    bs::platform::redirect_output(dir / "jogo.log");
    std::fprintf(stderr, "nova");
    std::ifstream     a(dir / "jogo-anterior.log"), b(dir / "jogo.log");
    const std::string sa{std::istreambuf_iterator<char>(a), {}}, sb{std::istreambuf_iterator<char>(b), {}};
    return sa == "falha antiga" && sb == "nova" ? 0 : 1;
}

// a thread vigiada presa numa espera: o log tem as tres amostras com a pilha dela
int watched_thread() {
    std::atomic<bool> ready{false};
    HANDLE            go = CreateEventW(nullptr, TRUE, FALSE, nullptr);
    std::thread       t([&] {
        bs::platform::watch_this_thread();
        ready = true;
        WaitForSingleObject(go, INFINITE);
    });
    while (!ready) Sleep(1);
    Sleep(20);
    bs::platform::log_watched_thread();
    SetEvent(go);  // e a thread continua viva depois das amostras
    t.join();
    return 0;
}

// quando a janela considera o jogo travado: 60 voltas por segundo
int stall_rules() {
    using E = bs::StallDetector::Event;
    int  fails = 0;
    auto run = [&](const char* name, bs::StallDetector& d, double& t, double seconds, bool paused, uint64_t& vb, bool moving, int want) {
        int got = 0;
        for (int i = 0; i < int(seconds * 60); ++i, t += 1.0 / 60) {
            if (moving) ++vb;
            const E e = d.update(vb, paused, t);
            got += e == E::Stalled ? 1 : e == E::Recovered ? 100 : 0;
        }
        if (got != want) ++fails, std::printf("%s: %d, esperado %d\n", name, got, want);
    };
    bs::StallDetector d;
    double            t = 10;
    uint64_t          vb = 0;
    run("antes do primeiro VBlank", d, t, 20, false, vb, false, 0);
    run("jogando", d, t, 10, false, vb, true, 0);
    run("pausa longa", d, t, 60, true, vb, false, 0);
    run("logo depois da pausa", d, t, 4, false, vb, false, 0);
    run("travado (um registro so)", d, t, 30, false, vb, false, 1);
    run("menu aberto com o jogo travado", d, t, 10, true, vb, false, 0);
    run("volta a andar", d, t, 1, false, vb, true, 100);
    t += 3600;  // PC suspenso
    run("depois da suspensao", d, t, 4, false, vb, false, 0);
    run("jogando de novo", d, t, 1, false, vb, true, 0);
    // o relato: menu aberto e fechado depois de travar; cada trecho fora da pausa pode ser curto
    run("trava curta", d, t, 3, false, vb, false, 0);
    run("menu", d, t, 2, true, vb, false, 0);
    run("travado depois do menu", d, t, 6, false, vb, false, 1);
    run("anda", d, t, 1, false, vb, true, 100);
    run("terceiro", d, t, 6, false, vb, false, 1);
    run("anda", d, t, 1, false, vb, true, 100);
    run("limite de registros", d, t, 60, false, vb, false, 0);
    return fails;
}

// As etapas do encerramento chegam ao log na ordem, tambem a que o finish_process escreve depois dos atexit
int exit_stages() {
    bs::platform::exit_stage("antes do pedido");  // sem exit_begin: nada no log
    std::atexit([] { Sleep(60), std::fprintf(stderr, "atexit\n"); });
    bs::platform::exit_begin();
    Sleep(30);
    bs::platform::exit_stage("primeira");
    bs::platform::finish_process(0);
    return 1;
}

// O ctest da como reprovado qualquer processo que cai: quem cai e um filho, com a mesma saida, e este confere que ele caiu
int run_child(const char* mode) {
    char exe[MAX_PATH];
    GetModuleFileNameA(nullptr, exe, sizeof exe);
    std::string         cmd = std::string("\"") + exe + "\" " + mode + " filho";
    STARTUPINFOA        si{};
    PROCESS_INFORMATION pi{};
    si.cb = sizeof si;
    if (!CreateProcessA(nullptr, cmd.data(), nullptr, nullptr, TRUE, 0, nullptr, nullptr, &si, &pi)) return 3;
    WaitForSingleObject(pi.hProcess, INFINITE);
    DWORD rc = 0;
    GetExitCodeProcess(pi.hProcess, &rc);
    return rc ? 0 : 1;
}
} // namespace

int main(int argc, char** argv) {
    const std::string mode = argc > 1 ? argv[1] : "";
    if (mode == "rotacao") return argc > 2 ? log_rotation(argv[2]) : 2;
    if (mode == "regras") return stall_rules();
    SetErrorMode(SEM_FAILCRITICALERRORS | SEM_NOGPFAULTERRORBOX);  // sem a janela do Windows durante o teste
    std::setvbuf(stderr, nullptr, _IONBF, 0);
    bs::platform::log_runtime_failures();
    bs::platform::set_failure_vblank(1234);
    if (mode == "travado") return watched_thread();
    if (mode == "encerramento") return exit_stages();
    if (argc == 2) return run_child(argv[1]);
    if (mode == "leitura") std::thread(read_null).join();
    if (mode == "salto") call_null();
    if (mode == "pilha") g_sink = overflow(0);
    if (mode == "excecao") std::thread([] { throw std::runtime_error("teste de falha"); }).join();
    if (mode == "fibra") {
        ConvertThreadToFiber(nullptr);
        SwitchToFiber(CreateFiber(0, in_fiber, nullptr));
    }
    return 0;
}
