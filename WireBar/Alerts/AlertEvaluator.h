#pragma once
#include "Alerts/AlertData.h"
#include "Settings/UserSettings.h"

namespace WireBar::Alerts
{
  struct AlertEvaluation
  {
    AlertLevel Level = AlertLevel::Normal;
    AlertCause Cause = AlertCause::None;
    uint8_t Pin = 0;
    float Value = 0.f;
    float Threshold = 0.f;
    float Duration = 0.f; //s
    bool IsNewAlarm = false;
  };

  //Decides the alert at each reading. An alarm starts as soon as a device limit is exceeded or the device reports a
  //fault, and ends only once the readings stayed under the limits for a moment, so a reading dipping under does not
  //restart the actions' countdown. A warning needs a reading above its threshold for the warning delay.
  class AlertEvaluator
  {
  public:
    using clock = std::chrono::steady_clock;

    AlertEvaluation Evaluate(const Device::SensorReading& reading, const Device::DeviceLimits& limits, const Settings::UserSettings& settings, clock::time_point now);

    //Silences the warning until the readings drop back below every warning threshold
    void DismissWarning();

    //Forgets everything, as when the device is gone
    void Reset();

  private:
    inline static const Axodox::Infrastructure::logger _logger{ "AlertEvaluator" };

    //Readings under the limits for this long end an alarm
    static constexpr std::chrono::milliseconds _alarmClearDelay{ 2000 };

    struct Check
    {
      AlertCause Cause;
      uint8_t Pin;
      float Value;
      float Limit;
      float Warning;
    };

    std::array<std::optional<clock::time_point>, 4> _warningSince;
    bool _isWarningDismissed = false;

    std::optional<clock::time_point> _alarmSince;
    std::optional<clock::time_point> _alarmClearSince;
    AlertEvaluation _lastAlarm;

    std::optional<AlertEvaluation> FindAlarm(std::span<const Check> checks, const Device::SensorReading& reading) const;
  };
}
