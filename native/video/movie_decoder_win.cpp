// O decodificador de filmes do Windows, escolhido pelo conteudo do arquivo: o SFD do disco (Sofdec) pelo pl_mpeg e o ADX
// proprio, como no Linux; o resto (os MP4 do Builder e dos mods) pelo Media Foundation. O SFD so aparece aqui quando o
// Builder nao conseguiu converter os filmes (Wine/Proton: o Media Foundation deles nao grava H.264).
#include "video/mf_movie.h"
#include "video/movie_backends_posix.h"

namespace bs::native::video {

namespace {

class AutoDecoder final : public IMovieDecoder {
public:
    bool open(const std::filesystem::path& file, std::string* err) override {
        close();
        if (sniff_movie(file) == MovieContainer::MpegProgramStream) {
            impl_ = make_sfd_decoder();
            std::string e;
            if (impl_->open(file, &e)) return true;
            impl_ = std::make_unique<MfMovieReader>();  // MPEG-PS que nao e Sofdec: como antes
            if (impl_->open(file, nullptr)) return true;
            impl_.reset();
            if (err) *err = e;
            return false;
        }
        impl_ = std::make_unique<MfMovieReader>();
        if (impl_->open(file, err)) return true;
        impl_.reset();
        return false;
    }
    const MovieFormat& format() const override { return impl_ ? impl_->format() : none_; }
    bool next_frame(VideoFrame& f, std::string* err) override { return impl_ && impl_->next_frame(f, err); }
    bool next_audio(std::vector<int16_t>& pcm, int64_t& t, std::string* err) override { return impl_ && impl_->next_audio(pcm, t, err); }
    void close() override {
        if (impl_) impl_->close();
        impl_.reset();
    }

private:
    std::unique_ptr<IMovieDecoder> impl_;
    MovieFormat                    none_;
};

} // namespace

std::unique_ptr<IMovieDecoder> make_movie_decoder() { return std::make_unique<AutoDecoder>(); }
bool                           plays_disc_movies() { return false; }  // o MP4 convertido vem primeiro; o SFD so sem ele
bool                           can_decode(const std::filesystem::path&) { return true; }  // tenta ao abrir (video_mw_core volta ao original)

} // namespace bs::native::video
