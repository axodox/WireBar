#include "pch.h"
#include "AlertData.h"

using namespace std;

namespace WireBar::Alerts
{
  string_view GetCauseUnit(AlertCause cause)
  {
    switch (cause)
    {
    case AlertCause::Power:
      return "W";
    case AlertCause::TotalCurrent:
    case AlertCause::WireCurrent:
      return "A";
    case AlertCause::Temperature:
    case AlertCause::ChipTemperature:
      return "°C";
    case AlertCause::CurrentImbalance:
      return "%";
    default:
      return "";
    }
  }
}
