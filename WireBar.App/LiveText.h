#pragma once
#include "LiveLink.h"
#include "Alerts/AlertText.h"

//The texts the views share for the live state
namespace WireBar
{
  using Alerts::FormatNumber;

  //"10.5 A", or "—" when zero, as for an unknown limit
  std::wstring FormatQuantity(float value, std::wstring_view unit);

  //"Read from WireView Pro II (fw 5) on COM8. Change them in the official app.", or why there are none
  std::wstring FormatLimitsSource(const LiveState& state);

  //"Beep, hard power off": what the device does itself for any fault
  std::wstring FormatDeviceActions(const Device::DeviceLimits& limits);

  //"Wire over current, over power" for a mask of DeviceFaults, "None" for none
  std::wstring FormatFaults(uint16_t faults);
}
