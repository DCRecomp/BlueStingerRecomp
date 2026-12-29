// N9-L (L4): o decodificador de filme do Linux, escolhido pelo conteudo do arquivo e nao pela extensao: o SFD do disco (e
// qualquer MPEG-1 Program Stream com audio ADX) pelo pl_mpeg; o resto (MP4 de mod) pelo ffmpeg do sistema, se houver. Um MPEG-PS
// que o leitor do SFD recusa ainda tenta o ffmpeg (revisao Codex 20261103-030426).
#include "video/movie_backends_posix.h"

#include <vector>

namespace bs::native::video {

namespace {

class AutoDecoder final : public IMovieDecoder {
public:
    bool open(const std::filesystem::path& file, std::string* err) override {
        close();
        switch (sniff_movie(file)) {
        case MovieContainer::Unreadable:
            if (err) *err = "filme nao encontrado: " + file.filename().string();
            return false;
        case MovieContainer::MpegProgramStream: {
            impl_ = make_sfd_decoder();
            std::string e;
            if (impl_->open(file, &e)) return true;
            if (!ffmpeg_available()) {  // o erro do leitor do SFD
                impl_.reset();
                if (err) *err = e;
                return false;
            }
            break;  // MPEG-PS que nao e Sofdec (audio MPEG): o ffmpeg tenta
        }
        case MovieContainer::Other:
            if (!ffmpeg_available()) {
                if (err) *err = file.filename().string() + ": formato sem decodificador neste sistema (instale o ffmpeg)";
                return false;
            }
            break;
        }
        impl_ = make_ffmpeg_decoder();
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
bool                           plays_disc_movies() { return true; }
// a sonda real: o leitor do SFD so para Sofdec/MPEG-PS com ADX; o resto, so se o ffprobe ler um video no arquivo
bool can_decode(const std::filesystem::path& file) {
    switch (sniff_movie(file)) {
    case MovieContainer::MpegProgramStream: return sfd_reader_fits(file) || ffmpeg_can_read(file);
    case MovieContainer::Other: return ffmpeg_can_read(file);
    default: return false;
    }
}

} // namespace bs::native::video
