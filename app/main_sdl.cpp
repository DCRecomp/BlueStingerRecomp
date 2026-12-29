// bluestinger: executavel nativo. Janela, apresentacao e eventos pelo SDL3 (so neste
// arquivo); o jogo roda no GameHost (outra thread). Os dados do jogo vem da pasta data/
// ao lado do executavel, preparada pelo Builder a partir do CDI do usuario: o jogo NAO le
// o CDI (nem precisa dele depois da conversao).
//
//   bluestinger [--data <pasta>] [--flash <arquivo>] [--map <arquivo>] [--scale N] [--capture <dir>]
//   bluestinger [--data <pasta>] --headless <vblanks> [--dump <arquivo.bmp>]   (sem janela)
//   bluestinger [--data <pasta>] --verify-data   (confere o SHA-256 de todos os arquivos)
//   bluestinger --version
// Caminhos em UTF-16/UTF-8 (nomes com acentos ou outros alfabetos funcionam). Subsistema
// grafico: sem console, o log vai para bluestinger.log ao lado do executavel (ou em
// %LOCALAPPDATA%\BlueStingerRecomp).
#include "boot/native_boot.h"
#include "versao/enderecos.h"  // kJogoIdentidade
#include "runtime_data.h"
#include "assist.h"
#include "bs_version.h"
#include "encerramento.h"
#include "platform.h"
#include "disc/disc_image.h"
#include "funcs.h"
#include "game_host.h"
#include "remaster/desenho.h"
#include "remaster/entrada_titulo.h"
#include "remaster/interface.h"
#include "remaster/save_nativo.h"
#include "subtitle_overlay.h"
#include "bug_prompt.h"
#include "menu_overlay.h"
#include "window_present.h"
#include "cpu/time_hooks.h"  // kFieldRateNum/Den
#include "lentidao.h"
#include "velocidade_cpu.h"
#include "settings_menu.h"
#include "atalho_gravacao.h"
#include "cursor_policy.h"
#include "travamento.h"
#include "relatorio.h"
#include "free_camera.h"
#include "core/path_case.h"
#include "localization/mod_packages.h"
#include "localization/subtitle_service.h"
#include "platform/camera_settings.h"
#include "platform/graphics_settings.h"
#include "platform/user_settings.h"
#include "render/vulkan/vk_device.h"
#include "render/wide_frame.h"
#include "render/texture_packs.h"  // N9.8 fase 8.2
#include "platform/telemetry.h"  // N9.5 fase 5C
#include "render_capture.h"
#include "gdfs_adapter.h"
#include "input/input.h"
#include "input_bridge.h"
#include "debug/file_log.h"
#include "pad_contract.h"
#include "platform/install_config.h"
#include "video_mw_core.h"
#include "text/text_engine.h"
#include "platform/input.h"
#include "platform/input_remap.h"

#include <SDL3/SDL.h>
#include <SDL3/SDL_vulkan.h>

#include <algorithm>
#include <atomic>
#include <cmath>
#include <cstdio>
#include <cstdlib>
#include <exception>
#include <cstring>
#include <chrono>
#include <deque>
#include <filesystem>
#include <fstream>
#include <map>
#include <memory>
#include <mutex>
#include <sstream>
#include <string>
#include <thread>
#include <vector>


namespace fs = std::filesystem;
namespace ni = bs::native::input;
namespace ib = bs::transitional::input_bridge;

namespace {

const char* kTitle = "Blue Stinger (recompilado)";

// N6-H: o padrao dos tres provedores de audio (efeitos, falas, musica): NATIVO desde a fase H (docs/N6-PLANO.md secoes
// 20.5 e 20.6; H1-H9 aprovados, o H9 com o Vulkan padrao desde 2026-10-23). O legado continua como fallback ate
// o N8: --audio legado ou BS_AUDIO=legado; --audio-efeitos/-falas/-musica valem sobre os dois.
constexpr bool kAudioNativeDefault = true;
// N2 (2026-10-24): o tempo experimental (logico, N2b-2) e o padrao da JANELA, onde o jogador joga; o --headless (baterias,
// referencias, reproducao das gravacoes antigas) continua no estavel, como o render (Vulkan na janela, software no
// headless). --tempo vale sobre os dois; --tempo nativo e o recuo. docs/N2-PLANO.md 14.
constexpr bool kTimeExperimentalWindowDefault = true;
// N7 (fechamento, docs/N7-PLANO.md secao 25): o renderizador padrao da janela e o VULKAN, com recuo seguro para o
// software (sem dispositivo na partida: o menu fica no software; perda do dispositivo no jogo: ate 3 recriacoes e
// depois o software ate o fim da sessao). O --headless (diagnostico e baterias) continua no software, a referencia.
// --render software|nativo ou BS_RENDER valem sobre o padrao; a opcao vale sobre a variavel.
constexpr bool kRenderNativeDefault = true;

struct Args {
    fs::path gameData, flash, map, dump, capture;
    fs::path positional;  // argumento solto (antes: a imagem CDI) -> mensagem explicando
    uint64_t headless   = 0;
    uint64_t dumpEvery  = 0;  // headless: quadro a cada N VBlanks em --capture
    int      scale      = 2;
    bool     version    = false;
    bool     verifyData = false;
    bs::FilesProvider files = bs::FilesProvider::Native;  // --arquivos nativo|legado (N1)
    bs::SystemProvider system = bs::SystemProvider::Native;  // --sistema nativo|hle (N8.3; hle so na validacao)
    bool               systemSet = false;
    bs::TimeProviderKind time = bs::TimeProviderKind::Native;  // --tempo nativo|legado|experimental (N2a/N2b-2)
    bool                 timeSet = false;  // --tempo dado (senao: experimental na janela, estavel no headless)
    bs::ControlsProvider controls = bs::ControlsProvider::Native;  // --controles nativo|legado (N3; legado = fallback)
    bs::SavesProvider saves = bs::SavesProvider::Native;  // --saves nativo|legado (N4; legado = fallback)
    fs::path savesDir;          // --saves-pasta <dir>
    bs::VideoProvider video = bs::VideoProvider::Native;  // --video nativo|legado (N5; legado = fallback)
    int render = -1;  // --render nativo|software (N7b; -1 = nao dado)
    bool renderExplicit = false;  // --render ou BS_RENDER dados (valem sobre o graficos.toml do menu)
    uint32_t internalHeight = 0;  // --resolucao-interna <altura> (N7c; 0 = a do graficos.toml)
    int      aspect = 0;          // --proporcao 4:3|16:9 (N9.5 fase 1; 0 = a do graficos.toml; 16:9 so na Remastered com o Vulkan)
    int      ssao   = 0;          // --ssao ligado|desligado (N9.6 fase 1; 0 = o do graficos.toml; so na Remastered com o Vulkan)
    int      ssaoQuality = -1;    // --ssao-qualidade baixa|media|alta (N9.6 fase 1; -1 = a do graficos.toml)
    int      light  = 0;          // --iluminacao ligado|desligado (N9.6 fase 3; 0 = o do graficos.toml; so na Remastered)
    int      shadows = 0;         // --sombras original|aprimoradas (N9.6 fase 4; 0 = o do graficos.toml; so na Remastered)
    int      water = 0;           // --agua original|aprimorada|alta (N9.7; 0 = a do graficos.toml; 1 + qualidade; so na Remastered)
    int      filter = 0;          // --filtragem original|bilinear|anisotropica (N9.8 fase 8.1; 0 = a do graficos.toml; 1 + modo)
    int      hdTextures = 0;      // --texturas-hd desligado|ligado (N9.8 fase 8.2; 0 = a do graficos.toml; 1 desligado, 2 ligado)
    int      aa = 0;              // --antialiasing original|area|bordas (N9.8 fase 8.3; 0 = o do graficos.toml; 1 + modo)
    int      cameraMode = -1;     // --camera original|livre (N7c; -1 = a do controles.toml, ou Original sem janela)
    int      present = -1;        // --apresentacao vulkan|sdl (N7c; -1 = Vulkan quando houver)
    bs::AudioEffectsProvider audioEffects = bs::AudioEffectsProvider::Legacy;  // --audio-efeitos nativo|legado (N6)
    bs::AudioVoicesProvider  audioVoices  = bs::AudioVoicesProvider::Legacy;   // --audio-falas nativo|legado (N6 fase E)
    bs::AudioMusicProvider   audioMusic   = bs::AudioMusicProvider::Legacy;    // --audio-musica nativo|legado (N6 fase F)
    std::string              dubbing;                                         // --dublagem <idioma> (mods\audio)
    int                      audioAll = -1;  // --audio nativo|legado (os tres provedores; -1 = nao dado)
    bool                     effectsSet = false, voicesSet = false, musicSet = false;  // --audio-* explicitos (valem sobre --audio)
    std::string       subtitles;  // --legendas <idioma>|nenhuma
    bool              subtitlesSet = false;
    bool     savesPortable = false;  // --saves-portatil: saves\ ao lado do executavel
    fs::path savesImport, savesExport;       // --saves-importar/--saves-exportar <arquivo.vms>
    std::string savesName = "BLUESTIN.000";  // --saves-nome (slot 1 do jogo; 2-6 = .001-.005)
};

std::string utf8(const fs::path& p) { return bs::disc::pathText(p); }

std::string narrow(const std::wstring& w) { return bs::platform::to_utf8(w); }

bool parseArgs(Args& a) {
    const std::vector<std::wstring> args = bs::platform::command_line();
    for (size_t i = 0; i < args.size(); ++i) {
        const std::wstring& s    = args[i];
        auto                next = [&]() -> const std::wstring* { return i + 1 < args.size() ? &args[++i] : nullptr; };
        const std::wstring* v    = nullptr;
        if (s == L"--flash" && (v = next())) a.flash = *v;
        else if (s == L"--map" && (v = next())) a.map = *v;
        else if (s == L"--dump" && (v = next())) a.dump = *v;
        else if (s == L"--capture" && (v = next())) a.capture = *v;
        else if (s == L"--dump-every" && (v = next())) a.dumpEvery = std::wcstoull(v->c_str(), nullptr, 10);
        else if (s == L"--headless" && (v = next())) a.headless = std::wcstoull(v->c_str(), nullptr, 10);
        else if (s == L"--scale" && (v = next())) a.scale = int(std::wcstol(v->c_str(), nullptr, 10));
        else if (s == L"--data" && (v = next())) a.gameData = *v;
        else if (s == L"--arquivos" && (v = next())) {
            if (*v == L"nativo") a.files = bs::FilesProvider::Native;
            else if (*v == L"legado") a.files = bs::FilesProvider::Legacy;
            else return false;
        }
        else if (s == L"--sistema" && (v = next())) {
            a.systemSet = true;
            if (*v == L"nativo") a.system = bs::SystemProvider::Native;
            else if (*v == L"hle") a.system = bs::SystemProvider::Hle;
            else return false;
        }
        else if (s == L"--tempo" && (v = next())) {
            a.timeSet = true;
            if (*v == L"nativo") a.time = bs::TimeProviderKind::Native;
            else if (*v == L"legado") a.time = bs::TimeProviderKind::Legacy;
            else if (*v == L"experimental") a.time = bs::TimeProviderKind::Experimental;  // N2b-2
            else return false;
        }
        else if (s == L"--controles" && (v = next())) {
            if (*v == L"legado") a.controls = bs::ControlsProvider::Legacy;
            else if (*v == L"nativo") a.controls = bs::ControlsProvider::Native;
            else return false;
        }
        else if (s == L"--saves" && (v = next())) {
            if (*v == L"legado") a.saves = bs::SavesProvider::Legacy;
            else if (*v == L"nativo") a.saves = bs::SavesProvider::Native;
            else return false;
        }
        else if (s == L"--saves-pasta" && (v = next())) a.savesDir = *v;
        else if (s == L"--video" && (v = next())) {
            if (*v == L"legado") a.video = bs::VideoProvider::Legacy;
            else if (*v == L"nativo") a.video = bs::VideoProvider::Native;
            else return false;
        }
        else if (s == L"--render" && (v = next())) {
            if (*v == L"software") a.render = 0;
            else if (*v == L"nativo") a.render = 1;
            else return false;
        }
        else if (s == L"--legendas" && (v = next())) a.subtitles = utf8(fs::path(*v)), a.subtitlesSet = true;
        else if (s == L"--apresentacao" && (v = next())) {
            if (*v == L"vulkan") a.present = 1;
            else if (*v == L"sdl") a.present = 0;
            else return false;
        }
        else if (s == L"--camera" && (v = next())) {
            if (*v == L"original") a.cameraMode = 0;
            else if (*v == L"livre" || *v == L"hibrida") a.cameraMode = 1;  // hibrida: modo retirado (2026-10-23)
            else return false;
        }
        else if (s == L"--proporcao" && (v = next())) {
            if (*v == L"4:3") a.aspect = 1;
            else if (*v == L"16:9") a.aspect = 2;
            else return false;
        }
        else if (s == L"--ssao" && (v = next())) {  // N9.6 fase 1: so nesta execucao
            if (*v == L"desligado") a.ssao = 1;
            else if (*v == L"ligado") a.ssao = 2;
            else return false;
        }
        else if (s == L"--filtragem" && (v = next())) {  // N9.8 fase 8.1: so nesta execucao (nao vai para o graficos.toml)
            if (*v == L"original") a.filter = 1;
            else if (*v == L"bilinear") a.filter = 2;
            else if (*v == L"anisotropica") a.filter = 3;
            else return false;
        }
        else if (s == L"--antialiasing" && (v = next())) {  // N9.8 fase 8.3: so nesta execucao (nao vai para o graficos.toml)
            if (*v == L"original") a.aa = 1;
            else if (*v == L"area") a.aa = 2;
            else if (*v == L"bordas") a.aa = 3;
            else return false;
        }
        else if (s == L"--texturas-hd" && (v = next())) {  // N9.8 fase 8.2: so nesta execucao (nao vai para o graficos.toml)
            if (*v == L"desligado") a.hdTextures = 1;
            else if (*v == L"ligado") a.hdTextures = 2;
            else return false;
        }
        else if (s == L"--agua" && (v = next())) {  // N9.7: so nesta execucao (nao vai para o graficos.toml)
            if (*v == L"original") a.water = 1;
            else if (*v == L"aprimorada") a.water = 2;
            else if (*v == L"alta") a.water = 3;
            else return false;
        }
        else if (s == L"--sombras" && (v = next())) {  // N9.6 fase 4: so nesta execucao
            if (*v == L"original") a.shadows = 1;
            else if (*v == L"aprimoradas") a.shadows = 2;
            else return false;
        }
        else if (s == L"--iluminacao" && (v = next())) {  // N9.6 fase 3: so nesta execucao
            if (*v == L"desligado") a.light = 1;
            else if (*v == L"ligado") a.light = 2;
            else return false;
        }
        else if (s == L"--ssao-qualidade" && (v = next())) {  // N9.6 fase 1: so nesta execucao
            if (*v == L"baixa") a.ssaoQuality = 0;
            else if (*v == L"media") a.ssaoQuality = 1;
            else if (*v == L"alta") a.ssaoQuality = 2;
            else return false;
        }
        else if (s == L"--resolucao-interna" && (v = next())) {
            a.internalHeight = uint32_t(std::wcstoul(v->c_str(), nullptr, 10));
            if (a.internalHeight < 240 || a.internalHeight > 4320) return false;
        }
        else if (s == L"--audio" && (v = next())) {
            if (*v == L"legado") a.audioAll = 0;
            else if (*v == L"nativo") a.audioAll = 1;
            else return false;
        }
        else if (s == L"--audio-falas" && (v = next())) {
            a.voicesSet = true;
            if (*v == L"legado") a.audioVoices = bs::AudioVoicesProvider::Legacy;
            else if (*v == L"nativo") a.audioVoices = bs::AudioVoicesProvider::Native;
            else return false;
        }
        else if (s == L"--dublagem" && (v = next())) a.dubbing = utf8(fs::path(*v));
        else if (s == L"--audio-musica" && (v = next())) {
            a.musicSet = true;
            if (*v == L"legado") a.audioMusic = bs::AudioMusicProvider::Legacy;
            else if (*v == L"nativo") a.audioMusic = bs::AudioMusicProvider::Native;
            else return false;
        }
        else if (s == L"--audio-efeitos" && (v = next())) {
            a.effectsSet = true;
            if (*v == L"legado") a.audioEffects = bs::AudioEffectsProvider::Legacy;
            else if (*v == L"nativo") a.audioEffects = bs::AudioEffectsProvider::Native;
            else return false;
        }
        else if (s == L"--saves-portatil") a.savesPortable = true;
        else if (s == L"--saves-importar" && (v = next())) a.savesImport = *v;
        else if (s == L"--saves-exportar" && (v = next())) a.savesExport = *v;
        else if (s == L"--saves-nome" && (v = next())) a.savesName = utf8(*v);
        else if (s == L"--version") a.version = true;
        else if (s == L"--verify-data") a.verifyData = true;
        else if (!s.empty() && s[0] != L'-' && a.positional.empty()) a.positional = s;
        else return false;
    }
    bool native = kAudioNativeDefault;
    if (const char* e = std::getenv("BS_AUDIO"); e && *e) {
        if (std::strcmp(e, "nativo") == 0) native = true;
        else if (std::strcmp(e, "legado") == 0) native = false;
        else return false;
    }
    if (a.audioAll >= 0) native = a.audioAll == 1;
    bool vk = kRenderNativeDefault && !a.headless;
    if (const char* e = std::getenv("BS_RENDER"); e && *e) {
        if (std::strcmp(e, "nativo") == 0) vk = true;
        else if (std::strcmp(e, "software") == 0) vk = false;
        else return false;
    }
    a.renderExplicit = a.render >= 0 || (std::getenv("BS_RENDER") && *std::getenv("BS_RENDER"));
    if (a.render < 0) a.render = vk ? 1 : 0;
    // N8.3: o provedor legado de arquivos (setores), a flash de arquivo e o tempo reios do drive so existem no modelo HLE
    const char* gdTiming = std::getenv("BS_GDROM_TIMING");
    if (a.files == bs::FilesProvider::Legacy || !a.flash.empty() || (gdTiming && *gdTiming)) {
        if (a.systemSet && a.system == bs::SystemProvider::Native) return false;
        a.system = bs::SystemProvider::Hle;
    }
    if (!a.timeSet) a.time = kTimeExperimentalWindowDefault && !a.headless ? bs::TimeProviderKind::Experimental : bs::TimeProviderKind::Native;
    if (!a.effectsSet) a.audioEffects = native ? bs::AudioEffectsProvider::Native : bs::AudioEffectsProvider::Legacy;
    if (!a.voicesSet) a.audioVoices = native ? bs::AudioVoicesProvider::Native : bs::AudioVoicesProvider::Legacy;
    if (!a.musicSet) a.audioMusic = native ? bs::AudioMusicProvider::Native : bs::AudioMusicProvider::Legacy;
    return a.scale >= 1 && a.scale <= 8;
}

void nativeBox(const std::string& msg, bs::platform::BoxKind kind) { bs::platform::message_box(kTitle, msg, kind); }

fs::path exeDir() { return bs::platform::exe_dir(); }
// N9-L (A11): a pasta dos mods ao lado do executavel e as subpastas, sem diferenciar maiusculas ("Mods/Video" no Linux)
fs::path modsPath(const wchar_t* sub = nullptr) {
    return bs::native::resolve_case(exeDir(), sub ? fs::path(L"mods") / sub : fs::path(L"mods"));
}

// N9.8 fase 8.2: os pacotes de texturas HD (mods\<pacote>\mod.toml com texturas\); os avisos no stderr
bs::native::render::TexturePacks discoverTexturePacks() {
    std::vector<std::string> problems;
    auto packs = bs::native::render::TexturePacks::discover(modsPath(), "T13001N V1.000", &problems);
    for (const auto& p : packs.packages())
        std::fprintf(stderr, "[texturas-hd] pacote %s %s (prioridade %d): %u texturas\n", p.id.c_str(), p.version.c_str(),
                     p.priority, p.textures);
    for (const auto& pr : problems) std::fprintf(stderr, "[texturas-hd] %s\n", pr.c_str());
    if (packs.empty()) std::fprintf(stderr, "[texturas-hd] nenhum pacote com texturas em mods\\: a opcao fica indisponivel\n");
    return packs;
}

// Pasta dos arquivos do usuario (log): ao lado do executavel se der para gravar la; senao
// %LOCALAPPDATA%\BlueStingerRecomp. (Os dados do jogo ficam em data/, so leitura.)
// N9.0: o perfil da instalacao, lido uma vez ao abrir (docs/N9-0-EDICOES.md). Nao ha opcao de linha de comando para ele.
const bs::native::edition::EditionProfile& editionProfile() {
    static const bs::native::edition::EditionProfile profile = [] {
        std::string warn;
        const auto  cfg = bs::native::install::read_config(exeDir(), &warn);
        if (!warn.empty()) std::fprintf(stderr, "[edicao] %s\n", warn.c_str());
        std::fprintf(stderr, "[edicao] perfil %s\n", bs::native::edition::edition_name(cfg.edition));
        return bs::native::edition::profile_for(cfg.edition);
    }();
    return profile;
}

fs::path userDir() {
    const fs::path  here  = exeDir();
    const fs::path  probe = here / L".bluestinger_teste_escrita";
    std::error_code ec;
    {
        std::ofstream t(probe);
        if (t) {
            t.close();
            fs::remove(probe, ec);
            return here;
        }
    }
    const fs::path d = bs::platform::user_data_dir();
    fs::create_directories(d, ec);
    return d;
}

// Falhas que encerram o processo sem mensagem (parametro invalido do CRT, std::terminate)
// ficam registradas no log antes de abortar.
void setupCrashLog() {
    bs::platform::log_runtime_failures();
    std::set_terminate([] {
        std::fprintf(stderr, "ERRO FATAL: std::terminate (excecao nao tratada)\n");
        std::fflush(stderr);
        std::abort();
    });
}

std::string readFile(const fs::path& path) {
    std::ifstream f(path, std::ios::binary);
    if (!f) throw std::runtime_error("nao foi possivel abrir " + utf8(path));
    std::ostringstream ss;
    ss << f.rdbuf();
    return ss.str();
}

// BMP de 24 bits (de baixo para cima), sem dependencias.
bool writeBmp(const fs::path& path, const bs::GameFrame& f) { return bs::report::write_bmp(path, f.width, f.height, f.argb); }

// Nome neutro (o do mapa de teclado de runtime/input) de uma tecla do SDL; vazio se nao mapeavel.
std::string keyName(SDL_Keycode k) {
    if (k >= SDLK_A && k <= SDLK_Z) return std::string(1, char('A' + (k - SDLK_A)));
    if (k >= SDLK_0 && k <= SDLK_9) return std::string(1, char('0' + (k - SDLK_0)));
    if (k >= SDLK_F1 && k <= SDLK_F12) return "F" + std::to_string(1 + (k - SDLK_F1));
    switch (k) {
    case SDLK_RETURN: case SDLK_KP_ENTER: return "ENTER";
    case SDLK_SPACE: return "SPACE";
    case SDLK_ESCAPE: return "ESC";
    case SDLK_TAB: return "TAB";
    case SDLK_BACKSPACE: return "BACKSPACE";
    case SDLK_LSHIFT: case SDLK_RSHIFT: return "SHIFT";
    case SDLK_LCTRL: case SDLK_RCTRL: return "CTRL";
    case SDLK_UP: return "UP";
    case SDLK_DOWN: return "DOWN";
    case SDLK_LEFT: return "LEFT";
    case SDLK_RIGHT: return "RIGHT";
    default: return "";
    }
}

void printStats(const bs::GameHost& host) {
    const bs::GameStats s = host.stats();
    std::printf("desempenho: %llu VBlanks; trabalho por campo: media %.2f ms, maximo %.2f ms; acima de %s ms: "
                "%llu; ultimo ritmo %.2f campos/s\n",
                (unsigned long long)s.vblanks, s.workAvgMs, s.workMaxMs,
                BS_VERSAO_PAL ? "20" : "16,68",  // o orcamento por campo de game_host.cpp (kFieldMs)
                (unsigned long long)s.overBudget, s.fieldsPerSecond);
}

void errorBox(SDL_Window* parent, const std::string& msg) {
    std::fprintf(stderr, "erro: %s\n", msg.c_str());
    SDL_ShowSimpleMessageBox(SDL_MESSAGEBOX_ERROR, kTitle, msg.c_str(), parent);
}

// Dados do jogo validos = manifesto e arquivos presentes, executavel de boot com o hash da
// versao recompilada. A mensagem diz o que falta e como gerar de novo.
bool validateData(const fs::path& dir, bs::FilesProvider files, std::string& err) {
    try {
        bs::boot_read_data(dir);
        const fs::path mods = modsPath(L"assets");
        if (files == bs::FilesProvider::Native) {
            bs::native::files::DataFileSystem check(dir / L"disc", mods);  // mods de recursos validos?
            bs::transitional::gdfs::check_sizes(check);                    // cabem no contrato do jogo?
        }
        else
            bs::disc::RuntimeDisc check(dir, mods);  // legado: mods de arquivo cabem nos setores?
        return true;
    } catch (const std::exception& e) {
        err = e.what();
        return false;
    }
}

#if BS_VALIDACAO
// N9.8 fase 8.4, so validacao: BS_HUD_MASCARA=1 liga a mascara do HUD tambem sem a janela e grava o alfa do slot nas
// capturas (vNNNNNN_mascara.bmp); BS_HUD_MASCARA=0 a desliga na janela (os efeitos como antes, para a comparacao). -1 = sem
// a variavel. O produto nao le a variavel.
int hudMaskEnv() {
    const char* v = std::getenv("BS_HUD_MASCARA");
    return v && *v == '1' ? 1 : v && *v == '0' ? 0 : -1;
}
#endif

// Capturas do headless (--dump-every N --capture <dir>), na thread do jogo, nos VBlanks multiplos de N (exatos: a mesma
// rota em duas execucoes captura os mesmos quadros). BS_CAPTURA_VBLANKS=a-b,c-d limita a essas faixas; BS_CAPTURA_CRUA=1
// grava tambem o quadro sem a legenda (vNNNNNN_crua.bmp) quando ha legenda; com a resolucao interna, vNNNNNN_hd.bmp.
std::function<void(const bs::GameFrame&)> headlessCapture(const Args& a) {
    std::error_code ec;
    fs::create_directories(a.capture, ec);
    std::vector<std::pair<uint64_t, uint64_t>> ranges;
    if (const char* r = std::getenv("BS_CAPTURA_VBLANKS"))
        for (const char* q = r; *q;) {
            unsigned long long x = 0, y = 0;
            int                n = 0;
            if (std::sscanf(q, "%llu-%llu%n", &x, &y, &n) != 2) break;
            ranges.push_back({x, y}), q += n;
            if (*q == ',') ++q;
        }
    const bool raw  = std::getenv("BS_CAPTURA_CRUA") != nullptr;
#if BS_VALIDACAO
    const bool hudMaskDump = hudMaskEnv() == 1;  // N9.8 fase 8.4: o alfa do slot (a mascara do HUD) em vNNNNNN_mascara.bmp
#else
    const bool hudMaskDump = false;
#endif
    auto       subs = std::make_shared<bs::SubtitleOverlay>();  // N7c: a captura mostra a legenda como o jogador a ve
    return [dir = a.capture, ranges, raw, subs, hudMaskDump](const bs::GameFrame& f) {
        const uint64_t v = f.vblank;
        bool           want = ranges.empty();
        for (const auto& [x, y] : ranges) want = want || (v >= x && v <= y);
        if (!want || !f.width) return;
        char name[40];
        std::snprintf(name, sizeof name, "v%06llu.bmp", (unsigned long long)v);
        writeBmp(dir / name, subs->composed(f));
        if (raw && !f.subtitle.empty()) {
            std::snprintf(name, sizeof name, "v%06llu_crua.bmp", (unsigned long long)v);
            writeBmp(dir / name, f);
        }
        if (f.hires) {  // N7c: a imagem na resolucao interna (sem a legenda), as linhas exibidas
            bs::GameFrame hd;
            hd.argb.assign(f.hires->begin() + size_t(f.hiresY0) * f.hiresWidth,
                           f.hires->begin() + size_t(f.hiresY0 + f.hiresRows) * f.hiresWidth);
            hd.width = f.hiresWidth, hd.height = f.hiresRows;
            std::snprintf(name, sizeof name, "v%06llu_hd.bmp", (unsigned long long)v);
            writeBmp(dir / name, hd);
            if (hudMaskDump) {  // N9.8 fase 8.4 (so validacao): o alfa em cinza
                for (uint32_t& p : hd.argb) p = 0xFF000000u | (p >> 24) * 0x010101u;
                std::snprintf(name, sizeof name, "v%06llu_mascara.bmp", (unsigned long long)v);
                writeBmp(dir / name, hd);
            }
            // N9.5 fase 4: o estado do pilar dinamico nesta captura (o criterio H6 de tools/dev/n95_headless.py)
            if (hd.width > hd.height * 4 / 3) {
                const auto p = bs::transitional::render_capture::pillar_sides();
                std::fprintf(stderr, "[captura] v%06llu pilar esquerda=%d direita=%d\n", (unsigned long long)v, p.left ? 1 : 0,
                             p.right ? 1 : 0);
            }
        }
    };
}

int runHeadless(bs::GameHost& host, const Args& a) {
    // as capturas (--dump-every N --capture <dir>) sao feitas na thread do jogo (headlessCapture)
    host.join();
    bs::native::telemetry::finish();  // N9.5 fase 5C: sem janela, o resumo depois da thread do jogo parar
    bs::GameFrame f;
    uint64_t      seq = 0;
    const bool    got = host.latestFrame(f, seq);
    std::printf("VBlanks: %llu; quadro %ux%u\n", (unsigned long long)host.vblanks(), f.width, f.height);
    printStats(host);
    if (!host.error().empty()) {
        std::fprintf(stderr, "erro: %s\n", host.error().c_str());
        return 1;
    }
    if (!a.dump.empty() && (!got || !writeBmp(a.dump, f))) {
        std::fprintf(stderr, "nao foi possivel gravar %s\n", utf8(a.dump).c_str());
        return 1;
    }
    return 0;
}

void gamepadEvent(ni::InputSystem& sys, const SDL_Event& e);

// Diagnostico BS_CONTROLE_VIRTUAL=<roteiro> (N3-1, so desenvolvimento): um controle virtual do SDL3
// percorre o caminho real dos controles (eventos do SDL -> InputSystem -> ponte -> Maple) sem
// hardware. Linhas "<ms desde a abertura> <comando> [valor]"; comandos: conectar, desconectar, sair
// e os nomes do SDL de botoes (valor 0/1) e eixos (-32768..32767; gatilhos 0..32767).
class VirtualPad {
public:
    explicit VirtualPad(const std::string& text) {
        std::istringstream in(text);
        std::string        line;
        while (std::getline(in, line)) {
            line = line.substr(0, line.find('#'));
            std::istringstream ls(line);
            Ev                 ev;
            if (!(ls >> ev.ms >> ev.what)) continue;
            ls >> ev.value;
            evs_.push_back(ev);
        }
        t0_ = SDL_GetTicks();
        // o teste roda sem foco garantido: sem isto o SDL descarta os eventos do controle em segundo plano
        SDL_SetHint(SDL_HINT_JOYSTICK_ALLOW_BACKGROUND_EVENTS, "1");
    }
    ~VirtualPad() { disconnect(); }

    // Aplica o que venceu; true = pedido de sair.
    bool step() {
        bool quit = false;
        for (; next_ < evs_.size() && SDL_GetTicks() - t0_ >= evs_[next_].ms; ++next_) {
            const Ev& e = evs_[next_];
            std::printf("[controle virtual] %llu ms: %s %d\n", static_cast<unsigned long long>(e.ms), e.what.c_str(), e.value);
            if (e.what == "conectar") connect();
            else if (e.what == "desconectar") disconnect();
            else if (e.what == "sair") quit = true;
            else if (!pad_) continue;
            else if (const SDL_GamepadButton b = SDL_GetGamepadButtonFromString(e.what.c_str()); b != SDL_GAMEPAD_BUTTON_INVALID)
                SDL_SetJoystickVirtualButton(pad_, b, e.value != 0);
            else if (const SDL_GamepadAxis x = SDL_GetGamepadAxisFromString(e.what.c_str()); x != SDL_GAMEPAD_AXIS_INVALID) {
                const bool trig = x == SDL_GAMEPAD_AXIS_LEFT_TRIGGER || x == SDL_GAMEPAD_AXIS_RIGHT_TRIGGER;
                // gatilho virtual: bruto -32768..32767 vira 0..32767 no gamepad
                SDL_SetJoystickVirtualAxis(pad_, x, Sint16(std::clamp(trig ? 2 * e.value - 32768 : e.value, -32768, 32767)));
            }
        }
        return quit;
    }

private:
    struct Ev {
        uint64_t    ms = 0;
        std::string what;
        int         value = 0;
    };
    void connect() {
        if (pad_) return;
        SDL_VirtualJoystickDesc d;
        SDL_INIT_INTERFACE(&d);
        d.type     = SDL_JOYSTICK_TYPE_GAMEPAD;
        d.naxes    = SDL_GAMEPAD_AXIS_COUNT;
        d.nbuttons = SDL_GAMEPAD_BUTTON_COUNT;
        d.name     = "Controle virtual";
        id_        = SDL_AttachVirtualJoystick(&d);
        pad_       = id_ ? SDL_OpenJoystick(id_) : nullptr;
        if (!pad_) std::fprintf(stderr, "[controle virtual] falhou: %s\n", SDL_GetError());
    }
    void disconnect() {
        if (pad_) SDL_CloseJoystick(pad_), pad_ = nullptr;
        if (id_) SDL_DetachVirtualJoystick(id_), id_ = 0;
    }
    std::vector<Ev> evs_;
    size_t          next_ = 0;
    uint64_t        t0_   = 0;
    SDL_JoystickID  id_   = 0;
    SDL_Joystick*   pad_  = nullptr;
};

// Modo espectador (desenvolvimento): BS_INPUT_SCRIPT com janela. O roteiro e a unica entrada (teclado e
// controles nao chegam ao jogo) e o titulo mostra passo de jogo, sala e botoes. O estado e lido no gancho
// de VBlank (passo, PDS da porta A na RAM) e no registro de arquivos (ultimo R*.BIN), sem mudar o jogo.
struct Spectator {
    std::atomic<bool>     on{false};
    std::atomic<uint64_t> step{0};
    std::atomic<uint32_t> buttons{0};  // `on` do PDS da porta A (bits do SDK pd)
};
Spectator g_spectator;

std::string spectatorText() {
    static const std::pair<uint32_t, const char*> kBits[] = {
        {0x8, "START"}, {0x10, "UP"}, {0x20, "DOWN"}, {0x40, "LEFT"}, {0x80, "RIGHT"}, {0x4, "A"},
        {0x2, "B"},     {0x400, "X"}, {0x200, "Y"},   {0x20000, "LT"}, {0x10000, "RT"}};
    std::string    pad;
    const uint32_t on = g_spectator.buttons.load();
    for (const auto& [bit, name] : kBits)
        if (on & bit) pad += (pad.empty() ? "" : "+") + std::string(name);
    const std::string room = bs::file_log_last_room();
    char              t[160];
    std::snprintf(t, sizeof t, " | ESPECTADOR passo %llu, sala %s, pad %s", static_cast<unsigned long long>(g_spectator.step.load()),
                  room.empty() ? "-" : room.c_str(), pad.empty() ? "-" : pad.c_str());
    return t;
}

// Gravacao de sessao (desenvolvimento, tools/dev/gravacoes.py): BS_GRAVAR=<arquivo> na janela grava o que o
// jogador faz com teclado ou controle como um roteiro "indice passo" (o formato do BS_INPUT_SCRIPT), uma linha a
// cada mudanca. A amostra fica congelada dentro do passo de jogo e passa pelos bytes do controle do Dreamcast, entao
// o jogo ve na gravacao exatamente o que vera na reproducao. BS_GRAVAR_BASE=<roteiro> com BS_GRAVAR_ATE=<passo>:
// antes desse passo vale o roteiro (copiado para a gravacao) e o jogador nao controla (continuar de um checkpoint).
// F5 marca um checkpoint (comentario com o passo e o quadro em <pasta do arquivo>/checkpoint_<n>.bmp; o quadro e o mais
// recente no fim da iteracao da janela, entao pode ser de um VBlank antes do passo anotado: so ilustra). A logica da
// gravacao fica em transitional/input_bridge.h (SessionRecorder, com testes); aqui so o arquivo e os checkpoints.
struct Recorder {
    FILE*                                              f = nullptr;
    fs::path                                           dir;
    std::unique_ptr<ib::SessionRecorder>               rec;
    int                                                checkpoints = 0;
    bool                                               pendingCheckpoint = false;

    void checkpoint(uint64_t gameStep, const bs::GameFrame& frame) {
        ++checkpoints;
        rec->comment("checkpoint " + std::to_string(checkpoints) + " passo " + std::to_string(gameStep));
        if (frame.width) writeBmp(dir / ("checkpoint_" + std::to_string(checkpoints) + ".bmp"), frame);
        std::printf("[gravacao] checkpoint %d no passo %llu\n", checkpoints, static_cast<unsigned long long>(gameStep));
    }
};
std::unique_ptr<Recorder> g_recorder;

namespace st = bs::native::settings;

// A apresentacao da janela (Vulkan direta ou SDL); trocada pelo SDL se a do Vulkan falhar (o menu usa a atual).
struct PresenterRef {
    std::unique_ptr<bs::WindowPresenter> p;
};

// N9.2: os saves de PC como perfis da Remastered (BLUESTIN.000 a .005 do cartao nativo, sem VMU, soquete nem bloco). Valido =
// envelope e imagem VMS conferidos; a data e a do envelope.
std::vector<bs::remaster::Perfil> listarPerfis(const fs::path& root) {
    namespace ns = bs::native::saves;
    std::vector<bs::remaster::Perfil> r;
    if (root.empty()) return r;
    auto                       store = ns::make_file_store(root);
    std::vector<ns::SaveEntry> es;
    if (store->list(0, es) != ns::SaveError::None) return r;
    for (const auto& e : es) {
        if (e.name.size() != 12 || e.name.rfind("BLUESTIN.00", 0) != 0 || e.name[11] < '0' || e.name[11] > '5') continue;
        bs::remaster::Perfil p;
        p.arquivo = e.name[11] - '0';
        p.gravado = e.modified_unix;
        std::vector<std::byte> img;
        p.valido = store->load(0, e.name, img) == ns::SaveError::None && ns::vms_check(img);
        r.push_back(p);
    }
    std::sort(r.begin(), r.end(), [](const auto& a, const auto& b) { return a.arquivo < b.arquivo; });
    return r;
}

// N7c: o menu interno na janela (docs/N7-PLANO.md secao 19). O estado e a navegacao sao de app/settings_menu, o desenho
// de app/menu_overlay; aqui so a ligacao com o SDL e com o jogo:
//   - abre com ESC ou com o botao View/Back do controle (o jogo nao os usa no mapa padrao); fecha com eles ou com
//     Voltar na pagina principal. Aberto, o jogo fica PAUSADO entre VBlanks (GameHost::setPaused) e a entrada vai so
//     para o menu: teclas e botoes pressionados nao chegam ao jogo; os soltos, sim (nada fica preso ao voltar);
//   - teclado (setas, Enter/Espaco, Esc/Backspace), controle (D-pad e analogico com repeticao, A, B, LB/RB) e mouse
//     (passar por cima seleciona, clique na linha escolhe, nas setas muda, botao direito volta, roda rola);
//   - cada mudanca vale na hora quando e segura (volumes, legendas, renderizador, V-Sync, modo e tamanho da janela,
//     estes com a confirmacao de 15 s do modelo) e vai para graficos.toml, audio.toml e legendas.toml (gravacao
//     atomica) na pasta do usuario.
class InGameMenu {
public:
    // `prefs`: a configuracao efetiva (com as opcoes da linha de comando); `persisted`: a dos arquivos. Uma opcao da
    // linha de comando (`renderOverride`, `subtitleOverride`) vale so nesta execucao e nunca vai para o arquivo, a nao
    // ser que o jogador mude esse item no menu (revisao Codex 2026-10-22).
    InGameMenu(bs::GameHost& host, ni::InputSystem& input, SDL_Window* window, PresenterRef& pres, fs::path dir,
               bs::Preferences prefs, bs::Preferences persisted, bool renderOverride, bool subtitleOverride, bool cameraOverride,
               st::Capabilities caps, std::vector<std::string> languages)
        : host_(host), input_(input), window_(window), pres_(pres), dir_(std::move(dir)),
          menu_(prefs, caps, std::move(languages), editionProfile()), applied_(prefs), persisted_(std::move(persisted)),
          renderOverride_(renderOverride), subtitleOverride_(subtitleOverride), cameraOverride_(cameraOverride),
          confirmed_(prefs.graphics) {
        menu_.set_quit_available(true);
        showControls();
    }

    // Issue 12: o que nao da para remapear nesta execucao (o arquivo tem erro, --map, XInput de reserva)
    void set_remap_locks(bs::ControlsInfo::Lock keyboard, bs::ControlsInfo::Lock gamepad) {
        keyboardLock_ = keyboard, gamepadLock_ = gamepad;
        showControls();
    }

    // Gravacao de problema pelo controle: o laco da janela diz se ela existe nesta execucao e se esta em curso, e busca aqui
    // o pedido do jogador (o item do menu ou o atalho). O F5 nao passa por aqui.
    void set_recording(bool available, bool active) {
        recordAvailable_ = available && enabled_;
        if (remaster_) ui_.set_gravacao(recordAvailable_, active);
        else menu_.set_recording(recordAvailable_, active);
    }
    bool take_recording_toggle() { return std::exchange(recordToggle_, false); }
    // segurar LB + RB vale agora para o controle em uso (o aviso diz como parar)
    bool shortcut_ready() const { return applied_.recording.pad_shortcut && !input_.uses_xinput() && !shouldersMapped(padGuid()); }
    // um aviso curto no alto da area do jogo, por cima de tudo (vazio = tira o que estiver la)
    void toast(const char* pt, const char* en, const std::string& detail = {}) {
        toastText_  = bs::platform::from_utf8(std::string(T(pt, en)) + detail);
        toastUntil_ = SDL_GetTicks() / 1000.0 + kToastSeconds;
    }

    bs::UiLang lang() const { return menu_.lang(); }
    bool open() const { return menu_.is_open() || (remaster_ && ui_.aberta()); }
    const bs::Preferences& prefs() const { return applied_; }

    // N9.2: a interface nativa da Remastered (menu inicial, pausa e configuracoes no estilo do projeto). `saves` = a pasta dos
    // saves nativos (os perfis). A Original nunca chama isto: o menu interno do N7c segue como sempre.
    void set_remaster(fs::path saves, std::string versao) {
        remaster_ = true, savesRoot_ = std::move(saves);
        ui_.set_versao(std::move(versao));
        ui_.set_idioma(menu_.lang());
        menu_.set_return_label("Voltar", "Back");
        menu_.set_quit_available(false);  // o menu da pausa e o inicial tem o "Sair"
    }

    // true = o evento foi do menu (nao vai ao jogo)
    bool event(const SDL_Event& e) {
        if (!enabled_) return false;
        shoulderEvent(e);  // so observa: o evento segue o caminho de sempre
        if (remaster_) return remasterEvent(e);
        if (menu_.is_open() && captureEvent(e)) return true;
        const double now = SDL_GetTicks() / 1000.0;
        const bool   down = e.type == SDL_EVENT_KEY_DOWN || e.type == SDL_EVENT_GAMEPAD_BUTTON_DOWN;
        // abrir/fechar
        if ((e.type == SDL_EVENT_KEY_DOWN && e.key.key == SDLK_ESCAPE && !e.key.repeat && !menu_.is_open()) ||
            (e.type == SDL_EVENT_GAMEPAD_BUTTON_DOWN && e.gbutton.button == SDL_GAMEPAD_BUTTON_BACK)) {
            if (menu_.is_open()) close();
            else openMenu();
            return true;
        }
        if (!menu_.is_open()) return false;
        switch (e.type) {
        case SDL_EVENT_KEY_DOWN:
            switch (e.key.key) {
            case SDLK_UP: act(bs::MenuAction::Up, now); break;
            case SDLK_DOWN: act(bs::MenuAction::Down, now); break;
            case SDLK_LEFT: act(bs::MenuAction::Left, now); break;
            case SDLK_RIGHT: act(bs::MenuAction::Right, now); break;
            case SDLK_RETURN:
            case SDLK_KP_ENTER:
            case SDLK_SPACE: act(bs::MenuAction::Confirm, now); break;
            case SDLK_ESCAPE:
            case SDLK_BACKSPACE: act(bs::MenuAction::Back, now); break;
            default: break;
            }
            return true;
        case SDL_EVENT_GAMEPAD_BUTTON_DOWN:
            switch (e.gbutton.button) {
            case SDL_GAMEPAD_BUTTON_DPAD_UP: act(bs::MenuAction::Up, now), hold(bs::MenuAction::Up, now); break;
            case SDL_GAMEPAD_BUTTON_DPAD_DOWN: act(bs::MenuAction::Down, now), hold(bs::MenuAction::Down, now); break;
            case SDL_GAMEPAD_BUTTON_DPAD_LEFT:
            case SDL_GAMEPAD_BUTTON_LEFT_SHOULDER: act(bs::MenuAction::Left, now), hold(bs::MenuAction::Left, now); break;
            case SDL_GAMEPAD_BUTTON_DPAD_RIGHT:
            case SDL_GAMEPAD_BUTTON_RIGHT_SHOULDER: act(bs::MenuAction::Right, now), hold(bs::MenuAction::Right, now); break;
            case SDL_GAMEPAD_BUTTON_SOUTH: act(bs::MenuAction::Confirm, now); break;
            case SDL_GAMEPAD_BUTTON_EAST: act(bs::MenuAction::Back, now); break;
            default: break;
            }
            return true;
        case SDL_EVENT_GAMEPAD_BUTTON_UP:
            held_ = -1;
            return false;  // soltar sempre chega ao jogo (nada preso ao voltar)
        case SDL_EVENT_KEY_UP: return false;
        case SDL_EVENT_GAMEPAD_AXIS_MOTION:
            if (e.gaxis.axis == SDL_GAMEPAD_AXIS_LEFTX || e.gaxis.axis == SDL_GAMEPAD_AXIS_LEFTY) {
                const float v = float(e.gaxis.value) / 32767.0f;
                const bool  y = e.gaxis.axis == SDL_GAMEPAD_AXIS_LEFTY;
                stick_[y ? 1 : 0] = v;
                const int dir = std::fabs(v) > 0.6f ? (v > 0 ? 1 : -1) : 0;
                const bs::MenuAction a = y ? (dir > 0 ? bs::MenuAction::Down : bs::MenuAction::Up)
                                           : (dir > 0 ? bs::MenuAction::Right : bs::MenuAction::Left);
                if (dir && held_ != int(a)) act(a, now), hold(a, now);
                if (!dir && std::fabs(stick_[0]) < 0.6f && std::fabs(stick_[1]) < 0.6f) held_ = -1;
            }
            return false;  // o eixo vai ao jogo (pausado; ao voltar ele le o estado atual)
        case SDL_EVENT_MOUSE_MOTION:
            if (const auto h = overlay_.hit(px(e.motion.x), py(e.motion.y))) menu_.select(h->item);
            return true;
        case SDL_EVENT_MOUSE_BUTTON_DOWN:
            if (e.button.button == SDL_BUTTON_RIGHT) act(bs::MenuAction::Back, now);
            else if (e.button.button == SDL_BUTTON_LEFT) {
                if (!menu_.view().prompt.empty()) act(bs::MenuAction::Confirm, now);  // pergunta aberta: clique confirma
                else if (const auto h = overlay_.hit(px(e.button.x), py(e.button.y))) {
                    if (h->part == bs::MenuHit::Part::Decrease) menu_.adjust(h->item, -1, now);
                    else if (h->part == bs::MenuHit::Part::Increase) menu_.adjust(h->item, +1, now);
                    else menu_.select(h->item), act(bs::MenuAction::Confirm, now);
                }
            }
            return true;
        case SDL_EVENT_MOUSE_WHEEL:
            act(e.wheel.y > 0 ? bs::MenuAction::Up : bs::MenuAction::Down, now);
            return true;
        default: return down;
        }
    }

    // A cada volta do laco da janela: repeticao do controle, reversao da confirmacao, aplicacao e gravacao.
    void update() {
        const double now = SDL_GetTicks() / 1000.0;
        if (remaster_ && enabled_) remasterUpdate(now);
        if (menu_.is_open()) {
            menu_.tick(now);
            if (held_ >= 0 && now >= nextRepeat_ && !capturing()) act(bs::MenuAction(held_), now), nextRepeat_ = now + 0.12;
        }
        if (const auto q = menu_.take_request()) request(*q);
        resumeIfClosed();
        padShortcut(now);
        bs::Preferences next;
        if (menu_.take_changes(next)) apply(next, false);
        // a tela so vai para o arquivo depois de aceita: sem confirmacao em curso, a aplicada e a confirmada
        if (!menu_.display_pending() && !sameDisplay(confirmed_, applied_.graphics)) {
            confirmed_ = applied_.graphics;
            persist();
        }
    }

    // As camadas nativas (legendas e menu) por cima do quadro, em pixels da saida w x h, posicionadas na area do jogo
    // (texto nitido, sem distorcer). capture = a apresentacao deste quadro deve ser capturada (BS_MENU_CAPTURA).
    void layers(bs::SubtitleOverlay& subs, const std::wstring& subtitle, int w, int h, const SDL_FRect& area,
                std::vector<bs::WindowLayer>& out, bool& capture) {
        capture = false;
        out.assign(bs::kWindowLayers, bs::WindowLayer{});  // indices fixos: 0 legendas, 1 menu, 2 aviso
        if (w <= 0 || h <= 0) return;
        if (styleDirty_) subs.set_style(style_), styleDirty_ = false;
        if (const auto* l = subs.layer(subtitle, uint32_t(w), uint32_t(h), area.x, area.y, area.w, area.h))
            out[0] = {l, uint32_t(w), uint32_t(h), subs.version()};
        // N9.2: a camada inteira da saida, com fade na entrada e na saida (nada de corte seco)
        const double agora = SDL_GetTicks() / 1000.0;
        if (remaster_) {
            if (ui_.aberta()) {
                if (!eraAberta_) abertoEm_ = agora, eraAberta_ = true;
                ultimaVista_ = ui_.vista();
            } else if (eraAberta_) {
                eraAberta_ = false, fechouEm_ = agora;
            }
        }
        const float alfa = !remaster_ ? 0.f
                         : ui_.aberta() ? float(std::min(1.0, (agora - abertoEm_) / kFade))
                                        : float(std::max(0.0, 1.0 - (agora - fechouEm_) / kFade));
        const bs::remaster::Area jogo{area.x, area.y, area.w, area.h};
        if (remaster_ && alfa > 0.f) {
            const auto& l = ui_.aberta() && menu_.is_open()
                                ? desenho_.camada_config(menu_.view(), uint32_t(w), uint32_t(h), !ui_.na_pausa(), jogo, alfa)
                                : desenho_.camada(ultimaVista_, uint32_t(w), uint32_t(h), jogo, alfa);
            out[1] = {&l, uint32_t(w), uint32_t(h), desenho_.versao()};
            static const char* capDir = std::getenv("BS_MENU_CAPTURA");
            const auto         v      = ui_.vista();
            const bs::MenuView c      = menu_.is_open() ? menu_.view() : bs::MenuView{};
            const std::string  k      = (menu_.is_open() ? c.title + std::to_string(c.selected) + "|" + c.prompt +
                                                               (c.selected >= 0 && c.selected < int(c.items.size()) ? c.items[size_t(c.selected)].value : "")
                                                         : v.titulo + std::to_string(int(v.tela)) + "|" + std::to_string(v.selecionado));
            if (capDir && *capDir && alfa >= 1.f && k != lastCapture_) lastCapture_ = k, capture = true;
        } else if (menu_.is_open()) {
            const bs::MenuView v = menu_.view();
            const auto&        l = overlay_.layer(v, uint32_t(w), uint32_t(h), area.x, area.y, area.w, area.h);
            out[1] = {&l, uint32_t(w), uint32_t(h), overlay_.version()};
            // diagnostico: BS_MENU_CAPTURA=<pasta> grava a imagem APRESENTADA (jogo + legendas + menu) a cada mudanca do menu
            static const char* capDir = std::getenv("BS_MENU_CAPTURA");
            const std::string  k      = v.title + "|" + std::to_string(v.selected) + "|" + v.prompt +
                                  (v.selected >= 0 && v.selected < int(v.items.size()) ? v.items[size_t(v.selected)].value : "");
            if (capDir && *capDir && k != lastCapture_) lastCapture_ = k, capture = true;
        }
        if (agora < toastUntil_ && !toastText_.empty()) {  // na faixa de cima: as legendas e o rodape do menu ficam livres
            if (const auto* l = toast_.layer(toastText_, uint32_t(w), uint32_t(h), area.x, area.y, area.w, area.h * bs::kToastBand)) {
                out[2] = {l, uint32_t(w), uint32_t(h), toast_.version()};
                if (toastText_ != lastToast_) {
                    lastToast_ = toastText_;
                    std::fprintf(stderr, "[aviso] %s\n", bs::platform::to_utf8(toastText_).c_str());
                    static const char* capDir = std::getenv("BS_MENU_CAPTURA");
                    if (capDir && *capDir) capture = true;
                }
            }
        } else {
            lastToast_.clear();
        }
        outW_ = w, outH_ = h;
    }
    // o shader de mod escolhido falhou depois de aplicado (perda do dispositivo, recarga recusada): desativado e gravado
    void shader_failed(const std::string& why) {
        const std::string name = applied_.graphics.shader;
        std::fprintf(stderr, "[menu] shader %s desativado: %s\n", name.empty() ? "?" : name.c_str(), why.c_str());
        if (!name.empty()) menu_.mark_shader_invalid(name, why);
    }

    void captured(const std::vector<uint32_t>& img, int w, int h) {
        static const char* capDir = std::getenv("BS_MENU_CAPTURA");
        if (!capDir || !*capDir || w <= 0 || h <= 0 || img.size() < size_t(w) * h) return;
        bs::GameFrame f;
        f.argb = img, f.width = uint32_t(w), f.height = uint32_t(h);
        char name[48];
        std::snprintf(name, sizeof name, "menu_%03d.bmp", ++captures_);
        std::error_code ec;
        fs::create_directories(capDir, ec);
        writeBmp(fs::path(capDir) / name, f);
    }

    // As preferencias que ja valem na partida (no inicio e a cada mudanca do menu); `start` = so aplica, sem gravar.
    // N9.5 fase 1: o quadro largo ativo (0 = 4:3): a janela desenha a imagem larga e poe as camadas no 4:3 central
    uint32_t wide_width() const { return wide_; }
    const bs::native::settings::GraphicsSettings& applied() const { return applied_.graphics; }
    void     set_wide_frame(bool allowed) { wideAllowed_ = allowed; }
    void     set_aspect_override() { aspectOverride_ = true; }
    void     set_ssao_override() { ssaoOverride_ = true; }  // N9.6 fase 1: --ssao nao vai para o graficos.toml
    void     set_ssao_quality_override() { ssaoQualityOverride_ = true; }  // nem --ssao-qualidade
    void     set_light_override() { lightOverride_ = true; }  // nem --iluminacao (N9.6 fase 3)
    void     set_shadows_override() { shadowsOverride_ = true; }  // nem --sombras (N9.6 fase 4)
    void     set_water_override() { waterOverride_ = true; }  // nem --agua (N9.7)
    void     set_filter_override() { filterOverride_ = true; }  // nem --filtragem (N9.8 fase 8.1)
    void     set_hd_override() { hdOverride_ = true; }  // nem --texturas-hd (N9.8 fase 8.2)
    void     set_aa_override() { aaOverride_ = true; }  // nem --antialiasing (N9.8 fase 8.3)
    // antes do apply(prefs, true): a --resolucao-interna e o limite 4:3 da GPU (VulkanStats::max_internal_height)
    void     set_internal_height_override(uint32_t h, uint32_t gpuMax) { heightOverride_ = h, gpuMax_ = (std::max)(480u, gpuMax); }
    // a apresentacao recuou para o SDL (sem slots): o quadro largo deixa de existir nesta execucao
    // N9.5 fase 5B: tambem quando o Vulkan desiste (o render fica no software ate o fim da sessao, 4:3)
    void drop_wide(const char* why = "a apresentacao SDL nao desenha o quadro largo") {
        if (!wideAllowed_) return;
        wideAllowed_ = false, wide_ = 0;
        menu_.set_wide_frame_available(false);  // N9.5 fase 5: o menu mostra 4:3 (16:9 indisponivel)
        host_.setWideWidth(0);  // a largura antes da altura (que pode subir)
        std::fprintf(stderr, "[menu] proporcao: 4:3 (%s)\n", why);
        // revisao Codex 20261110-011045: a altura e os efeitos do 4:3 voltam (a escolha inteira, se o limite do 16:9 a
        // reduzia; o CRT pela altura em uso), pelo mesmo caminho do menu
        apply(applied_, false);
    }

    void apply(const bs::Preferences& p, bool start) {
        const bs::Preferences old = applied_;
        applied_                  = p;
        // legendas: estilo na camada; idioma (ou desligadas) no jogo (falas e filmes)
        bs::native::video::OverlayStyle s;
        s.scale = float(p.subtitles.size_pct) / 100.0f, s.outline = p.subtitles.outline, s.box = p.subtitles.box;
        style_ = s, styleDirty_ = true;
        if (start || p.subtitles.effective_language() != old.subtitles.effective_language())
            host_.setSubtitleLanguage(p.subtitles.effective_language()),
                bs::native::text::TextEngine::shared().set_language(p.subtitles.language);  // a forma dos ideogramas
        host_.setSubtitleSpeaker(p.subtitles.speaker);  // "Nome: texto" quando o pacote diz quem fala
        // audio (nativo): os tres barramentos com o volume geral
        if (start || !(p.audio == old.audio)) host_.setVolumes(p.audio.gain_music(), p.audio.gain_voices(), p.audio.gain_effects());
        // graficos que ja existem: renderizador, V-Sync, modo e tamanho da janela
        const auto& g = p.graphics;
        if (!start && g.vulkan != old.graphics.vulkan)
            host_.setRenderer(g.vulkan ? bs::RenderProvider::Native : bs::RenderProvider::Software);
        // N9.5 fase 5A: a proporcao em uso pela regra pura (graphics_settings: effective_aspect); a troca vale na hora (D5-2)
        const st::Capabilities& caps = menu_.capabilities();
        const uint32_t          w    = st::effective_aspect(g, caps, editionProfile().wide_frame) == st::Aspect::Wide16x9
                                           ? bs::native::render::kWideWidth
                                           : 0;
        // N9.5 fase 5B: a resolucao interna (so o Vulkan; o software desenha na do jogo) com o limite da proporcao em uso
        // (max_height_wide no quadro largo): a escolha fica, a altura em uso desce pelos degraus do menu ate caber, e volta ao
        // sair do 16:9. A --resolucao-interna vale ate o jogador mudar a resolucao no menu.
        if (!start && (g.resolution != old.graphics.resolution || g.scale_pct != old.graphics.scale_pct)) heightOverride_ = 0;
        const uint32_t wanted = heightOverride_ ? heightOverride_ : st::internal_height(g);
        const uint32_t limit  = heightOverride_ ? st::max_internal_height(w ? st::Aspect::Wide16x9 : st::Aspect::Original4x3, gpuMax_, 4320)
                                : w && caps.max_height_wide ? caps.max_height_wide
                                                            : caps.max_height;
        const uint32_t height = g.vulkan ? st::effective_internal_height(wanted, limit) : 480;
        const bool     wideChanged = start || w != wide_, heightChanged = start || height != appliedHeight_;
        // a ordem dos dois pedidos (a thread do jogo atende cada um no VBlank seguinte): a altura que desce vai antes do
        // alargamento, a que sobe depois dele; assim nenhum render usa o alvo largo com a altura do 4:3 acima do limite
        // N7c (secao 21): efeitos de imagem na apresentacao (so a imagem do jogo; desligados = nenhum passe)
        if (pres_.p) {
            bs::PostSpec ps;
            ps.color = g.color, ps.brightness = g.brightness, ps.contrast = g.contrast, ps.gamma = g.gamma, ps.saturation = g.saturation;
            ps.tonemap = g.tonemap, ps.exposure = g.exposure, ps.highlights = g.highlights, ps.toneShadows = g.tone_shadows;
            ps.sharpen = g.sharpen;
            ps.bloom = g.bloom, ps.bloomThreshold = g.bloom_threshold, ps.bloomRadius = g.bloom_radius, ps.bloomStrength = g.bloom_strength;
            // revisao Codex 20261110-011045: pela altura em uso (o limite do 16:9 pode reduzi-la abaixo de 1080)
            ps.crt = g.crt && g.vulkan && height >= st::kCrtMinHeight;
            ps.crtScanlines = g.crt_scanlines, ps.crtMask = g.crt_mask, ps.crtVignette = g.crt_vignette;
            ps.areaFilter = g.vulkan && g.antialiasing != st::Antialiasing::Original;  // N9.8 fase 8.3 (A1)
            ps.hudMask    = g.vulkan && editionProfile().post_hud_mask;                 // N9.8 fase 8.4
#if BS_VALIDACAO
            if (hudMaskEnv() == 0) ps.hudMask = false;  // so validacao: BS_HUD_MASCARA=0, os efeitos como antes (comparacao)
#endif
            for (const auto& pkg : shaders_)
                if (pkg.error.empty() && pkg.name == g.shader) {
                    ps.shader = &pkg;
                    for (const auto& q : pkg.params) {
                        const auto it = g.shader_params.find(q.name);
                        ps.shaderParams.push_back(it != g.shader_params.end() ? it->second : q.def);
                    }
                }
            if (start || !(ps == post_)) {
                post_ = ps;
                if (const std::string why = pres_.p->set_post(ps); !why.empty()) {
                    std::fprintf(stderr, "[menu] shader %s desativado: %s\n", g.shader.c_str(), why.c_str());
                    menu_.mark_shader_invalid(g.shader, why);  // o proximo update aplica e grava sem ele
                }
            }
        }
        // N9.5 fase 1: o quadro largo (so a Remastered com o Vulkan; o software e a Original ficam em 4:3)
        const bool heightFirst = heightChanged && height < appliedHeight_;
        auto sendHeight = [&] {
            appliedHeight_ = height;
            host_.setRenderScale(float(height) / 480.f);
            if (height < wanted && g.vulkan)
                std::fprintf(stderr, "[menu] resolucao interna: %u pedida, %u em uso (limite da GPU %s)\n", wanted, height,
                             w ? "para o quadro largo" : "");
        };
        if (heightFirst) sendHeight();
        if (wideChanged) {
            wide_ = w;
            host_.setWideWidth(w);
            if (w || !start) std::fprintf(stderr, "[menu] proporcao: %s\n", w ? "16:9 (quadro largo)" : "4:3");
        }
        if (heightChanged && !heightFirst) sendHeight();
        if (start || g.vulkan != old.graphics.vulkan || g.water != old.graphics.water)
            host_.setWaterQuality(g.vulkan ? uint32_t(g.water) : 0);
        // N9.8 fase 8.1: a filtragem (clamp_to ja a leva ao original sem o recurso: a Original e o software)
        if (start || g.vulkan != old.graphics.vulkan || g.filter != old.graphics.filter || g.anisotropy != old.graphics.anisotropy)
            host_.setFiltering(g.vulkan ? uint32_t(g.filter) : 0, g.anisotropy);
        if (start || g.vulkan != old.graphics.vulkan || g.antialiasing != old.graphics.antialiasing)  // N9.8 fase 8.3 (A2)
            host_.setEdgeAntialiasing(g.vulkan && g.antialiasing == st::Antialiasing::Edges);
        if (editionProfile().hd_textures && (start || g.widescreen_movies != old.graphics.widescreen_movies))
            bs::transitional::video::set_widescreen_movie_preference(g.widescreen_movies);
        if (start || g.vulkan != old.graphics.vulkan || g.hd_textures != old.graphics.hd_textures)  // N9.8 fase 8.2
            host_.setHdTextures(g.vulkan && g.hd_textures);
        // N9.6 fase 1: a oclusao ambiente (clamp_to ja a desliga sem o recurso: a Original e o recuo para o SDL)
        if (start || g.ssao != old.graphics.ssao || g.ssao_quality != old.graphics.ssao_quality || g.vulkan != old.graphics.vulkan)
            host_.setAmbientOcclusion(g.vulkan && g.ssao, uint32_t(g.ssao_quality));
        if (start || g.shadows != old.graphics.shadows || g.vulkan != old.graphics.vulkan)  // N9.6 fase 4
            host_.setShadows(g.vulkan && g.shadows == st::Shadows::Enhanced);
        if (start || g.lighting != old.graphics.lighting || g.vulkan != old.graphics.vulkan)  // N9.6 fase 3
            host_.setLighting(g.vulkan && g.lighting);
        if ((start || g.vsync != old.graphics.vsync) && pres_.p) pres_.p->set_vsync(g.vsync);
        if (start || g.window != old.graphics.window || g.window_w != old.graphics.window_w || g.window_h != old.graphics.window_h) {
            if (!applyWindow(g)) {  // o SDL recusou: nunca fica sem imagem
                std::fprintf(stderr, "[menu] modo de tela recusado (%s): ", SDL_GetError());
                if (start) {  // o salvo nao serve: janela no tamanho padrao, e o arquivo fica como estava
                    std::fprintf(stderr, "janela\n");
                    applied_.graphics.window = st::WindowMode::Windowed, applied_.graphics.window_w = applied_.graphics.window_h = 0;
                    confirmed_ = applied_.graphics;
                    applyWindow(applied_.graphics);
                } else {
                    std::fprintf(stderr, "a configuracao anterior volta\n");
                    menu_.cancel_display();  // o proximo update aplica a anterior
                }
            }
        }
        // N7c: camera livre (o GameHost ja comecou com ela; a troca de modo instala ou desinstala na thread do jogo)
        if (!start && !(p.camera == old.camera)) host_.setCamera(p.camera);
        if (start) return;
        // um item da linha de comando mudado no menu deixa de ser so desta execucao
        if (g.vulkan != old.graphics.vulkan) renderOverride_ = false;
        if (g.aspect != old.graphics.aspect) aspectOverride_ = false;  // N9.5 fase 5A: escolhida no menu, deixa de ser da linha de comando
        if (p.camera.mode != old.camera.mode) cameraOverride_ = false;
        if (p.subtitles.enabled != old.subtitles.enabled || p.subtitles.language != old.subtitles.language) subtitleOverride_ = false;
        // N9.8 (revisao Codex 20261113-135423): a filtragem, as texturas HD e o antialiasing mudados no menu tambem
        if (g.filter != old.graphics.filter || g.anisotropy != old.graphics.anisotropy) filterOverride_ = false;
        if (g.hd_textures != old.graphics.hd_textures) hdOverride_ = false;
        if (g.antialiasing != old.graphics.antialiasing) aaOverride_ = false;
        persist();
    }

    const bs::native::video::OverlayStyle& subtitle_style() const { return style_; }

    // O que vai para os arquivos: a configuracao aplicada, menos o que ainda nao e escolha do jogador (a tela sem
    // confirmacao e as opcoes da linha de comando que ele nao mudou). So grava os grupos que mudaram (atomico).
    void persist() {
        bs::Preferences d = persisted_;
        d.audio           = applied_.audio;
        d.graphics        = applied_.graphics;
        st::keep_marks(d.graphics, persisted_.graphics);  // "Restaurar padroes" zera as marcas do menu
        d.graphics.window = confirmed_.window, d.graphics.window_w = confirmed_.window_w, d.graphics.window_h = confirmed_.window_h;
        d.graphics.resolution = confirmed_.resolution, d.graphics.scale_pct = confirmed_.scale_pct;
        if (renderOverride_) d.graphics.vulkan = persisted_.graphics.vulkan;
        if (ssaoOverride_) d.graphics.ssao = persisted_.graphics.ssao;  // N9.6 fase 1
        if (ssaoQualityOverride_) d.graphics.ssao_quality = persisted_.graphics.ssao_quality;
        if (lightOverride_) d.graphics.lighting = persisted_.graphics.lighting;  // N9.6 fase 3
        if (shadowsOverride_) d.graphics.shadows = persisted_.graphics.shadows;  // N9.6 fase 4
        if (waterOverride_) d.graphics.water = persisted_.graphics.water;  // N9.7
        if (filterOverride_) d.graphics.filter = persisted_.graphics.filter, d.graphics.anisotropy = persisted_.graphics.anisotropy;
        if (aaOverride_) d.graphics.antialiasing = persisted_.graphics.antialiasing;  // N9.8 fase 8.3
        // N9.8 fase 8.2: sem pacote nesta execucao (a opcao nao existe) a escolha do arquivo fica para quando ele voltar
        if (hdOverride_ || !menu_.capabilities().features.hd_textures) d.graphics.hd_textures = persisted_.graphics.hd_textures;
        // N9.5 fase 5A (D5-2, D5-4): a ultima proporcao aplicada de fato; a do arquivo na Original, com --proporcao ou
        // quando a escolha nao valeu (software, recuo para o SDL)
        d.graphics.aspect = st::aspect_for_file(applied_.graphics.aspect, wide_ ? st::Aspect::Wide16x9 : st::Aspect::Original4x3,
                                                persisted_.graphics.aspect,
                                                st::aspect_choice(applied_.graphics, menu_.capabilities(), editionProfile().wide_frame),
                                                aspectOverride_);
        d.subtitles = applied_.subtitles;
        if (subtitleOverride_) d.subtitles.enabled = persisted_.subtitles.enabled, d.subtitles.language = persisted_.subtitles.language;
        d.camera = bs::native::edition::for_file(applied_.camera, persisted_.camera, editionProfile());
        if (cameraOverride_) d.camera.mode = persisted_.camera.mode;
        d.recording = applied_.recording;
        std::string err;
        bool        wrote = false;
        if (!(d.graphics == persisted_.graphics)) wrote = true, st::write_graphics(dir_, d.graphics, &err) || log(err);
        if (!(d.audio == persisted_.audio)) wrote = true, st::write_audio(dir_, d.audio, &err) || log(err);
        if (!(d.subtitles == persisted_.subtitles)) wrote = true, st::write_subtitles(dir_, d.subtitles, &err) || log(err);
        if (!(d.camera == persisted_.camera)) wrote = true, st::write_camera(dir_, d.camera, &err) || log(err);  // so a secao [camera]
        if (!(d.recording == persisted_.recording)) wrote = true, st::write_recording(dir_, d.recording, &err) || log(err);
        persisted_ = d;
        if (wrote) std::fprintf(stderr, "[menu] preferencias gravadas em %s\n", utf8(dir_).c_str());
    }

private:
    bs::GameHost&                     host_;
    ni::InputSystem&                  input_;
    SDL_Window*                       window_;
    PresenterRef&                     pres_;
    fs::path                          dir_;
    std::vector<bs::native::render::PostShaderPackage> shaders_;  // mods\shaders (validos e invalidos)
    bs::PostSpec                      post_;

public:
    void set_speakers_available(bool on) { menu_.set_speakers_available(on); }
    void set_shaders(std::vector<bs::native::render::PostShaderPackage> pkgs) {
        shaders_ = std::move(pkgs);
        std::vector<bs::ShaderChoice> choices;
        for (const auto& p : shaders_) {
            bs::ShaderChoice c;
            c.name = p.name, c.description = p.description, c.error = p.error;
            for (const auto& q : p.params) c.params.push_back({q.name, q.label, q.min, q.max, q.def, q.step});
            choices.push_back(std::move(c));
        }
        menu_.set_shaders(std::move(choices));
    }

private:
    bs::SettingsMenu                  menu_;
    bs::MenuOverlay                   overlay_;
    bs::Preferences                   applied_, persisted_;
    bool                              renderOverride_ = false, subtitleOverride_ = false, cameraOverride_ = false;
    // N9.5 fase 1: o quadro largo (16:9 hor+) pode existir (Remastered + Vulkan direta), o ativo (0 = 4:3) e se a
    // proporcao veio da linha de comando (so nesta execucao)
    bool                              wideAllowed_ = false, aspectOverride_ = false, ssaoOverride_ = false,
                                      ssaoQualityOverride_ = false, lightOverride_ = false,
                                      shadowsOverride_ = false, waterOverride_ = false, filterOverride_ = false,
                                      hdOverride_ = false, aaOverride_ = false;
    uint32_t                          wide_ = 0;
    // N9.5 fase 5B: a --resolucao-interna (0 = a do graficos.toml; so nesta execucao) e a altura interna enviada ao jogo
    uint32_t                          heightOverride_ = 0, appliedHeight_ = 0, gpuMax_ = 480;
    st::GraphicsSettings              confirmed_;  // a ultima tela aceita (a que vai para o arquivo)

    static bool sameDisplay(const st::GraphicsSettings& a, const st::GraphicsSettings& b) {
        return a.window == b.window && a.window_w == b.window_w && a.window_h == b.window_h && a.resolution == b.resolution &&
               a.scale_pct == b.scale_pct;
    }
    static bool log(const std::string& e) {
        std::fprintf(stderr, "[menu] %s\n", e.c_str());
        return true;
    }
    bs::native::video::OverlayStyle   style_;
    bool                              styleDirty_ = true;
    bool                              enabled_    = true;

public:
    void disable() { enabled_ = false; }  // modo espectador: o roteiro controla, sem menu

private:
    // ---- N9.2: Remastered (docs/N9-2-INTERFACE.md) ----
    enum class Fase : uint8_t { Nada, Agindo, Saindo, Reiniciando, Salvando, Salvo };
    bool                              remaster_ = false;
    fs::path                          savesRoot_;
    bs::remaster::Interface           ui_;
    bs::remaster::Desenho             desenho_;
    Fase                              fase_ = Fase::Nada;
    double                            desde_ = 0, ultimoQuadroTitulo_ = -10;
    uint64_t                          quadrosVistos_ = 0;
    bool                              tituloAtivo_ = false, remPausado_ = false;
    int                               carregarDepois_ = -1;  // Carregar pela pausa: o arquivo, depois do reinicio
    bool                              pediuMenu_ = false;     // o "PRESS START" ja foi pedido (5 -> 6)
    uint64_t                          saveVez_ = 0;          // o ultimo pedido de save do jogo que abriu a lista
    // fade (segundos): entrada e saida da interface
    static constexpr double           kFade = 0.25;
    bool                              eraAberta_ = false;
    double                            abertoEm_ = 0, fechouEm_ = -10;
    bs::remaster::Vista               ultimaVista_;

    const char* T(const char* pt, const char* en) const { return bs::ui_text(menu_.lang(), pt, en); }
    std::vector<bs::remaster::Perfil> perfis() const { return listarPerfis(savesRoot_); }
    void pausar(bool on) {
        if (on) input_.release_keyboard();  // o que estava apertado solta (o jogo fica parado)
        host_.setPaused(on), remPausado_ = on;
    }
    // O titulo original continua animado por baixo (o logotipo e a personagem): o jogo NAO pausa. No estado 6 (menu do
    // titulo aberto) ele nao cai na demonstracao (medido: 3200 passos parado no 6); as opcoes originais ficam sob a faixa.
    void abrirInicial() {
        input_.release_keyboard();
        ui_.abrir_inicial(perfis());
        std::fprintf(stderr, "[remaster] menu inicial (titulo no estado 6)\n");
    }
    void abrirPausa() {
        ui_.abrir_pausa(perfis());
        pausar(true);
        std::fprintf(stderr, "[remaster] pausa no VBlank %llu\n", static_cast<unsigned long long>(host_.vblanks()));
    }
    // A navegacao vai para as configuracoes (se abertas) ou para as telas da Remastered
    void navegar(bs::MenuAction a, double now) {
        if (menu_.is_open()) act(a, now);
        else ui_.input(a);
    }

    bool remasterEvent(const SDL_Event& e) {
        const double now = SDL_GetTicks() / 1000.0;
        const bool   down = e.type == SDL_EVENT_KEY_DOWN || e.type == SDL_EVENT_GAMEPAD_BUTTON_DOWN;
        if (!ui_.aberta()) {
            // pausa: Esc ou View/Back durante o jogo (no titulo, o menu inicial abre sozinho no "PRESS START")
            const bool pede = (e.type == SDL_EVENT_KEY_DOWN && e.key.key == SDLK_ESCAPE && !e.key.repeat) ||
                              (e.type == SDL_EVENT_GAMEPAD_BUTTON_DOWN && e.gbutton.button == SDL_GAMEPAD_BUTTON_BACK);
            if (pede && !tituloAtivo_ && fase_ == Fase::Nada) {
                input_.release_keyboard();
                abrirPausa();
                return true;
            }
            return false;
        }
        // com o controle virtual (testes), o mouse fisico nao mexe na selecao: o teste nao depende de onde o ponteiro esta
        static const bool semMouse = std::getenv("BS_CONTROLE_VIRTUAL") != nullptr;
        if (semMouse && (e.type == SDL_EVENT_MOUSE_MOTION || e.type == SDL_EVENT_MOUSE_BUTTON_DOWN || e.type == SDL_EVENT_MOUSE_WHEEL))
            return true;
        // e so o controle virtual: um controle de verdade ligado no computador nao mexe no teste
        if (semMouse && (e.type == SDL_EVENT_GAMEPAD_BUTTON_DOWN || e.type == SDL_EVENT_GAMEPAD_BUTTON_UP ||
                         e.type == SDL_EVENT_GAMEPAD_AXIS_MOTION)) {
            const char* nome = SDL_GetGamepadNameForID(e.type == SDL_EVENT_GAMEPAD_AXIS_MOTION ? e.gaxis.which : e.gbutton.which);
            if (!nome || std::strcmp(nome, "Controle virtual") != 0) return true;
        }
        if (menu_.is_open() && captureEvent(e)) return true;
        switch (e.type) {
        case SDL_EVENT_KEY_DOWN:
            switch (e.key.key) {
            case SDLK_UP: navegar(bs::MenuAction::Up, now); break;
            case SDLK_DOWN: navegar(bs::MenuAction::Down, now); break;
            case SDLK_LEFT: navegar(bs::MenuAction::Left, now); break;
            case SDLK_RIGHT: navegar(bs::MenuAction::Right, now); break;
            case SDLK_RETURN:
            case SDLK_KP_ENTER:
            case SDLK_SPACE: navegar(bs::MenuAction::Confirm, now); break;
            case SDLK_ESCAPE:
            case SDLK_BACKSPACE: navegar(bs::MenuAction::Back, now); break;
            default: break;
            }
            return true;
        case SDL_EVENT_GAMEPAD_BUTTON_DOWN:
            switch (e.gbutton.button) {
            case SDL_GAMEPAD_BUTTON_DPAD_UP: navegar(bs::MenuAction::Up, now), hold(bs::MenuAction::Up, now); break;
            case SDL_GAMEPAD_BUTTON_DPAD_DOWN: navegar(bs::MenuAction::Down, now), hold(bs::MenuAction::Down, now); break;
            case SDL_GAMEPAD_BUTTON_DPAD_LEFT:
            case SDL_GAMEPAD_BUTTON_LEFT_SHOULDER: navegar(bs::MenuAction::Left, now), hold(bs::MenuAction::Left, now); break;
            case SDL_GAMEPAD_BUTTON_DPAD_RIGHT:
            case SDL_GAMEPAD_BUTTON_RIGHT_SHOULDER: navegar(bs::MenuAction::Right, now), hold(bs::MenuAction::Right, now); break;
            case SDL_GAMEPAD_BUTTON_SOUTH:
            case SDL_GAMEPAD_BUTTON_START: navegar(bs::MenuAction::Confirm, now); break;
            case SDL_GAMEPAD_BUTTON_EAST:
            case SDL_GAMEPAD_BUTTON_BACK: navegar(bs::MenuAction::Back, now); break;
            default: break;
            }
            return true;
        case SDL_EVENT_GAMEPAD_BUTTON_UP: held_ = -1; return false;  // soltar chega ao jogo (nada preso ao voltar)
        case SDL_EVENT_KEY_UP: return false;
        case SDL_EVENT_GAMEPAD_AXIS_MOTION:
            if (e.gaxis.axis == SDL_GAMEPAD_AXIS_LEFTX || e.gaxis.axis == SDL_GAMEPAD_AXIS_LEFTY) {
                const float v = float(e.gaxis.value) / 32767.0f;
                const bool  y = e.gaxis.axis == SDL_GAMEPAD_AXIS_LEFTY;
                stick_[y ? 1 : 0] = v;
                const int            dir = std::fabs(v) > 0.6f ? (v > 0 ? 1 : -1) : 0;
                const bs::MenuAction a   = y ? (dir > 0 ? bs::MenuAction::Down : bs::MenuAction::Up)
                                             : (dir > 0 ? bs::MenuAction::Right : bs::MenuAction::Left);
                if (dir && held_ != int(a)) navegar(a, now), hold(a, now);
                if (!dir && std::fabs(stick_[0]) < 0.6f && std::fabs(stick_[1]) < 0.6f) held_ = -1;
            }
            // o eixo e estado: chega ao jogo sempre (revisao Codex 20261104-222855), senao o valor de antes da pausa ficaria
            // preso ao voltar. Na pausa o jogo esta parado; no titulo ele so mexe o cursor original, que nao e desenhado e
            // que a acao nativa grava
            return false;
        case SDL_EVENT_MOUSE_MOTION:
            if (menu_.is_open()) {
                if (const auto h = desenho_.config_em(px(e.motion.x), py(e.motion.y))) menu_.select(h->item);
            } else if (const auto i = desenho_.item_em(px(e.motion.x), py(e.motion.y))) ui_.selecionar(*i);
            return true;
        case SDL_EVENT_MOUSE_BUTTON_DOWN:
            if (e.button.button == SDL_BUTTON_RIGHT) navegar(bs::MenuAction::Back, now);
            else if (e.button.button == SDL_BUTTON_LEFT) {
                if (menu_.is_open()) {
                    if (!menu_.view().prompt.empty()) act(bs::MenuAction::Confirm, now);
                    else if (const auto h = desenho_.config_em(px(e.button.x), py(e.button.y))) {
                        if (h->part == bs::MenuHit::Part::Decrease) menu_.adjust(h->item, -1, now);
                        else if (h->part == bs::MenuHit::Part::Increase) menu_.adjust(h->item, +1, now);
                        else menu_.select(h->item), act(bs::MenuAction::Confirm, now);
                    }
                } else if (const auto i = desenho_.item_em(px(e.button.x), py(e.button.y))) {
                    ui_.selecionar(*i), ui_.input(bs::MenuAction::Confirm);
                }
            }
            return true;
        case SDL_EVENT_MOUSE_WHEEL: navegar(e.wheel.y > 0 ? bs::MenuAction::Up : bs::MenuAction::Down, now); return true;
        default: return down;
        }
    }

    void remasterUpdate(double now) {
        namespace rm = bs::remaster;
        const rm::EstadoTitulo st = rm::EntradaTitulo::get().estado();
        if (st.quadros != quadrosVistos_) quadrosVistos_ = st.quadros, ultimoQuadroTitulo_ = now;
        // o titulo esta rodando: quadros dele recentes (com o jogo parado, vale o que era antes de parar)
        if (!host_.paused()) tituloAtivo_ = st.noTitulo && now - ultimoQuadroTitulo_ < 0.5;
        ui_.set_idioma(menu_.lang());
        if (held_ >= 0 && now >= nextRepeat_ && ui_.aberta() && !menu_.is_open()) ui_.input(bs::MenuAction(held_)), nextRepeat_ = now + 0.12;
        {  // 2026-11-25: o save nativo nos pontos de save (app/remaster/save_nativo.h)
            const rm::EstadoSave sv = rm::SaveNativo::get().estado();
            if (sv.aguardando && sv.vez != saveVez_ && fase_ == Fase::Nada) {
                saveVez_ = sv.vez;
                if (menu_.is_open()) menu_.close();
                input_.release_keyboard();
                ui_.abrir_salvar(perfis());
                std::fprintf(stderr, "[remaster] save: lista nativa aberta\n");
            } else if (!sv.aguardando && fase_ == Fase::Nada && ui_.tela() == rm::Tela::Salvar) {
                ui_.fechar();  // o jogo saiu do fluxo de save sem a lista (reproducao)
            }
        }
        switch (fase_) {
        case Fase::Nada:
            if (!ui_.aberta() && tituloAtivo_ && !st.ocupado) {
                // no "PRESS START" o ponto de entrada abre o menu do titulo (como o START); com ele aberto, o menu nativo
                if (st.estado == 5 && !pediuMenu_) rm::EntradaTitulo::get().pedir(rm::Acao::AbrirMenu), pediuMenu_ = true;
                else if (st.estado == 6) abrirInicial(), pediuMenu_ = false;
            }
            if (!tituloAtivo_) pediuMenu_ = false;
            break;
        case Fase::Agindo:  // o pedido foi feito: espera o ponto de entrada terminar
            if (st.resultado < 0 || now - desde_ > 40) {
                if (!ui_.aberta()) ui_.abrir_inicial(perfis());
                ui_.erro(T("N\xC3\xA3o foi poss\xC3\xADvel carregar este perfil. O arquivo pode estar danificado ou n\xC3\xA3o ser deste jogo.",
                           "This profile could not be loaded. The file may be damaged or not belong to this game."));
                fase_ = Fase::Nada;
            } else if (st.resultado > 0 && !st.ocupado) {
                if (ui_.aberta()) fase_ = Fase::Saindo, desde_ = now;  // a tela de espera do load fecha quando o titulo para
                else fase_ = Fase::Nada;                                 // novo jogo: o fade original ja esta a vista
            }
            break;
        case Fase::Saindo:  // a acao valeu: o titulo termina por baixo da tela de espera; ela fecha quando ele para
            if (now - ultimoQuadroTitulo_ > 0.35 || now - desde_ > 20) ui_.fechar(), fase_ = Fase::Nada;
            break;
        case Fase::Salvando: {  // a gravacao pedida: espera o jogo terminar
            const rm::EstadoSave sv = rm::SaveNativo::get().estado();
            if (sv.ocupado || sv.resultado == 0) {
                if (now - desde_ > 40) ui_.erro(T("O jogo n\xC3\xA3o terminou de gravar.", "The game did not finish saving.")), fase_ = Fase::Nada;
            } else if (sv.resultado == 1) {
                ui_.aguardar(bs::ui_fill(T("Jogo salvo no perfil {0}.", "Game saved to profile {0}."), std::to_string(sv.arquivo + 1)));
                fase_ = Fase::Salvo, desde_ = now;
            } else {
                ui_.erro(T("N\xC3\xA3o foi poss\xC3\xADvel gravar. Verifique o espa\xC3\xA7o em disco e tente de novo no ponto de save.",
                           "The game could not be saved. Check the free disk space and try again at the save point."));
                fase_ = Fase::Nada;
            }
            break;
        }
        case Fase::Salvo:  // a confirmacao fica um instante e a lista some
            if (now - desde_ > 1.2) ui_.fechar(), fase_ = Fase::Nada;
            break;
        case Fase::Reiniciando:  // depois do reinicio, com o titulo no "PRESS START": o load pedido ou o menu inicial
            if (tituloAtivo_ && st.estado == 5) {
                if (carregarDepois_ >= 0) {
                    rm::EntradaTitulo::get().pedir(rm::Acao::Carregar, carregarDepois_);
                    carregarDepois_ = -1, fase_ = Fase::Agindo, desde_ = now;
                } else {
                    fase_ = Fase::Nada;  // o menu inicial abre na proxima volta
                }
            }
            break;
        }
        if (const auto s = ui_.tomar()) executar(*s, now);
    }

    void executar(const bs::remaster::Saida& s, double now) {
        namespace rm = bs::remaster;
        switch (s.pedido) {
        case rm::Pedido::NovoJogo:
            ui_.fechar();  // a interface sai em fade e o fade original do titulo aparece (o NEW GAME do jogo)
            rm::EntradaTitulo::get().pedir(rm::Acao::NovoJogo);
            fase_ = Fase::Agindo, desde_ = now;
            break;
        case rm::Pedido::Carregar: {
            const std::string txt = bs::ui_fill(T("Carregando o perfil {0}...", "Loading profile {0}..."), std::to_string(s.arquivo + 1));
            if (ui_.na_pausa()) {  // a partida acaba: o jogo reinicia e carrega no titulo, coberto pela tela de espera
                ui_.abrir_inicial(perfis());
                ui_.aguardar(txt);
                carregarDepois_ = s.arquivo;
                remPausado_     = false;
                host_.restart();
                fase_ = Fase::Reiniciando, desde_ = now;
            } else {
                ui_.aguardar(txt);
                rm::EntradaTitulo::get().pedir(rm::Acao::Carregar, s.arquivo);
                fase_ = Fase::Agindo, desde_ = now;
            }
            break;
        }
        case rm::Pedido::Salvar:
            rm::SaveNativo::get().pedir(rm::Acao::Salvar, s.arquivo);
            ui_.aguardar(bs::ui_fill(T("Gravando no perfil {0}...", "Saving to profile {0}..."), std::to_string(s.arquivo + 1)));
            fase_ = Fase::Salvando, desde_ = now;
            break;
        case rm::Pedido::CancelarSave:
            rm::SaveNativo::get().pedir(rm::Acao::CancelarSave);
            ui_.fechar();
            break;
        case rm::Pedido::Retomar:
            ui_.fechar();
            pausar(false);
            break;
        case rm::Pedido::Gravacao:  // o problema se grava jogando: a partida continua
            recordToggle_ = true;
            ui_.fechar();
            pausar(false);
            break;
        case rm::Pedido::Configuracoes: menu_.open(); break;
        case rm::Pedido::MenuPrincipal:
            ui_.fechar();
            carregarDepois_ = -1, remPausado_ = false;
            host_.restart();  // a abertura do jogo aparece de novo; o menu inicial volta no "PRESS START"
            fase_ = Fase::Reiniciando, desde_ = now;
            std::fprintf(stderr, "[remaster] menu principal: o jogo reiniciou\n");
            break;
        case rm::Pedido::Sair: quitGame(); break;
        default: break;
        }
    }

public:

private:
    int                               outW_ = 0, outH_ = 0;
    int                               held_ = -1, captures_ = 0;
    bool                              hostPaused_ = false;  // o jogo esta pausado por este menu
    std::string                       lastCapture_;
    double                            nextRepeat_ = 0;
    float                             stick_[2] = {};

    // ---- Issue 12: remapear pelo menu (native/platform/input_remap.h) e sair do jogo ----
    bs::ControlsInfo::Lock            keyboardLock_ = bs::ControlsInfo::Lock::None, gamepadLock_ = bs::ControlsInfo::Lock::None;
    std::string                       padGuid_;  // o controle usado por ultimo no menu (vazio: o jogador 1)
    std::map<std::pair<SDL_JoystickID, int>, bool> triggers_;  // gatilhos apertados (so a passagem da metade conta)

    // ---- gravacao de problema pelo controle (app/atalho_gravacao.h) ----
    static constexpr double           kToastSeconds = 6;
    bs::RecordShortcut                shortcut_;
    bool                              recordAvailable_ = false, recordToggle_ = false;
    bs::SubtitleOverlay               toast_{bs::toast_style()};
    std::wstring                      toastText_, lastToast_;
    double                            toastUntil_ = -1;

    void shoulderEvent(const SDL_Event& e) {
        if (e.type == SDL_EVENT_GAMEPAD_REMOVED) shortcut_.removed(e.gdevice.which);
        if (e.type != SDL_EVENT_GAMEPAD_BUTTON_DOWN && e.type != SDL_EVENT_GAMEPAD_BUTTON_UP) return;
        const bool left = e.gbutton.button == SDL_GAMEPAD_BUTTON_LEFT_SHOULDER;
        if (left || e.gbutton.button == SDL_GAMEPAD_BUTTON_RIGHT_SHOULDER)
            shortcut_.button(e.gbutton.which, left, e.type == SDL_EVENT_GAMEPAD_BUTTON_DOWN, SDL_GetTicks() / 1000.0);
    }
    // LB ou RB fazem alguma coisa no jogo com este controle (o padrao nao os usa; o jogador pode te-los ligado)
    bool shouldersMapped(const std::string& guid) const {
        for (const char* a : ni::remap_actions(ni::Device::Gamepad))
            for (const auto& c : ni::controls_of(input_.map(), ni::Device::Gamepad, guid, a))
                if (c == "leftshoulder" || c == "rightshoulder") return true;
        return false;
    }
    void padShortcut(double now) {
        // nas configuracoes LB e RB ja mudam os valores; nas telas da Remastered eles nao fazem nada
        const auto id = shortcut_.tick(now, recordAvailable_ && applied_.recording.pad_shortcut && !menu_.is_open());
        if (!id) return;
        // o estado de agora: a janela da descricao do F5 fica com os eventos, e um "soltar" pode nao ter chegado aqui
        SDL_Gamepad* pad = SDL_GetGamepadFromID(*id);
        if (!pad || !SDL_GetGamepadButton(pad, SDL_GAMEPAD_BUTTON_LEFT_SHOULDER) ||
            !SDL_GetGamepadButton(pad, SDL_GAMEPAD_BUTTON_RIGHT_SHOULDER))
            return shortcut_.removed(*id);
        char guid[33] = {};
        SDL_GUIDToString(SDL_GetGamepadGUIDForID(*id), guid, sizeof guid);
        if (shouldersMapped(guid)) return;
        padGuid_      = guid;
        recordToggle_ = true;
    }

    static void quitGame() {
        SDL_Event q{};
        q.type = SDL_EVENT_QUIT;
        SDL_PushEvent(&q);
    }
    bool capturing() const { return menu_.capturing() != bs::SettingsMenu::Capture::None; }
    std::string padGuid() const { return padGuid_.empty() ? input_.active_guid() : padGuid_; }

    void showControls() {
        bs::ControlsInfo  info;
        const std::string guid = padGuid();
        for (const char* a : ni::remap_actions(ni::Device::Keyboard))
            info.keyboard.push_back({a, ni::controls_of(input_.map(), ni::Device::Keyboard, {}, a)});
        for (const char* a : ni::remap_actions(ni::Device::Gamepad))
            info.gamepad.push_back({a, ni::controls_of(input_.map(), ni::Device::Gamepad, guid, a)});
        info.sticks       = bs::ControlsInfo::Sticks(ni::sticks_of(input_.map(), guid));
        info.keyboardLock = keyboardLock_, info.gamepadLock = gamepadLock_;
        menu_.set_controls_info(std::move(info));
    }

    // Antes da navegacao: acompanha o controle em uso e, com o menu esperando uma tecla ou um botao, fica com a entrada.
    // true = o evento foi usado aqui. Soltar segue o caminho de sempre (nada fica preso no jogo).
    bool captureEvent(const SDL_Event& e) {
        using Capture = bs::SettingsMenu::Capture;
        if (e.type == SDL_EVENT_GAMEPAD_BUTTON_DOWN) {
            char guid[33] = {};
            SDL_GUIDToString(SDL_GetGamepadGUIDForID(e.gbutton.which), guid, sizeof guid);
            if (padGuid() != guid) padGuid_ = guid, showControls();
        }
        bool pressed = false;  // um gatilho que passou da metade agora (segurado desde antes nao conta)
        if (e.type == SDL_EVENT_GAMEPAD_AXIS_MOTION &&
            (e.gaxis.axis == SDL_GAMEPAD_AXIS_LEFT_TRIGGER || e.gaxis.axis == SDL_GAMEPAD_AXIS_RIGHT_TRIGGER)) {
            bool& was = triggers_[{e.gaxis.which, int(e.gaxis.axis)}];
            pressed   = !was && e.gaxis.value >= 16384;
            was       = e.gaxis.value >= 16384;
        }
        const Capture want = menu_.capturing();
        if (want == Capture::None) return false;
        auto offer = [&](ni::Device d, const std::string& control) {  // o que nao pode ser ligado e ignorado: continua esperando
            if (ni::can_bind(d, d == ni::Device::Keyboard ? "A" : "START", control)) menu_.capture(control), held_ = -1;
        };
        switch (e.type) {
        case SDL_EVENT_KEY_DOWN:
            if (e.key.repeat) return true;
            if (e.key.key == SDLK_ESCAPE) menu_.cancel_capture();
            else if (want == Capture::Keyboard) offer(ni::Device::Keyboard, keyName(e.key.key));
            return true;
        case SDL_EVENT_GAMEPAD_BUTTON_DOWN:
            if (e.gbutton.button == SDL_GAMEPAD_BUTTON_BACK || (want == Capture::Keyboard && e.gbutton.button == SDL_GAMEPAD_BUTTON_EAST))
                menu_.cancel_capture();
            else if (const char* n = SDL_GetGamepadStringForButton(SDL_GamepadButton(e.gbutton.button)); n && want == Capture::Gamepad)
                offer(ni::Device::Gamepad, n);
            return true;
        case SDL_EVENT_GAMEPAD_AXIS_MOTION:
            if (pressed && want == Capture::Gamepad) offer(ni::Device::Gamepad, SDL_GetGamepadStringForAxis(SDL_GamepadAxis(e.gaxis.axis)));
            return false;  // o eixo e estado: o jogo (pausado) sempre o recebe; os analogicos nao navegam (input() ignora)
        case SDL_EVENT_MOUSE_BUTTON_DOWN:
            if (e.button.button == SDL_BUTTON_RIGHT) menu_.cancel_capture();
            return true;
        case SDL_EVENT_MOUSE_MOTION:
        case SDL_EVENT_MOUSE_WHEEL: return true;
        default: return false;
        }
    }

    void request(const bs::MenuRequest& q) {
        if (q.kind == bs::MenuRequest::Kind::Record) return void(recordToggle_ = true);
        if (q.kind == bs::MenuRequest::Kind::Quit) {
            std::fprintf(stderr, "[menu] sair do jogo\n");
            quitGame();
            return;
        }
        std::string err;
        if (!remap(q, err)) {
            std::fprintf(stderr, "[menu] controles nao alterados: %s\n", err.c_str());
            menu_.notice("Não foi possível gravar os controles. Nada mudou. (Enter/A = continuar)",
                         "The controls could not be saved. Nothing changed. (Enter/A = continue)");
        }
        showControls();
    }

    // Muda o controles.toml (lido de novo agora: o jogador pode te-lo editado) e, so depois de gravado, o mapa em uso.
    bool remap(const bs::MenuRequest& q, std::string& err) {
        const fs::path  path = dir_ / L"controles.toml";
        std::error_code ec;
        std::string     text;
        if (!fs::exists(path, ec)) text = ni::ActionMap::default_text();
        else try {
            text = readFile(path);
        } catch (const std::exception& x) {
            err = x.what();
            return false;
        }
        const auto now = ni::ActionMap::parse(text, &err);
        if (!now) return false;
        const std::string          guid = padGuid();
        std::vector<ni::RemapEdit> edits;
        switch (q.kind) {
        case bs::MenuRequest::Kind::Bind:
            edits = ni::remap_edits(now.value(), q.gamepad ? ni::Device::Gamepad : ni::Device::Keyboard, guid, q.action, q.control);
            break;
        case bs::MenuRequest::Kind::Sticks:
            edits = ni::sticks_edits(now.value(), guid, q.swapped ? ni::Sticks::Swapped : ni::Sticks::Default);
            break;
        default: edits = ni::default_edits(now.value(), guid); break;
        }
        std::string   out;
        ni::ActionMap map;
        if (!ni::apply_edits(text, edits, out, map, &err)) return false;
        if (!edits.empty() && !st::write_text_atomic(path, out, &err)) return false;
        if (keyboardLock_ == bs::ControlsInfo::Lock::LegacyMap) map.keyboard = input_.map().keyboard;  // o teclado do --map continua
        input_.set_map(std::move(map));
        std::fprintf(stderr, "[menu] controles: %zu acoes gravadas\n", edits.size());
        return true;
    }

    // posicao do mouse (coordenadas da janela) em pixels de saida
    float px(float x) const {
        int ww = 0, wh = 0;
        SDL_GetWindowSize(window_, &ww, &wh);
        return ww > 0 ? x * float(outW_) / float(ww) : x;
    }
    float py(float y) const {
        int ww = 0, wh = 0;
        SDL_GetWindowSize(window_, &ww, &wh);
        return wh > 0 ? y * float(outH_) / float(wh) : y;
    }

    void act(bs::MenuAction a, double now) {
        menu_.input(a, now);
        resumeIfClosed();
    }
    // O modelo fecha sozinho ("Voltar ao jogo", Voltar na pagina principal, Esc): o jogo volta junto, por qualquer caminho.
    // Antes so o botao View/Back retomava; fechar com B/Esc depois de visitar uma pagina deixava o jogo pausado.
    void resumeIfClosed() {
        if (hostPaused_ && !menu_.is_open()) close();
    }
    void hold(bs::MenuAction a, double now) { held_ = int(a), nextRepeat_ = now + 0.4; }

    void openMenu() {
        input_.release_keyboard();  // teclas do jogo seguras ate aqui soltam (o jogo fica pausado)
        menu_.open();
        host_.setPaused(true), hostPaused_ = true;
        std::fprintf(stderr, "[menu] aberto (jogo pausado no VBlank %llu)\n", static_cast<unsigned long long>(host_.vblanks()));
    }
    void close() {
        if (menu_.is_open()) menu_.close();
        bs::Preferences next;
        if (menu_.take_changes(next)) apply(next, false);  // uma confirmacao de tela pendente voltou ao fechar
        held_ = -1;
        host_.setPaused(false), hostPaused_ = false;
        std::fprintf(stderr, "[menu] fechado no VBlank %llu (jogo continua)\n", static_cast<unsigned long long>(host_.vblanks()));
    }

    // false = o SDL recusou alguma parte (quem chama desfaz); SDL_SyncWindow espera a mudanca assincrona terminar
    bool applyWindow(const st::GraphicsSettings& g) {
        bool ok = true;
        if (g.window == st::WindowMode::Windowed) {
            ok = SDL_SetWindowFullscreen(window_, false);
            if (ok && g.window_w && g.window_h) ok = SDL_SetWindowSize(window_, int(g.window_w), int(g.window_h));
            else if (ok && wide_) {  // N9.5: sem tamanho salvo, a janela padrao fica 16:9 (a mesma altura)
                int w = 0, h = 0;
                SDL_GetWindowSize(window_, &w, &h);
                if (h > 0 && w * 9 < h * 16 - 9) ok = SDL_SetWindowSize(window_, (h * 16 + 8) / 9, h);
            }
        } else if (g.window == st::WindowMode::Borderless) {
            ok = SDL_SetWindowFullscreenMode(window_, nullptr) && SDL_SetWindowFullscreen(window_, true);  // area de trabalho
        } else {
            const SDL_DisplayMode* dm = SDL_GetDesktopDisplayMode(SDL_GetDisplayForWindow(window_));
            ok = dm && SDL_SetWindowFullscreenMode(window_, dm) && SDL_SetWindowFullscreen(window_, true);  // exclusiva
        }
        if (ok) ok = SDL_SyncWindow(window_);
        return ok;
    }
};

// A apresentacao Vulkan falhou de vez: a janela continua com o SDL_Renderer (nunca sem imagem).
bool fallbackToSdl(SDL_Window* window, PresenterRef& pres, SDL_Renderer*& renderer) {
    std::fprintf(stderr, "[apresentacao] a apresentacao Vulkan falhou: recuando para o SDL\n");
    pres.p.reset();
    if (!renderer) renderer = SDL_CreateRenderer(window, nullptr);
    pres.p = bs::make_sdl_presenter(window, renderer);
    if (pres.p) pres.p->set_vsync(true);
    return pres.p != nullptr;
}

struct BugSample {
    uint64_t ms, sample;
    bs::PadState pad;
};

fs::path g_ownLog;  // o log desta execucao, se a saida vai para ele (main)

std::string optionsText(const bs::native::settings::GraphicsSettings& g) {
    char b[400];
    std::snprintf(b, sizeof b, "16:9 %d, filtro %d, antialiasing %d, oclusao "
                         "%d (qualidade %d), sombras %d, luz %d, agua %d, texturas HD %d, bloom %d, CRT %d, shader %d",
                 int(g.aspect), int(g.filter), int(g.antialiasing), g.ssao,
                 int(g.ssao_quality), int(g.shadows), g.lighting, int(g.water), g.hd_textures, g.bloom, g.crt, !g.shader.empty());
    return b;
}

// F5: o primeiro toque comeca, o segundo salva em bugs\bug-<hora>. O jogo congelado salva sozinho em bugs\travamento-<hora>
// (FreezeWatch): ai a janela pode nem responder ao F5.
class BugReport {
    std::mutex lock_;
    std::deque<BugSample> samples_;

public:
    bs::report::BlackBox box;

    void add(const ni::SampleContext& ctx, const ni::ControllerState& state) {
        const auto now = SDL_GetTicks();
        std::lock_guard guard(lock_);
        while (!samples_.empty() && (now - samples_.front().ms > 10000 || samples_.size() >= 20000))
            samples_.pop_front();
        samples_.push_back({now, ctx.sample, ib::to_pad(state)});
        if (active_ && captured_.size() < 200000)
            captured_.push_back(samples_.back());
        else if (active_)
            truncated_ = true;
    }

    // Na thread do jogo, a cada VBlank: a cena 10 vezes por segundo, os desenhos 2 vezes por segundo.
    void sample(const bs::GameOptions::VblankView& v) {
        namespace cap = bs::transitional::render_capture;
        if (v.vblank % 6 == 0) {
            const auto        view = bs::transitional::free_camera::game_view(v.ram);
            bs::report::Scene s;
            s.ms = SDL_GetTicks(), s.vblank = v.vblank, s.room = bs::transitional::gdfs::last_room();
            s.camera[0] = view.camera.x, s.camera[1] = view.camera.y, s.camera[2] = view.camera.z;
            s.player[0] = view.player.x, s.player[1] = view.player.y, s.player[2] = view.player.z;
            s.pitch = view.pitch, s.yaw = view.yaw, s.scripted = view.scripted;
            s.turned = bs::transitional::free_camera::move_yaw();
            box.add(std::move(s));
        }
        if (v.vblank % 30 != 0) return;
        box.set_gpu(cap::stats().vk_device);
        const cap::Frame&  f = cap::last_frame();
        bs::report::Pieces p;
        p.ms = SDL_GetTicks(), p.vblank = v.vblank;
        uint32_t last = ~0u;
        for (const auto& d : f.cl.draws) {
            if (!d.vertex_count || size_t(d.first_vertex) + d.vertex_count > f.cl.vertices.size()) continue;
            const uint32_t t = d.state.texture.value;
            if (p.list.empty() || t != last || p.list.back().list != uint8_t(d.state.list)) {
                bs::report::Piece n;
                n.list = uint8_t(d.state.list);
                if (t && t <= f.textures.size())
                    n.texture = f.textures[t - 1].tcw, n.textureWidth = f.textures[t - 1].width, n.textureHeight = f.textures[t - 1].height;
                n.x0 = n.y0 = n.nearW = 1e9f, n.x1 = n.y1 = n.farW = -1e9f;
                p.list.push_back(n), last = t;
            }
            bs::report::Piece& n = p.list.back();
            ++n.draws, n.vertices += d.vertex_count;
            for (uint32_t i = 0; i < d.vertex_count; ++i) {
                const auto& x = f.cl.vertices[d.first_vertex + i];
                const float w = x.inv_w != 0 ? 1 / x.inv_w : 0;
                n.x0 = std::min(n.x0, x.x), n.x1 = std::max(n.x1, x.x), n.y0 = std::min(n.y0, x.y), n.y1 = std::max(n.y1, x.y);
                n.nearW = std::min(n.nearW, w), n.farW = std::max(n.farW, w);
            }
        }
        box.add(std::move(p));
    }

    bool active() const { return active_; }
    bool asking() const { return asking_; }  // a janela da descricao esta aberta: o laco da janela para de proposito

    void start() {
        std::lock_guard guard(lock_);
        captured_.assign(samples_.begin(), samples_.end());
        marked_ = SDL_GetTicks();
        truncated_ = false;
        active_ = true;
        box.start();
    }

    // Os dados vao para o disco antes da pergunta: se a janela da descricao falhar, eles ja estao salvos
    // `ask` = false (pedido pelo controle): sem a pergunta, que precisa de teclado
    fs::path finish(SDL_Window* window, const bs::GameFrame& frame, bs::UiLang lang, bool ask = true) {
        const Folder folder = create("bug");
        const auto   text   = write(folder.pending, ask ? "F5" : "controle / gamepad");
        box.stop();
        {
            std::lock_guard guard(lock_);
            active_ = false;
            captured_ = {};
        }
        if (frame.width && !writeBmp(folder.pending / "captura.bmp", frame))
            throw std::runtime_error("Falha ao salvar a captura.");
        const std::string pendingNote = "(sem descricao / no description)";
        writeText(folder.pending, text, ask ? pendingNote : "(gravado pelo controle, sem descricao / recorded with the gamepad, no description)");
        if (!ask) {
            fs::rename(folder.pending, folder.ready);
            return folder.ready;
        }
        std::string description;
        asking_ = true;
        try {
            description = describe(window, lang);
        } catch (const std::exception& e) {
            std::fprintf(stderr, "[relatorio] %s\n", e.what());
            description = pendingNote;
        }
        asking_ = false;
        if (description.empty()) {  // cancelado
            fs::remove_all(folder.pending);
            return {};
        }
        writeText(folder.pending, text, description);
        fs::rename(folder.pending, folder.ready);
        return folder.ready;
    }

    // Sem o jogador: de outra thread, com o jogo ou a janela presos.
    fs::path saveFreeze(const std::string& reason) {
        const Folder folder = create("travamento");
        writeText(folder.pending, write(folder.pending, reason), "(salvo sozinho / saved automatically)");
        fs::rename(folder.pending, folder.ready);
        std::lock_guard guard(lock_);
        notice_ = utf8(folder.ready.filename());
        return folder.ready;
    }
    std::string notice() {  // a pasta do ultimo congelamento, para o titulo da janela
        std::lock_guard guard(lock_);
        return notice_;
    }

private:
    std::atomic<bool> active_{false}, asking_{false};
    bool truncated_ = false;
    uint64_t marked_ = 0;
    std::vector<BugSample> captured_;
    std::string notice_;
    const fs::path root_ = userDir() / "bugs";  // ao lado do executavel, se a pasta aceita escrita
    const std::string user_ = envText(L"USERNAME", L"USER"), home_ = envText(L"USERPROFILE", L"HOME");

    struct Folder {
        fs::path pending, ready;
    };

    static std::string envText(const wchar_t* windows, const wchar_t* posix) {
        auto v = bs::platform::env(windows);
        if (!v) v = bs::platform::env(posix);
        return v ? bs::platform::to_utf8(*v) : std::string();
    }

    Folder create(const char* kind) const {
        const auto stamp = std::chrono::duration_cast<std::chrono::milliseconds>(
            std::chrono::system_clock::now().time_since_epoch()).count();
        const auto name = std::string(kind) + "-" + std::to_string(stamp);
        const Folder f{root_ / (name + ".tmp"), root_ / name};
        if (!fs::create_directories(f.pending)) throw std::runtime_error("Pasta de relatorio ja existe.");
        return f;
    }

    static void save(const fs::path& p, const std::string& text) {
        std::ofstream out(p, std::ios::binary);
        out << text;
        out.close();
        if (!out) throw std::runtime_error("Falha ao gravar os arquivos.");
    }

    void writeText(const fs::path& dir, const std::string& text, const std::string& description) const {
        save(dir / "relatorio.txt", bs::report::anonymize(text + "\n" + description + "\n", user_, home_));
    }

    // Tudo menos o relatorio.txt, de que devolve o texto
    std::string write(const fs::path& dir, const std::string& reason) {
        std::vector<BugSample> captured;
        std::ostringstream     head;
        {
            std::lock_guard guard(lock_);
            if (active_) captured = captured_;
            else captured.assign(samples_.begin(), samples_.end());
            head << "Blue Stinger " << BS_VERSION << "\nMotivo / Reason: " << reason
                 << "\nEdicao / Edition: " << (editionProfile().native_menus ? "Remastered" : "Original") << "\n"
                 << "F5 inicial / first F5 (ms): " << (active_ ? std::to_string(marked_) : "-") << "\n"
                 << "Salvo em / Saved at (ms): " << SDL_GetTicks() << "\n"
                 << "Registro atingiu o limite / Input limit reached: " << (truncated_ ? "sim / yes" : "nao / no") << "\n";
        }
        std::ostringstream entries;
        entries << "ms\tamostra\tbotoes\tLT\tRT\tX\tY\tX2\tY2\tconectado\n";
        for (const auto& [ms, sample, pad] : captured)
            entries << ms << '\t' << sample << '\t' << pad.buttons << '\t'
                    << int(pad.ltrig) << '\t' << int(pad.rtrig) << '\t'
                    << int(pad.joyx) << '\t' << int(pad.joyy) << '\t'
                    << int(pad.joy2x) << '\t' << int(pad.joy2y) << '\t' << pad.connected << '\n';
        save(dir / "controles.tsv", entries.str());
        // os logs antes das imagens: com o disco cheio, o mais util ja foi
        if (g_ownLog.empty()) {
            head << "Log: a saida do jogo foi redirecionada por outro programa / the game output was redirected by another program\n";
        } else {
            constexpr size_t kLogLimit = 2u << 20;
            const fs::path   before    = g_ownLog.parent_path() / (g_ownLog.stem().string() + "-anterior.log");
            for (const fs::path& log : {g_ownLog, before})
                if (const std::string t = bs::report::read_log(log, kLogLimit, user_, home_); !t.empty()) save(dir / log.filename(), t);
        }
        return head.str() + box.write(dir, double(bs::kFieldRateNum) / double(bs::kFieldRateDen));
    }

    static std::string describe(SDL_Window* parent, bs::UiLang lang) {
        const bool fullscreen = (SDL_GetWindowFlags(parent) & SDL_WINDOW_FULLSCREEN) != 0;
        if (fullscreen) SDL_SetWindowFullscreen(parent, false);
        SDL_Window* popup = SDL_CreateWindow(bs::BugPrompt::title(lang).c_str(), bs::BugPrompt::kWidth, bs::BugPrompt::kHeight, SDL_WINDOW_ALWAYS_ON_TOP);
        SDL_Renderer* renderer = popup ? SDL_CreateRenderer(popup, nullptr) : nullptr;
        SDL_Texture* picture = renderer ? SDL_CreateTexture(renderer, SDL_PIXELFORMAT_ARGB8888, SDL_TEXTUREACCESS_STREAMING,
                                                            bs::BugPrompt::kWidth, bs::BugPrompt::kHeight) : nullptr;
        std::string description;
        if (picture) {
            bs::BugPrompt prompt(lang);
            std::string   drawn = "\x01";  // o que a textura mostra (nada ainda)
            SDL_SetWindowParent(popup, parent);
            SDL_SetWindowModal(popup, true);
            SDL_RaiseWindow(popup);
            SDL_StartTextInput(popup);
            const auto id = SDL_GetWindowID(popup);
            bool done = false;
            while (!done) {
                SDL_Event e;
                while (SDL_PollEvent(&e)) {
                    if (e.type == SDL_EVENT_QUIT ||
                        (e.type == SDL_EVENT_WINDOW_CLOSE_REQUESTED && e.window.windowID == id)) {
                        description.clear();
                        done = true;
                    } else if (e.type == SDL_EVENT_TEXT_INPUT && e.text.windowID == id) {
                        if (description.size() + std::strlen(e.text.text) <= 1600) description += e.text.text;
                    } else if (e.type == SDL_EVENT_KEY_DOWN && e.key.windowID == id) {
                        if (e.key.key == SDLK_ESCAPE) {
                            description.clear();
                            done = true;
                        } else if (e.key.key == SDLK_RETURN && !description.empty()) {
                            done = true;
                        } else if (e.key.key == SDLK_BACKSPACE && !description.empty()) {
                            size_t pos = description.size() - 1;
                            while (pos && (static_cast<unsigned char>(description[pos]) & 0xc0) == 0x80) --pos;
                            description.resize(pos);
                        }
                    }
                }
                if (description != drawn) {
                    drawn = description;
                    SDL_UpdateTexture(picture, nullptr, prompt.image(description).data(), int(bs::BugPrompt::kWidth * 4));
                }
                SDL_RenderTexture(renderer, picture, nullptr, nullptr);
                SDL_RenderPresent(renderer);
                SDL_Delay(16);
            }
            SDL_StopTextInput(popup);
            SDL_DestroyTexture(picture);
        }
        if (renderer) SDL_DestroyRenderer(renderer);
        if (popup) SDL_DestroyWindow(popup);
        if (fullscreen) SDL_SetWindowFullscreen(parent, true);
        SDL_RaiseWindow(parent);
        if (!picture) throw std::runtime_error("Nao foi possivel abrir a janela de descricao.");
        return description;
    }
};

// Vigia o jogo e a janela de uma thread propria: o registro do congelamento sai mesmo com a janela presa. So observa.
class FreezeWatch {
public:
    FreezeWatch(const bs::GameHost& host, BugReport& bugs, bool save)
        : host_(host), bugs_(bugs), save_(save), beat_(SDL_GetTicks()), thread_([this] { run(); }) {}
    ~FreezeWatch() {
        stop_ = true;
        thread_.join();
    }
    void beat() { beat_ = SDL_GetTicks(); }

private:
    const bs::GameHost&   host_;
    BugReport&            bugs_;
    const bool            save_;
    std::atomic<bool>     stop_{false};
    std::atomic<uint64_t> beat_;
    std::thread           thread_;

    void run() {
        using Event = bs::StallDetector::Event;
        using Watched = bs::platform::Watched;
        bs::StallDetector stall;
        bs::WindowStall   window;
        while (!stop_) {
            SDL_Delay(100);
            const double now = SDL_GetTicks() / 1000.0;
            const auto   vb  = static_cast<unsigned long long>(host_.vblanks());
            const Event  e   = stall.update(vb, host_.paused() || !host_.running(), now);
            if (e == Event::Stalled) {
                char head[320];
                std::snprintf(head, sizeof head,
                              "[travado] o jogo nao avanca ha %.0f s, no VBlank %llu; %s; janela: ultima volta ha %.1f s\n",
                              bs::StallDetector::kSeconds, vb, host_.whereabouts().c_str(), now - beat_ / 1000.0);
                std::string dump = head;
                std::fprintf(stderr, "%s", head);
                const std::string g = bs::platform::dump_watched_thread(Watched::Game);
                std::fprintf(stderr, "%s", g.c_str());
                dump += g;
                const std::string after = "[travado] depois das amostras: " + host_.whereabouts() + "\n";
                std::fprintf(stderr, "%s", after.c_str());
                dump += after;
                const std::string w = bs::platform::dump_watched_thread(Watched::Window);
                std::fprintf(stderr, "%s", w.c_str());
                dump += w;
                save("o jogo parou de avancar / the game stopped advancing", dump);
            } else if (e == Event::Recovered) {
                std::fprintf(stderr, "[travado] o jogo voltou a andar, no VBlank %llu\n", vb);
            }
            if (window.update(beat_ / 1000.0, bugs_.asking() || !vb, now)) {
                char head[256];
                std::snprintf(head, sizeof head, "[travado] a janela nao responde ha %.0f s, com o jogo no VBlank %llu\n",
                              bs::WindowStall::kSeconds, vb);
                std::string dump = head;
                std::fprintf(stderr, "%s", head);
                const std::string w = bs::platform::dump_watched_thread(Watched::Window);
                std::fprintf(stderr, "%s", w.c_str());
                dump += w;
                save("a janela parou de responder / the window stopped responding", dump);
            }
        }
    }

    void save(const char* reason, const std::string& dump = {}) {
        if (!save_) return;
        try {
            const fs::path dir = bugs_.saveFreeze(reason);
            if (!dump.empty()) {
                std::ofstream out(dir / "pilha.txt", std::ios::binary);
                out << dump;
            }
            std::fprintf(stderr, "[travado] diagnostico salvo em bugs: %s\n", utf8(dir.filename()).c_str());
        } catch (const std::exception& e) {
            std::fprintf(stderr, "[travado] diagnostico nao salvo: %s\n", e.what());
        }
    }
};

// O que a maquina faz com a velocidade (energia, temperatura), para o log e o relatorio do F5
struct MachineState {
    bool   integrated = false;       // GPU integrada
    double cpuGhz = 0, cpuBest = 0;  // agora e a maior desta execucao

    void measure() { cpuGhz = bs::measure_cpu_ghz(), cpuBest = (std::max)(cpuBest, cpuGhz); }
    std::string text() const {
        int         percent = -1;
        const char* power   = "energia desconhecida / unknown power";
        switch (SDL_GetPowerInfo(nullptr, &percent)) {
        case SDL_POWERSTATE_ON_BATTERY: power = "na bateria / on battery"; break;
        case SDL_POWERSTATE_NO_BATTERY: power = "sem bateria / no battery"; break;
        case SDL_POWERSTATE_CHARGING:
        case SDL_POWERSTATE_CHARGED: power = "na tomada / plugged in"; break;
        default: break;
        }
        char b[240];
        std::snprintf(b, sizeof b, "GPU %s, %s%s, processador / processor ~%.1f GHz (maximo / highest %.1f)",
                      integrated ? "integrada / integrated" : "dedicada ou desconhecida / discrete or unknown", power,
                      percent >= 0 ? (" " + std::to_string(percent) + "%").c_str() : "", cpuGhz, cpuBest);
        return b;
    }
} g_machine;

// Uma linha `[lento]` por trecho abaixo do ritmo: o trabalho por campo ja inclui a espera pela GPU, entao a diferenca entre os
// dois diz se o limite e o processador ou a placa de video. As opcoes em uso vao junto (o log so tinha as mudancas).
void logSlow(const bs::GameHost& host, bs::SlowDetector& slow, uint64_t shown, double presentMs, const bs::GameFrame& frame,
             int ow, int oh, const char* presenter, const bs::native::settings::GraphicsSettings& g) {
    const bs::GameStats s       = host.stats();
    const double        nominal = double(bs::kFieldRateNum) / double(bs::kFieldRateDen);
    const auto r = slow.update({s.vblanks, s.overBudget, s.gpuRenders, shown, s.workSumMs, s.gpuSumMs, presentMs}, host.paused(),
                               nominal, SDL_GetTicksNS() / 1e9);
    if (!r.found) return;
    std::fprintf(stderr, "[lento] %.1f de %.1f campos/s em %.0f s, ate o VBlank %llu: trabalho %.1f ms por campo (%llu de %llu acima do "
                         "limite), GPU %.1f ms por render (%llu renders), apresentacao %.1f ms por quadro (%.0f por segundo)\n",
                 r.rate, nominal, r.seconds, (unsigned long long)s.vblanks, r.d.workMs / double(r.d.vblank),
                 (unsigned long long)r.d.overBudget, (unsigned long long)r.d.vblank,
                 r.d.renders ? r.d.gpuMs / double(r.d.renders) : 0.0, (unsigned long long)r.d.renders,
                 r.d.shown ? r.d.presentMs / double(r.d.shown) : 0.0, double(r.d.shown) / r.seconds);
    std::fprintf(stderr, "[lento] em uso: %s, janela %dx%d (%s), imagem %ux%u, vsync %d; processador: %d threads\n",
                 g.vulkan ? "Vulkan" : "software", ow, oh, presenter, frame.hiresSeq ? frame.hiresWidth : frame.width,
                 frame.hiresSeq ? frame.hiresHeight : frame.height, g.vsync, SDL_GetNumLogicalCPUCores());
    std::fprintf(stderr, "[lento] maquina: %s\n", g_machine.text().c_str());
    if (!g.vulkan) return;  // o software desenha como o original: as opcoes abaixo nao valem
    std::fprintf(stderr, "[lento] opcoes: %s\n", optionsText(g).c_str());
}

// A maquina e as opcoes em uso, no relatorio.txt
std::string reportInfo(const std::string& machine, const bs::Preferences& p, bool wide, const bs::GameFrame& frame, int ow, int oh,
                       bool fullscreen, const char* presenter) {
    const auto&        g = p.graphics;
    std::ostringstream o;
    o << "Disco / Disc: " << bs::kJogoIdentidade << "\nSistema / System: " << machine << ", " << SDL_GetNumLogicalCPUCores() << " threads, "
      << SDL_GetSystemRAM() << " MB\nMaquina / Machine: " << g_machine.text() << "\nRenderizador / Renderer: " << (g.vulkan ? "Vulkan" : "software") << " (" << presenter << ")\nImagem / Image: "
      << (wide ? "16:9" : "4:3") << ", " << (frame.hiresSeq ? frame.hiresWidth : frame.width) << 'x'
      << (frame.hiresSeq ? frame.hiresHeight : frame.height) << ", janela / window " << ow << 'x' << oh
      << (fullscreen ? " (tela cheia / fullscreen)" : "") << ", vsync " << int(g.vsync) << "\nOpcoes / Options: " << optionsText(g)
      << "\nCamera: " << bs::native::settings::camera_mode_name(p.camera.mode) << "\n";
    return o.str();
}

// Comeca ou para a gravacao de problema pelo controle (item do menu ou LB + RB): nenhuma janela nem pergunta, so o aviso na
// tela. A gravacao e a mesma do F5, e um pode parar a que o outro comecou.
void toggleRecording(bs::GameHost& host, SDL_Window* window, InGameMenu& menu, BugReport& bugs, const bs::GameFrame& frame) {
    if (!bugs.active()) {
        bugs.start();
        std::fprintf(stderr, "[relatorio] gravacao iniciada pelo controle\n");
        if (menu.shortcut_ready())
            menu.toast("Gravando o problema. Para parar e salvar, segure LB + RB ou use o menu.",
                       "Recording the problem. To stop and save, hold LB + RB or use the menu.");
        else
            menu.toast("Gravando o problema. Para parar e salvar, use o menu.", "Recording the problem. To stop and save, use the menu.");
        return;
    }
    const bool wasPaused = host.paused();
    host.setPaused(true);
    try {
        const auto saved = bugs.finish(window, frame, menu.lang(), false);
        std::fprintf(stderr, "[relatorio] gravacao salva pelo controle: %s\n", utf8(saved.filename()).c_str());
        menu.toast("Gravação salva na pasta bugs do jogo:\n", "Recording saved in the game's bugs folder:\n", utf8(saved.filename()));
    } catch (const std::exception& error) {
        std::fprintf(stderr, "[relatorio] %s\n", error.what());
        if (bugs.active())
            menu.toast("Não foi possível salvar. A gravação continua.", "Could not save. The recording is still running.");
        else menu.toast("Não foi possível salvar a gravação.", "Could not save the recording.");
    }
    host.setPaused(wasPaused);
}

std::string recordingTitle(bs::UiLang l) { return bs::ui_both(l, "Gravando relatorio: F5 encerra", "Recording report: F5 ends it", " / "); }

int runWindow(bs::GameHost& host, ni::InputSystem& input, const Args& a, SDL_Window* window, PresenterRef& pres,
              SDL_Renderer*& renderer, InGameMenu& menu, BugReport& bugs) {
    // N7c: legendas das falas por cima do gameplay, na resolucao da janela (camada propria; o quadro nao e tocado)
    bs::SubtitleOverlay subs;
    bs::GameFrame frame;
    uint64_t      seq  = 0;
    bool          quit = false;
    uint64_t      lastTitle = SDL_GetTicks();
    uint64_t      presentations = 0, renderUpdates = 0, lastRender = 0;
    double        pauseUiMs = 0, pausePresentMs = 0;
    uint64_t      pauseSamples = 0;
    bs::SlowDetector slow;       // app/lentidao.h
    uint64_t      shownTotal = 0;
    double        presentTotalMs = 0;
    uint64_t      pictureMs = 0, pictureVblank = 0;  // relatorio do F5
    bs::SlowSample perfFrom;
    uint64_t      perfRenders = 0;
    int           captures  = 0;
    int           gfxFailures = 0;
    uint64_t      lastWinShot = 0;  // BS_JANELA_CAPTURA
    std::string   gfxError;
    std::unique_ptr<VirtualPad> virtualPad;
    if (const char* v = std::getenv("BS_CONTROLE_VIRTUAL"); v && *v) virtualPad = std::make_unique<VirtualPad>(readFile(v));
    bs::CursorWhy cursorWhy    = bs::CursorWhy::Fullscreen;  // o estado inicial do SDL: visivel
    bool          cursorHidden = false;
    // RecompLauncher (SDK, "Controllers and Big Picture mode"): Play no modo Big Picture (controle, sofa, Steam Deck)
    // abre em tela cheia; no modo desktop e sem o launcher, a janela de sempre. F11 continua alternando.
    if (const char* m = std::getenv("RECOMPLAUNCHER_MODE"); m && std::string(m) == "bigpicture") {
        SDL_SetWindowFullscreen(window, true);
    }
    bs::platform::watch_this_thread(bs::platform::Watched::Window);
    const std::string machine = bs::platform::system_description();
    auto watch = std::make_unique<FreezeWatch>(host, bugs, !g_recorder && !g_spectator.on);
    while (!quit) {
        watch->beat();
        if (virtualPad && virtualPad->step()) quit = true;
        SDL_Event e;
        while (SDL_PollEvent(&e)) {
            if (!g_recorder && !g_spectator.on &&
                (e.type == SDL_EVENT_KEY_DOWN || e.type == SDL_EVENT_KEY_UP) && e.key.key == SDLK_F5) {
                if (e.type == SDL_EVENT_KEY_DOWN && !e.key.repeat) {
                    if (!bugs.active()) {
                        bugs.start();
                        SDL_SetWindowTitle(window, ("Blue Stinger | " + recordingTitle(menu.lang())).c_str());
                    } else {
                        input.release_keyboard();
                        const bool wasPaused = host.paused();
                        host.setPaused(true);
                        try {
                            const auto saved = bugs.finish(window, frame, menu.lang());
                            if (!saved.empty())
                                SDL_ShowSimpleMessageBox(SDL_MESSAGEBOX_INFORMATION, bs::ui_both(menu.lang(), "Relatorio salvo", "Report saved", " / ").c_str(),
                                                         (bs::ui_both(menu.lang(), "Envie esta pasta em um ZIP.", "Send this folder as a ZIP file.", "\n") + "\n\n" + utf8(saved)).c_str(),
                                                         window);
                        } catch (const std::exception& error) {
                            SDL_ShowSimpleMessageBox(SDL_MESSAGEBOX_ERROR, bs::ui_both(menu.lang(), "Falha ao salvar relatorio", "Could not save the report", " / ").c_str(), error.what(), window);
                        }
                        host.setPaused(wasPaused);
                    }
                }
                continue;
            }
            if (e.type != SDL_EVENT_QUIT && menu.event(e)) continue;  // N7c: o menu interno (aberto, a entrada e dele)
            switch (e.type) {
            case SDL_EVENT_QUIT:
                if (std::getenv("BS_APP_TRACE")) std::fprintf(stderr, "[janela] pedido de fechar\n");
                quit = true;
                break;
            case SDL_EVENT_KEY_DOWN:
            case SDL_EVENT_KEY_UP: {
                if (e.key.key == SDLK_F12 && e.type == SDL_EVENT_KEY_DOWN && !e.key.repeat && !a.capture.empty() &&
                    frame.width) {  // captura do quadro exibido
                    const fs::path path = a.capture / ("quadro_" + std::to_string(++captures) + ".bmp");
                    std::printf("captura %s: %s\n", utf8(path).c_str(), writeBmp(path, subs.composed(frame)) ? "ok" : "FALHOU");
                    break;
                }
                if (e.key.key == SDLK_F5 && g_recorder) {
                    if (e.type == SDL_EVENT_KEY_DOWN && !e.key.repeat) g_recorder->pendingCheckpoint = true;  // depois do quadro
                    break;
                }
                if (e.key.key == SDLK_F11 && e.type == SDL_EVENT_KEY_DOWN && !e.key.repeat) {
                    // pelo estado real da janela: o modo de tela do menu tambem o muda
                    SDL_SetWindowFullscreen(window, (SDL_GetWindowFlags(window) & SDL_WINDOW_FULLSCREEN) == 0);
                    break;
                }
                const std::string n = keyName(e.key.key);
                if (!n.empty()) input.key(n, e.type == SDL_EVENT_KEY_DOWN);
                break;
            }
            case SDL_EVENT_WINDOW_FOCUS_LOST:
                input.release_keyboard();
                gfxFailures = 0;
                break;
            case SDL_EVENT_WINDOW_FOCUS_GAINED:
            case SDL_EVENT_WINDOW_RESTORED:
            case SDL_EVENT_WINDOW_PIXEL_SIZE_CHANGED:
                gfxFailures = 0;
                pres.p->window_changed();
                break;
            default: gamepadEvent(input, e); break;
            }
        }
        for (const ni::ConnectionEvent& ev : input.drain_events()) {
            if (ev.kind == ni::ConnectionEvent::Kind::Disconnected) std::printf("[controles] desconectado: %s\n", ev.name.c_str());
            else  // o GUID e o que o usuario copia para um [perfis."<guid>"]
                std::printf("[controles] conectado: %s (GUID %s; %s)\n", ev.name.c_str(), ev.guid.empty() ? "-" : ev.guid.c_str(),
                            ev.profile.empty() ? "mapa [controle]" : ("perfil " + ev.profile).c_str());
        }
        // cursor (app/cursor_policy.h): pelas flags da janela a cada volta, entao Alt+Tab, F11 e a troca de modo pelo menu
        // valem na hora, sem depender da ordem dos eventos
        {
            const SDL_WindowFlags fl  = SDL_GetWindowFlags(window);
            const bs::CursorWhy   why = bs::cursor_state((fl & SDL_WINDOW_FULLSCREEN) != 0, (fl & SDL_WINDOW_INPUT_FOCUS) != 0, menu.open());
            if (why != cursorWhy) {
                bool ok = true;
                if (bs::cursor_hidden(why) != cursorHidden) {
                    ok = bs::cursor_hidden(why) ? SDL_HideCursor() : SDL_ShowCursor();
                    if (ok) cursorHidden = bs::cursor_hidden(why);  // recusado: tenta de novo na proxima volta
                }
                if (ok) cursorWhy = why;
                // o estado efetivo do SDL junto (o teste n7_cursor.py confere que bate com a regra)
                std::fprintf(stderr, "[cursor] %s; SDL %s%s\n", bs::cursor_why_name(why), SDL_CursorVisible() ? "visivel" : "oculto",
                             ok ? "" : (std::string(" (recusado: ") + SDL_GetError() + ")").c_str());
            }
        }
        // falhas de apresentacao viram erro (janela preta com codigo 0 pareceria sucesso):
        // criar a textura falha de vez; as demais so se persistirem (~2 s seguidos)
        bool ok = true;
        host.latestFrame(frame, seq);
        if (g_recorder && g_recorder->pendingCheckpoint)  // F5: com o quadro desta iteracao
            g_recorder->pendingCheckpoint = false, g_recorder->checkpoint(g_spectator.step.load(), frame);
        // N7c: o quadro na area 4:3 da saida e as camadas nativas (legendas, menu) por cima, pela apresentacao atual
        menu.set_recording(!g_recorder && !g_spectator.on, bugs.active());
        menu.update();
        if (menu.take_recording_toggle()) toggleRecording(host, window, menu, bugs, frame);
        int ow = 0, oh = 0;
        pres.p->output_size(ow, oh);
        const auto flags = SDL_GetWindowFlags(window);
        if (quit || !host.running()) break;
        if (ow <= 0 || oh <= 0 || (flags & (SDL_WINDOW_MINIMIZED | SDL_WINDOW_HIDDEN)) ||
            ((flags & SDL_WINDOW_FULLSCREEN) && !(flags & SDL_WINDOW_INPUT_FOCUS))) {
            gfxFailures = 0;
            SDL_Delay(16);
            continue;
        }
        // N9.5 fase 1: com o quadro largo, a imagem larga ocupa o maior 16:9 da saida, e o 4:3 do jogo (camadas, filmes,
        // telas da CPU) e o centro dele
        const uint32_t               wideW    = menu.wide_width();
        const SDL_FRect              wideArea = wideW ? bs::frame_area(ow, oh, wideW, 480) : SDL_FRect{};
        const SDL_FRect              area     = wideW ? bs::center_area(wideArea, 640, wideW) : bs::game_area(ow, oh);
        const bool wideSlot  = frame.hiresSeq && bs::native::render::is_wide_slot(frame.hiresWidth, frame.hiresHeight);
        // um slot largo que sobrou de antes do 4:3 (o quadro largo desligado com o jogo pausado, ex.: troca para o
        // software no menu: nenhum quadro novo e publicado) nunca e desenhado na area 4:3: a imagem da CPU no lugar
        // (revisao Codex 20261108-134326)
        if (!bs::native::render::use_slot(frame.hiresSeq, frame.hiresWidth, frame.hiresHeight, wideW != 0)) frame.hiresSeq = 0;
        const bool wideImage = wideW && wideSlot;
        std::vector<bs::WindowLayer> layers;
        bool                         shot = false;
        const bool timingPause = host.paused() && menu.open();
        const uint64_t uiStart = timingPause ? SDL_GetTicksNS() : 0;
        menu.layers(subs, frame.subtitle, ow, oh, area, layers, shot);
        if (timingPause) pauseUiMs += (SDL_GetTicksNS() - uiStart) / 1000000.0;
        // diagnostico: BS_JANELA_CAPTURA=<pasta> grava a imagem APRESENTADA a cada BS_JANELA_CAPTURA_CADA quadros novos do
        // jogo (padrao 300): o que o jogador ve, com legendas e menu, no tamanho real da janela; BS_JANELA_CAPTURA_VBLANKS=a-b
        // limita a essa faixa
        static const char*     winDir   = std::getenv("BS_JANELA_CAPTURA");
        static const uint64_t  winEvery = [] {
            const char* v = std::getenv("BS_JANELA_CAPTURA_CADA");
            return v && *v ? std::max<uint64_t>(1, std::strtoull(v, nullptr, 10)) : 300ull;
        }();
        static const std::pair<uint64_t, uint64_t> winRange = [] {
            unsigned long long x = 0, y = ~0ull;
            if (const char* v = std::getenv("BS_JANELA_CAPTURA_VBLANKS")) std::sscanf(v, "%llu-%llu", &x, &y);
            return std::pair<uint64_t, uint64_t>{x, y};
        }();
        const bool winShot = winDir && *winDir && frame.vblank && frame.vblank / winEvery != lastWinShot &&
                             frame.vblank >= winRange.first && frame.vblank <= winRange.second;
        std::vector<uint32_t> image;
        // v0.9.7-2: uma imagem da CPU mais larga que 4:3 so vem de um filme de mod (os filmes widescreen: o jogo e os filmes do
        // disco sao 4:3) e ocupa a propria proporcao na janela, em vez de ser espremida na area 4:3. So acima de 640 de largura:
        // o framebuffer do jogo nunca passa de 640 (640x476 e 640x240 tambem contam como "largos" para o is_wide_slot)
        const bool      wideCpu = !frame.hiresSeq && frame.width > 640 && bs::native::render::is_wide_slot(frame.width, frame.height);
        const SDL_FRect cpuArea = wideCpu ? bs::frame_area(ow, oh, frame.width, frame.height) : area;
        // relatorio do F5: duas imagens por segundo. Durante a gravacao no 16:9, a imagem da janela (o quadro da CPU e so o centro)
        const bool picture = frame.vblank != pictureVblank && SDL_GetTicks() - pictureMs >= 500;
        const bool pictureWide = picture && wideW && bugs.active();
        const uint64_t presentStart = SDL_GetTicksNS();
        const bool presented = pres.p->present(frame, seq, wideImage ? wideArea : area, cpuArea, layers,
                                               shot || winShot || pictureWide ? &image : nullptr);
        const double presentMs = (SDL_GetTicksNS() - presentStart) / 1000000.0;
        if (picture) {
            pictureMs = SDL_GetTicks(), pictureVblank = frame.vblank;
            auto p = pictureWide && image.size() >= size_t(ow) * oh ? bs::report::shrink(image, uint32_t(ow), uint32_t(oh), 240)
                                                                   : bs::report::shrink(frame.argb, frame.width, frame.height, 240);
            p.ms = pictureMs, p.vblank = frame.vblank;
            bugs.box.add(std::move(p));
        }
        if (presented && pres.p->frame_shown()) ++presentations;
        if (frame.renderCount >= lastRender) renderUpdates += frame.renderCount - lastRender;
        lastRender = frame.renderCount;
        if (timingPause) {
            pausePresentMs += presentMs;
            ++pauseSamples;
        }
        ok &= presented;
        // N9.5 fase 5C (BS_TELEMETRIA; desligada, so a leitura de um bool): o quadro apresentado (so os que deram certo, com a
        // janela visivel: minimizada, a apresentacao nao mostra nada; revisao Codex 20261110-014042), a CPU desta thread, a linha.
        // Uma volta sem quadro visto quebra a sequencia dos frametimes (revisao Codex 20261110-041638)
        if (bs::native::telemetry::enabled()) {
            if (presented && !(SDL_GetWindowFlags(window) & SDL_WINDOW_MINIMIZED)) bs::native::telemetry::frame_presented();
            else bs::native::telemetry::frame_gap();
            bs::native::telemetry::window_tick(), bs::native::telemetry::tick();
        }
        if (shot && !image.empty()) menu.captured(image, ow, oh);
        if (const std::string why = pres.p->take_post_error(); !why.empty()) menu.shader_failed(why);
        if (winShot && !image.empty() && image.size() >= size_t(ow) * oh) {
            lastWinShot = frame.vblank / winEvery;
            bs::GameFrame f;
            f.argb = std::move(image), f.width = uint32_t(ow), f.height = uint32_t(oh);
            std::error_code ec;
            fs::create_directories(winDir, ec);
            char name[64];
            std::snprintf(name, sizeof name, "janela_v%06llu_%dx%d.bmp", (unsigned long long)frame.vblank, ow, oh);
            writeBmp(fs::path(winDir) / name, f);
        }
#if BS_VALIDACAO
        // N9.8 fase 8.4 (so validacao): BS_JANELA_SAIR_VBLANK=<n> fecha a janela pelo caminho normal depois do VBlank n (as
        // suites da janela leem o resumo do render, que so sai no fim do processo)
        static const uint64_t quitAt = [] {
            const char* v = std::getenv("BS_JANELA_SAIR_VBLANK");
            return v && *v ? std::strtoull(v, nullptr, 10) : 0ull;
        }();
        if (quitAt && frame.vblank >= quitAt) quit = true;
#endif
#if BS_VALIDACAO
        // N9.5 fase 5 (so validacao, revisao Codex 20261110-004711): BS_APRESENTACAO_FALHAR=<n> da a apresentacao Vulkan como
        // falha a partir do n-esimo quadro apresentado: o caminho real do recuo para o SDL (fallbackToSdl, drop_wide)
        static const uint64_t failFrom = [] {
            const char* v = std::getenv("BS_APRESENTACAO_FALHAR");
            return v && *v ? std::strtoull(v, nullptr, 10) : 0ull;
        }();
        static uint64_t presentCount = 0;
        if (failFrom && ++presentCount >= failFrom && std::strcmp(pres.p->name(), "Vulkan") == 0) ok = false;
#endif
        gfxFailures = ok ? 0 : gfxFailures + 1;
        if (gfxFailures >= 120 && std::strcmp(pres.p->name(), "Vulkan") == 0 && fallbackToSdl(window, pres, renderer)) {
            gfxFailures = 0;
            menu.drop_wide();  // N9.5: o SDL nao desenha o slot; o quadro volta ao 4:3 (revisao Codex 20261105-180747)
        }
        // revisao Codex 20261110-011045: tambem com o 4:3 em uso (o 16:9 sai do menu); drop_wide so age uma vez
        if (bs::transitional::render_capture::vulkan_gave_up()) {
            menu.drop_wide("o renderizador ficou no software: a recuperacao do Vulkan falhou");
        }
        if (gfxFailures >= 120) {
            gfxError = std::string("falha ao apresentar o quadro: ") + SDL_GetError();
            break;
        }
        bs::platform::set_failure_vblank(frame.vblank);
        if (!host.running()) quit = true;  // o jogo parou (erro): mostra a mensagem abaixo
        ++shownTotal, presentTotalMs += presentMs;
        logSlow(host, slow, shownTotal, presentTotalMs, frame, ow, oh, pres.p->name(), menu.applied());
        if (SDL_GetTicks() - lastTitle >= 1000) {  // ritmo do jogo no titulo da janela
            const uint64_t now = SDL_GetTicks();
            const double seconds = (now - lastTitle) / 1000.0;
            lastTitle = now;
            g_machine.measure();
            const bs::GameStats s = host.stats();
            const bs::SlowSample total{s.vblanks, s.overBudget, s.gpuRenders, shownTotal, s.workSumMs, s.gpuSumMs, presentTotalMs};
            if (total.vblank >= perfFrom.vblank && total.renders >= perfFrom.renders && total.workMs >= perfFrom.workMs)  // senao, o jogo recomecou
                bugs.box.add(bs::report::Perf{now, s.vblanks, seconds, total.vblank - perfFrom.vblank, frame.renderCount - std::min(frame.renderCount, perfRenders),
                                              total.renders - perfFrom.renders, total.shown - perfFrom.shown, total.workMs - perfFrom.workMs,
                                              total.gpuMs - perfFrom.gpuMs, total.presentMs - perfFrom.presentMs, host.paused(), g_machine.cpuGhz});
            perfFrom = total, perfRenders = frame.renderCount;
            bugs.box.set_info(reportInfo(machine, menu.prefs(), wideW != 0, frame, ow, oh, (flags & SDL_WINDOW_FULLSCREEN) != 0, pres.p->name()));
            char t[240];
            std::snprintf(t, sizeof t, "%s %s - %.1f apresentacoes/s, %.1f quadros 3D/s, %.1f campos/s",
                          kTitle, BS_VERSION, presentations / seconds, renderUpdates / seconds, s.fieldsPerSecond);
            if (pauseSamples && std::getenv("BS_APP_TRACE"))
                std::fprintf(stderr, "[pausa] %llu amostras, interface %.2f ms, apresentacao %.2f ms\n",
                             static_cast<unsigned long long>(pauseSamples), pauseUiMs / pauseSamples,
                             pausePresentMs / pauseSamples);
            presentations = renderUpdates = pauseSamples = 0;
            pauseUiMs = pausePresentMs = 0;
            std::string full = g_spectator.on ? t + spectatorText() : std::string(t);
            if (const std::string n = bugs.notice(); !n.empty()) full += " | " + bs::ui_both(menu.lang(), "Congelamento registrado", "Freeze recorded: ", " / ") + "bugs/" + n;
            if (bugs.active()) full += " | " + recordingTitle(menu.lang());
            if (g_recorder) {
                const uint64_t st = g_spectator.step.load();
                full += (st < g_recorder->rec->base_until() ? " | REPRODUZINDO ate o passo " + std::to_string(g_recorder->rec->base_until())
                                                    : std::string(" | GRAVANDO")) +
                        ", passo " + std::to_string(st) + " (F5 = checkpoint)";
            }
            SDL_SetWindowTitle(window, full.c_str());
        }
    }
    bs::platform::exit_begin();
    watch.reset();
    if (cursorHidden) {  // nunca sai escondido
        SDL_ShowCursor();
        std::fprintf(stderr, "[cursor] visivel (encerramento); SDL %s\n", SDL_CursorVisible() ? "visivel" : "oculto");
    }
    host.requestStop();
    host.join();
    bs::platform::exit_stage("jogo parado");
    bs::native::telemetry::finish();  // N9.5 fase 5C: o resumo depois de parar as threads do jogo (revisao Codex 20261110-014042)
    printStats(host);
    if (pres.p) std::fprintf(stderr, "%s", pres.p->stats().c_str());
    const std::string err = host.error();
    if (!err.empty()) errorBox(window, bs::ui_text(menu.lang(), "O jogo parou com erro:\n", "The game stopped with an error:\n") + err);
    else if (!gfxError.empty()) errorBox(window, bs::ui_text(menu.lang(), "Falha de video:\n", "Video failure:\n") + gfxError);
    bs::platform::exit_stage("estatisticas e avisos");
    return err.empty() && gfxError.empty() ? 0 : 1;
}

// Mapa de acoes (N3-1): controles.toml na pasta do usuario, criado com o padrao na primeira
// execucao; --map (formato antigo "ACAO = TECLA") substitui o teclado. Arquivo invalido: aviso e
// mapa padrao (o jogo abre do mesmo jeito).
bool g_controlsInvalid = false;  // o arquivo foi ignorado: o menu nao o edita
ni::ActionMap loadActionMap(const Args& a, std::string& warning) {
    const fs::path path = userDir() / L"controles.toml";
    std::error_code ec;
    if (!fs::exists(path, ec)) {
        std::ofstream out(path, std::ios::binary);
        out << ni::ActionMap::default_text();
    }
    ni::ActionMap m = ni::ActionMap::defaults();
    std::string   err;
    if (fs::exists(path, ec)) {
        auto parsed = ni::ActionMap::parse(readFile(path), &err);
        if (parsed) m = parsed.value();
        else g_controlsInvalid = true, warning = "O arquivo de controles tem um erro e foi ignorado (valem os controles padrao):\n" +
                       utf8(path) + "\n" + err;
    }
    if (!a.map.empty() && !m.set_keyboard_legacy(readFile(a.map), &err))
        warning += (warning.empty() ? "" : "\n\n") + std::string("Mapa de teclado (--map) ignorado: ") + err;
    std::printf("[controles] mapa: %s%s\n", utf8(path).c_str(), a.map.empty() ? "" : " (teclado de --map)");
    return m;
}

// Entrada (N3-1): tudo passa pelo nucleo nativo (native/platform/input.h) e o Maple le dele pela
// ponte (transitional/input_bridge.h). Janela: teclado e controles (SDL3 Gamepad ou XInput).
// Testes: roteiro (BS_INPUT_SCRIPT) ou gameplay assistido como fonte exclusiva. Sem nada disso no
// headless, nenhuma fonte (testes diferenciais nao dependem do teclado de quem roda).
// Diagnostico BS_CONTROLE_FISICO=<roteiro> (N3-3, so headless): o roteiro (formato de sempre, indice por
// passo ou leitura) descreve CONTROLES FISICOS na posicao padrao (A = botao a, UP = dpup, AX = leftx,
// LT = lefttrigger...), aplicados a um controle simulado num InputSystem real com o mapa de
// BS_CONTROLES_TOML (padrao: o mapa padrao) e o GUID de BS_CONTROLE_GUID. Prova que o remapeamento e os
// perfis produzem no jogo o efeito das acoes equivalentes (test_pd_nativo P9).
ni::SampleFn physicalScript(const char* path) {
    ni::ActionMap m = ni::ActionMap::defaults();
    if (const char* toml = std::getenv("BS_CONTROLES_TOML"); toml && *toml) {
        std::string err;
        auto        parsed = ni::ActionMap::parse(readFile(toml), &err);
        if (!parsed) throw std::runtime_error("BS_CONTROLES_TOML: " + err);
        m = parsed.value();
    }
    auto              phys = std::make_shared<ni::InputSystem>(m);
    const std::string guidText(std::getenv("BS_CONTROLE_GUID") ? std::getenv("BS_CONTROLE_GUID") : "");
    const char*       guid = guidText.empty() ? nullptr : guidText.c_str();
    phys->gamepad_added(1, "controle do roteiro", guidText);
    auto plugged = std::make_shared<bool>(true);
    std::shared_ptr<bs::InputSource> src(bs::make_scripted_input(readFile(path)));
    std::fprintf(stderr, "[input] roteiro fisico %s (mapa %s, GUID %s)\n", path,
                 std::getenv("BS_CONTROLES_TOML") ? std::getenv("BS_CONTROLES_TOML") : "padrao", guid ? guid : "-");
    // DESCONECTADO tira o controle (ele solta tudo; o teclado continua, entao a porta do jogo fica
    // presente e neutra); o estado seguinte o reconecta com o mesmo GUID (o perfil volta a valer)
    return [phys, src, plugged, guidText](const ni::SampleContext& ctx) {
        const bs::PadState p = src->read(0, ctx.sample);
        if (!p.connected) {
            if (*plugged) phys->gamepad_removed(1), *plugged = false;
            return phys->latch(ctx);
        }
        if (!*plugged) phys->gamepad_added(1, "controle do roteiro", guidText), *plugged = true;
        if (p.buttons & (bs::kPadC | bs::kPadZ | bs::kPadD)) throw std::runtime_error("BS_CONTROLE_FISICO: C/Z/D nao tem botao fisico padrao");
        static const std::pair<uint16_t, const char*> kButtons[] = {
            {bs::kPadA, "a"},       {bs::kPadB, "b"},          {bs::kPadX, "x"},          {bs::kPadY, "y"},
            {bs::kPadStart, "start"}, {bs::kPadUp, "dpup"},    {bs::kPadDown, "dpdown"}, {bs::kPadLeft, "dpleft"},
            {bs::kPadRight, "dpright"}};
        for (const auto& [bit, name] : kButtons) phys->gamepad_button(1, name, (p.buttons & bit) != 0);
        phys->gamepad_axis(1, "leftx", ib::axis_from_byte(p.joyx));
        phys->gamepad_axis(1, "lefty", ib::axis_from_byte(p.joyy));
        phys->gamepad_axis(1, "rightx", ib::axis_from_byte(p.joy2x));
        phys->gamepad_axis(1, "righty", ib::axis_from_byte(p.joy2y));
        phys->gamepad_axis(1, "lefttrigger", ib::trigger_from_byte(p.ltrig));
        phys->gamepad_axis(1, "righttrigger", ib::trigger_from_byte(p.rtrig));
        return phys->latch(ctx);
    };
}

std::unique_ptr<ni::InputSystem> setupInput(const Args& a, bool window, std::string& warning,
                                            std::shared_ptr<bs::LiveScriptInput> live = nullptr) {
    std::unique_ptr<ni::InputSystem> sys;
    if (const char* fis = std::getenv("BS_CONTROLE_FISICO"); fis && *fis && !window && !live) {
        if (std::getenv("BS_INPUT_SCRIPT")) throw std::runtime_error("BS_CONTROLE_FISICO e BS_INPUT_SCRIPT sao exclusivos");
        sys = std::make_unique<ni::InputSystem>();
        sys->set_test_source(physicalScript(fis));
    } else if (live) {
        sys = std::make_unique<ni::InputSystem>();
        sys->set_test_source(ib::from_runtime_source(live));
    } else if (const char* script = std::getenv("BS_INPUT_SCRIPT")) {
        sys = std::make_unique<ni::InputSystem>();
        sys->set_test_source(ib::from_runtime_source(std::shared_ptr<bs::InputSource>(bs::make_scripted_input(readFile(script)))));
        std::fprintf(stderr, "[input] roteiro %s\n", script);
    } else if (window) {
        sys = std::make_unique<ni::InputSystem>(loadActionMap(a, warning));
        if (sys->map().options.backend == "xinput") sys->enable_xinput();
    } else if (const char* host = std::getenv("BS_INPUT"); host && std::string(host) == "host") {
        // headless com o teclado do Windows e XInput (diagnostico, como antes do N3-1)
        std::vector<std::unique_ptr<bs::InputSource>> v;
        const char* map = std::getenv("BS_INPUT_MAP");
        v.push_back(bs::make_keyboard_input(map ? readFile(map) : ""));
        v.push_back(bs::make_xinput_input());
        sys = std::make_unique<ni::InputSystem>();
        sys->set_test_source(ib::from_runtime_source(std::shared_ptr<bs::InputSource>(bs::make_combined_input(std::move(v)))));
        std::fprintf(stderr, "[input] teclado%s + XInput\n", map ? " (mapa do usuario)" : "");
    }
    // N3-2: no --controles nativo o pd nativo tira as amostras e o Maple nao tem controle nem
    // fonte (a ponte so fica no negativo BS_PAD_NATIVO_MUTACAO=maple). Sem fonte nenhuma, um
    // InputSystem vazio: controle presente e neutro, como o estado fixo do Maple no legado.
    // N8.4: a ponte para o Maple (controle no barramento) so existe na validacao; o produto recusa antes o que a pede.
    if (a.controls == bs::ControlsProvider::Native) {
        if (!sys) sys = std::make_unique<ni::InputSystem>();
#if BS_VALIDACAO
        const char* m = std::getenv("BS_PAD_NATIVO_MUTACAO");
        ib::install(m && std::strstr(m, "maple") ? sys.get() : nullptr);
#endif
        return sys;
    }
#if BS_VALIDACAO
    ib::install(sys.get());
#endif
    return sys;
}

// Controles pelo SDL3 (N3-1): o SDL ja traz o banco de mapeamentos de Xbox, PlayStation, Switch e
// genericos; os nomes de botoes e eixos do SDL sao os do arquivo de controles.
void gamepadEvent(ni::InputSystem& sys, const SDL_Event& e) {
    switch (e.type) {
    case SDL_EVENT_GAMEPAD_ADDED:
        if (SDL_Gamepad* g = SDL_OpenGamepad(e.gdevice.which)) {
            const char* n = SDL_GetGamepadName(g);
            char        guid[33] = {};  // N3-3: perfis por GUID ([perfis."<guid>"] no controles.toml)
            SDL_GUIDToString(SDL_GetGamepadGUIDForID(e.gdevice.which), guid, sizeof guid);
            sys.gamepad_added(e.gdevice.which, n ? n : "controle", guid);
        }
        break;
    case SDL_EVENT_GAMEPAD_REMOVED:
        sys.gamepad_removed(e.gdevice.which);
        if (SDL_Gamepad* g = SDL_GetGamepadFromID(e.gdevice.which)) SDL_CloseGamepad(g);
        break;
    case SDL_EVENT_GAMEPAD_BUTTON_DOWN:
    case SDL_EVENT_GAMEPAD_BUTTON_UP:
        if (const char* n = SDL_GetGamepadStringForButton(SDL_GamepadButton(e.gbutton.button)))
            sys.gamepad_button(e.gbutton.which, n, e.type == SDL_EVENT_GAMEPAD_BUTTON_DOWN);
        break;
    case SDL_EVENT_GAMEPAD_AXIS_MOTION:
        if (const char* n = SDL_GetGamepadStringForAxis(SDL_GamepadAxis(e.gaxis.axis))) {
            const bool trig = e.gaxis.axis == SDL_GAMEPAD_AXIS_LEFT_TRIGGER || e.gaxis.axis == SDL_GAMEPAD_AXIS_RIGHT_TRIGGER;
            sys.gamepad_axis(e.gaxis.which, n, trig ? ni::trigger_from_s16(e.gaxis.value) : ni::axis_from_s16(e.gaxis.value));
        }
        break;
    default: break;
    }
}

// Pasta dos saves nativos (N4, decisao do mantenedor 2026-10-19): Documentos\DC-Recomp\Blue Stinger\saves
// (FOLDERID_Documents, que segue o redirecionamento do Windows); --saves-pasta <dir> ou --saves-portatil
// (saves\ ao lado do executavel) escolhem outra. Sem a pasta Documentos, a pasta do usuario do log.
// instalacao.toml ao lado do executavel (gravado pelo BlueStinger-Recompiler, "Modo portatil") pede
// saves\ ali tambem, inclusive ao abrir o jogo direto e depois de mover a pasta.
// --headless (testes e diagnostico) sem --saves-pasta/--saves-portatil: cartao vazio e temporario do
// processo (apagado no fim), para que nenhum teste leia ou grave os saves do usuario.
struct TempSaves {
    fs::path dir;
    ~TempSaves() {
        std::error_code ec;
        if (!dir.empty()) fs::remove_all(dir, ec);
    }
};
TempSaves g_tempSaves;

// "auto" (o padrao): o idioma do sistema se houver um pacote de legendas nele (2026-11-24: espanhol, frances, russo, japones e
// chines), senao pt-BR se um pacote de mods\ tiver as falas em pt-BR, senao en-US, senao desligadas (com aviso).
std::vector<std::string> autoSubtitleCandidates() {
    static const std::pair<const char*, const char*> kPacote[] = {{"pt", "pt-BR"}, {"en", "en-US"}, {"es", "es-ES"},
                                                                  {"fr", "fr-FR"}, {"ru", "ru-RU"}, {"ja", "ja-JP"},
                                                                  {"zh", "zh-CN"}};
    std::vector<std::string> out;
    auto add = [&](const std::string& l) {
        if (std::find(out.begin(), out.end(), l) == out.end()) out.push_back(l);
    };
    int n = 0;
    if (SDL_Locale** locs = SDL_GetPreferredLocales(&n)) {
        for (int i = 0; i < n; ++i) {
            if (!locs[i] || !locs[i]->language) continue;
            const std::string lang = locs[i]->language;
            for (const auto& [pri, pkg] : kPacote)
                if (lang == pri) add(pkg);
        }
        SDL_free(locs);
    }
    add("pt-BR");
    add("en-US");
    return out;
}

std::string resolveAutoSubtitles() {
    const auto mods = bs::native::localization::ModPackages::discover(modsPath(), bs::kJogoIdentidade);
    for (const auto& lang : autoSubtitleCandidates())
        if (const auto f = mods.find("legendas/falas.{idioma}.toml", lang); f && f->language == lang) {
            std::fprintf(stderr, "[legenda] idioma automatico: %s (pacote %s)\n", lang.c_str(), f->package->id.c_str());
            return lang;
        }
    std::fprintf(stderr, "[legenda] idioma automatico: nenhum pacote de legendas em mods\\; legendas desativadas\n");
    return {};
}

// Idioma das legendas: --legendas > legendas.idioma do instalacao.toml > "auto" (padrao). "" = desligadas.
std::string subtitlesLanguage(const Args& a) {
    std::string out;
    if (a.subtitlesSet) {
        if (bs::native::install::parse_subtitles(a.subtitles, &out)) return out == "auto" ? resolveAutoSubtitles() : out;
        std::fprintf(stderr, "[legenda] --legendas \"%s\" invalido; usando o automatico\n", a.subtitles.c_str());
        return resolveAutoSubtitles();
    }
    std::string warn;
    const auto  cfg = bs::native::install::read_config(exeDir(), &warn);
    if (!warn.empty()) std::fprintf(stderr, "[legenda] %s\n", warn.c_str());
    return cfg.subtitles == "auto" ? resolveAutoSubtitles() : cfg.subtitles;
}

// N9.5 fase 5B (so validacao, revisao Codex 20261110-011045): BS_VK_ALTURA_MAX=<altura> finge uma GPU com esse limite
// 4:3 (VulkanStats::max_internal_height), para provar o limite do 16:9 e as transicoes numa GPU com folga
uint32_t simulatedGpuLimit(uint32_t real) {
#if BS_VALIDACAO
    if (const char* v = std::getenv("BS_VK_ALTURA_MAX"); v && *v) {
        const uint32_t h = uint32_t(std::strtoul(v, nullptr, 10));
        if (h >= 480 && h < real) {
            std::fprintf(stderr, "[validacao] limite da GPU simulado: %u (real %u)\n", h, real);
            return h;
        }
    }
#endif
    return real;
}

fs::path savesRoot(const Args& a) {
    // Precedencia: --saves-pasta > --saves-portatil > instalacao.toml (modo portatil gravado pelo
    // BlueStinger-Recompiler; vale ao abrir o executavel direto) > no --headless, cartao temporario >
    // Documentos. O portatil fica dentro da propria instalacao, entao vale tambem no --headless.
    std::string                     warn;
    const bs::native::install::InstallConfig cfg = bs::native::install::read_config(exeDir(), &warn);
    if (!warn.empty()) std::fprintf(stderr, "[saves] %s\n", warn.c_str());
    if (!a.savesDir.empty() || a.savesPortable || cfg.saves == bs::native::install::SavesLocation::Portable) {
        if (a.savesDir.empty() && !a.savesPortable) std::fprintf(stderr, "[saves] modo portatil (instalacao.toml)\n");
        return bs::native::install::saves_root(a.savesDir, a.savesPortable, exeDir(), cfg, {}, {});
    }
    if (a.headless && a.savesImport.empty() && a.savesExport.empty()) {
        if (g_tempSaves.dir.empty())
            g_tempSaves.dir = fs::temp_directory_path() / (L"bs-saves-headless-" + std::to_wstring(bs::platform::process_id()));
        std::error_code ec;
        fs::remove_all(g_tempSaves.dir, ec);
        return g_tempSaves.dir;
    }
    fs::path root = bs::platform::default_saves_dir();
    if (root.empty()) {
        root = userDir() / L"saves";
        std::fprintf(stderr, "[saves] pasta Documentos indisponivel: usando %s\n", utf8(root).c_str());
    }
    if (*bs::kVersaoPastaSaves) root /= bs::kVersaoPastaSaves;  // PAL P6: cada versao do jogo com a sua subpasta
    return root;
}

// N9.2: os pontos de entrada nativos do titulo, na Remastered, a cada sessao (app/remaster/entrada_titulo.h). Reproducao e
// testes, sem janela: BS_REMASTER_ACOES=<arquivo> com linhas "passo acao [arquivo]" (os eventos de uma gravacao) e
// BS_REMASTER_PEDIR=<acao>[:<arquivo>] (o pedido que o menu nativo faria, aplicado no primeiro quadro em que o titulo aceita).
// Com BS_GRAVAR, cada acao aplicada vai para <gravacao>.acoes (o mesmo formato).
void remasterSession() {
    namespace rm = bs::remaster;
    std::vector<rm::Evento> eventos;
    if (const char* f = std::getenv("BS_REMASTER_ACOES"); f && *f) {
        std::ifstream in(f);
        if (!in) throw std::runtime_error(std::string("BS_REMASTER_ACOES: nao abre ") + f);
        for (std::string l; std::getline(in, l);) {
            l = l.substr(0, l.find('#'));
            std::istringstream ls(l);
            rm::Evento         e;
            std::string        nome;
            if (!(ls >> e.passo >> nome)) continue;
            if (!rm::acao_de_nome(nome, e.acao)) throw std::runtime_error("BS_REMASTER_ACOES: acao desconhecida: " + nome);
            ls >> e.arquivo;
            if (e.arquivo < 0 || e.arquivo > 5) throw std::runtime_error("BS_REMASTER_ACOES: arquivo fora de 0..5");
            eventos.push_back(e);
        }
    }
    std::function<void(const rm::Evento&)> aplicado;
    if (const char* g = std::getenv("BS_GRAVAR"); g && *g) {
        const std::string path = std::string(g) + ".acoes";
        // uma gravacao nova comeca o arquivo vazio; os reinicios da mesma execucao ("Menu principal") acrescentam
        // (revisao Codex 20261104-222855)
        static bool zerado = false;
        if (!zerado) {
            if (FILE* f = std::fopen(path.c_str(), "w")) std::fclose(f);
            zerado = true;
        }
        aplicado = [path](const rm::Evento& e) {
            if (FILE* f = std::fopen(path.c_str(), "a")) {
                std::fprintf(f, "%llu %s %d\n", static_cast<unsigned long long>(e.passo), rm::acao_nome(e.acao), e.arquivo);
                std::fclose(f);
            }
        };
    }
    // o menu original so deixa de ser desenhado quando o menu nativo conduz o titulo (a janela com a interface ou a reproducao
    // de eventos dela); um roteiro ou uma gravacao-base conduzem o menu original, inteiro (revisao Codex 20261104-222855)
    const bool roteiroOriginal = (std::getenv("BS_INPUT_SCRIPT") || std::getenv("BS_GRAVAR_BASE")) && eventos.empty() &&
                                 !std::getenv("BS_REMASTER_PEDIR");
    std::vector<rm::Evento> eventosSave;
    for (auto it = eventos.begin(); it != eventos.end();)
        if (it->acao == rm::Acao::Salvar || it->acao == rm::Acao::CancelarSave) eventosSave.push_back(*it), it = eventos.erase(it);
        else ++it;
    rm::SaveNativo::get().instalar(std::move(eventosSave), aplicado);
    if (const char* sv = std::getenv("BS_REMASTER_SALVAR"); sv && *sv)
        rm::SaveNativo::get().escolha_automatica(std::string(sv) == "cancelar" ? rm::Acao::CancelarSave : rm::Acao::Salvar,
                                                 std::string(sv) == "cancelar" ? 0 : std::atoi(sv));
    rm::EntradaTitulo::get().instalar(std::move(eventos), std::move(aplicado), !roteiroOriginal);
    if (const char* p = std::getenv("BS_REMASTER_PEDIR"); p && *p) {
        std::string s = p, nome = s.substr(0, s.find(':'));
        rm::Acao    a;
        if (!rm::acao_de_nome(nome, a)) throw std::runtime_error("BS_REMASTER_PEDIR: acao desconhecida: " + nome);
        const int arquivo = s.find(':') == std::string::npos ? 0 : std::atoi(s.c_str() + s.find(':') + 1);
        rm::EntradaTitulo::get().pedir(a, arquivo);
    }
}

bs::GameOptions gameOptions(const Args& a) {
    bs::GameOptions opt;
    opt.data              = a.gameData;
    opt.modAssets         = modsPath(L"assets");  // mods de arquivos (opcional)
    opt.flash             = a.flash;
    opt.files             = a.files;
    opt.system            = a.system;
    opt.time              = a.time;
    opt.controls          = a.controls;
    opt.saves             = a.saves;
    if (a.saves == bs::SavesProvider::Native) opt.savesRoot = savesRoot(a);
    opt.video             = a.video;
    opt.render            = a.render == 1 ? bs::RenderProvider::Native : bs::RenderProvider::Software;
    opt.audioEffects      = a.audioEffects;
    opt.audioVoices       = a.audioVoices;
    opt.audioMusic        = a.audioMusic;
    opt.dubbing           = a.dubbing;
    opt.modAudio          = modsPath(L"audio");  // dublagens e audio de mods (opcional)
    opt.modVideo          = modsPath(L"video");  // filmes e legendas de mods (opcional)
    opt.subtitles         = subtitlesLanguage(a);
    opt.registerFunctions = [] { bsg::register_functions(); };
    if (a.cameraMode >= 0) opt.camera.mode = st::CameraMode(a.cameraMode);
    opt.camera            = bs::native::edition::clamp_to(opt.camera, editionProfile());
    opt.realtime          = a.headless == 0;
    opt.vblankLimit       = a.headless;
    opt.onSessionStart = [] {
        bs::platform::watch_this_thread();  // o registro de travamento da janela
        if (editionProfile().native_menus) remasterSession();  // N9.2
    };
    return opt;
}

const char* kUsage =
    "uso: bluestinger [--data <pasta>] [--flash <arquivo>] [--map <arquivo>] [--scale N] [--capture <dir>]\n"
    "     bluestinger [--data <pasta>] --headless <vblanks> [--dump <arquivo.bmp>] [--dump-every N --capture <dir>]\n"
    "     bluestinger [--data <pasta>] --verify-data\n"
    "     bluestinger --version\n"
    "     --arquivos nativo|legado: provedor dos arquivos do jogo (padrao: nativo; legado so no build de validacao)\n"
    "     --sistema nativo|hle: syscalls do sistema (padrao: nativo = servico nativo; hle = BIOS, GD-ROM e flash\n"
    "       simulados, so no build de validacao, implicito com --arquivos legado, --flash e BS_GDROM_TIMING)\n"
    "     --tempo nativo|legado|experimental: provedor de tempo e eventos (padrao na janela: experimental =\n"
    "       tempo logico sem ciclos estimados, N2b-2; padrao no --headless: nativo = o estavel, por ciclos, e o\n"
    "       recuo; legado so para comparacao ate o N8)\n"
    "     --controles nativo|legado: provedor dos controles (padrao: nativo = o SDK de controles alimentado\n"
    "       direto, sem controle no Maple; legado = pelo Maple emulado, so no build de validacao)\n"
    "     --saves nativo|legado: saves (padrao: nativo = arquivos em Documentos\\DC-Recomp\\Blue Stinger\\saves;\n"
    "       legado = sem VMU, so no build de validacao; --saves-portatil = saves\\ ao lado do executavel;\n"
    "       --saves-pasta <dir> = outra pasta)\n"
    "     --saves-importar <arquivo.vms> | --saves-exportar <arquivo.vms> [--saves-nome BLUESTIN.00n]:\n"
    "       copia um save de VMU (VMS) para a pasta de saves, ou de la para fora, e sai\n"
    "     --video nativo|legado: filmes (padrao: nativo = MP4 do Builder em data\\video, mods em mods\\video;\n"
    "       legado = Sofdec original, so no build de validacao)\n"
    "     --render nativo|software: renderizador (padrao na janela: nativo = Vulkan, com recuo para o software sem\n"
    "       Vulkan ou se o dispositivo falhar; padrao no --headless: software = rasterizador de referencia, e --render\n"
    "       nativo o troca pelo Vulkan nas baterias; BS_RENDER muda o padrao;\n"
    "       o graficos.toml do menu vale sobre o padrao da janela)\n"
    "     --apresentacao vulkan|sdl: janela (padrao: vulkan = apresentacao direta pelo dispositivo do renderizador, a\n"
    "       resolucao interna sem passar pela CPU; sdl = SDL_Renderer, recuo; BS_APRESENTACAO=sdl muda o padrao)\n"
    "     --resolucao-interna <altura>: resolucao interna do Vulkan so nesta execucao (480 = original; 720, 1080)\n"
    "     --legendas <idioma>|auto|nenhuma: legendas de mods nos filmes e nas falas (padrao: auto = pt-BR se o pacote\n"
    "       estiver instalado, senao en-US; ou legendas.idioma do instalacao.toml; en-US recua para en)\n"
    "     --audio nativo|legado: os tres provedores de audio de uma vez (padrao: nativo; legado = SDK de som e driver\n"
    "       Manatee originais na AICA emulada, so no build de validacao); as opcoes abaixo valem sobre ela\n"
    "     --audio-efeitos nativo|legado: efeitos sonoros (padrao: nativo = BS_SND.MLT do disco pelo mixer nativo)\n"
    "     --audio-falas nativo|legado: falas (padrao: nativo = WAV do disco e dublagens de mods)\n"
    "     --audio-musica nativo|legado: musica (padrao: nativo = sequenciador e sintetizador Manatee em C++ com os\n"
    "       M*.MPB/MSB e o MANATEE.DRV do disco, e o DSP da AICA)\n"
    "     --camera original|livre: camera livre no analogico direito so nesta execucao (padrao: [camera] do\n"
    "       controles.toml, ou original; original = a camera do jogo, sem nada instalado)\n"
    "     --map <arquivo>: teclado no formato antigo ACAO = TECLA (substitui o [teclado] de controles.toml)\n"
    "Os dados do jogo ficam em data\\ ao lado do executavel (preparados pelo Blue Stinger Builder).\n"
    "Controles: controles.toml na pasta do usuario (ao lado do bluestinger.log), criado na primeira execucao.\n";

const char* kNoCdi =
    "O jogo nao le mais o CDI: os dados ficam na pasta data\\ ao lado do executavel, preparada\n"
    "pelo Blue Stinger Builder a partir do seu CDI. Rode o executavel sem argumentos.";

int mainHeadless(Args& a) {
    std::string err;
    if (!validateData(a.gameData, a.files, err)) {
        std::fprintf(stderr, "erro: %s\n", err.c_str());
        return 1;
    }
    // desenvolvimento: gameplay assistido (app/assist.h); a entrada vem so dos comandos
    std::unique_ptr<bs::Assist>      assist;
    std::unique_ptr<ni::InputSystem> input;
    std::string                      warning;  // sem janela: nao ha mapa de usuario a avisar
    if (const auto dir = bs::platform::env(L"BS_ASSISTIDO"); dir && !dir->empty()) {
        if (std::getenv("BS_INPUT_SCRIPT")) throw std::runtime_error("BS_ASSISTIDO e BS_INPUT_SCRIPT sao exclusivos");
        std::shared_ptr<bs::LiveScriptInput> live = bs::make_live_script_input();
        assist = std::make_unique<bs::Assist>(fs::path(*dir), live.get());
        input  = setupInput(a, false, warning, live);
    }
    else input = setupInput(a, false, warning);
    bs::GameOptions opt = gameOptions(a);
    // N9.5 fase 1: o quadro largo so existe na Remastered e no Vulkan (o software e a Original ficam em 4:3)
    if (a.aspect == 2 && (!editionProfile().wide_frame || opt.render != bs::RenderProvider::Native)) {
        std::fprintf(stderr, "erro: --proporcao 16:9 so na edicao Remastered com --render nativo\n");
        return 2;
    }
    if (a.shadows == 2 && (!editionProfile().lighting_effects || opt.render != bs::RenderProvider::Native)) {  // N9.6 fase 4
        std::fprintf(stderr, "erro: --sombras aprimoradas so na edicao Remastered com --render nativo\n");
        return 2;
    }
    if (a.filter >= 2 && (!editionProfile().texture_filtering || opt.render != bs::RenderProvider::Native)) {  // N9.8 fase 8.1
        std::fprintf(stderr, "erro: --filtragem bilinear|anisotropica so na edicao Remastered com --render nativo\n");
        return 2;
    }
    if (a.aa >= 2 && (!editionProfile().antialiasing || opt.render != bs::RenderProvider::Native)) {  // N9.8 fase 8.3
        std::fprintf(stderr, "erro: --antialiasing area|bordas so na edicao Remastered com --render nativo\n");
        return 2;
    }
    if (a.hdTextures == 2 && (!editionProfile().hd_textures || opt.render != bs::RenderProvider::Native)) {  // N9.8 fase 8.2
        std::fprintf(stderr, "erro: --texturas-hd ligado so na edicao Remastered com --render nativo\n");
        return 2;
    }
    if (a.water >= 2 && (!editionProfile().enhanced_water || opt.render != bs::RenderProvider::Native)) {  // N9.7
        std::fprintf(stderr, "erro: --agua aprimorada|alta so na edicao Remastered com --render nativo\n");
        return 2;
    }
    if (a.light == 2 && (!editionProfile().lighting_effects || opt.render != bs::RenderProvider::Native)) {  // N9.6 fase 3
        std::fprintf(stderr, "erro: --iluminacao ligado so na edicao Remastered com --render nativo\n");
        return 2;
    }
    if (a.ssao == 2 && (!editionProfile().lighting_effects || opt.render != bs::RenderProvider::Native)) {  // N9.6 fase 1
        std::fprintf(stderr, "erro: --ssao ligado so na edicao Remastered com --render nativo\n");
        return 2;
    }
    opt.input           = input.get();
    if (assist) opt.vblankHook = [&assist](const bs::GameOptions::VblankView& v) { return assist->onVblank(v); };
    bs::native::render::TexturePacks packs;  // N9.8 fase 8.2: antes do host (vive mais que a thread do jogo)
    bs::GameHost host;
    if (a.dumpEvery && !a.capture.empty()) opt.captureEvery = a.dumpEvery, opt.capture = headlessCapture(a);
    const bool headlessNative = opt.render == bs::RenderProvider::Native;
    // N9.6 fase 2b: o catalogo de materiais so na Remastered (a Original nao calcula identidade nenhuma para ele)
    bs::transitional::render_capture::set_materials(editionProfile().lighting_effects);
    // N9.8 fase 8.2: as texturas HD sem janela so com --texturas-hd ligado (validado acima)
    if (a.hdTextures == 2) {
        packs = discoverTexturePacks();
        host.setTexturePacks(&packs);
    }
    host.start(std::move(opt));
    if (a.hdTextures == 2) host.setHdTextures(true);
    if (a.internalHeight) {
        // N9.5 fase 5B: o mesmo limite da janela (o alvo largo tem outro); a altura desce pelos degraus do menu ate caber
        uint32_t h = a.internalHeight;
        if (h > 480 && headlessNative) {
            std::string vkErr;
            if (const auto dev = bs::native::render::vulkan_shared(&vkErr)) {
                const uint32_t lim = st::max_internal_height(a.aspect == 2 ? st::Aspect::Wide16x9 : st::Aspect::Original4x3,
                                                             simulatedGpuLimit(dev->stats().max_internal_height), 4320);
                h = st::effective_internal_height(h, lim);
                if (h != a.internalHeight)
                    std::fprintf(stderr, "[render] resolucao interna: %u pedida, %u em uso (limite da GPU%s)\n", a.internalHeight, h,
                                 a.aspect == 2 ? " para o quadro largo" : "");
            }
        }
        host.setRenderScale(float(h) / 480.f);
    }
    if (a.aspect == 2) host.setWideWidth(bs::native::render::kWideWidth);  // validado antes de comecar (headlessAspect)
    if (a.light == 2) host.setLighting(true);  // N9.6 fase 3 (validado acima)
    if (a.shadows == 2) host.setShadows(true);  // N9.6 fase 4 (validado acima)
    if (a.water >= 2) host.setWaterQuality(uint32_t(a.water - 1));  // N9.7 (validado acima)
    if (a.filter >= 2) host.setFiltering(uint32_t(a.filter - 1), 16);  // N9.8 fase 8.1 (validado acima)
    if (a.aa == 3) host.setEdgeAntialiasing(true);  // N9.8 fase 8.3: sem janela so as bordas (a area e da apresentacao)
#if BS_VALIDACAO
    if (hudMaskEnv() == 1) {  // N9.8 fase 8.4: so validacao, a mascara do HUD tambem sem a janela (o alfa do slot)
        bs::transitional::render_capture::set_hud_mask_diagnostic();
        std::fprintf(stderr, "[render] BS_HUD_MASCARA=1: a mascara do HUD no alfa do slot (so validacao)\n");
    }
#endif
    if (a.ssao == 2)  // N9.6 fase 1 (validado acima); sem --ssao-qualidade, a media (o padrao do graficos.toml)
        host.setAmbientOcclusion(true, a.ssaoQuality >= 0 ? uint32_t(a.ssaoQuality) : uint32_t(st::SsaoQuality::Medium));
#if BS_VALIDACAO
    // N9.2: prova do reinicio (GameHost::restart, "Menu principal" da Remastered): BS_REINICIO_TESTE=<vblanks> reinicia a
    // sessao uma vez depois desses VBlanks; a sessao nova tem de dar o mesmo estado por passo de um processo novo
    if (const char* r = std::getenv("BS_REINICIO_TESTE"); r && *r) {
        const uint64_t at = std::strtoull(r, nullptr, 10);
        while (host.running() && host.vblanks() < at) std::this_thread::sleep_for(std::chrono::milliseconds(1));
        std::fprintf(stderr, "[reinicio] no VBlank %llu\n", static_cast<unsigned long long>(host.vblanks()));
        host.restart();
    }
#endif
    const int rc = runHeadless(host, a);
    host.requestStop();
    host.join();
    bs::native::telemetry::finish();  // N9.5 fase 5C: o resumo depois de parar as threads do jogo (revisao Codex 20261110-014042)
#if BS_VALIDACAO
    ib::install(nullptr);  // a thread do jogo ja parou: a fonte pode sair antes do InputSystem
#endif
    return rc;
}

// --saves-importar / --saves-exportar: um arquivo VMS (o de uma VMU, p.ex. extraido do Flycast) entra
// na pasta de saves nativa como o slot --saves-nome, ou sai dela. A importacao so aceita VMS integro
// (cabecalho e CRC) e usa a mesma gravacao atomica do jogo; nao sobrescreve save de versao futura.
int mainSavesTransfer(const Args& a) {
    namespace ns          = bs::native::saves;
    const fs::path   root = savesRoot(a);
    ns::FileStoreOptions so;
    so.log = [](const std::string& m) { std::fprintf(stderr, "%s\n", m.c_str()); };
    auto                store = ns::make_file_store(root, so);
    const bool          imp   = !a.savesImport.empty();
    if (!imp) {  // o destino nao pode ser um arquivo do proprio slot (trocaria o envelope por um VMS puro)
        std::error_code ec;
        const fs::path  out = fs::weakly_canonical(a.savesExport, ec);
        for (const wchar_t* ext : {L".bsv", L".bsv.bak", L".bsv.tmp"}) {
            const fs::path own = fs::weakly_canonical(root / L"card0" / (fs::path(a.savesName).wstring() + ext), ec);
            if (fs::equivalent(out, own, ec) || out == own) {
                std::fprintf(stderr, "erro: o destino da exportacao e o proprio arquivo do slot %s\n", a.savesName.c_str());
                return 1;
            }
        }
    }
    const ns::SaveError e     = imp ? ns::import_vms(*store, 0, a.savesName, a.savesImport)
                                    : ns::export_vms(*store, 0, a.savesName, a.savesExport);
    if (e != ns::SaveError::None) {
        std::fprintf(stderr, "erro: %s %s: %s\n", imp ? "importar" : "exportar", a.savesName.c_str(), ns::save_error_name(e));
        return 1;
    }
    std::printf("%s %s %s %s (pasta %s)\n", imp ? "importado" : "exportado", utf8(imp ? a.savesImport : a.savesExport).c_str(),
                imp ? "->" : "<-", a.savesName.c_str(), utf8(root).c_str());
    return 0;
}

int mainVerifyData(const Args& a) {
    std::string err;
    if (!validateData(a.gameData, a.files, err)) {
        std::fprintf(stderr, "erro: %s\n", err.c_str());
        return 1;
    }
    const std::string bad = bs::disc::check_runtime_files(a.gameData);
    if (!bad.empty()) {
        std::fprintf(stderr, "erro: %s\n", bad.c_str());
        return 1;
    }
    std::printf("dados do jogo conferidos: %s\n", utf8(a.gameData).c_str());
    return 0;
}

int mainWindow(Args& a) {
    if (const auto dir = bs::platform::env(L"BS_ASSISTIDO"); dir && !dir->empty()) {
        std::fprintf(stderr, "erro: BS_ASSISTIDO exige --headless\n");
        return 2;
    }
    // dados validados antes de abrir a janela: sem eles, so a mensagem
    std::string err;
    if (!validateData(a.gameData, a.files, err)) {
        std::fprintf(stderr, "erro: %s\n", err.c_str());
        nativeBox("Os dados do jogo nao puderam ser carregados.\n\n" + err, bs::platform::BoxKind::Error);
        return 1;
    }
    if (!SDL_Init(SDL_INIT_VIDEO)) {
        const std::string msg = std::string("nao foi possivel iniciar o video: ") + SDL_GetError();
        std::fprintf(stderr, "erro: %s\n", msg.c_str());
        nativeBox(msg, bs::platform::BoxKind::Error);
        return 1;
    }
    const std::string title = std::string(kTitle) + " " + BS_VERSION;
    // N7c: apresentacao direta pelo Vulkan (o mesmo dispositivo do renderizador: a resolucao interna nao passa pela
    // CPU) quando ha Vulkan; senao, ou com --apresentacao sdl / BS_APRESENTACAO=sdl, o SDL_Renderer
    bool wantVk = a.present != 0;
    if (const char* e = std::getenv("BS_APRESENTACAO"); a.present < 0 && e && std::strcmp(e, "sdl") == 0) wantVk = false;
    if (wantVk && SDL_Vulkan_LoadLibrary(nullptr)) {
        Uint32             n   = 0;
        const char* const* ext = SDL_Vulkan_GetInstanceExtensions(&n);
        if (ext && n) bs::native::render::vulkan_shared_configure(std::vector<std::string>(ext, ext + n));
        else wantVk = false;
    } else {
        wantVk = false;
    }
    SDL_Window* window = SDL_CreateWindow(title.c_str(), 640 * a.scale, 480 * a.scale,
                                          SDL_WINDOW_RESIZABLE | (wantVk ? SDL_WINDOW_VULKAN : 0));
    PresenterRef  pres;
    SDL_Renderer* renderer = nullptr;
    if (window && wantVk) {
        std::string perr;
        pres.p = bs::make_vulkan_presenter(window, &perr);
        if (!pres.p) std::fprintf(stderr, "[apresentacao] Vulkan indisponivel (%s): SDL\n", perr.c_str());
    }
    if (window && !pres.p) {
        renderer = SDL_CreateRenderer(window, nullptr);
        pres.p   = bs::make_sdl_presenter(window, renderer);
    }
    auto cleanup = [&] {
        pres.p.reset();  // a superficie Vulkan antes da janela
        if (renderer) SDL_DestroyRenderer(renderer);
        if (window) SDL_DestroyWindow(window);
        SDL_Quit();
    };
    if (!pres.p) {
        errorBox(window, std::string("nao foi possivel criar a janela: ") + SDL_GetError());
        cleanup();
        return 1;
    }
    pres.p->set_vsync(true);  // a janela apresenta na frequencia do monitor (o menu aplica o V-Sync escolhido)

    int rc = 0;
    // modo espectador: o roteiro (setupInput o escolhe antes do teclado) e a sala pelo registro de arquivos
    g_spectator.on = std::getenv("BS_INPUT_SCRIPT") != nullptr;
    if (g_spectator.on && !bs::g_file_log)
        bs::file_log_init(utf8(fs::temp_directory_path() / L"bs-espectador-arquivos.tsv"));
    std::string                      warning;
    std::unique_ptr<ni::InputSystem> input = setupInput(a, true, warning);
    // controles pelo SDL3; sem o subsistema de controles, o XInput de reserva. No modo espectador o jogo so ve o roteiro
    // (fonte de teste), mas o controle ainda chega a camera livre (N7c: InputSystem::peek)
    if (input->map().options.backend == "sdl" && !SDL_InitSubSystem(SDL_INIT_GAMEPAD)) {
        if (g_spectator.on)  // o XInput de reserva so e lido na amostra do jogo, que o roteiro substitui
            std::fprintf(stderr, "[controles] SDL3 Gamepad indisponivel (%s): no modo espectador, sem controle para a camera\n",
                         SDL_GetError());
        else {
            std::fprintf(stderr, "[controles] SDL3 Gamepad indisponivel (%s): usando XInput\n", SDL_GetError());
            input->enable_xinput();
        }
    }
    if (!warning.empty()) {
        std::fprintf(stderr, "aviso: %s\n", warning.c_str());
        nativeBox(warning, bs::platform::BoxKind::Warning);
    }
    if (const auto rec = bs::platform::env(L"BS_GRAVAR"); rec && !rec->empty()) {
        const char* why = g_spectator.on ? "BS_GRAVAR e BS_INPUT_SCRIPT sao exclusivos"
                          : a.time == bs::TimeProviderKind::Legacy ? "BS_GRAVAR exige --tempo nativo ou experimental (roteiro por passo)"
                                                                   : nullptr;
        if (why) {
            std::fprintf(stderr, "erro: %s\n", why);
            cleanup();
            return 2;
        }
        g_recorder      = std::make_unique<Recorder>();
        g_recorder->dir = fs::path(*rec).parent_path();
        g_recorder->f   = bs::platform::open_for_write(*rec);
        if (!g_recorder->f) {
            std::fprintf(stderr, "erro: BS_GRAVAR: nao abre %s\n", utf8(fs::path(*rec)).c_str());
            cleanup();
            return 2;
        }
        const char*    base  = std::getenv("BS_GRAVAR_BASE");
        const char*    until = std::getenv("BS_GRAVAR_ATE");
        const uint64_t ate   = base && *base && until ? std::strtoull(until, nullptr, 10) : 0;
        std::fprintf(g_recorder->f, "# gravacao de sessao (BS_GRAVAR, %s %s)%s\nindice passo\n", kTitle, BS_VERSION,
                     ate ? (" continuada de um roteiro ate o passo " + std::to_string(ate)).c_str() : "");
        std::fflush(g_recorder->f);
        try {
            FILE* f         = g_recorder->f;
            g_recorder->rec = std::make_unique<ib::SessionRecorder>(
                [f](const std::string& line) { std::fprintf(f, "%s\n", line.c_str()), std::fflush(f); },
                base && *base ? readFile(base) : std::string(), ate);
        } catch (const std::exception& ex) {
            std::fprintf(stderr, "erro: BS_GRAVAR_BASE: %s\n", ex.what());
            std::fclose(g_recorder->f);
            g_recorder.reset();
            cleanup();
            return 2;
        }
        input->set_filter([](const ni::SampleContext&, const ni::ControllerState& s) { return g_recorder->rec->filter(s); });
        std::printf("[gravacao] gravando em %s\n", utf8(fs::path(*rec)).c_str());
    }
    // N7c: preferencias do menu interno (pasta do usuario). Precedencia: linha de comando > estes arquivos >
    // instalacao.toml > padroes (software; legendas en-US ligadas; volumes 100).
    const fs::path  prefsDir = userDir();
    bs::Preferences prefs, persisted;
    bool            renderOverride = false, subtitleOverride = false, cameraOverride = false;
    {
        std::string w1, w2, w3, w4, w5;
        bool        legFile = false;
        prefs.graphics  = st::read_graphics(prefsDir, &w1);
        prefs.audio     = st::read_audio(prefsDir, &w2);
        prefs.subtitles = st::read_subtitles(prefsDir, &w3, &legFile);
        prefs.camera    = st::read_camera(prefsDir, &w4);
        prefs.recording = st::read_recording(prefsDir, &w5);
        for (const std::string& w : {w1, w2, w3, w4, w5})
            if (!w.empty()) std::fprintf(stderr, "[menu] %s\n", w.c_str());
        // v0.9.7-1 (mantenedor, 2026-11-12): a Remastered instalada vem com o melhor possivel (remastered_best: o Alto, 16:9,
        // sombras aprimoradas, luz, SSAO alto e agua alta), uma vez: sem graficos.toml (instalacao nova) ou com o arquivo que o
        // menu de uma versao anterior gravou (o cabecalho do jogo, sem a marca [padroes] desta versao). Um arquivo escrito a
        // mao (as suites da janela) e a marca ja gravada valem como estao; o --headless (testes) nunca aplica. O arquivo
        // recebe os padroes e a marca na hora; o jogador muda o que quiser depois, pelo menu.
        if (editionProfile().edition == bs::native::edition::Edition::Remastered && !a.headless &&
            prefs.graphics.remaster_defaults < st::kRemasterDefaults) {
            std::string     text;
            std::error_code ec;
            const bool      exists = fs::exists(prefsDir / st::kGraphicsFile, ec);
            if (exists) {
                std::ifstream in(prefsDir / st::kGraphicsFile, std::ios::binary);
                std::getline(in, text);
            }
            if (!exists || text.rfind(st::kGraphicsHeader, 0) == 0) {
                prefs.graphics = st::remastered_best(prefs.graphics);
                std::string err;
                if (!st::write_graphics(prefsDir, prefs.graphics, &err)) std::fprintf(stderr, "[menu] %s\n", err.c_str());
                std::fprintf(stderr, "[menu] Remastered: os padroes graficos melhores (%s; versao %u): Alto, 16:9, sombras "
                                     "aprimoradas, luz das fontes, SSAO alto e agua alta\n",
                             exists ? "graficos.toml de uma versao anterior" : "instalacao nova", st::kRemasterDefaults);
            }
        }
        // N9.8 (D2 b, mantenedor 2026-11-14): migracao unica do antialiasing. O graficos.toml que o menu gravou antes da fase
        // 8.3 (sem [imagem] antialiasing e sem a marca [padroes] antialiasing) recebe a reducao por area, uma vez; o resto do
        // arquivo nao muda. Arquivo escrito a mao, a Original e o --headless nunca migram; o --antialiasing so vale na execucao.
        if (editionProfile().edition == bs::native::edition::Edition::Remastered && !a.headless &&
            prefs.graphics.aa_defaults < st::kAntialiasingDefaults) {
            std::error_code ec;
            if (fs::exists(prefsDir / st::kGraphicsFile, ec)) {
                std::ifstream     in(prefsDir / st::kGraphicsFile, std::ios::binary);
                std::stringstream ss;
                ss << in.rdbuf();
                if (st::antialiasing_migration_due(ss.str())) {
                    prefs.graphics.antialiasing = st::Antialiasing::Area;
                    prefs.graphics.aa_defaults  = st::kAntialiasingDefaults;
                    std::string err;
                    if (!st::write_graphics(prefsDir, prefs.graphics, &err)) std::fprintf(stderr, "[menu] %s\n", err.c_str());
                    std::fprintf(stderr, "[menu] Remastered: antialiasing por area no graficos.toml de uma versao anterior "
                                         "(migracao unica, versao %u)\n", st::kAntialiasingDefaults);
                }
            }
        }
        // a marca acompanha toda gravacao do menu na Remastered (um arquivo gravado por esta versao nunca e tratado como de
        // uma anterior); o arquivo so muda quando o jogador muda algo
        if (editionProfile().edition == bs::native::edition::Edition::Remastered) {
            prefs.graphics.remaster_defaults = (std::max)(prefs.graphics.remaster_defaults, st::kRemasterDefaults);
            prefs.graphics.aa_defaults       = (std::max)(prefs.graphics.aa_defaults, st::kAntialiasingDefaults);  // N9.8 (D2)
        }
        persisted        = prefs;
        // O perfil fornece o padrao sem reescrever a preferencia compartilhada entre edicoes. Um arquivo existente
        // sempre vence (fora a vez unica dos padroes da Remastered, acima).
        renderOverride   = a.renderExplicit;
        cameraOverride   = a.cameraMode >= 0;
        if (cameraOverride) prefs.camera.mode = st::CameraMode(a.cameraMode);
        {  // N9.0: o que o perfil impoe nao muda o controles.toml do jogador (persist, for_file)
            std::vector<std::string> notes;
            prefs.camera = bs::native::edition::clamp_to(prefs.camera, editionProfile(), &notes);
            for (const std::string& n : notes) std::fprintf(stderr, "[edicao] %s\n", n.c_str());
        }
        subtitleOverride = a.subtitlesSet || !legFile;  // sem legendas.toml, o idioma vem do instalacao.toml
        if (a.renderExplicit) prefs.graphics.vulkan = a.render == 1;
        else a.render = prefs.graphics.vulkan ? 1 : 0;
        // 2026-11-24: idioma = "auto" no legendas.toml (o padrao do painel do RecompLauncher) segue a mesma regra do instalacao.toml:
        // o idioma do sistema com pacote, senao pt-BR, senao en-US; "ligadas" continua valendo
        const bool autoLang = legFile && prefs.subtitles.language == "auto";
        if (!a.subtitlesSet && legFile && !autoLang) {
            a.subtitles    = prefs.subtitles.enabled ? prefs.subtitles.language : "nenhuma";
            a.subtitlesSet = true;
        } else if (!a.subtitlesSet && autoLang) {
            const std::string lang   = resolveAutoSubtitles();
            prefs.subtitles.language = lang.empty() ? "en-US" : lang;
            a.subtitles              = prefs.subtitles.enabled && !lang.empty() ? lang : "nenhuma";
            a.subtitlesSet           = true;
        } else {
            const std::string lang    = subtitlesLanguage(a);
            prefs.subtitles.enabled   = !lang.empty();
            if (!lang.empty()) prefs.subtitles.language = lang;
        }
    }
    st::Capabilities caps;  // o que o renderizador ja implementa (o resto: "em breve" no menu)
    bs::native::render::TexturePacks texturePacks;  // N9.8 fase 8.2: vivo ate o fim do jogo (GameHost::setTexturePacks)
    uint32_t         gpuMaxHeight = 480;
    {
        std::string vkErr;
        const auto  dev = bs::native::render::vulkan_shared(&vkErr);  // o dispositivo do processo (o mesmo da janela)
        caps.vulkan     = dev != nullptr;
        if (dev) gpuMaxHeight = simulatedGpuLimit(dev->stats().max_internal_height);
        g_machine.integrated = dev && dev->stats().integrated;
        if (!caps.vulkan) std::fprintf(stderr, "[menu] Vulkan indisponivel (%s): so o renderizador em software\n", vkErr.c_str());
    }
    // Relato 227097: a GPU integrada nao da conta dos padroes da Remastered. Uma vez, e so com o arquivo do jogo ainda igual a
    // eles, os padroes ficam leves (st::light_graphics); a escolha do jogador e o arquivo escrito a mao nao mudam.
    if (g_machine.integrated && editionProfile().edition == bs::native::edition::Edition::Remastered && !a.headless) {
        std::string text;
        if (st::integrated_defaults_due(persisted.graphics)) {
            std::ifstream in(prefsDir / st::kGraphicsFile, std::ios::binary);
            std::getline(in, text);
        }
        if (text.rfind(st::kGraphicsHeader, 0) == 0) {
            const bool vulkan = persisted.graphics.vulkan;
            persisted.graphics                     = st::light_graphics(persisted.graphics);
            persisted.graphics.vulkan              = vulkan;  // o renderizador escolhido fica
            persisted.graphics.integrated_defaults = st::kIntegratedDefaults;
            const bool now        = prefs.graphics.vulkan;  // a linha de comando ja pode ter mudado
            prefs.graphics        = persisted.graphics;
            prefs.graphics.vulkan = now;
            std::string err;
            if (!st::write_graphics(prefsDir, persisted.graphics, &err)) std::fprintf(stderr, "[menu] %s\n", err.c_str());
            std::fprintf(stderr, "[menu] Remastered: GPU integrada, padroes graficos leves (720p, sem SSAO; versao %u)\n",
                         st::kIntegratedDefaults);
        }
        // a marca vai com a proxima gravacao do menu: quem escolher de proposito o mesmo que os padroes pesados fica com eles
        persisted.graphics.integrated_defaults = prefs.graphics.integrated_defaults = st::kIntegratedDefaults;
    }
    caps.features.water = caps.vulkan && editionProfile().enhanced_water;
    caps.max_height = 480, caps.features.window_modes = true, caps.features.vsync = true;
    // N7c: resolucao interna com o Vulkan e a apresentacao direta (pela do SDL a imagem maior nao chega a janela): ate 4K
    // (2160), no maximo o que a GPU comporta (o lado das imagens e a memoria local; VulkanStats::max_internal_height)
    if (caps.vulkan && std::strcmp(pres.p->name(), "Vulkan") == 0) {
        caps.features.scaling = true, caps.max_height = (std::min)(2160u, gpuMaxHeight);
        caps.features.color = caps.features.shaders = true;  // N7c (secao 21): pos-processamento na apresentacao direta
        caps.features.tonemap = caps.features.sharpen = caps.features.bloom = caps.features.crt = true;
        caps.wide_frame = editionProfile().wide_frame;  // N9.5 fase 1: o quadro largo vai pelo slot da apresentacao direta
        caps.features.ssao = editionProfile().lighting_effects;  // N9.6 fase 1: a oclusao ambiente da Remastered
        caps.features.lighting = editionProfile().lighting_effects;  // N9.6 fase 3: a luz das fontes do catalogo
        caps.features.shadows = editionProfile().lighting_effects;   // N9.6 fase 4: as sombras aprimoradas
        caps.features.antialiasing = editionProfile().antialiasing;  // N9.8 fase 8.3: a reducao por area e as bordas
        // N9.8 fase 8.1: a filtragem (mipmaps pela GPU, trilinear, anisotropica ate o limite do dispositivo)
        const auto vk = bs::native::render::vulkan_shared(nullptr);
        if (vk && vk->stats().mipmaps) {
            caps.features.filtering = editionProfile().texture_filtering;
            caps.max_anisotropy     = vk->stats().max_anisotropy;
        }
        // N9.8 fase 8.2: as texturas HD na Remastered, quando algum pacote de mods\ tem texturas
        if (editionProfile().hd_textures) {
            texturePacks            = discoverTexturePacks();
            caps.features.hd_textures = !texturePacks.empty();
        }
    }
    // N9.5 fase 5A: a edicao tem a opcao 4:3/16:9 (com o Vulkan): a escolha 16:9 fica guardada mesmo quando o quadro largo
    // nao existe nesta execucao (caps.wide_frame; o recuo para o SDL), e so a imagem fica em 4:3 (effective_aspect)
    caps.features.aspect_wide = caps.vulkan && editionProfile().wide_frame;
    if (a.aspect) prefs.graphics.aspect = a.aspect == 2 ? st::Aspect::Wide16x9 : st::Aspect::Original4x3;  // so nesta execucao
    if (a.ssao) prefs.graphics.ssao = a.ssao == 2;  // N9.6 fase 1: so nesta execucao (clamp_to desliga sem o recurso)
    if (a.ssaoQuality >= 0) prefs.graphics.ssao_quality = st::SsaoQuality(a.ssaoQuality);
    if (a.light) prefs.graphics.lighting = a.light == 2;  // N9.6 fase 3: so nesta execucao
    if (a.shadows) prefs.graphics.shadows = a.shadows == 2 ? st::Shadows::Enhanced : st::Shadows::Original;  // N9.6 fase 4
    if (a.water) prefs.graphics.water = st::Water(a.water - 1);  // N9.7: so nesta execucao (clamp_to desliga sem o recurso)
    if (a.filter) prefs.graphics.filter = st::Filter(a.filter - 1);  // N9.8 fase 8.1: so nesta execucao
    if (a.hdTextures) prefs.graphics.hd_textures = a.hdTextures == 2;  // N9.8 fase 8.2: so nesta execucao
    if (a.aa) prefs.graphics.antialiasing = st::Antialiasing(a.aa - 1);  // N9.8 fase 8.3: so nesta execucao
    // N9.5 (revisao Codex 20261105-180747; fase 5B): o limite da GPU (max_internal_height) e calculado para um alvo 4:3; o
    // quadro largo tem 854/640 da largura e o seu limite e outro (graphics_settings: max_internal_height). Antes da fase 5B
    // ele so valia com o 16:9 ja no inicio; agora vale na proporcao em uso, inclusive depois de uma troca pelo menu, e a
    // escolha do jogador nao muda (a altura em uso desce ate caber: InGameMenu::apply).
    if (caps.wide_frame && caps.features.scaling)
        caps.max_height_wide = st::max_internal_height(st::Aspect::Wide16x9, gpuMaxHeight, caps.max_height);
    // shaders de pos-processamento de mods (mods\shaders\<nome>): validados aqui; os invalidos ficam com o motivo
    auto postShaders = bs::native::render::discover_post_shaders(modsPath(L"shaders"));
    for (const auto& p : postShaders)
        std::fprintf(stderr, "[pos] shader de mod %s: %s\n", p.name.c_str(), p.error.empty() ? "valido" : ("INVALIDO: " + p.error).c_str());
    if (caps.vulkan)
        std::fprintf(stderr, "[menu] resolucao interna: ate %u, no quadro largo ate %u (GPU: ate %u)\n", caps.max_height,
                     caps.max_height_wide ? caps.max_height_wide : caps.max_height, gpuMaxHeight);
    prefs.graphics = st::clamp_to(prefs.graphics, caps);
    if (!editionProfile().enhanced_water) prefs.graphics.water = st::Water::Original;
    if (!prefs.graphics.vulkan) a.render = 0;
    std::vector<std::string> languages;  // os idiomas dos pacotes de legendas encontrados
    const auto modPackages = bs::native::localization::ModPackages::discover(modsPath(), bs::kJogoIdentidade);
    for (const auto& pr : modPackages.problems())
        std::fprintf(stderr, "[menu] pacote de mod recusado (%s): %s\n", utf8(pr.dir.filename()).c_str(), pr.message.c_str());
    for (const auto& pkg : modPackages.packages())
        for (const auto& l : pkg.languages)
            if (std::find(languages.begin(), languages.end(), l) == languages.end()) languages.push_back(l);
    if (std::find(languages.begin(), languages.end(), prefs.subtitles.language) == languages.end())
        languages.insert(languages.begin(), prefs.subtitles.language);
    {
        std::string l;
        for (const auto& x : languages) l += (l.empty() ? "" : ", ") + x;
        std::fprintf(stderr, "[menu] idiomas das legendas: %s (atual: %s)\n", l.c_str(), prefs.subtitles.language.c_str());
    }
    bool speakers = false;  // algum pacote diz quem fala (campo "personagem"): so entao o menu oferece a identificacao
    for (const auto& l : languages) speakers = speakers || bs::native::localization::SubtitleService(modPackages, l).has_speakers();
    uint64_t endVblank = 0;
    {
        bs::GameHost host;
        BugReport bugs;
        if (!g_recorder && !g_spectator.on)
            input->set_filter([&bugs](const ni::SampleContext& ctx, const ni::ControllerState& state) {
                bugs.add(ctx, state);
                return state;
            });
        bs::GameOptions opt = gameOptions(a);
        opt.input           = input.get();
        opt.camera          = prefs.camera;  // N7c: [camera] do controles.toml (--camera troca o modo so nesta execucao)
        if (!g_recorder && !g_spectator.on)
            opt.vblankHook = [&bugs](const bs::GameOptions::VblankView& v) {
                bugs.sample(v);
                return true;
            };
        else
            opt.vblankHook = [](const bs::GameOptions::VblankView& v) {
                g_spectator.step = v.step;
                uint32_t on      = 0;  // PDS_PERIPHERAL da porta A, campo `on` (+8)
                std::memcpy(&on, v.ram + ((bs::transitional::pad::kTable + 8) & 0xFFFFFF), 4);
                g_spectator.buttons = on;
                return true;
            };
        bs::transitional::render_capture::set_materials(editionProfile().lighting_effects);  // N9.6 fase 2b
        host.setTexturePacks(texturePacks.empty() ? nullptr : &texturePacks);  // N9.8 fase 8.2
        if (editionProfile().hd_textures)
            bs::transitional::video::set_widescreen_movie_preference(prefs.graphics.widescreen_movies);
        host.start(std::move(opt));
        InGameMenu menu(host, *input, window, pres, prefsDir, prefs, persisted, renderOverride, subtitleOverride, cameraOverride, caps,
                        languages);
        if (g_spectator.on) menu.disable();
        {
            using Lock = bs::ControlsInfo::Lock;
            const Lock file = g_controlsInvalid ? Lock::BadFile : Lock::None;
            menu.set_remap_locks(file != Lock::None ? file : a.map.empty() ? Lock::None : Lock::LegacyMap,
                                 file != Lock::None ? file : input->uses_xinput() ? Lock::XInput : Lock::None);
        }
        // N9.2: a interface da Remastered, menos quando um roteiro ou uma gravacao conduz o titulo original
        if (editionProfile().native_menus && !g_spectator.on && !std::getenv("BS_GRAVAR_BASE")) menu.set_remaster(savesRoot(a), BS_VERSION);
        menu.set_shaders(std::move(postShaders));
        menu.set_wide_frame(caps.wide_frame);
        if (a.aspect) menu.set_aspect_override();
        if (a.ssao) menu.set_ssao_override();
        if (a.ssaoQuality >= 0) menu.set_ssao_quality_override();
        if (a.light) menu.set_light_override();
        if (a.shadows) menu.set_shadows_override();
        if (a.water) menu.set_water_override();
        if (a.filter) menu.set_filter_override();
        if (a.hdTextures) menu.set_hd_override();
        if (a.aa) menu.set_aa_override();
        menu.set_speakers_available(speakers);
        menu.set_internal_height_override(a.internalHeight, gpuMaxHeight);  // so nesta execucao (com o limite da proporcao em uso)
        menu.apply(prefs, true);
        rc = runWindow(host, *input, a, window, pres, renderer, menu, bugs);
        // a thread do jogo le a fonte de entrada: para e espera ANTES de destrui-la, em todos
        // os caminhos (revisao Codex 2026-10-14)
        host.requestStop();
        host.join();
        if (!g_recorder && !g_spectator.on) input->set_filter({});
        bs::native::telemetry::finish();  // N9.5 fase 5C: o resumo depois de parar as threads do jogo
        endVblank = host.vblanks();
    }
    bs::platform::exit_stage("menu, entrada e jogo liberados");
    if (g_recorder) {  // o ponto final (passo e o VBlank em que o jogo parou): a reproducao para no mesmo VBlank
        g_recorder->rec->comment("fim passo " + std::to_string(g_spectator.step.load()) + " vblank " + std::to_string(endVblank));
        std::fclose(g_recorder->f);
        g_recorder.reset();
    }
#if BS_VALIDACAO
    ib::install(nullptr);
#endif
    cleanup();
    bs::platform::exit_stage("apresentacao e janela");
    return rc;
}

} // namespace

static int runMain() {
    // N8.8: o esvaziamento final da stdout pelo CRT nao e confiavel neste processo: num processo curto (--version, ~12 ms)
    // o exit roda os atexit e 1 a 14% das vezes o que estava no buffer se perde, com codigo 0 (corrida com a inicializacao
    // das threads do sistema, sem causa exata dentro do ucrtbase; 0 de 600 com alguns ms a mais; medido desde a Preview do
    // N8.0). Este e o primeiro atexit do main, logo o ultimo deles a rodar: pega o que os relatorios registrados depois
    // escreverem. Quem escreve em destrutor estatico fica fora dele.
    const int exitFlush = std::atexit([] { std::fflush(nullptr); });
    if (const fs::path log = userDir() / L"bluestinger.log"; bs::platform::redirect_output(log)) g_ownLog = log;
    setupCrashLog();
    if (exitFlush != 0) {
        std::fprintf(stderr, "erro: nao foi possivel registrar o esvaziamento da saida no encerramento\n");
        return 1;
    }
    Args a;
    if (!parseArgs(a)) {
        std::fprintf(stderr, "%s", kUsage);
        nativeBox(kUsage, bs::platform::BoxKind::Info);
        return 2;
    }
    if (a.cameraMode == int(st::CameraMode::Original) && editionProfile().free_camera_required) {  // o resto le o perfil ao usar
        std::fprintf(stderr, "[edicao] --camera original ignorado: a edicao exige a camera livre\n");
        a.cameraMode = -1;
    }
    // N8.3 (docs/N8-3-BOOT.md): o modelo HLE do sistema e o que depende dele sairam do produto: pedido explicito, recusa
    // explicita (nunca um recuo silencioso para o servico nativo)
#if !BS_VALIDACAO
    if (a.system == bs::SystemProvider::Hle) {
        const char* what = a.files == bs::FilesProvider::Legacy ? "--arquivos legado"
                           : !a.flash.empty()                   ? "--flash"
                           : a.systemSet                        ? "--sistema hle"
                                                                : "BS_GDROM_TIMING";
        std::fprintf(stderr,
                     "erro: %s (modelo HLE do BIOS, do GD-ROM e da flash) so existe no build de validacao "
                     "(-DBS_VALIDACAO=ON, preset msvc-validacao); o produto usa o servico nativo do sistema (N8.3)\n",
                     what);
        return 2;
    }
    // N8.4 (docs/N8-4-PERIFERICOS.md): o modelo do Maple (controle no barramento, bu original) e os diagnosticos dele
    {
        const char* mut  = std::getenv("BS_PAD_NATIVO_MUTACAO");
        const char* what = a.controls == bs::ControlsProvider::Legacy ? "--controles legado"
                           : a.saves == bs::SavesProvider::Legacy     ? "--saves legado"
                           : mut && std::strstr(mut, "maple")         ? "BS_PAD_NATIVO_MUTACAO=maple"
                                                                      : nullptr;
        for (const char* v : {"BS_MAPLE_PORTS", "BS_MAPLE_FUNCAO", "BS_PAD_MUTACAO", "BS_PAD_LEITURAS"})
            if (!what && std::getenv(v) && *std::getenv(v)) what = v;
        if (!what && std::getenv("BS_MAPLE_DEBUG")) what = "BS_MAPLE_DEBUG";  // o modelo o liga so pela presenca (revisao Codex)
        if (what) {
            std::fprintf(stderr,
                         "erro: %s (modelo do Maple: controle e VMU simulados no barramento) so existe no build de "
                         "validacao (-DBS_VALIDACAO=ON, preset msvc-validacao); o produto usa os controles e saves "
                         "nativos e o barramento sem dispositivos (N8.4)\n",
                         what);
            return 2;
        }
    }
    // N8.5 (docs/N8-5-FILMES.md): o filme legado (Sofdec original e o conversor YUV)
    if (a.video == bs::VideoProvider::Legacy) {
        std::fprintf(stderr,
                     "erro: --video legado (filme legado: Sofdec original e o conversor YUV do PVR) so existe no build "
                     "de validacao (-DBS_VALIDACAO=ON, preset msvc-validacao); o produto usa os filmes nativos (N8.5)\n");
        return 2;
    }
    // N8.6 (docs/N8-6-AUDIO.md): o audio legado (SDK de som e driver originais na AICA) e o modelo da AICA
    {
        const char* what = a.audioEffects == bs::AudioEffectsProvider::Legacy ? "efeitos legados (--audio/--audio-efeitos legado)"
                           : a.audioVoices == bs::AudioVoicesProvider::Legacy  ? "falas legadas (--audio/--audio-falas legado)"
                           : a.audioMusic == bs::AudioMusicProvider::Legacy    ? "musica legada (--audio/--audio-musica legado)"
                                                                               : nullptr;
        for (const char* v : {"BS_AICA_TRACE", "BS_AICA_LOG", "BS_AICA_MUTACAO", "BS_AICA_DUMP_AT", "BS_AICA_LOG_TUDO"})
            if (!what && std::getenv(v)) what = v;  // o modelo os liga pela presenca
        if (what) {
            std::fprintf(stderr,
                         "erro: %s (audio legado: SDK de som e driver originais na AICA simulada) so existe no build de "
                         "validacao (-DBS_VALIDACAO=ON, preset msvc-validacao); o produto usa o audio nativo (N8.6)\n",
                         what);
            return 2;
        }
    }
    // N8.7 (docs/N8-7-GRAFICOS.md): o produto desenha so pela IR (software ou Vulkan); os modos que comparam com o
    // rasterizador do caminho do TA (BS_RENDER_IR=capturar|conferir|comparar) sao da validacao
    for (const char* v : {"BS_RENDER_IR", "BS_RENDER_IR_BMP"})
        if (std::getenv(v)) {
            std::fprintf(stderr,
                         "erro: %s (o rasterizador do caminho do TA, a referencia das comparacoes) so existe no build de "
                         "validacao (-DBS_VALIDACAO=ON, preset msvc-validacao); o produto desenha pela IR (N8.7)\n",
                         v);
            return 2;
        }
#endif
    if (a.version) {
        std::printf("Blue Stinger (recompilado) %s, compilado em %s\n", BS_VERSION, BS_BUILD_DATE);
        std::fflush(stdout);  // o caminho que o Builder e os testes conferem nao depende do encerramento
        return 0;
    }
    if (!a.positional.empty()) {  // antes era a imagem CDI: explica em vez de ignorar
        std::fprintf(stderr, "erro: argumento %s nao e usado.\n%s\n", utf8(a.positional).c_str(), kNoCdi);
        if (!a.headless && !a.verifyData) nativeBox(kNoCdi, bs::platform::BoxKind::Info);
        return 2;
    }
    if (a.gameData.empty()) a.gameData = exeDir() / L"data";
    std::fprintf(stderr, "%s %s (%s); dados: %s\n", kTitle, BS_VERSION, BS_BUILD_DATE, utf8(a.gameData).c_str());
    try {
        if (a.verifyData) return mainVerifyData(a);
        if (!a.savesImport.empty() && !a.savesExport.empty()) {
            std::fprintf(stderr, "erro: --saves-importar e --saves-exportar sao exclusivos\n");
            return 2;
        }
        if (!a.savesImport.empty() || !a.savesExport.empty()) return mainSavesTransfer(a);
        return a.headless ? mainHeadless(a) : mainWindow(a);
    } catch (const std::exception& e) {
        std::fprintf(stderr, "erro: %s\n", e.what());
        if (!a.headless) nativeBox(e.what(), bs::platform::BoxKind::Error);
        return 1;
    }
}

int main(int, char**) {
    const int code = runMain();
    bs::platform::finish_process(code);  // nao volta no Windows
    return code;
}
