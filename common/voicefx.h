// Iron Signal: what happens to a clean recording of a voice before it is played.
#pragma once
#include "vorbisdec.h"
#include <vector>

// Mono samples from -1 to 1. All voices come out equally loud.
std::vector<short> Treat_Voice(const float* samples, int count, int rate, VoiceKind kind);
