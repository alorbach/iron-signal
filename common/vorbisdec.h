// Iron Signal: Ogg Vorbis and MP3 inside the classic AUD container (compression types 50 and 51).
#pragma once
#include <stddef.h>
#include <stdint.h>

enum
{
    AUD_COMPRESSION_VORBIS = 50,
    AUD_COMPRESSION_MP3 = 51 // Speech. The first byte says how it is treated (see VoiceKind), then comes the file.
};

// The recordings of the speakers are dry. What the listener hears between them and himself is added while decoding.
// The numbers are part of the data files, see VOICE_KINDS in ironsignal/assetgen/studio.py.
enum VoiceKind
{
    VOICE_CLEAN, // Only the common loudness.
    VOICE_DESK,  // Announcer at a good microphone.
    VOICE_FIELD, // Hand-held radio of a soldier.
    VOICE_MASK,  // Under the mask of the Regime.
    VOICE_RADIO, // Radio message from far away.
};

struct DecodedSound
{
    const int16_t* Data;
    int Bytes;
    int Rate;
    bool Stereo;
};

// Decodes a whole AUD file held in memory. Results are kept, so a sound is only decoded once
// while the cache has room for it. The pointer stays valid until the next call.
bool Vorbis_Decode(const void* aud_file, DecodedSound& out);

// Music: decodes piece by piece. The stream takes ownership of the (malloc'ed) Ogg data.
struct VorbisStream;
VorbisStream* Vorbis_Open(void* ogg, int size, int& rate, bool& stereo);
void Vorbis_Rewind(VorbisStream* stream);
int Vorbis_Read(VorbisStream* stream, void* buffer, int bytes);
void Vorbis_Close(VorbisStream* stream);
