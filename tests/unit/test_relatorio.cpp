// O relatorio do F5 (app/relatorio.h, app/travamento.h): nomes de usuario, o que fica na memoria e os arquivos gravados.
#include "test.h"

#include "relatorio.h"
#include "travamento.h"

#include <algorithm>
#include <chrono>
#include <fstream>
#include <iterator>
#include <string>

namespace rp = bs::report;
namespace fs = std::filesystem;

namespace {
std::string clean(const char* t) { return rp::anonymize(t, "Joao Silva", "D:\\Perfis\\Joao Silva"); }
std::string file(const fs::path& p) {
    std::ifstream in(p, std::ios::binary);
    return {std::istreambuf_iterator<char>(in), {}};
}
size_t lines(const std::string& s) { return size_t(std::count(s.begin(), s.end(), '\n')); }
fs::path folder(const char* name) {
    const fs::path d = fs::temp_directory_path() /
                       (std::string(name) + "-" + std::to_string(std::chrono::steady_clock::now().time_since_epoch().count()));
    fs::remove_all(d);
    fs::create_directories(d);
    return d;
}
}  // namespace

BS_TEST(relatorio_sem_nome_do_usuario) {
    BS_CHECK(clean("dados: C:\\Users\\Joao Silva\\jogos\\data") == "dados: C:\\Users\\<usuario>\\jogos\\data");
    BS_CHECK(clean("c:/users/outra pessoa/x.log\n") == "c:/users/<usuario>/x.log\n");
    BS_CHECK(clean("C:\\\\Users\\\\Maria\\\\x") == "C:\\\\Users\\\\<usuario>\\\\x");
    BS_CHECK(clean("/home/maria/.local e /home/ana") == "/home/<usuario>/.local e /home/<usuario>");
    BS_CHECK(clean("C:\\Users\\Maria\nfim") == "C:\\Users\\<usuario>\nfim");
    BS_CHECK(clean("d:\\perfis\\joao silva\\Documents") == "<pasta do usuario>\\Documents");
    BS_CHECK(clean("E:\\Jogos\\Joao Silva\\BlueStinger") == "E:\\Jogos\\<usuario>\\BlueStinger");
    BS_CHECK(clean("C:\\Users\\Jo\xC3\xA3o D'Avila\\x") == "C:\\Users\\<usuario>\\x");
    BS_CHECK(clean("sala R12.BIN, 59.9 campos/s, users 3") == "sala R12.BIN, 59.9 campos/s, users 3");
    BS_CHECK(rp::anonymize("C:\\jogo\\a", "", "") == "C:\\jogo\\a");
}

BS_TEST(relatorio_log_so_o_fim) {
    const fs::path d = folder("bs_relatorio_log");
    BS_CHECK(rp::read_log(d / "nao.log", 100, "", "").empty());
    {
        std::ofstream o(d / "a.log", std::ios::binary);
        for (int i = 0; i < 100; ++i) o << "linha " << i << " C:\\Users\\Ana\\x\n";
    }
    const std::string t = rp::read_log(d / "a.log", 60, "", "");
    BS_CHECK(t == "linha 98 C:\\Users\\<usuario>\\x\nlinha 99 C:\\Users\\<usuario>\\x\n");
    fs::remove_all(d);
}

BS_TEST(relatorio_memoria_antes_e_durante) {
    rp::Track<int> t(1000, 50);
    for (int i = 0; i < 100; ++i) t.add(i, uint64_t(i) * 100, false);
    BS_CHECK(t.copy().size() == 11 && t.copy().front() == 89 && !t.lost());  // o ultimo segundo
    for (int i = 100; i < 130; ++i) t.add(i, uint64_t(i) * 100, true);
    BS_CHECK(t.copy().size() == 41 && t.copy().front() == 89 && !t.lost());  // gravando: nada sai
    for (int i = 130; i < 200; ++i) t.add(i, uint64_t(i) * 100, true);
    BS_CHECK(t.copy().size() == 50 && t.copy().back() == 199 && t.lost());  // no limite, fica o fim
}

BS_TEST(relatorio_limite_do_ritmo) {
    auto one = [](double rate, double work, double gpu, bool paused = false) {
        rp::Perf p;
        p.seconds = 1, p.fields = uint64_t(rate), p.workMs = work * rate, p.gpuMs = gpu * rate, p.paused = paused;
        return p;
    };
    auto says = [&](const rp::Perf& p, const char* what) { return rp::performance_summary({p, one(1, 0, 0, true)}, 59.94).find(what) != std::string::npos; };
    BS_CHECK(says(one(60, 8, 2), "normal speed"));
    BS_CHECK(says(one(40, 25, 3), "processor"));
    BS_CHECK(says(one(40, 25, 20), "graphics card"));
    BS_CHECK(rp::performance_summary({one(60, 1, 1, true)}, 59.94).find("no data") != std::string::npos);
    // a velocidade do processador: a menor e a maior do trecho; sem medida, sem linha
    rp::Perf a = one(40, 25, 3), b = a;
    BS_CHECK(rp::performance_summary({a}, 59.94).find("GHz") == std::string::npos);
    a.cpuGhz = 4.5, b.cpuGhz = 1.5;  // exatos em binario: o SH-4 deixa a FPU arredondando para zero
    BS_CHECK(rp::performance_summary({a, b}, 59.94).find("~1.5 a/to 4.5 GHz") != std::string::npos);
}

BS_TEST(relatorio_arquivos) {
    const fs::path d = folder("bs_relatorio_arquivos");
    rp::BlackBox   b;
    b.set_info("Disco / Disc: X\n"), b.set_gpu("GPU Y");
    b.add(rp::Perf{1000, 60, 1, 60, 30, 30, 60, 480, 90, 60, false, 3.25});
    rp::Scene s;
    s.ms = 1000, s.vblank = 60, s.room = "DP3/R12.BIN", s.camera[1] = 2.5f, s.yaw = -5, s.scripted = true;
    b.add(s);
    b.add(rp::Pieces{1000, 60, {rp::Piece{0, 0xABC, 64, 32, 2, 9, 1, 2, 3, 4, 5, 6}, rp::Piece{}}});
    b.add(rp::shrink(std::vector<uint32_t>(64 * 48, 0xFF102030), 64, 48, 24));
    b.add(rp::Picture{});  // vazia: ignorada
    const std::string t = b.write(d, 59.94);
    BS_CHECK(t.find("Disc: X") != std::string::npos && t.find("GPU Y") != std::string::npos && t.find("DP3/R12.BIN") != std::string::npos);
    BS_CHECK(lines(file(d / "desempenho.tsv")) == 2 && lines(file(d / "cena.tsv")) == 2 && lines(file(d / "desenhos.tsv")) == 3);
    BS_CHECK(file(d / "cena.tsv").find("DP3/R12.BIN\t0.00\t2.50\t0.00\t0\t-5\t") != std::string::npos);
    BS_CHECK(file(d / "desenhos.tsv").find("00000ABC\t64\t32\t2\t9\t1\t2\t3\t4\t5\t6\n") != std::string::npos);
    BS_CHECK(file(d / "desempenho.tsv").find("\t60.0\t3.25\n") != std::string::npos);
    size_t images = 0;
    for (const auto& e : fs::directory_iterator(d / "quadros")) {
        ++images;
        const std::string bmp = file(e.path());
        BS_CHECK(bmp.size() == 54 + 32 * 3 * 24 && uint8_t(bmp[54]) == 0x30 && uint8_t(bmp[56]) == 0x10);
    }
    BS_CHECK(images == 1);
    fs::remove_all(d);
}

BS_TEST(relatorio_janela_presa) {
    bs::WindowStall w;
    int             n = 0;
    double          now = 100;
    auto run = [&](double seconds, bool alive, bool excused) {
        const double beat = now;
        n = 0;
        for (int i = 0; i < int(seconds * 10); ++i) now += 0.1, n += w.update(alive ? now : beat, excused, now);
        return n;
    };
    BS_CHECK(run(60, true, false) == 0);
    BS_CHECK(run(60, false, true) == 0);  // a janela da descricao aberta
    BS_CHECK(run(10, false, false) == 0);
    BS_CHECK(run(1, true, false) == 0);
    now += 3600;  // o PC dormiu
    BS_CHECK(run(14, false, false) == 0);
    BS_CHECK(run(16, false, false) == 1);
    BS_CHECK(run(60, false, false) == 0);  // um por execucao
}
