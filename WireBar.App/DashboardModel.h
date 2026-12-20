#pragma once
#include "LiveLink.h"

//What the dashboard shows for the live state: every reading of the WireView, coloured by how close it is to its
//warning and limit, and a summary of the warnings, the actions and the device's limits
namespace WireBar
{
  using Alerts::AlertLevel;

  //A value with its bar: the bar runs to the limit, with a tick at the warning
  struct GaugeModel
  {
    std::wstring Value;       //"7.6 A", or "—"
    float Ratio = 0.f;        //of the limit, 0..1; zero without a limit
    float WarningRatio = 0.f; //where the warning's tick is, 0..1; zero for none
    AlertLevel Level = AlertLevel::Normal;
  };

  //A big value, as the totals are shown
  struct TotalModel
  {
    std::wstring Value;   //"574"
    std::wstring Unit;    //"W"
    std::wstring Limit;   //"limit 660 W", or empty without a limit
    GaugeModel Gauge;
  };

  struct WireModel
  {
    std::wstring Voltage; //"12.08 V"
    GaugeModel Current;
  };

  struct TemperatureModel
  {
    std::wstring Name; //"In · onboard", "Probe 1"
    bool IsFitted = true;
    GaugeModel Gauge;
  };

  //One of the actions when a limit is exceeded, ticked or crossed
  struct ActionModel
  {
    std::wstring Name;   //"Close the GPU-heavy app"
    std::wstring Detail; //"after 4 s", empty when off
    bool IsOn = false;
  };

  struct DashboardModel
  {
    //"Protected · WireView Pro II · fw 5 · COM8", "Protection off · WireView not connected", or the alert's title
    std::wstring Status;
    AlertLevel StatusLevel = AlertLevel::Normal;
    bool IsProtected = false;
    std::wstring Device; //"Cable 600 W (sense pins) · Faults: none"

    std::wstring WireLimit; //"of 10.5 A"
    std::array<WireModel, Device::PinCount> Wires;
    std::wstring Spread;            //"Spread 2.9 A": the highest wire current less the lowest
    std::wstring ImbalanceLimit;    //"limit 40 % above 6 A"
    AlertLevel ImbalanceLevel = AlertLevel::Normal; //as the device reports it

    TotalModel Power;
    TotalModel Current;

    std::wstring TemperatureLimit; //"of 80 °C"
    std::array<TemperatureModel, Device::TemperatureSensorCount> Temperatures;
    std::wstring Fan;          //"35 %"
    std::wstring Supply;       //"3.30 V"
    std::wstring LoggedFaults; //"None"

    //For the power graph, in W; zero when not known
    std::optional<float> PowerReading;
    float PowerWarning = 0.f;
    float PowerLimit = 0.f;

    //The summary under the readout
    std::array<std::wstring, 4> Warnings; //power, total current, wire current, temperature
    std::array<ActionModel, 4> Actions;   //alarm, close, kill, shut down
    std::array<std::wstring, 4> Limits;   //power, total current, wire current, temperature
  };

  DashboardModel BuildDashboardModel(const LiveState& state);
}
