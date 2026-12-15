#pragma once
#include "LiveLink.h"

//The texts the views show for the live state
namespace WireBar
{
  //"575 W", or "—" while there is no reading
  std::wstring FormatPower(const LiveState& state);

  //"8.3 A · pin 5 · 61.4 °C · In", or what is missing
  std::wstring FormatReadingSummary(const LiveState& state);

  //"WireView Pro II (firmware 5) on COM8 · limits 660 W · 55 A · 10.5 A per wire · 80 °C"
  std::wstring FormatDeviceSummary(const LiveState& state);
}
