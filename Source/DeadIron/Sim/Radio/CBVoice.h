// A voice through the CB, and the microphone's sound for speech to text, plain C++ (Docs/Despatcher.md).
//
//   Filter:   narrow band (about 300 to 3,000 Hz), a little drive, static under it that grows the weaker the
//             signal, a click as the squelch opens and a burst of hiss as it closes. Weak 0 is the yard's
//             own set, 1 the far end of the estate from a cab.
//   ToMono16: the microphone's float frames (any rate, any channels) as 16 kHz mono 16-bit, what speech to
//             text wants.
//   Wav:      16-bit mono samples as a .wav file's bytes.
//   MuLaw:    16-bit samples as 8-bit G.711 mu-law and back: how a voice crosses the network in co-op (half
//             the bytes, telephone quality, more than the CB's 3 kHz band needs).
#pragma once

#include <cstdint>
#include <vector>

namespace DeadIronRadio
{
void CBFilter(std::vector<int16_t>& Pcm, int Rate, double Weak, uint32_t Seed);
std::vector<int16_t> ToMono16(const float* Frames, int NumFrames, int Channels, int Rate, int OutRate = 16000);
std::vector<uint8_t> Wav(const std::vector<int16_t>& Pcm, int Rate);
std::vector<uint8_t> MuLaw(const std::vector<int16_t>& Pcm);
std::vector<int16_t> UnMuLaw(const uint8_t* Bytes, size_t Count);
// Signal level (RMS, 0..1) of 16-bit samples, and of a band of them (the tests).
double Rms(const std::vector<int16_t>& Pcm, size_t From = 0, size_t Count = size_t(-1));
} // namespace DeadIronRadio
