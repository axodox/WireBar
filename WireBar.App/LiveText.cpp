#include "pch.h"
#include "LiveText.h"

using namespace std;
using namespace WireBar::Device;

namespace WireBar
{
  wstring FormatPower(const LiveState& state)
  {
    return state.Reading ? std::format(L"{:.0f} W", state.Reading->Sensors.TotalPower) : L"— W";
  }

  wstring FormatReadingSummary(const LiveState& state)
  {
    if (!state.IsLinked) return L"Not connected to the tray app";
    if (!state.Device.IsConnected) return L"WireView not connected: protection off";
    if (!state.Reading) return L"Reading…";

    auto& sensors = state.Reading->Sensors;
    auto result = std::format(L"{:.1f} A · pin {}", sensors.HighestPinCurrent(), sensors.HighestCurrentPin() + 1);

    auto sensor = sensors.HottestSensor();
    if (sensor < TemperatureSensorCount)
    {
      result += std::format(L" · {:.1f} °C · {}", sensors.Temperatures[sensor], winrt::to_hstring(GetSensorName(TemperatureSensor(sensor))).c_str());
    }

    return result;
  }

  wstring FormatDeviceSummary(const LiveState& state)
  {
    if (!state.Device.HasDevice) return L"";

    auto& device = state.Device.Device;
    auto& limits = state.Device.Limits;
    return std::format(L"{} (firmware {}) on {}{} · limits {:.0f} W · {:.0f} A · {:.1f} A per wire · {:.0f} °C",
      winrt::to_hstring(GetModelName(device.Model)).c_str(), device.FirmwareVersion, winrt::to_hstring(device.Port).c_str(),
      state.Device.IsConnected ? L"" : L", last seen",
      limits.Power, limits.TotalCurrent, limits.WireCurrent, limits.Temperature);
  }
}
