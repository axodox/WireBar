#include "pch.h"
#include "AlarmSound.h"

#pragma comment(lib, "winmm.lib")

using namespace Axodox::Infrastructure;
using namespace std;

namespace
{
  constexpr uint32_t SampleRate = 22050;
  constexpr float ToneDuration = 0.25f; //s
  constexpr array<float, 2> Tones{ 880.f, 1320.f }; //Hz
  constexpr float Amplitude = 0.6f;
  constexpr float Fade = 0.005f; //s at each tone's edges, against clicks

#pragma pack(push, 1)
  struct WaveHeader
  {
    char Riff[4] = { 'R', 'I', 'F', 'F' };
    uint32_t RiffSize = 0;
    char Wave[4] = { 'W', 'A', 'V', 'E' };
    char Format[4] = { 'f', 'm', 't', ' ' };
    uint32_t FormatSize = 16;
    uint16_t FormatTag = WAVE_FORMAT_PCM;
    uint16_t Channels = 1;
    uint32_t SamplesPerSecond = SampleRate;
    uint32_t BytesPerSecond = SampleRate * sizeof(int16_t);
    uint16_t BlockAlign = sizeof(int16_t);
    uint16_t BitsPerSample = 16;
    char Data[4] = { 'd', 'a', 't', 'a' };
    uint32_t DataSize = 0;
  };
#pragma pack(pop)

  vector<uint8_t> MakeSiren()
  {
    auto toneSamples = uint32_t(SampleRate * ToneDuration);
    auto fadeSamples = uint32_t(SampleRate * Fade);

    vector<int16_t> samples;
    samples.reserve(toneSamples * Tones.size());
    for (auto frequency : Tones)
    {
      for (uint32_t index = 0; index < toneSamples; index++)
      {
        auto envelope = min({ 1.f, float(index) / fadeSamples, float(toneSamples - index) / fadeSamples });
        auto value = sin(2.f * 3.14159265f * frequency * index / SampleRate) * Amplitude * envelope;
        samples.push_back(int16_t(value * INT16_MAX));
      }
    }

    WaveHeader header;
    header.DataSize = uint32_t(samples.size() * sizeof(int16_t));
    header.RiffSize = uint32_t(sizeof(WaveHeader) - 8 + header.DataSize);

    vector<uint8_t> result(sizeof(WaveHeader) + header.DataSize);
    memcpy(result.data(), &header, sizeof(header));
    memcpy(result.data() + sizeof(header), samples.data(), header.DataSize);
    return result;
  }
}

namespace WireBar::Alerts
{
  AlarmSound::AlarmSound() :
    _wave(MakeSiren())
  { }

  AlarmSound::~AlarmSound()
  {
    Stop();
  }

  void AlarmSound::Play()
  {
    if (_isPlaying || _hasFailed) return;

    _isPlaying = PlaySoundW(LPCWSTR(_wave.data()), nullptr, SND_MEMORY | SND_ASYNC | SND_LOOP | SND_NODEFAULT);
    _hasFailed = !_isPlaying;
    _logger.log(_isPlaying ? log_severity::information : log_severity::error, _isPlaying ? "Sounding the alarm." : "Sounding the alarm failed.");
  }

  void AlarmSound::Stop()
  {
    _hasFailed = false;
    if (!_isPlaying) return;

    PlaySoundW(nullptr, nullptr, 0);
    _isPlaying = false;
    _logger.log(log_severity::information, "Alarm sound stopped.");
  }

  bool AlarmSound::IsPlaying() const
  {
    return _isPlaying;
  }
}
