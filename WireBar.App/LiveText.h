#pragma once
#include "LiveLink.h"

//The texts the views share for the live state
namespace WireBar
{
  //"10.5", "55": a decimal only where it says something
  std::wstring FormatNumber(float value);

  //"10.5 A", or "—" when zero, as for an unknown limit
  std::wstring FormatQuantity(float value, std::wstring_view unit);

  //"Read from WireView Pro II (fw 5) on COM8. Change them in the official app.", or why there are none
  std::wstring FormatLimitsSource(const LiveState& state);

  //"Beep, hard power off": what the device does itself for any fault
  std::wstring FormatDeviceActions(const Device::DeviceLimits& limits);
}
