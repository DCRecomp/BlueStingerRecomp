#include "relatorio.h"

#include <algorithm>
#include <cctype>
#include <cstdio>
#include <fstream>
#include <stdexcept>

namespace bs::report {
namespace fs = std::filesystem;
namespace {

char lower(char c) { return c >= 'A' && c <= 'Z' ? char(c + 32) : c == '/' ? '\\' : c; }  // e as duas barras iguais
bool bar(char c) { return c == '\\' || c == '/'; }

bool starts(std::string_view text, size_t at, std::string_view what) {
    if (at + what.size() > text.size()) return false;
    for (size_t i = 0; i < what.size(); ++i)
        if (lower(text[at + i]) != lower(what[i])) return false;
    return true;
}

constexpr const char* kUser = "<usuario>";

template <class... A>
void row(std::string& out, const char* fmt, A... a) {
    char b[320];
    std::snprintf(b, sizeof b, fmt, a...);
    out += b;
}

void save(const fs::path& p, const std::string& text) {
    std::ofstream out(p, std::ios::binary);
    out << text;
    out.close();
    if (!out) throw std::runtime_error("falha ao gravar " + p.filename().string());
}

using ull = unsigned long long;

} // namespace

std::string anonymize(std::string_view text, const std::string& user, const std::string& home) {
    std::string out;
    out.reserve(text.size());
    for (size_t i = 0; i < text.size();) {
        const bool edge = !i || !((text[i - 1] >= '0' && text[i - 1] <= '9') || (lower(text[i - 1]) >= 'a' && lower(text[i - 1]) <= 'z'));
        if (home.size() > 3 && edge && starts(text, i, home)) {
            const size_t end = i + home.size();
            if (end == text.size() || !(static_cast<unsigned char>(text[end]) >= 0x80 || std::isalnum(static_cast<unsigned char>(text[end])))) {
                out += "<pasta do usuario>", i = end;
                continue;
            }
        }
        size_t skip = 0;
        for (const std::string_view root : {"\\users\\", "\\home\\"})
            if (starts(text, i, root)) skip = root.size();
        if (skip) {
            while (i + skip < text.size() && bar(text[i + skip])) ++skip;  // barras dobradas, como num texto com escape
            size_t end = i + skip;
            // o nome vai ate a proxima barra; sem outra barra na linha, ate o que nao cabe num nome de pasta
            while (end < text.size() && !bar(text[end]) && std::string_view("\r\n\t\"<>|:;,)").find(text[end]) == std::string_view::npos) ++end;
            out.append(text.substr(i, skip)), out += kUser, i = end;
            continue;
        }
        if (bar(text[i]) && !user.empty() && starts(text, i + 1, user) &&
            (i + 1 + user.size() == text.size() || bar(text[i + 1 + user.size()]) || text[i + 1 + user.size()] == '\n' ||
             text[i + 1 + user.size()] == '\r' || text[i + 1 + user.size()] == '"')) {
            out += text[i], out += kUser, i += 1 + user.size();
            continue;
        }
        out += text[i++];
    }
    return out;
}

std::string read_log(const fs::path& p, size_t limit, const std::string& user, const std::string& home) {
    std::ifstream in(p, std::ios::binary | std::ios::ate);
    if (!in) return {};
    const size_t size = size_t(in.tellg()), from = size > limit ? size - limit : 0;
    std::string  text(size - from, '\0');
    in.seekg(std::streamoff(from));
    in.read(text.data(), std::streamsize(text.size()));
    text.resize(size_t(in.gcount()));
    if (from) text.erase(0, text.find('\n') + 1);  // sem quebra de linha: npos + 1 = 0, fica tudo
    return anonymize(text, user, home);
}

bool write_bmp(const fs::path& path, uint32_t width, uint32_t height, const std::vector<uint32_t>& argb) {
    std::ofstream out(path, std::ios::binary);
    if (!out || argb.size() < size_t(width) * height) return false;
    const uint32_t rowBytes = (width * 3 + 3) & ~3u, dataSize = rowBytes * height;
    auto           u32      = [&](uint32_t v) { out.write(reinterpret_cast<const char*>(&v), 4); };
    auto           u16      = [&](uint16_t v) { out.write(reinterpret_cast<const char*>(&v), 2); };
    out.write("BM", 2);
    u32(54 + dataSize), u32(0), u32(54);
    u32(40), u32(width), u32(height), u16(1), u16(24), u32(0), u32(dataSize), u32(2835), u32(2835), u32(0), u32(0);
    std::vector<uint8_t> line(rowBytes, 0);
    for (uint32_t y = height; y-- > 0;) {
        for (uint32_t x = 0; x < width; ++x) {
            const uint32_t p = argb[size_t(y) * width + x];
            line[3 * x] = uint8_t(p), line[3 * x + 1] = uint8_t(p >> 8), line[3 * x + 2] = uint8_t(p >> 16);
        }
        out.write(reinterpret_cast<const char*>(line.data()), rowBytes);
    }
    return bool(out);
}

Picture shrink(const std::vector<uint32_t>& argb, uint32_t width, uint32_t height, uint32_t maxHeight) {
    Picture p;
    if (!width || !height || argb.size() < size_t(width) * height) return p;
    p.height = std::min(height, maxHeight);
    p.width  = std::max(1u, uint32_t((uint64_t(width) * p.height + height / 2) / height));
    p.argb.resize(size_t(p.width) * p.height);
    for (uint32_t y = 0; y < p.height; ++y) {
        const uint32_t* a = &argb[size_t(uint64_t(4 * y + 1) * height / (4 * p.height)) * width];
        const uint32_t* b = &argb[size_t(uint64_t(4 * y + 3) * height / (4 * p.height)) * width];
        for (uint32_t x = 0; x < p.width; ++x) {  // media de quatro pontos do pixel de destino
            const size_t   l = size_t(uint64_t(4 * x + 1) * width / (4 * p.width)), r = size_t(uint64_t(4 * x + 3) * width / (4 * p.width));
            const uint32_t v[4] = {a[l], a[r], b[l], b[r]};
            uint32_t       rb = 0, g = 0;
            for (uint32_t c : v) rb += (c & 0xFF00FF), g += (c & 0x00FF00);
            p.argb[size_t(y) * p.width + x] = 0xFF000000 | ((rb >> 2) & 0xFF00FF) | ((g >> 2) & 0x00FF00);
        }
    }
    return p;
}

std::string performance_summary(const std::vector<Perf>& p, double nominal) {
    double seconds = 0, work = 0, gpu = 0, worst = 0;
    double fields = 0, cpuLow = 0, cpuHigh = 0;
    for (const Perf& i : p) {
        if (i.cpuGhz > 0) cpuLow = cpuLow > 0 ? std::min(cpuLow, i.cpuGhz) : i.cpuGhz, cpuHigh = std::max(cpuHigh, i.cpuGhz);
        if (i.paused || !i.fields || i.seconds <= 0) continue;
        const double rate = double(i.fields) / i.seconds;
        if (seconds == 0 || rate < worst) worst = rate;
        seconds += i.seconds, fields += double(i.fields), work += i.workMs, gpu += i.gpuMs;
    }
    if (seconds == 0) return "Ritmo / Speed: sem dados / no data\n";
    std::string  out;
    const double rate = fields / seconds, share = work > 0 ? gpu / work : 0;
    row(out, "Ritmo / Speed: %.1f de/of %.1f campos/s (%.0f s; pior segundo / worst second %.1f)\n", rate, nominal, seconds, worst);
    row(out, "Tempo por campo / Time per field: %.1f ms, GPU %.1f ms (%.0f%%)\n", work / fields, gpu / fields, 100 * share);
    row(out, "Limite provavel / Likely limit: %s\n",
        rate >= nominal * 0.95 ? "nenhum, ritmo normal / none, normal speed"
        : share >= 0.5         ? "placa de video / graphics card"
                               : "processador / processor");
    if (cpuHigh > 0) row(out, "Velocidade do processador / Processor speed: ~%.1f a/to %.1f GHz\n", cpuLow, cpuHigh);
    return out;
}

void BlackBox::start() {
    std::lock_guard g(lock_);
    recording_ = true;
    perf_.reset_lost(), scene_.reset_lost(), pieces_.reset_lost(), pictures_.reset_lost();
}
void BlackBox::stop() {
    std::lock_guard g(lock_);
    recording_ = false;
}
void BlackBox::add(const Perf& p) {
    std::lock_guard g(lock_);
    perf_.add(p, p.ms, recording_);
}
void BlackBox::add(Scene s) {
    std::lock_guard g(lock_);
    const uint64_t ms = s.ms;
    scene_.add(std::move(s), ms, recording_);
}
void BlackBox::add(Pieces p) {
    auto            v = std::make_shared<const Pieces>(std::move(p));
    std::lock_guard g(lock_);
    pieces_.add(v, v->ms, recording_);
}
void BlackBox::add(Picture p) {
    if (p.argb.empty()) return;
    auto            v = std::make_shared<const Picture>(std::move(p));
    std::lock_guard g(lock_);
    pictures_.add(v, v->ms, recording_);
}
void BlackBox::set_gpu(const std::string& name) {
    std::lock_guard g(lock_);
    gpu_ = name;
}
void BlackBox::set_info(std::string lines) {
    std::lock_guard g(lock_);
    info_ = std::move(lines);
}

std::string BlackBox::write(const fs::path& dir, double nominal) const {
    std::vector<Perf>                           perf;
    std::vector<Scene>                          scene;
    std::vector<std::shared_ptr<const Pieces>>  pieces;
    std::vector<std::shared_ptr<const Picture>> pictures;
    std::string                                 text;
    bool                                        lost = false;
    {
        std::lock_guard g(lock_);
        perf = perf_.copy(), scene = scene_.copy(), pieces = pieces_.copy(), pictures = pictures_.copy();
        text = info_ + "Placa de video / Graphics card: " + (gpu_.empty() ? "nenhuma pelo Vulkan / none through Vulkan" : gpu_) + "\n";
        lost = perf_.lost() || scene_.lost() || pieces_.lost() || pictures_.lost();
    }
    text += performance_summary(perf, nominal);
    if (!scene.empty()) {
        const Scene& s = scene.back();
        row(text, "Sala / Room: %s, VBlank %llu, jogador / player %.1f %.1f %.1f\n", s.room.empty() ? "?" : s.room.c_str(), ull(s.vblank),
            s.player[0], s.player[1], s.player[2]);
    }
    if (lost) text += "Gravacao longa: o comeco foi descartado / Long recording: the beginning was discarded\n";

    std::string out = "ms\tvblank\tpausado\tcampos_s\ttrabalho_ms_campo\tgpu_ms_render\trenders_s\tapresentacao_ms\tapresentacoes_s\tcpu_ghz\n";
    for (const Perf& p : perf) {
        const double s = p.seconds > 0 ? p.seconds : 1;
        row(out, "%llu\t%llu\t%d\t%.1f\t%.2f\t%.2f\t%.1f\t%.2f\t%.1f\t%.2f\n", ull(p.ms), ull(p.vblank), int(p.paused), double(p.fields) / s,
            p.fields ? p.workMs / double(p.fields) : 0.0, p.gpuRenders ? p.gpuMs / double(p.gpuRenders) : 0.0, double(p.renders) / s,
            p.shown ? p.presentMs / double(p.shown) : 0.0, double(p.shown) / s, p.cpuGhz);
    }
    save(dir / "desempenho.tsv", out);

    out = "ms\tvblank\tsala\tcamera_x\tcamera_y\tcamera_z\tpitch\tyaw\tgiro_livre\tjogador_x\tjogador_y\tjogador_z\tcena\n";
    for (const Scene& s : scene)
        row(out, "%llu\t%llu\t%s\t%.2f\t%.2f\t%.2f\t%d\t%d\t%.1f\t%.2f\t%.2f\t%.2f\t%d\n", ull(s.ms), ull(s.vblank), s.room.c_str(),
            s.camera[0], s.camera[1], s.camera[2], int(s.pitch), int(s.yaw), s.turned, s.player[0], s.player[1], s.player[2], int(s.scripted));
    save(dir / "cena.tsv", out);

    out = "ms\tvblank\tlista\ttextura\ttex_larg\ttex_alt\tdesenhos\tvertices\tx0\ty0\tx1\ty1\tperto\tlonge\n";
    for (const auto& s : pieces)
        for (const Piece& p : s->list)
            row(out, "%llu\t%llu\t%d\t%08X\t%u\t%u\t%u\t%u\t%.0f\t%.0f\t%.0f\t%.0f\t%.4g\t%.4g\n", ull(s->ms), ull(s->vblank), int(p.list),
                p.texture, p.textureWidth, p.textureHeight, p.draws, p.vertices, p.x0, p.y0, p.x1, p.y1, p.nearW, p.farW);
    save(dir / "desenhos.tsv", out);

    if (!pictures.empty()) fs::create_directories(dir / "quadros");
    for (const auto& p : pictures) {
        char name[64];
        std::snprintf(name, sizeof name, "%09llu_v%06llu.bmp", ull(p->ms), ull(p->vblank));
        if (!write_bmp(dir / "quadros" / name, p->width, p->height, p->argb)) throw std::runtime_error("falha ao gravar uma imagem");
    }
    return text;
}

} // namespace bs::report
