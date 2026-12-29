#include "toolchain.h"

#include "builder_platform.h"
#include "compilador_portatil.h"

#define WIN32_LEAN_AND_MEAN
#define NOMINMAX
#include <windows.h>

#include <fstream>
#include <sstream>
#include <stdexcept>

namespace fs = std::filesystem;

namespace bs::builder {

const char* const kToolchainHelp =
    "O Builder compila o jogo com o compilador C++ da Microsoft, que nao vem junto.\n"
    "Instale o \"Build Tools para Visual Studio\" (gratuito) em\n"
    "https://visualstudio.microsoft.com/downloads/ (Ferramentas para Visual Studio)\n"
    "e marque a carga de trabalho \"Desenvolvimento para desktop com C++\"\n"
    "(inclui o MSVC x64, o SDK do Windows e as ferramentas CMake do C++).\n"
    "Um Visual Studio 2022 ou mais novo com essa carga de trabalho tambem serve.\n"
    "Ou use o compilador portatil (Zig, CMake e Ninja oficiais, ~125 MB, nada instalado no sistema): no instalador, marque\n"
    "\"Baixar o compilador portatil\" na tela da pasta; no bs-builder, --compilador-portatil.";

namespace {

std::wstring envGet(const Env& env, const wchar_t* name) {
    for (const auto& [k, v] : env)
        if (CompareStringOrdinal(k.c_str(), int(k.size()), name, -1, TRUE) == CSTR_EQUAL) return v;
    return {};
}

fs::path findOnPath(const Env& env, const wchar_t* exe) {
    const std::wstring path = envGet(env, L"PATH");
    size_t             a    = 0;
    while (a <= path.size()) {
        size_t b = path.find(L';', a);
        if (b == std::wstring::npos) b = path.size();
        if (b > a) {
            const fs::path p = fs::path(path.substr(a, b - a)) / exe;
            std::error_code ec;
            if (fs::is_regular_file(p, ec)) return p;
        }
        a = b + 1;
    }
    return {};
}

std::string trim(std::string s) {
    while (!s.empty() && (s.back() == '\\' || s.back() == ' ')) s.pop_back();
    return s;
}

// v0.9.7-5: o compilador portatil (compilador_portatil.h), montado pelo Builder: o mesmo formato do toolchain/ do Linux.
// Cada peca roda uma vez (--version): arquivo corrompido ou bloqueado aparece aqui, com o nome, e nao no meio da compilacao.
Toolchain portable_toolchain(const fs::path& dir, const std::function<void(const std::string&)>& say) {
    Toolchain   tc;
    std::string motivo;
    const portatil::Conjunto& cj = portatil::conjunto();  // Zig no Windows; llvm-mingw no Wine/Proton
    if (!portatil::pronta(dir, &motivo, cj.arvore))
        throw std::runtime_error("compilador portatil incompleto em " + path_text(dir) + " (" + motivo +
                                 "): o Builder o monta de novo na proxima instalacao com o compilador portatil.");
    tc.env = current_env();
    // nada do ambiente de um Visual Studio aberto: o Zig usa so o que traz
    for (const wchar_t* v : {L"INCLUDE", L"LIB", L"LIBPATH", L"CL", L"_CL_"}) tc.env.erase(v);
    tc.installRoot = dir;
    tc.cmake       = dir / L"cmake" / L"bin" / L"cmake.exe";
    tc.ninja       = dir / L"bin" / L"ninja.exe";
    auto primeira  = [&](const std::vector<std::wstring>& argv) {
        std::string first;
        const auto  r = run_process_argv(argv, {}, tc.env, [&](const std::string& l) {
            if (first.empty() && !l.empty()) first = l;
        }, nullptr, 60000);
        return r.started && r.exitCode == 0 ? first : std::string();
    };
    const std::string cm = primeira({tc.cmake.native(), L"--version"}), nj = primeira({tc.ninja.native(), L"--version"});
    const std::string zg = cj.proton ? primeira({(dir / L"llvm" / L"bin" / L"x86_64-w64-mingw32-clang++.exe").native(), L"--version"})
                                     : primeira({(dir / L"zig" / L"zig.exe").native(), L"version"});
    const std::string nome = cj.proton ? "llvm-mingw 20240619: " + zg : "Zig " + zg;
    if (cm.empty() || nj.empty() || zg.empty())
        throw std::runtime_error("o compilador portatil nao executa (" + std::string(cm.empty() ? "CMake" : nj.empty() ? "Ninja" : cj.proton ? "llvm-mingw" : "Zig") +
                                 "): um antivirus pode estar bloqueando " + path_text(dir));
    std::ifstream      in(dir / L"VERSAO.txt", std::ios::binary);
    std::ostringstream versao;
    versao << in.rdbuf();
    tc.cmakeArgs   = {L"-DCMAKE_TOOLCHAIN_FILE=" + plat::cmake_path(dir / L"bs-toolchain.cmake")};
    tc.licenses    = {{dir / L"licencas" / L"mingw-w64-COPYING.txt", L"mingw-w64-COPYING.txt"},
                      {dir / L"licencas" / L"libcxx-LICENSE.txt", L"libcxx-LICENSE.txt"}};
    if (cj.proton)
        for (const wchar_t* l : {L"mingw-w64-COPYING.MinGW-w64.txt", L"mingw-w64-COPYING.runtime.txt", L"mingw-w64-COPYING.winpthreads.txt"})
            tc.licenses.push_back({dir / L"licencas" / l, l});
    tc.stamp       = path_text(dir) + "\n" + versao.str();
    tc.description = "Compilador: portatil do Builder (" + nome + ")\n" + versao.str() + "CMake: " + cm + "\nNinja: " + nj + "\n";
    say("compilador portatil: " + path_text(dir) + " (" + nome + ")");
    say("cmake: " + cm + "; ninja " + nj);
    return tc;  // sem runtime do MSVC: o jogo do Zig so usa DLLs do Windows (UCRT)
}
} // namespace

Toolchain find_toolchain(const ToolchainOptions& opt, const std::function<void(const std::string&)>& log) {
    Toolchain tc;
    auto      say = [&](const std::string& s) {
        if (log) log(s);
    };
    if (!opt.toolchainDir.empty()) return portable_toolchain(opt.toolchainDir, say);
    std::error_code ec;
    if (!opt.vcvars.empty()) {
        tc.vcvars = opt.vcvars;
        if (!fs::is_regular_file(tc.vcvars, ec))
            throw std::runtime_error("vcvars64.bat nao encontrado: " + path_text(tc.vcvars));
        tc.installRoot = tc.vcvars.parent_path().parent_path().parent_path().parent_path();
    } else {
        fs::path vswhere = opt.vswhere;
        if (vswhere.empty()) {
            const std::wstring pf = envGet(current_env(), L"ProgramFiles(x86)");
            vswhere = fs::path(pf.empty() ? L"C:\\Program Files (x86)" : pf) / L"Microsoft Visual Studio" /
                      L"Installer" / L"vswhere.exe";
        }
        if (!fs::is_regular_file(vswhere, ec))
            throw std::runtime_error(std::string("Visual Studio / Build Tools nao encontrado (sem ") +
                                     path_text(vswhere) + ").\n\n" + kToolchainHelp);
        std::string        found;
        const std::wstring cmd = quote_arg(vswhere.native()) +
                                 L" -latest -products * -prerelease -requires "
                                 L"Microsoft.VisualStudio.Component.VC.Tools.x86.x64 -property installationPath -utf8";
        const auto r = run_process(cmd, {}, {}, [&](const std::string& l) {
            if (found.empty() && !l.empty()) found = l;
        });
        if (!r.started || r.exitCode != 0 || found.empty())
            throw std::runtime_error("nenhuma instalacao do Visual Studio com o compilador C++ x64 foi encontrada.\n\n" +
                                     std::string(kToolchainHelp));
        tc.installRoot = fs::path(widen(trim(found)));
        tc.vcvars      = tc.installRoot / L"VC" / L"Auxiliary" / L"Build" / L"vcvars64.bat";
        if (!fs::is_regular_file(tc.vcvars, ec))
            throw std::runtime_error("instalacao incompleta: falta " + path_text(tc.vcvars) + "\n\n" + kToolchainHelp);
    }
    say("compilador: " + path_text(tc.installRoot));

    // ambiente do vcvars: "set" do cmd em UTF-16 (/u). O caminho vai por variavel de
    // ambiente: escrito na linha de comando, o cmd expandiria % e interpretaria & ^ (revisao
    // Codex 2026-10-14); o conteudo de uma variavel expandida entre aspas nao e reinterpretado.
    // Sem "call": ele faz uma segunda expansao de % (testado). Fora de um .bat, o cmd volta
    // da execucao do .bat e segue para o "&& set".
    Env vcEnv              = current_env();
    vcEnv[L"BS_VCVARS_PATH"] = tc.vcvars.native();
    const std::wstring cmd = L"cmd.exe /d /u /s /c \"\"%BS_VCVARS_PATH%\" >nul 2>nul && set\"";
    std::vector<std::string> out;
    const auto r = run_process(cmd, {}, vcEnv, [&](const std::string& l) { out.push_back(l); }, nullptr, true, 120000);
    if (!r.started || r.exitCode != 0) throw std::runtime_error("vcvars64.bat falhou (codigo " + std::to_string(r.exitCode) + ")");
    for (const auto& l : out) {
        const size_t eq = l.find('=', 1);
        if (eq != std::string::npos) tc.env[widen(l.substr(0, eq))] = widen(l.substr(eq + 1));
    }
    tc.env.erase(L"BS_VCVARS_PATH");
    const std::wstring tools = envGet(tc.env, L"VCToolsInstallDir");
    const std::wstring sdk   = envGet(tc.env, L"WindowsSdkDir");
    const std::wstring redist = envGet(tc.env, L"VCToolsRedistDir");
    if (tools.empty()) throw std::runtime_error("o vcvars64.bat nao configurou o compilador C++ x64.\n\n" + std::string(kToolchainHelp));
    if (sdk.empty()) throw std::runtime_error("SDK do Windows nao encontrado na instalacao.\n\n" + std::string(kToolchainHelp));
    tc.msvcVersion = trim(narrow(envGet(tc.env, L"VCToolsVersion")));
    tc.sdkVersion  = trim(narrow(envGet(tc.env, L"WindowsSDKVersion")));
    if (findOnPath(tc.env, L"cl.exe").empty()) throw std::runtime_error("cl.exe nao esta no PATH do vcvars");

    // CMake e Ninja: os que vem com o Visual Studio; senao, os do PATH
    const fs::path cmakeExt = tc.installRoot / L"Common7" / L"IDE" / L"CommonExtensions" / L"Microsoft" / L"CMake";
    tc.cmake = cmakeExt / L"CMake" / L"bin" / L"cmake.exe";
    tc.ninja = cmakeExt / L"Ninja" / L"ninja.exe";
    if (!fs::is_regular_file(tc.cmake, ec)) tc.cmake = findOnPath(tc.env, L"cmake.exe");
    if (!fs::is_regular_file(tc.ninja, ec)) tc.ninja = findOnPath(tc.env, L"ninja.exe");
    if (tc.cmake.empty() || tc.ninja.empty())
        throw std::runtime_error("CMake ou Ninja nao encontrado (componente \"Ferramentas CMake do C++\").\n\n" +
                                 std::string(kToolchainHelp));

    // runtime do MSVC (instalacao local ao lado do jogo)
    if (!redist.empty()) {
        for (const auto& e : fs::directory_iterator(fs::path(redist) / L"x64", ec)) {
            const std::wstring n = e.path().filename().native();
            if (e.is_directory() && n.rfind(L"Microsoft.VC", 0) == 0 && n.size() > 4 && n.substr(n.size() - 4) == L".CRT") {
                tc.crtDir = e.path();
                break;
            }
        }
    }
    if (tc.crtDir.empty()) throw std::runtime_error("runtime redistribuivel do MSVC (Microsoft.VC*.CRT) nao encontrado");
    say("MSVC " + tc.msvcVersion + ", SDK do Windows " + tc.sdkVersion);
    // N9-L (L5): o que o fluxo comum usa, com os mesmos valores de antes (argumentos, marca do build e VERSAO.txt)
    tc.cmakeArgs   = {L"-DCMAKE_C_COMPILER=cl", L"-DCMAKE_CXX_COMPILER=cl"};
    tc.stamp       = path_text(tc.installRoot) + "\n" + tc.msvcVersion;
    tc.description = "Compilador: MSVC " + tc.msvcVersion + ", SDK do Windows " + tc.sdkVersion + "\nRuntime do MSVC: " +
                     path_text(tc.crtDir.filename()) + "\n";
    say("cmake: " + path_text(tc.cmake));
    say("ninja: " + path_text(tc.ninja));
    return tc;
}

} // namespace bs::builder
