#include "pch.h"
#include "WidgetModel.h"

using namespace std;
using namespace WireBar::Device;

namespace
{
  using namespace WireBar;

  //"10.5", "55": a decimal only where it says something
  wstring FormatLimit(float value)
  {
    return value == floor(value) ? std::format(L"{:.0f}", value) : std::format(L"{:.1f}", value);
  }

  wstring GetShortSensorName(TemperatureSensor sensor)
  {
    switch (sensor)
    {
    case TemperatureSensor::In:
      return L"IN";
    case TemperatureSensor::Out:
      return L"OUT";
    case TemperatureSensor::Probe1:
      return L"P1";
    case TemperatureSensor::Probe2:
      return L"P2";
    default:
      return L"?";
    }
  }

  MetricModel MakeMetric(wstring label, float value, int decimals, int compactDecimals, wstring_view unit, float limit)
  {
    MetricModel result;
    result.Label = move(label);
    result.Value = std::vformat(decimals == 0 ? L"{:.0f}" : L"{:.1f}", make_wformat_args(value));
    result.CompactValue = std::vformat(compactDecimals == 0 ? L"{:.0f}" : L"{:.1f}", make_wformat_args(value));
    result.Unit = unit;

    if (limit > 0.f)
    {
      result.Limit = std::format(L"limit {} {}", FormatLimit(limit), unit);
      result.Ratio = clamp(value / limit, 0.f, 1.f);
      if (value > limit) result.Level = AlertLevel::Alarm;
    }

    return result;
  }

  //The first limit exceeded, by the readings or by the device's own live fault bits
  optional<BannerModel> FindAlarm(const SensorReading& sensors, const DeviceLimits& limits)
  {
    auto make = [&](wstring title, wstring line) {
      return BannerModel{ .Level = AlertLevel::Alarm, .Icon = BannerIcon::Alarm, .Title = move(title), .Lines = { move(line) } };
    };

    auto faults = sensors.FaultStatus;
    auto hasFault = [faults](DeviceFaults fault) { return (faults & uint16_t(fault)) != 0; };

    auto pin = sensors.HighestCurrentPin();
    auto current = sensors.PinCurrents[pin];
    if ((limits.WireCurrent > 0.f && current > limits.WireCurrent) || hasFault(DeviceFaults::WireOverCurrent))
    {
      return make(std::format(L"Wire {} over limit · {:.1f} A", pin + 1, current), std::format(L"Limit {} A.", FormatLimit(limits.WireCurrent)));
    }

    if ((limits.Power > 0.f && sensors.TotalPower > limits.Power) || hasFault(DeviceFaults::OverPower))
    {
      return make(std::format(L"Power over limit · {:.0f} W", sensors.TotalPower), std::format(L"Limit {} W.", FormatLimit(limits.Power)));
    }

    if ((limits.TotalCurrent > 0.f && sensors.TotalCurrent > limits.TotalCurrent) || hasFault(DeviceFaults::OverCurrent))
    {
      return make(std::format(L"Current over limit · {:.1f} A", sensors.TotalCurrent), std::format(L"Limit {} A in all.", FormatLimit(limits.TotalCurrent)));
    }

    auto temperature = sensors.HighestTemperature();
    if ((limits.Temperature > 0.f && temperature > limits.Temperature) || hasFault(DeviceFaults::SensorOverTemperature))
    {
      return make(std::format(L"Temperature over limit · {:.1f} °C", temperature), std::format(L"Limit {} °C.", FormatLimit(limits.Temperature)));
    }

    if (hasFault(DeviceFaults::CurrentImbalance))
    {
      return make(L"Wire currents unbalanced", std::format(L"More than {} % apart above {} A.", limits.CurrentImbalance, FormatLimit(limits.CurrentImbalanceMinLoad)));
    }

    if (hasFault(DeviceFaults::ChipOverTemperature))
    {
      return make(L"WireView overheating", L"Its own chip is over temperature.");
    }

    return nullopt;
  }
}

namespace WireBar
{
  WidgetModel BuildWidgetModel(const LiveState& state)
  {
    WidgetModel result;

    if (!state.IsLinked)
    {
      result.Banner = BannerModel{ .Icon = BannerIcon::ProtectionOff, .Title = L"Protection off", .Lines = { L"WireBar is not running · starting it" } };
      return result;
    }

    if (!state.Device.IsConnected)
    {
      result.Banner = BannerModel{ .Icon = BannerIcon::ProtectionOff, .Title = L"Protection off", .Lines = { L"WireView not connected · retrying every 2 s" } };
      return result;
    }

    if (!state.Reading)
    {
      result.Footer = L"Reading the WireView…";
      return result;
    }

    auto& sensors = state.Reading->Sensors;
    auto& limits = state.Device.Limits;

    result.HasMetrics = true;
    result.Metrics[0] = MakeMetric(L"POWER", sensors.TotalPower, 0, 0, L"W", limits.Power);

    auto pin = sensors.HighestCurrentPin();
    result.Metrics[1] = MakeMetric(std::format(L"CURRENT · I{}", pin + 1), sensors.PinCurrents[pin], 1, 1, L"A", limits.WireCurrent);

    auto sensor = sensors.HottestSensor();
    if (sensor < TemperatureSensorCount)
    {
      result.Metrics[2] = MakeMetric(std::format(L"TEMP · {}", GetShortSensorName(TemperatureSensor(sensor))), sensors.Temperatures[sensor], 1, 0, L"°C", limits.Temperature);
    }
    else
    {
      result.Metrics[2] = MetricModel{ .Label = L"TEMP", .Value = L"—", .CompactValue = L"—", .Unit = L"°C" };
    }

    result.Footer = std::format(L"Protected · {}", winrt::to_hstring(GetModelName(state.Device.Device.Model)).c_str());
    result.FooterDetail = std::format(L"{:.2f} V · {:.1f} A", sensors.AverageVoltage, sensors.TotalCurrent);
    result.Banner = FindAlarm(sensors, limits);
    return result;
  }

#ifdef _DEBUG
  LiveState MakePreviewState(PreviewState preview)
  {
    LiveState result;
    result.IsLinked = true;
    result.Device.IsConnected = preview != PreviewState::Disconnected;
    result.Device.HasDevice = true;
    result.Device.Device = { .Model = DeviceModel::WireViewPro2, .FirmwareVersion = 5, .ConfigVersion = 2, .Port = "COM8" };
    result.Device.Limits = { .Power = 660.f, .TotalCurrent = 55.f, .WireCurrent = 10.5f, .Temperature = 80.f, .CurrentImbalance = 40, .CurrentImbalanceMinLoad = 6.f, .PowerOffDelay = 10.f };

    if (result.Device.IsConnected)
    {
      SensorReading sensors;
      sensors.Temperatures = { 61.4f, 58.9f, numeric_limits<float>::quiet_NaN(), numeric_limits<float>::quiet_NaN() };
      sensors.PinCurrents = { 7.9f, 8.0f, 8.1f, 7.8f, 8.3f, 8.0f };
      if (preview == PreviewState::Alarm) sensors.PinCurrents[4] = 11.2f;
      sensors.PinVoltages.fill(12.08f);
      for (size_t pin = 0; pin < PinCount; pin++) sensors.PinPowers[pin] = sensors.PinVoltages[pin] * sensors.PinCurrents[pin];
      for (auto current : sensors.PinCurrents) sensors.TotalCurrent += current;
      for (auto power : sensors.PinPowers) sensors.TotalPower += power;
      sensors.AverageVoltage = 12.08f;
      sensors.PowerCapability = 600;

      result.Reading = Ipc::ReadingMessage{ .Sequence = 1, .Sensors = sensors };
    }

    return result;
  }
#endif
}
