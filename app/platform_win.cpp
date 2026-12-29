#include "platform.h"

#define WIN32_LEAN_AND_MEAN
#include <windows.h>
#include <shellapi.h>
#include <shlobj.h>
#pragma comment(lib, "shell32.lib")  // SHGetKnownFolderPath (pasta dos saves)
#pragma comment(lib, "ole32.lib")    // CoTaskMemFree
// (o compilador portatil, Zig/MinGW, ignora o #pragma comment: as duas tambem vao no app/CMakeLists.txt)

#include "encerramento.h"

#include <process.h>  // _cexit
#include <share.h>  // _SH_DENYNO (o MSVC o inclui por outro cabecalho; o MinGW nao)

#include <atomic>
#include <csignal>
#include <cstdlib>
#include <cstring>
#include <exception>

namespace bs::platform {

namespace fs = std::filesystem;

std::string to_utf8(const std::wstring& w) {
    if (w.empty()) return {};
    const int n = WideCharToMultiByte(CP_UTF8, 0, w.data(), int(w.size()), nullptr, 0, nullptr, nullptr);
    std::string s(size_t(n), '\0');
    WideCharToMultiByte(CP_UTF8, 0, w.data(), int(w.size()), s.data(), n, nullptr, nullptr);
    return s;
}

std::wstring from_utf8(const std::string& s) {
    if (s.empty()) return {};
    const int    n = MultiByteToWideChar(CP_UTF8, 0, s.data(), int(s.size()), nullptr, 0);
    std::wstring w(size_t(n), L'\0');
    MultiByteToWideChar(CP_UTF8, 0, s.data(), int(s.size()), w.data(), n);
    return w;
}

// Argumentos em UTF-16 (o argv de main usa a pagina de codigo ANSI e perde caracteres).
std::vector<std::wstring> command_line() {
    int     argc  = 0;
    LPWSTR* wargv = CommandLineToArgvW(GetCommandLineW(), &argc);
    if (!wargv) return {};
    std::vector<std::wstring> args(wargv + 1, wargv + argc);
    LocalFree(wargv);
    return args;
}

// Caixa de mensagem nativa (antes do SDL ou se ele falhar), em UTF-16.
void message_box(const std::string& title, const std::string& text, BoxKind kind) {
    const UINT icon = kind == BoxKind::Error ? MB_ICONERROR : kind == BoxKind::Warning ? MB_ICONWARNING : MB_ICONINFORMATION;
    MessageBoxW(nullptr, from_utf8(text).c_str(), from_utf8(title).c_str(), icon | MB_OK);
}

fs::path exe_dir() {
    std::wstring buf(32768, L'\0');
    const DWORD  n = GetModuleFileNameW(nullptr, buf.data(), DWORD(buf.size()));
    buf.resize(n);
    return fs::path(buf).parent_path();
}

fs::path user_data_dir() {
    const wchar_t* local = _wgetenv(L"LOCALAPPDATA");
    return local ? fs::path(local) / L"BlueStingerRecomp" : exe_dir();
}

fs::path default_saves_dir() {
    PWSTR    docs = nullptr;
    fs::path root;
    if (SUCCEEDED(SHGetKnownFolderPath(FOLDERID_Documents, KF_FLAG_CREATE, nullptr, &docs)) && docs)
        root = fs::path(docs) / L"DC-Recomp" / L"Blue Stinger" / L"saves";
    CoTaskMemFree(docs);
    return root;
}

uint32_t process_id() { return uint32_t(GetCurrentProcessId()); }

std::string system_description() {
    std::string   s = "Windows";
    const HMODULE nt = GetModuleHandleW(L"ntdll.dll");
    // RtlGetVersion: a versao de verdade (GetVersionEx depende do manifesto)
    using VersionFn = LONG(WINAPI*)(OSVERSIONINFOW*);
    OSVERSIONINFOW v{};
    v.dwOSVersionInfoSize = sizeof v;
    if (const auto f = nt ? reinterpret_cast<VersionFn>(reinterpret_cast<void*>(GetProcAddress(nt, "RtlGetVersion"))) : nullptr; f && f(&v) == 0)
        s += " " + std::to_string(v.dwMajorVersion) + "." + std::to_string(v.dwMinorVersion) + "." + std::to_string(v.dwBuildNumber);
    if (nt && GetProcAddress(nt, "wine_get_version")) s += " (Wine/Proton)";
    wchar_t cpu[128] = L"";
    DWORD   bytes = sizeof cpu;
    if (RegGetValueW(HKEY_LOCAL_MACHINE, L"HARDWARE\\DESCRIPTION\\System\\CentralProcessor\\0", L"ProcessorNameString", RRF_RT_REG_SZ,
                     nullptr, cpu, &bytes) == ERROR_SUCCESS)
        s += ", " + to_utf8(cpu);
    while (s.back() == ' ') s.pop_back();  // o nome do processador vem preenchido com espacos
    return s;
}

std::optional<std::wstring> env(const wchar_t* name) {
    const wchar_t* v = _wgetenv(name);
    if (!v) return std::nullopt;
    return std::wstring(v);
}

std::FILE* open_for_write(const fs::path& p) { return _wfopen(p.c_str(), L"w"); }

// Sem console (subsistema grafico) e sem redirecionamento pelo processo pai: stdout e
// stderr vao para bluestinger.log.
bool redirect_output(const fs::path& log) {
    const HANDLE h = GetStdHandle(STD_ERROR_HANDLE);
    if (h && h != INVALID_HANDLE_VALUE) return false;  // saida redirecionada (testes, scripts)
    // o arquivo e zerado uma vez e as duas streams abrem em modo de acrescimo: cada escrita
    // vai para o fim do arquivo, entao stdout e stderr nao se sobrescrevem (no subsistema
    // grafico as streams comecam sem descritor; as duas precisam ser reabertas)
    // Compartilhado (_SH_DENYNO): as variantes _s (_wfreopen_s) abrem sem compartilhar, entao
    // a segunda abertura (stdout) falhava, deixava a stream invalida e o primeiro printf
    // abortava o processo por parametro invalido. Tambem permite ler o log com o jogo aberto.
    MoveFileExW(log.c_str(), (log.parent_path() / (log.stem().wstring() + L"-anterior.log")).c_str(), MOVEFILE_REPLACE_EXISTING);
    FILE* t = _wfsopen(log.c_str(), L"w", _SH_DENYNO);  // zera o arquivo
    if (!t) return false;
    std::fclose(t);
    // _wfreopen (sem _s) reassocia as proprias streams e abre compartilhado, como fopen
    const bool errOk = _wfreopen(log.c_str(), L"a", stderr) != nullptr;
    const bool outOk = _wfreopen(log.c_str(), L"a", stdout) != nullptr;
    if (errOk) std::setvbuf(stderr, nullptr, _IONBF, 0);
    if (outOk) std::setvbuf(stdout, nullptr, _IONBF, 0);
    return errOk;
}

static std::atomic<uint64_t> g_failureVblank{0};
void set_failure_vblank(uint64_t vblank) { g_failureVblank.store(vblank, std::memory_order_relaxed); }

// "modulo+deslocamento": so o nome do arquivo (o caminho teria o nome do usuario do Windows)
static void print_address(const char* label, DWORD64 pc) {
    HMODULE     mod = nullptr;
    char        path[MAX_PATH] = "";
    const char* name = "?";
    if (GetModuleHandleExW(GET_MODULE_HANDLE_EX_FLAG_FROM_ADDRESS | GET_MODULE_HANDLE_EX_FLAG_UNCHANGED_REFCOUNT,
                           reinterpret_cast<LPCWSTR>(pc), &mod) &&
        GetModuleFileNameA(mod, path, sizeof path - 1)) {
        const char* bar = std::strrchr(path, '\\');
        name            = bar ? bar + 1 : path;
    }
    std::fprintf(stderr, "%s%s+0x%llX\n", label, name, static_cast<unsigned long long>(pc - reinterpret_cast<DWORD64>(mod)));
}

constexpr int kFrames = 48;

// A pilha pelas tabelas de desenrolamento do x64 (sem dbghelp, sem simbolos e sem alocar)
static int walk_stack(CONTEXT c, DWORD64 (&out)[kFrames]) {
    int n = 0;
    while (n < kFrames && (c.Rip || n == 0)) {  // n == 0: um salto para o endereco zero ainda tem o retorno na pilha
        out[n++] = c.Rip;
        DWORD64 base = 0;
        if (PRUNTIME_FUNCTION f = RtlLookupFunctionEntry(c.Rip, &base, nullptr)) {
            void*   data  = nullptr;
            DWORD64 frame = 0;
            RtlVirtualUnwind(UNW_FLAG_NHANDLER, base, c.Rip, f, &c, &data, &frame, nullptr);
        } else {  // funcao folha, ou salto para um endereco invalido: o retorno esta no topo da pilha
            MEMORY_BASIC_INFORMATION m{};
            if (!VirtualQuery(reinterpret_cast<void*>(c.Rsp), &m, sizeof m) || m.State != MEM_COMMIT ||
                (m.Protect & (PAGE_NOACCESS | PAGE_GUARD)))
                break;
            c.Rip = *reinterpret_cast<DWORD64*>(c.Rsp), c.Rsp += 8;
        }
    }
    return n;
}

static void print_stack(const CONTEXT& c) {
    DWORD64   pc[kFrames];
    const int n = walk_stack(c, pc);
    for (int i = 0; i < n; ++i) print_address("  em ", pc[i]);
}

static std::atomic<bool> g_failing{false};  // uma falha por processo (outra thread, ou uma falha dentro do registro)

static void print_failure_context() {
    const auto* dos = reinterpret_cast<const IMAGE_DOS_HEADER*>(GetModuleHandleW(nullptr));
    const auto* nt  = reinterpret_cast<const IMAGE_NT_HEADERS*>(reinterpret_cast<const char*>(dos) + dos->e_lfanew);
    std::fprintf(stderr, "  ultimo VBlank apresentado %llu; thread %lu; executavel de 0x%lX bytes, data 0x%lX\n",
                 static_cast<unsigned long long>(g_failureVblank.load(std::memory_order_relaxed)), GetCurrentThreadId(),
                 nt->OptionalHeader.SizeOfImage, nt->FileHeader.TimeDateStamp);
}

static LONG WINAPI on_unhandled_exception(EXCEPTION_POINTERS* e) {
    if (g_failing.exchange(true)) return EXCEPTION_CONTINUE_SEARCH;
    const EXCEPTION_RECORD& r = *e->ExceptionRecord;
    std::fprintf(stderr, "ERRO FATAL: excecao 0x%08lX nao tratada\n", r.ExceptionCode);
    if (r.ExceptionCode == EXCEPTION_ACCESS_VIOLATION && r.NumberParameters >= 2)
        std::fprintf(stderr, "  %s do endereco 0x%llX\n",
                     r.ExceptionInformation[0] == 0 ? "leitura" : r.ExceptionInformation[0] == 1 ? "escrita" : "execucao",
                     static_cast<unsigned long long>(r.ExceptionInformation[1]));
    print_failure_context();
    print_stack(*e->ContextRecord);
    std::fflush(stderr);
    return EXCEPTION_CONTINUE_SEARCH;  // o Windows encerra o processo como antes
}

static void on_abort(int) {
    if (g_failing.exchange(true)) return;
    std::fprintf(stderr, "ERRO FATAL: abort()\n");
    if (const auto ex = std::current_exception()) {  // std::terminate por excecao C++ numa thread
        try {
            std::rethrow_exception(ex);
        } catch (const std::exception& x) {
            std::fprintf(stderr, "  excecao C++: %s\n", x.what());
        } catch (...) {
            std::fprintf(stderr, "  excecao C++ de outro tipo\n");
        }
    }
    print_failure_context();
    CONTEXT c{};
    RtlCaptureContext(&c);
    print_stack(c);
    std::fflush(stderr);
}

// O tratador de um estouro de pilha roda na propria pilha estourada: sem a reserva, o processo morre calado
static void reserve_failure_stack() {
    ULONG bytes = 64 * 1024;
    SetThreadStackGuarantee(&bytes);
}

static std::atomic<HANDLE> g_watched[2];

void watch_this_thread(Watched who) {
    reserve_failure_stack();
    HANDLE h = nullptr;
    if (!DuplicateHandle(GetCurrentProcess(), GetCurrentThread(), GetCurrentProcess(), &h,
                         THREAD_SUSPEND_RESUME | THREAD_GET_CONTEXT, FALSE, 0))
        return;
    if (HANDLE old = g_watched[int(who)].exchange(h)) CloseHandle(old);  // o jogo reiniciou pelo menu: a thread anterior ja acabou
}

static std::string format_address(const char* prefix, DWORD64 addr) {
    char    b[512];
    HMODULE mod = nullptr;
    if (GetModuleHandleExW(GET_MODULE_HANDLE_EX_FLAG_FROM_ADDRESS | GET_MODULE_HANDLE_EX_FLAG_UNCHANGED_REFCOUNT,
                           reinterpret_cast<LPCWSTR>(addr), &mod) &&
        mod) {
        wchar_t path[MAX_PATH] = {};
        GetModuleFileNameW(mod, path, MAX_PATH);
        const wchar_t* name = wcsrchr(path, L'\\');
        std::snprintf(b, sizeof b, "%s%s+0x%llX\n", prefix, to_utf8(name ? name + 1 : path).c_str(),
                      static_cast<unsigned long long>(addr - reinterpret_cast<DWORD64>(mod)));
    } else {
        std::snprintf(b, sizeof b, "%s0x%llX\n", prefix, static_cast<unsigned long long>(addr));
    }
    return b;
}

std::string dump_watched_thread(Watched who) {
    const HANDLE h = g_watched[int(who)].load();
    if (!h) return {};
    std::string out;
    for (int sample = 0; sample < 3; ++sample) {
        if (sample) Sleep(50);
        CONTEXT c{};
        c.ContextFlags = CONTEXT_FULL;
        DWORD64 pc[kFrames];
        int     n = 0;
        if (SuspendThread(h) == DWORD(-1)) break;
        if (GetThreadContext(h, &c)) n = walk_stack(c, pc);
        ResumeThread(h);
        char head[96];
        std::snprintf(head, sizeof head, "  thread %s, amostra %d\n", who == Watched::Game ? "do jogo" : "da janela", sample + 1);
        out += head;
        for (int i = 0; i < n && i < (sample ? 8 : kFrames); ++i) out += format_address("  em ", pc[i]);
    }
    return out;
}

void log_watched_thread(Watched who) {
    const HANDLE h = g_watched[int(who)].load();
    if (!h) return;
    for (int sample = 0; sample < 3; ++sample) {
        if (sample) Sleep(50);
        CONTEXT c{};
        c.ContextFlags = CONTEXT_FULL;
        DWORD64 pc[kFrames];
        int     n = 0;
        // com a thread parada nada aloca nem escreve: ela pode estar com a trava do heap ou do stderr
        if (SuspendThread(h) == DWORD(-1)) return;
        if (GetThreadContext(h, &c)) n = walk_stack(c, pc);
        ResumeThread(h);
        std::fprintf(stderr, "  thread %s, amostra %d\n", who == Watched::Game ? "do jogo" : "da janela", sample + 1);
        for (int i = 0; i < n && i < (sample ? 8 : kFrames); ++i) print_address("  em ", pc[i]);
    }
}

void finish_process(int code) {
    // ExitProcess mata as outras threads e so depois avisa as DLLs. Se uma thread do sistema morreu no meio de um InitOnce do
    // combase, o destrutor ProcessToken dele espera esse InitOnce para sempre. _cexit faz a parte deste programa e volta.
    _cexit();
    exit_stage("destrutores e dispositivo de video");
    exit_stage("fim do programa; o resto e do Windows e do driver");
    std::fflush(nullptr);  // tambem o que os destrutores estaticos escreveram
    TerminateProcess(GetCurrentProcess(), UINT(code));
}

void log_runtime_failures() {
    reserve_failure_stack();
    SetUnhandledExceptionFilter(&on_unhandled_exception);
    std::signal(SIGABRT, &on_abort);
    _set_invalid_parameter_handler([](const wchar_t* expr, const wchar_t* func, const wchar_t* file, unsigned line, uintptr_t) {
        std::fprintf(stderr, "ERRO FATAL: parametro invalido no CRT: %s em %s (%s:%u)\n", to_utf8(expr ? expr : L"?").c_str(),
                     to_utf8(func ? func : L"?").c_str(), to_utf8(file ? file : L"?").c_str(), line);
        std::fflush(stderr);
        std::abort();
    });
}

} // namespace bs::platform
