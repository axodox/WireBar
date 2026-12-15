#include "pch.h"
#include "AlertEvaluator.h"

using namespace Axodox::Infrastructure;
using namespace std;
using namespace std::chrono;
using namespace WireBar::Device;
using namespace WireBar::Settings;

namespace
{
  float Seconds(steady_clock::duration value)
  {
    return duration_cast<duration<float>>(value).count();
  }
}

namespace WireBar::Alerts
{
  AlertEvaluation AlertEvaluator::Evaluate(const SensorReading& reading, const DeviceLimits& limits, const UserSettings& settings, clock::time_point now)
  {
    auto warnings = GetWarningThresholds(settings, limits);
    auto pin = uint8_t(reading.HighestCurrentPin());

    //Unknown limits and thresholds are zero, and missing temperatures NaN: neither is ever exceeded
    const array<Check, 4> checks{ {
      { AlertCause::Power, 0, reading.TotalPower, limits.Power, warnings.Power },
      { AlertCause::TotalCurrent, 0, reading.TotalCurrent, limits.TotalCurrent, warnings.TotalCurrent },
      { AlertCause::WireCurrent, pin, reading.PinCurrents[pin], limits.WireCurrent, warnings.WireCurrent },
      { AlertCause::Temperature, 0, reading.HighestTemperature(), limits.Temperature, warnings.Temperature }
    } };

    //Alarm
    if (auto alarm = FindAlarm(checks, reading))
    {
      alarm->IsNewAlarm = !_alarmSince;
      if (alarm->IsNewAlarm)
      {
        _alarmSince = now;
        _logger.log(log_severity::warning, "Alarm: cause {}, pin {}, value {:.2f} over {:.2f}.", int(alarm->Cause), alarm->Pin + 1, alarm->Value, alarm->Threshold);
      }

      _alarmClearSince.reset();
      alarm->Duration = Seconds(now - *_alarmSince);
      _lastAlarm = *alarm;
      return *alarm;
    }

    if (_alarmSince)
    {
      if (!_alarmClearSince) _alarmClearSince = now;

      if (now - *_alarmClearSince < _alarmClearDelay)
      {
        //Still counting: the last cause, with its value now
        auto result = _lastAlarm;
        auto check = ranges::find(checks, result.Cause, &Check::Cause);
        if (check != checks.end()) result.Value = check->Value;
        result.Duration = Seconds(now - *_alarmSince);
        result.IsNewAlarm = false;
        return result;
      }

      _logger.log(log_severity::information, "Alarm over after {:.1f} s.", Seconds(*_alarmClearSince - *_alarmSince));
      _alarmSince.reset();
      _alarmClearSince.reset();
    }

    //Warnings
    optional<AlertEvaluation> warning;
    auto isAnyAbove = false;
    for (size_t index = 0; index < checks.size(); index++)
    {
      auto& check = checks[index];
      auto& since = _warningSince[index];

      if (!(check.Warning > 0.f && check.Value > check.Warning))
      {
        since.reset();
        continue;
      }

      isAnyAbove = true;
      if (!since) since = now;

      auto duration = Seconds(now - *since);
      if (duration < *settings.WarningDelay) continue;

      //The one furthest above its threshold
      if (!warning || check.Value / check.Warning > warning->Value / warning->Threshold)
      {
        warning = AlertEvaluation{ .Level = AlertLevel::Warning, .Cause = check.Cause, .Pin = check.Pin, .Value = check.Value, .Threshold = check.Warning, .Duration = duration };
      }
    }

    if (!isAnyAbove) _isWarningDismissed = false;
    if (warning && !_isWarningDismissed) return *warning;

    return {};
  }

  void AlertEvaluator::DismissWarning()
  {
    _isWarningDismissed = true;
    _logger.log(log_severity::information, "Warning dismissed.");
  }

  void AlertEvaluator::Reset()
  {
    _warningSince = {};
    _isWarningDismissed = false;
    _alarmSince.reset();
    _alarmClearSince.reset();
  }

  optional<AlertEvaluation> AlertEvaluator::FindAlarm(span<const Check> checks, const SensorReading& reading) const
  {
    //The limit exceeded the most
    optional<AlertEvaluation> result;
    for (auto& check : checks)
    {
      if (!(check.Limit > 0.f && check.Value > check.Limit)) continue;

      if (!result || check.Value / check.Limit > result->Value / result->Threshold)
      {
        result = AlertEvaluation{ .Level = AlertLevel::Alarm, .Cause = check.Cause, .Pin = check.Pin, .Value = check.Value, .Threshold = check.Limit };
      }
    }
    if (result) return result;

    //Else what the device itself reports
    struct FaultCause
    {
      DeviceFaults Fault;
      AlertCause Cause;
    };

    static constexpr array<FaultCause, 6> faultCauses{ {
      { DeviceFaults::WireOverCurrent, AlertCause::WireCurrent },
      { DeviceFaults::OverPower, AlertCause::Power },
      { DeviceFaults::OverCurrent, AlertCause::TotalCurrent },
      { DeviceFaults::SensorOverTemperature, AlertCause::Temperature },
      { DeviceFaults::CurrentImbalance, AlertCause::CurrentImbalance },
      { DeviceFaults::ChipOverTemperature, AlertCause::ChipTemperature }
    } };

    for (auto& [fault, cause] : faultCauses)
    {
      if (!(reading.FaultStatus & uint16_t(fault))) continue;

      result = AlertEvaluation{ .Level = AlertLevel::Alarm, .Cause = cause };
      auto check = ranges::find(checks, cause, &Check::Cause);
      if (check != checks.end())
      {
        result->Pin = check->Pin;
        result->Value = check->Value;
        result->Threshold = check->Limit;
      }
      return result;
    }

    return nullopt;
  }
}
