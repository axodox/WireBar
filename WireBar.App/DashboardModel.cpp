#include "pch.h"
#include "DashboardModel.h"
#include "LiveText.h"

using namespace std;
using namespace WireBar::Alerts;
using namespace WireBar::Device;
using namespace WireBar::Settings;

namespace
{
  using namespace WireBar;

  const wstring NoValue = L"—";

  //Above the limit is an alarm, above the warning a warning, as the tray app decides them
  AlertLevel GetLevel(float value, float warning, float limit)
  {
    if (limit > 0.f && value > limit) return AlertLevel::Alarm;
    if (warning > 0.f && value > warning) return AlertLevel::Warning;
    return AlertLevel::Normal;
  }

  GaugeModel MakeGauge(float value, wstring text, float warning, float limit)
  {
    GaugeModel result;
    result.Value = move(text);
    if (limit > 0.f)
    {
      result.Ratio = clamp(value / limit, 0.f, 1.f);
      result.WarningRatio = warning > 0.f ? clamp(warning / limit, 0.f, 1.f) : 0.f;
    }
    result.Level = GetLevel(value, warning, limit);
    return result;
  }

  TotalModel MakeTotal(float value, wstring_view format, wstring_view unit, float warning, float limit)
  {
    TotalModel result;
    result.Value = vformat(format, make_wformat_args(value));
    result.Unit = unit;
    if (limit > 0.f) result.Limit = std::format(L"limit {} {}", FormatNumber(limit), unit);
    result.Gauge = MakeGauge(value, result.Value, warning, limit);
    return result;
  }

  //The total before the readings: no value, but the limit
  TotalModel MakeEmptyTotal(wstring_view unit, float warning, float limit)
  {
    auto result = MakeTotal(0.f, L"{}", unit, warning, limit);
    result.Value = NoValue;
    result.Gauge = MakeGauge(0.f, NoValue, warning, limit);
    return result;
  }

  //The sensors' names, saying where the onboard ones are
  wstring GetTemperatureName(TemperatureSensor sensor)
  {
    switch (sensor)
    {
    case TemperatureSensor::In:
      return L"In · onboard";
    case TemperatureSensor::Out:
      return L"Out · onboard";
    default:
      return winrt::to_hstring(GetSensorName(sensor)).c_str();
    }
  }

  wstring MakeStatus(const LiveState& state)
  {
    auto& device = state.Device.Device;
    return std::format(L"Connected · {} · fw {} · {}",
      winrt::to_hstring(GetModelName(device.Model)).c_str(), device.FirmwareVersion, winrt::to_hstring(device.Port).c_str());
  }
}

namespace WireBar
{
  DashboardModel BuildDashboardModel(const LiveState& state)
  {
    DashboardModel result;

    auto& limits = state.Device.Limits;
    auto& settings = state.Settings;
    auto warnings = GetWarningThresholds(settings, limits);
    auto reading = state.IsLinked && state.Device.IsConnected && state.Reading ? &state.Reading->Sensors : nullptr;

    //Status
    if (!state.IsLinked)
    {
      result.Status = L"Monitoring off · WireBar is not running";
      result.StatusLevel = AlertLevel::Warning;
    }
    else if (!state.Device.IsConnected)
    {
      result.Status = L"Monitoring off · WireView not connected";
      result.StatusLevel = AlertLevel::Warning;
    }
    else if (state.Alert.Level != AlertLevel::Normal)
    {
      result.Status = MakeAlertText(state.Alert).Title;
      result.StatusLevel = state.Alert.Level;
    }
    else
    {
      result.Status = MakeStatus(state);
      result.IsProtected = true;
    }

    if (reading)
    {
      auto faults = FormatFaults(reading->FaultStatus);
      faults[0] = towlower(faults[0]);
      result.Device = std::format(L"Cable {} · Faults: {}",
        reading->PowerCapability > 0 ? std::format(L"{} W (sense pins)", reading->PowerCapability) : L"not detected",
        faults);
    }

    //Wires
    result.WireLimit = limits.WireCurrent > 0.f ? std::format(L"of {} A", FormatNumber(limits.WireCurrent)) : L"";
    for (size_t pin = 0; pin < PinCount; pin++)
    {
      auto& wire = result.Wires[pin];
      if (reading)
      {
        auto current = reading->PinCurrents[pin];
        wire.Voltage = std::format(L"{:.2f} V", reading->PinVoltages[pin]);
        wire.Current = MakeGauge(current, std::format(L"{:.1f} A", current), warnings.WireCurrent, limits.WireCurrent);
      }
      else
      {
        wire.Voltage = NoValue;
        wire.Current = MakeGauge(0.f, NoValue, warnings.WireCurrent, limits.WireCurrent);
      }
    }

    if (reading)
    {
      auto [lowest, highest] = ranges::minmax(reading->PinCurrents);
      result.Spread = std::format(L"Spread {:.1f} A", highest - lowest);
      if (reading->FaultStatus & uint16_t(DeviceFaults::CurrentImbalance)) result.ImbalanceLevel = AlertLevel::Alarm;
    }
    else
    {
      result.Spread = std::format(L"Spread {}", NoValue);
    }

    result.ImbalanceLimit = limits.CurrentImbalance > 0
      ? std::format(L"limit {} % above {}", limits.CurrentImbalance, FormatQuantity(limits.CurrentImbalanceMinLoad, L"A"))
      : L"";

    //Totals
    if (reading)
    {
      result.Power = MakeTotal(reading->TotalPower, L"{:.0f}", L"W", warnings.Power, limits.Power);
      result.Current = MakeTotal(reading->TotalCurrent, L"{:.1f}", L"A", warnings.TotalCurrent, limits.TotalCurrent);
      result.PowerReading = reading->TotalPower;
    }
    else
    {
      result.Power = MakeEmptyTotal(L"W", warnings.Power, limits.Power);
      result.Current = MakeEmptyTotal(L"A", warnings.TotalCurrent, limits.TotalCurrent);
    }
    result.PowerWarning = warnings.Power;
    result.PowerLimit = limits.Power;

    //Temperatures; a sensor which is not fitted reads NaN
    result.TemperatureLimit = limits.Temperature > 0.f ? std::format(L"of {} °C", FormatNumber(limits.Temperature)) : L"";
    for (size_t index = 0; index < TemperatureSensorCount; index++)
    {
      auto& temperature = result.Temperatures[index];
      temperature.Name = GetTemperatureName(TemperatureSensor(index));

      auto value = reading ? reading->Temperatures[index] : 0.f;
      temperature.IsFitted = !reading || !isnan(value);
      if (reading && temperature.IsFitted)
      {
        temperature.Gauge = MakeGauge(value, std::format(L"{:.1f} °C", value), warnings.Temperature, limits.Temperature);
      }
      else
      {
        temperature.Gauge = MakeGauge(0.f, NoValue, warnings.Temperature, limits.Temperature);
      }
    }

    result.Fan = reading ? std::format(L"{} %", reading->FanDuty) : NoValue;
    result.Supply = reading && reading->SupplyVoltage > 0.f ? std::format(L"{:.2f} V", reading->SupplyVoltage) : NoValue;
    result.LoggedFaults = reading ? FormatFaults(reading->FaultLog) : NoValue;

    //What the tray app raised itself, e.g. from the device's fault bits, shows on the value it is about
    if (reading && state.Alert.Level != AlertLevel::Normal)
    {
      auto raise = [&](GaugeModel& gauge) { gauge.Level = max(gauge.Level, state.Alert.Level); };
      switch (state.Alert.Cause)
      {
      case AlertCause::Power:
        raise(result.Power.Gauge);
        break;
      case AlertCause::TotalCurrent:
        raise(result.Current.Gauge);
        break;
      case AlertCause::WireCurrent:
        if (state.Alert.Pin < PinCount) raise(result.Wires[state.Alert.Pin].Current);
        break;
      case AlertCause::Temperature:
        if (auto sensor = reading->HottestSensor(); sensor < TemperatureSensorCount) raise(result.Temperatures[sensor].Gauge);
        break;
      case AlertCause::CurrentImbalance:
        result.ImbalanceLevel = max(result.ImbalanceLevel, state.Alert.Level);
        break;
      default:
        break;
      }
    }

    //Summary
    result.Warnings = {
      FormatQuantity(warnings.Power, L"W"),
      FormatQuantity(warnings.TotalCurrent, L"A"),
      FormatQuantity(warnings.WireCurrent, L"A"),
      FormatQuantity(warnings.Temperature, L"°C")
    };

    auto isClosing = *settings.CloseApp;
    result.Actions = { {
      { L"Sound the alarm", L"", *settings.SoundAlarm },
      {
        *settings.CloseTarget == AppToClose::ForegroundApp ? L"Close the foreground app" : L"Close the GPU-heavy app",
        isClosing ? std::format(L"after {} s", FormatNumber(*settings.CloseDelay)) : L"",
        isClosing
      },
      { L"Then kill it", isClosing ? std::format(L"{} s later", FormatNumber(*settings.KillDelay)) : L"", isClosing },
      { L"Shut down the PC", *settings.ShutDown ? std::format(L"after {} s", FormatNumber(GetShutdownDelay(settings, limits))) : L"", *settings.ShutDown }
    } };

    result.Limits = {
      FormatQuantity(limits.Power, L"W"),
      FormatQuantity(limits.TotalCurrent, L"A"),
      FormatQuantity(limits.WireCurrent, L"A"),
      FormatQuantity(limits.Temperature, L"°C")
    };

    return result;
  }
}
