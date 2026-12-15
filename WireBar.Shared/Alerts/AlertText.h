#pragma once
#include "AlertData.h"

//The words for an alert, the same in the widget's banner and in the toasts
namespace WireBar::Alerts
{
  //"10.5", "55": a decimal only where it says something
  std::wstring FormatNumber(float value);

  //"638 W", "11.2 A": the cause's value in its unit
  std::wstring FormatCauseValue(AlertCause cause, float value);

  struct AlertText
  {
    std::wstring Title;      //"Power high", "Wire 5 over limit · 11.2 A"
    std::wstring Detail;     //warning: "638 W for 3 s, warning at 630 W"
    std::wstring AppStatus;  //alarm: "Closing Cyberpunk2077.exe in 3 s", "Asked … to close", "No app found to close"
    std::wstring NextSteps;  //alarm: "Kill at 8 s · PC shutdown at 10 s"
    std::wstring Simulation; //"Simulation: nothing is closed or shut down"

    //The non-empty lines under the title, in order
    std::vector<std::wstring> Lines() const;
  };

  AlertText MakeAlertText(const AlertState& alert);
}
