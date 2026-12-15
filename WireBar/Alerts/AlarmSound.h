#pragma once
#include "pch.h"

namespace WireBar::Alerts
{
  //A two-tone siren, made in memory and looped until stopped
  class AlarmSound
  {
  public:
    AlarmSound();
    ~AlarmSound();

    AlarmSound(const AlarmSound&) = delete;
    AlarmSound& operator=(const AlarmSound&) = delete;

    void Play();
    void Stop();

    bool IsPlaying() const;

  private:
    inline static const Axodox::Infrastructure::logger _logger{ "AlarmSound" };

    std::vector<uint8_t> _wave;
    bool _isPlaying = false;
    bool _hasFailed = false; //not retried until stopped
  };
}
