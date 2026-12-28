// Iron Signal: Ogg Vorbis and MP3 inside the classic AUD container (compression types 50 and 51).
#include "vorbisdec.h"
#include "audio.h"
#include "endianness.h"
#include "voicefx.h"
#include <list>
#include <stdlib.h>
#include <string.h>

#define DR_MP3_IMPLEMENTATION
#define DR_MP3_NO_STDIO
#include "dr_mp3.h"

#define STB_VORBIS_HEADER_ONLY
#include "stb_vorbis.c"

namespace
{
    struct CacheEntry
    {
        const void* Source;
        int32_t Size;
        uint32_t Checksum;
        int16_t* Data;
        int Bytes;
        int Rate;
        bool Stereo;
    };

    // Most recently used first.
    std::list<CacheEntry> Cache;
    size_t CacheBytes = 0;
    const size_t CACHE_LIMIT = 24 * 1024 * 1024;

    // The checksum of the last Ogg page tells files apart that were read into the same buffer.
    uint32_t Page_Checksum(const uint8_t* data, int size)
    {
        for (int i = size - 27; i >= 0; --i) {
            if (memcmp(data + i, "OggS", 4) == 0) {
                uint32_t crc;
                memcpy(&crc, data + i + 22, sizeof(crc));
                return crc;
            }
        }
        return 0;
    }

    // Speech is cut anew into the same buffers, so the content has to be part of the key.
    uint32_t Content_Hash(const uint8_t* data, int size)
    {
        uint32_t hash = 2166136261u;
        for (int i = 0; i < size; i += 7) {
            hash = (hash ^ data[i]) * 16777619u;
        }
        return hash;
    }

    int Decode_Voice(const uint8_t* data, int size, int& rate, short*& out)
    {
        if (size < 2) {
            return 0;
        }
        drmp3_config config = {};
        drmp3_uint64 frames = 0;
        float* samples = drmp3_open_memory_and_read_pcm_frames_f32(data + 1, size - 1, &config, &frames, nullptr);
        if (samples == nullptr) {
            return 0;
        }
        for (drmp3_uint64 i = 0; config.channels == 2 && i < frames; ++i) {
            samples[i] = (samples[i * 2] + samples[i * 2 + 1]) * 0.5f;
        }
        rate = config.sampleRate;
        std::vector<short> done = Treat_Voice(samples, int(frames), rate, VoiceKind(data[0]));
        drmp3_free(samples, nullptr);
        out = static_cast<short*>(malloc(done.size() * sizeof(short)));
        if (out == nullptr) {
            return 0;
        }
        memcpy(out, done.data(), done.size() * sizeof(short));
        return int(done.size());
    }
} // namespace

bool Vorbis_Decode(const void* aud_file, DecodedSound& out)
{
    AUDHeaderType header;
    memcpy(&header, aud_file, sizeof(header));
    const int size = le32toh(header.Size);
    const uint8_t* ogg = static_cast<const uint8_t*>(aud_file) + sizeof(header);
    const bool mp3 = header.Compression == AUD_COMPRESSION_MP3;
    const uint32_t checksum = mp3 ? Content_Hash(ogg, size) : Page_Checksum(ogg, size);

    for (auto it = Cache.begin(); it != Cache.end(); ++it) {
        if (it->Source == aud_file && it->Size == size && it->Checksum == checksum) {
            Cache.splice(Cache.begin(), Cache, it);
            out = {it->Data, it->Bytes, it->Rate, it->Stereo};
            return true;
        }
    }

    int channels = 1;
    int rate = 0;
    short* data = nullptr;
    int samples = mp3 ? Decode_Voice(ogg, size, rate, data) : stb_vorbis_decode_memory(ogg, size, &channels, &rate, &data);
    if (samples <= 0 || channels < 1 || channels > 2) {
        free(data);
        return false;
    }

    CacheEntry entry = {aud_file, size, checksum, data, int(samples * channels * sizeof(short)), rate, channels == 2};
    Cache.push_front(entry);
    CacheBytes += entry.Bytes;
    while (CacheBytes > CACHE_LIMIT && Cache.size() > 1) {
        CacheBytes -= Cache.back().Bytes;
        free(Cache.back().Data);
        Cache.pop_back();
    }
    out = {entry.Data, entry.Bytes, entry.Rate, entry.Stereo};
    return true;
}

struct VorbisStream
{
    stb_vorbis* Decoder;
    void* Ogg;
    int Channels;
};

VorbisStream* Vorbis_Open(void* ogg, int size, int& rate, bool& stereo)
{
    int error = 0;
    stb_vorbis* decoder = stb_vorbis_open_memory(static_cast<unsigned char*>(ogg), size, &error, nullptr);
    if (decoder == nullptr) {
        free(ogg);
        return nullptr;
    }
    stb_vorbis_info info = stb_vorbis_get_info(decoder);
    rate = info.sample_rate;
    stereo = info.channels > 1;
    return new VorbisStream{decoder, ogg, stereo ? 2 : 1};
}

void Vorbis_Rewind(VorbisStream* stream)
{
    stb_vorbis_seek_start(stream->Decoder);
}

int Vorbis_Read(VorbisStream* stream, void* buffer, int bytes)
{
    const int frame = stream->Channels * int(sizeof(short));
    int done = 0;
    while (done + frame <= bytes) {
        int got = stb_vorbis_get_samples_short_interleaved(stream->Decoder,
                                                           stream->Channels,
                                                           reinterpret_cast<short*>(static_cast<char*>(buffer) + done),
                                                           (bytes - done) / int(sizeof(short)));
        if (got <= 0) {
            break;
        }
        done += got * frame;
    }
    return done;
}

void Vorbis_Close(VorbisStream* stream)
{
    if (stream != nullptr) {
        stb_vorbis_close(stream->Decoder);
        free(stream->Ogg);
        delete stream;
    }
}
