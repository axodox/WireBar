#include "pch.h"
#include "LiveText.h"

using namespace std;
using namespace WireBar::Device;

namespace WireBar
{
  wstring FormatNumber(float value)
  {
    return value == floor(value) ? std::format(L"{:.0f}", value) : std::format(L"{:.1f}", value);
  }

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
}
