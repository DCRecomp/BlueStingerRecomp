// O que ha dentro de um arquivo de filme, pelo conteudo (os dois sistemas: movie_decoder_win.cpp e movie_decoder_posix.cpp).
#include "video/movie_backends_posix.h"
#include "video/sfd_info.h"

#include <cstring>
#include <fstream>
#include <iterator>
#include <vector>

namespace bs::native::video {

MovieContainer sniff_movie(std::span<const uint8_t> h) {
    if (h.size() >= 13 && std::memcmp(h.data(), "Sofdec Stream", 13) == 0) return MovieContainer::MpegProgramStream;
    if (h.size() >= 4 && h[0] == 0 && h[1] == 0 && h[2] == 1 && h[3] == 0xBA) return MovieContainer::MpegProgramStream;
    return MovieContainer::Other;
}

MovieContainer sniff_movie(const std::filesystem::path& file) {
    std::ifstream in(file, std::ios::binary);
    if (!in) return MovieContainer::Unreadable;
    uint8_t head[16] = {};
    in.read(reinterpret_cast<char*>(head), sizeof head);
    return sniff_movie(std::span<const uint8_t>(head, size_t(in.gcount())));
}

// o arquivo inteiro, como o leitor ao abrir (revisao Codex 20261103-034502: uma janela do comeco deixava passar audio MPEG que
// aparecesse depois dela). So os mods passam por aqui, uma vez, na carga do catalogo.
bool sfd_reader_fits(const std::filesystem::path& file) {
    std::ifstream              in(file, std::ios::binary);
    const std::vector<uint8_t> bytes((std::istreambuf_iterator<char>(in)), {});
    SfdInfo                    info;
    return in.good() || in.eof() ? sfd_identify(bytes, info) : false;
}

} // namespace bs::native::video
