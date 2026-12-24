#pragma once
// O que o relatorio do F5 leva alem dos controles, para problemas que nao se repetem nas nossas maquinas (lentidao da issue #7,
// congelamento e objetos que surgem no Hello Market): os ultimos momentos do jogo ficam na memoria e so vao para o disco
// quando o jogador pede (F5) ou quando o jogo congela. Nada sai da maquina sozinho, nada aqui muda o jogo, e o relatorio nao leva
// texturas nem a RAM (dados do disco): dos desenhos, so numeros.
// Sem SDL e sem chamadas ao sistema, para os testes: quem alimenta e app/main_sdl.cpp.
#include <cstdint>
#include <deque>
#include <filesystem>
#include <memory>
#include <mutex>
#include <string>
#include <string_view>
#include <vector>

namespace bs::report {

// Tira o nome do usuario do sistema dos caminhos: a pasta pessoal `home`, o que vem depois de Users\ ou /home/ e qualquer
// pasta com o nome `user`. Os outros textos ficam como estao.
std::string anonymize(std::string_view text, const std::string& user, const std::string& home);

// O fim de um log (no maximo `limit` bytes, a partir de uma linha inteira) sem o nome do usuario; vazio se nao existe.
std::string read_log(const std::filesystem::path& p, size_t limit, const std::string& user, const std::string& home);

bool write_bmp(const std::filesystem::path& p, uint32_t width, uint32_t height, const std::vector<uint32_t>& argb);

struct Perf {  // um intervalo de ~1 s
    uint64_t ms = 0, vblank = 0;
    double   seconds = 0;
    uint64_t fields = 0, renders = 0, gpuRenders = 0, shown = 0;  // no intervalo
    double   workMs = 0, gpuMs = 0, presentMs = 0;                // somas do intervalo
    bool     paused = false;
    double   cpuGhz = 0;  // velocidade aproximada do processador (velocidade_cpu.h); 0 = sem medida
};

struct Scene {
    uint64_t    ms = 0, vblank = 0;
    std::string room;  // o ultimo arquivo de sala lido (R*.BIN)
    float       camera[3] = {}, player[3] = {};
    int32_t     pitch = 0, yaw = 0;  // unidades do jogo: 65536 = 360 graus
    float       turned = 0;          // giro da camera livre, em graus
    bool        scripted = false;    // cena com camera do jogo
};

// Desenhos seguidos com a mesma textura: um objeto que surge na tela e um grupo que surge na lista
struct Piece {
    uint8_t  list = 0;                                     // native::render::ListType
    uint32_t texture = 0, textureWidth = 0, textureHeight = 0;  // TCW (endereco e formato); 0 = sem textura
    uint32_t draws = 0, vertices = 0;
    float    x0 = 0, y0 = 0, x1 = 0, y1 = 0;  // na tela de 640x480; no 16:9 passa dos lados
    float    nearW = 0, farW = 0;             // distancia (w)
};
struct Pieces {
    uint64_t           ms = 0, vblank = 0;
    std::vector<Piece> list;
};

struct Picture {
    uint64_t              ms = 0, vblank = 0;
    uint32_t              width = 0, height = 0;
    std::vector<uint32_t> argb;
};
// A imagem reduzida para `height` linhas (nunca aumenta)
Picture shrink(const std::vector<uint32_t>& argb, uint32_t width, uint32_t height, uint32_t maxHeight);

// Os ultimos `keepMs`; durante a gravacao do F5 guarda tudo desde o comeco, ate `cap` (dai em diante perde o mais antigo).
template <class T>
class Track {
public:
    Track(uint64_t keepMs, size_t cap) : keep_(keepMs), cap_(cap) {}
    void add(T v, uint64_t ms, bool recording) {
        while (!items_.empty() && ((!recording && ms - items_.front().first > keep_) || items_.size() >= cap_)) {
            lost_ = lost_ || recording;
            items_.pop_front();
        }
        items_.emplace_back(ms, std::move(v));
    }
    std::vector<T> copy() const {
        std::vector<T> r;
        for (const auto& i : items_) r.push_back(i.second);
        return r;
    }
    bool lost() const { return lost_; }
    void reset_lost() { lost_ = false; }

private:
    uint64_t                         keep_;
    size_t                           cap_;
    bool                             lost_ = false;
    std::deque<std::pair<uint64_t, T>> items_;
};

// Quem segurou o jogo nos intervalos fora da pausa: o trabalho de um campo ja inclui a espera pela placa de video.
std::string performance_summary(const std::vector<Perf>& p, double nominal);

class BlackBox {
public:
    void start();  // o primeiro F5
    void stop();

    void add(const Perf& p);
    void add(Scene s);
    void add(Pieces p);
    void add(Picture p);
    void set_gpu(const std::string& name);
    void set_info(std::string lines);  // versao, maquina e opcoes em uso ("campo: valor")

    // Grava desempenho.tsv, cena.tsv, desenhos.tsv e quadros/ em `dir`; devolve o texto para o relatorio.txt.
    // Pode ser chamado de outra thread com o jogo e a janela presos: so espera a propria trava, nunca segura durante o disco.
    std::string write(const std::filesystem::path& dir, double nominal) const;

private:
    mutable std::mutex                     lock_;
    bool                                   recording_ = false;
    Track<Perf>                            perf_{120000, 3600};
    Track<Scene>                           scene_{30000, 12000};
    Track<std::shared_ptr<const Pieces>>   pieces_{10000, 240};
    Track<std::shared_ptr<const Picture>>  pictures_{10000, 80};
    std::string                            gpu_, info_;
};

} // namespace bs::report
