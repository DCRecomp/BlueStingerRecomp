// bs-builder: o fluxo completo do Builder pela linha de comando (automacao e testes).
//   bs-builder --disc <imagem.cdi> --out <pasta> [--kit <pasta>] [--sdl3 <pasta>]
//              [--vcvars <vcvars64.bat> | --vswhere <vswhere.exe>] [--clean] [--verify-vblanks N] [--sem-filmes]
//              [--name <subpasta>]   (padrao BlueStinger; o jogo instalado nao precisa do CDI)
//              [--projeto <pasta>]   exporta tambem o projeto C++ editavel (project_export.h)
//              [--progresso-launcher]  o progresso como "progress <0..1> <passo>" (passo prepare do RecompLauncher)
//   bs-builder --de-projeto <pasta> --out <pasta> [--disc <cdi>]   compila um projeto editado
//   bs-builder --disc <cdi> --out <recursos> --projeto <pasta> --somente-exportar
//              so exporta (sem compilador, compilacao nem instalacao); [--tipo Release|Debug] no build
//   Linux (N9-L L5): [--compilador <pasta>] (padrao <Builder>/toolchain) ou --compilador-sistema (clang, cmake e ninja
//   do sistema, fora do compilador portatil da D-L2); o projeto C++ editavel so existe no Windows nesta versao.
// Codigo de saida: 0 = BlueStinger.exe instalado e verificado; 1 = falha; 2 = uso;
// 3 = cancelado (Ctrl+C; no Linux tambem SIGTERM e SIGHUP).
#include "builder_core.h"
#include "builder_platform.h"
#include "child_process.h"

#include <algorithm>
#include <atomic>
#include <cstdio>
#include <string>
#include <vector>

namespace fs = std::filesystem;
using namespace bs::builder;

namespace {

std::atomic<bool> g_cancel{false};

void out(const std::string& s) {  // UTF-8 no console e em pipes
    std::fwrite(s.data(), 1, s.size(), stdout);
    std::fflush(stdout);
}

bool parseEdition(const std::wstring& v, Request& req) {
    bs::native::edition::Edition e{};
    if (!bs::native::edition::parse_edition(narrow(v), &e)) return false;
    req.edition = e;
    return true;
}

} // namespace

int main(int argc, char** argv) {
    const std::vector<std::wstring> args = plat::cli_args(argc, argv);
    auto P = [](const std::wstring& w) { return plat::to_path(w); };  // caminho do usuario sem passar pela localidade

    Request req;
    req.kitDir = plat::exe_dir() / L"kit";
    bool launcherProgress = false;  // --progresso-launcher: o passo "prepare" do RecompLauncher ("progress <0..1> <texto>")
    for (size_t i = 1; i < args.size(); ++i) {
        const std::wstring& a    = args[i];
        const bool          more = i + 1 < args.size();
        if (a == L"--disc" && more) req.disc = P(args[++i]);
        else if (a == L"--out" && more) req.outDir = P(args[++i]);
        else if (a == L"--kit" && more) req.kitDir = P(args[++i]);
        else if (a == L"--sdl3" && more) req.sdl3Dir = P(args[++i]);
        else if (a == L"--vcvars" && more) req.vcvars = P(args[++i]);
        else if (a == L"--vswhere" && more) req.vswhere = P(args[++i]);
        else if (a == L"--verify-vblanks" && more) req.verifyVblanks = unsigned(std::stoul(args[++i]));
        else if (a == L"--name" && more) req.installName = args[++i];
        else if (a == L"--version-label" && more) req.versionLabel = narrow(args[++i]);
        else if (a == L"--projeto" && more) req.exportProject = P(args[++i]);
        else if (a == L"--de-projeto" && more) req.fromProject = P(args[++i]);
        else if (a == L"--clean") req.clean = true;
        else if (a == L"--sem-filmes") req.movies = false;
        // 2026-11-24: os saves na pasta da instalacao (saves\ ao lado do jogo), como o modo portatil do instalador; o RecompLauncher
        // usa para o backup e os saves na nuvem (recomplauncher.json: saves)
        else if (a == L"--saves-portatil") req.portableSaves = true;
        else if (a == L"--saves-documentos") req.portableSaves = false;
        else if (a == L"--edicao" && more && parseEdition(args[i + 1], req)) ++i;
        else if (a == L"--somente-exportar") req.exportOnly = true;
        else if (a == L"--progresso-launcher") launcherProgress = true;
        else if (a == L"--filmes-widescreen") req.widescreenMovies = true;  // v0.9.7-2: baixa o mod (so a Remastered)
        else if (a == L"--directors-cut" && more && (args[i + 1] == L"en" || args[i + 1] == L"fr"))  // directors_cut.h (fr: recusado no Builder)
            req.directorsCut = args[++i] == L"en" ? dc::Language::En : dc::Language::Fr;
        else if (a == L"--disco-ocidental" && more) req.westernDisc = P(args[++i]);
        else if (a == L"--confirmar-download") req.directorsCutConfirmed = true;
        else if (a == L"--tipo" && more) req.buildType = narrow(args[++i]);
#ifdef _WIN32
        else if (a == L"--compilador-portatil") req.portableCompiler = true;  // v0.9.7-5: baixa o Zig, o CMake e o Ninja (a opcao e a confirmacao)
#endif
        else if (plat::cli_toolchain_options() && a == L"--compilador" && more) req.toolchainDir = P(args[++i]);  // so Linux
        else if (plat::cli_toolchain_options() && a == L"--compilador-sistema") req.systemToolchain = true;
        else {
            std::fprintf(stderr,
                         "uso: bs-builder --disc <imagem.cdi> --out <pasta> [--kit <pasta>] [--sdl3 <pasta>]\n"
                         "                [--vcvars <vcvars64.bat> | --vswhere <vswhere.exe>] [--clean] [--name <subpasta>]\n"
                         "                [--edicao original|remastered] [--filmes-widescreen]\n"
                         "                [--progresso-launcher]  (o progresso para o RecompLauncher)\n"
                         "                [--saves-portatil | --saves-documentos]  (onde ficam os saves)\n"
                         "                [--directors-cut en|fr --disco-ocidental <imagem> --confirmar-download]\n"
                         "                (disco japones v1.006 em --disc; baixa o patcher de terceiros, GPL-3.0)\n"
#ifdef _WIN32
                         "                [--compilador-portatil]  (sem o Visual Studio: baixa o Zig, o CMake e o Ninja oficiais;\n"
                         "                                         no Wine/Proton, o llvm-mingw no lugar do Zig e sem precisar pedir)\n"
#endif
                         "                [--projeto <pasta>]      exporta o projeto C++ editavel\n"
                         "  bs-builder --de-projeto <pasta> --out <pasta> [--disc <cdi>]   compila o projeto (mods)\n"
                         "                [--verify-vblanks N] [--sem-filmes] [--tipo Release|Debug]\n"
                         "  bs-builder --disc <cdi> --out <recursos> --projeto <pasta> --somente-exportar   so exporta\n"
                         "                (valida, prepara os dados em <recursos>, gera o C++ e exporta; sem compilador)\n%s",
                         plat::cli_usage_extra());
            return 2;
        }
    }
    if ((req.disc.empty() && req.fromProject.empty()) || req.outDir.empty()) {
        std::fprintf(stderr, "uso: bs-builder --disc <imagem.cdi> --out <pasta> (veja --help)\n");
        return 2;
    }
#ifdef _WIN32
    // no Wine/Proton nao ha Visual Studio, e o RecompLauncher so passa --compilador-portatil no Windows (a opcao tem "os")
    if (!req.portableCompiler && req.vcvars.empty() && req.vswhere.empty() && !plat::wine_version().empty()) req.portableCompiler = true;
#endif
    plat::cli_on_interrupt(&g_cancel);

    Callbacks cb;
    cb.cancel   = &g_cancel;
    int lastPct = -1;
    Step lastStep = Step::Done;
    double launcherShown = -1;  // --progresso-launcher: o numero so avanca (as subfases de um passo recomecam a fracao)
    cb.progress = [&](Step s, double f, const std::string&) {
        if (launcherProgress) {  // SDK do RecompLauncher: "progress 0.40 <passo>" por avanco, sem janela
            const double v = std::clamp(f, 0.0, 1.0);
            if (v < launcherShown + 0.01 && s == lastStep) return;
            launcherShown = (std::max)(launcherShown, v);
            lastStep      = s;
            char f2[16];
            std::snprintf(f2, sizeof f2, "%.2f", launcherShown);
            out(std::string("progress ") + f2 + " " + step_name(s) + "\n");
            return;
        }
        const int pct = int(f * 100);
        if (pct != lastPct || s != lastStep) {
            out("[progresso] " + std::to_string(pct) + "% " + step_name(s) + "\n");
            lastPct = pct, lastStep = s;
        }
    };
    const bool verbose = plat::env_present(L"BS_BUILDER_VERBOSE");
    cb.log = [&](const std::string& l) {
        if (verbose || l.rfind("== ", 0) == 0 || l.rfind("ERRO", 0) == 0 || l.rfind("OK:", 0) == 0) out(l + "\n");
    };
    const Result r = build(req, cb);
    if (r.ok && req.exportOnly) {
        out("exportado: " + path_text(r.projectDir) + "\n");
        return 0;
    }
    if (r.ok) {
        out("instalado: " + path_text(r.exe) + "\n");
        if (r.widescreenDownloaded >= 0)
            out("filmes widescreen: " + std::to_string(r.widescreenDownloaded) + " baixados, " + std::to_string(r.widescreenPresent) +
                " ja presentes\n");
        if (!r.warning.empty()) out("aviso: " + r.warning + "\n");
        return 0;
    }
    out(std::string("falhou em \"") + step_name(r.failedStep) + "\": " + r.error + "\n");
    out("log completo: " + path_text(r.logFile) + "\n");
    return r.cancelled ? 3 : 1;
}
