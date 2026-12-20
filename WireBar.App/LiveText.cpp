#include "pch.h"
#include "LiveText.h"

using namespace std;
using namespace WireBar::Device;

namespace WireBar
{
  wstring FormatQuantity(float value, wstring_view unit)
  {
    return value > 0.f ? std::format(L"{} {}", FormatNumber(value), unit) : L"—";
  }

  wstring FormatLimitsSource(const LiveState& state)
  {
    if (!state.IsLinked) return L"Not known while WireBar is not running.";
    if (!state.Device.HasDevice) return L"No WireView found yet. Plug it in over USB.";

    auto& device = state.Device.Device;
    return std::format(L"{} {} (fw {}) on {}. Change them in the official app.",
      state.Device.IsConnected ? L"Read from" : L"Last read from",
      winrt::to_hstring(GetModelName(device.Model)).c_str(), device.FirmwareVersion, winrt::to_hstring(device.Port).c_str());
  }

  wstring FormatDeviceActions(const DeviceLimits& limits)
  {
    vector<wstring_view> actions;
    if (limits.BuzzerFaults) actions.push_back(L"beep");
    if (limits.SoftPowerFaults) actions.push_back(L"soft power off");
    if (limits.HardPowerFaults) actions.push_back(L"hard power off");
    if (actions.empty()) return L"None";

    wstring result;
    for (auto& action : actions)
    {
      if (!result.empty()) result += L", ";
      result += action;
    }
    result[0] = towupper(result[0]);
    return result;
  }

  wstring FormatFaults(uint16_t faults)
  {
    struct FaultName
    {
      DeviceFaults Fault;
      wstring_view Name;
    };

    static constexpr array<FaultName, 6> names{ {
      { DeviceFaults::WireOverCurrent, L"wire over current" },
      { DeviceFaults::OverCurrent, L"over current" },
      { DeviceFaults::OverPower, L"over power" },
      { DeviceFaults::SensorOverTemperature, L"over temperature" },
      { DeviceFaults::ChipOverTemperature, L"chip over temperature" },
      { DeviceFaults::CurrentImbalance, L"current imbalance" }
    } };

    wstring result;
    for (auto& [fault, name] : names)
    {
      if (!(faults & uint16_t(fault))) continue;
      if (!result.empty()) result += L", ";
      result += name;
    }

    if (result.empty()) return L"None";
    result[0] = towupper(result[0]);
    return result;
  }
}
