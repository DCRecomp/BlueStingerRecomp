// N5: passo do Builder sem o codificador de video do Windows (edicoes N sem o Media Feature Pack): os
// filmes ficam no SFD do disco e o jogo os toca assim; a compilacao segue, e um mod ainda pode fornecer o filme. O mesmo no
// Wine/Proton, que tem o codificador mas recusa a entrada de video. Disco ruim ou cheio continua sendo erro.
#include "sfd_fixture.h"
#include "test.h"

#include "video/movie_build.h"
#include "video/movie_catalog.h"
#include "video/movie_decoder.h"

#include <filesystem>
#include <fstream>
#include <random>
#include <string>

namespace fs = std::filesystem;
namespace bv = bs::builder::video;
namespace nv = bs::native::video;

BS_TEST(video_build_without_encoder) {
    const fs::path d = fs::temp_directory_path() / ("bs-vbuild-" + std::to_string(std::random_device{}()));
    fs::create_directories(d / "BSDATA");
    const auto sfd = bs::test::make_sfd();
    for (const char* n : {"E001.SFD", "E017.SFD"})
        std::ofstream(d / "BSDATA" / n, std::ios::binary).write(reinterpret_cast<const char*>(sfd.data()), std::streamsize(sfd.size()));
    bv::MovieBuildOptions o;
    o.conv.testNoEncoder = true;
    std::string log;
    o.log = [&](const std::string& m) { log += m + "\n"; };
    bv::MovieBuildResult r;
    std::string          err;
    BS_CHECK(bv::prepare_movies(d / "BSDATA", d / "video", o, r, &err) && err.empty());
    BS_CHECK(!r.encoderUnavailable.empty() && log.find("NAO convertidos") != std::string::npos);
    BS_CHECK(log.find("codificador H.264 indisponivel") != std::string::npos);  // o motivo no log e no resumo
    BS_CHECK(bv::movie_summary(r).find("codificador H.264 indisponivel") != std::string::npos);
    BS_CHECK(log.find("NAO convertidos") == log.rfind("NAO convertidos"));  // avisado uma vez
    // o catalogo do jogo no Windows aponta para o SFD, e o decodificador o abre
    const nv::CatalogOptions co{d / "video", d / "mods", d / "BSDATA", true, true};
    auto                     c = nv::MovieCatalog::load(co);
    BS_CHECK(c.find(3) && !c.find(3)->absent && c.find(3)->file.filename() == "E001.SFD" && c.problems().empty());
    auto           dec = nv::make_movie_decoder();
    nv::VideoFrame f;
    BS_CHECK(c.find(3) && dec->open(c.find(3)->file, &err) && dec->next_frame(f) && f.width == dec->format().width);
    dec->close();
    fs::create_directories(d / "mods");
    std::ofstream(d / "mods" / "E001.mp4") << "x";
    auto c2 = nv::MovieCatalog::load(co);
    BS_CHECK(c2.find(3) && !c2.find(3)->absent && c2.find(3)->mod);
    // um SFD estragado e erro do disco: para, com o nome do filme
    std::ofstream(d / "BSDATA" / "E001.SFD", std::ios::binary | std::ios::trunc) << "nao e um SFD";
    BS_CHECK(!bv::prepare_movies(d / "BSDATA", d / "video", o, r, &err) && err.find("E001.SFD") != std::string::npos);
    // --sem-filmes depois de uma compilacao com filmes: o manifesto anterior some, nada vai ao pacote
    BS_CHECK(fs::exists(d / "video" / "manifest.toml") && bv::clear_movies(d / "video") && !fs::exists(d / "video"));
    auto c3 = nv::MovieCatalog::load({d / "video", {}});
    BS_CHECK(!c3.find(3) || c3.find(3)->absent);
    BS_CHECK(bv::clear_movies(d / "video"));  // ja ausente: tudo bem
    std::error_code ec;
    fs::remove_all(d, ec);
}

// quais falhas da conversao tem saida (tocar o SFD) e quais param a instalacao
BS_TEST(video_build_media_foundation_failure) {
    for (const char* m : {"entrada de video recusada pelo H.264 (HRESULT 0x80004001)",  // Wine/Proton (GE-Proton10-4)
                          "Media Foundation indisponivel (MFStartup) (HRESULT 0x80004001)", "codificador AAC indisponivel (HRESULT 0xC00D5212)",
                          "erro ao finalizar o MP4 (HRESULT 0x80004005)"})
        BS_CHECK(bv::media_foundation_failure(m));
    for (const char* m : {"erro ao codificar (HRESULT 0x80070070)", "nao foi possivel criar o MP4 (HRESULT 0x80070005)",
                          "nao abre E001.SFD", "MPEG-1 sem quadros"})
        BS_CHECK(!bv::media_foundation_failure(m));
}
