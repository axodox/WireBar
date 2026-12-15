#include "pch.h"
#include "AlertText.h"

using namespace std;

namespace
{
  using namespace WireBar::Alerts;

  wstring GetUnit(AlertCause cause)
  {
    return winrt::to_hstring(GetCauseUnit(cause)).c_str();
  }

  //"Power high · 638 W for 3 s, warning at 630 W"
  AlertText MakeWarningText(const AlertState& alert)
  {
    using enum AlertCause;

    AlertText result;
    switch (alert.Cause)
    {
    case Power:
      result.Title = L"Power high";
      break;
    case TotalCurrent:
      result.Title = L"Current high";
      break;
    case WireCurrent:
      result.Title = std::format(L"Wire {} current high", alert.Pin + 1);
      break;
    default:
      result.Title = L"Temperature high";
      break;
    }

    result.Detail = std::format(L"{} for {:.0f} s, warning at {} {}", FormatCauseValue(alert.Cause, alert.Value), floor(alert.Duration), FormatNumber(alert.Threshold), GetUnit(alert.Cause));
    return result;
  }

  //"Wire 5 over limit · 11.2 A", "Closing Cyberpunk2077.exe in 3 s", "Kill at 8 s · PC shutdown at 10 s"
  AlertText MakeAlarmText(const AlertState& alert)
  {
    using enum AlertCause;

    AlertText result;
    switch (alert.Cause)
    {
    case Power:
      result.Title = std::format(L"Power over limit · {}", FormatCauseValue(alert.Cause, alert.Value));
      break;
    case TotalCurrent:
      result.Title = std::format(L"Current over limit · {}", FormatCauseValue(alert.Cause, alert.Value));
      break;
    case WireCurrent:
      result.Title = std::format(L"Wire {} over limit · {}", alert.Pin + 1, FormatCauseValue(alert.Cause, alert.Value));
      break;
    case Temperature:
      result.Title = std::format(L"Temperature over limit · {}", FormatCauseValue(alert.Cause, alert.Value));
      break;
    case CurrentImbalance:
      result.Title = L"Wire currents unbalanced";
      break;
    default:
      result.Title = L"WireView overheating";
      break;
    }

    //What happened to the app
    wstring target = winrt::to_hstring(alert.TargetName).c_str();
    auto isClosing = !isnan(alert.CloseAt);
    if (isClosing)
    {
      if (target.empty()) result.AppStatus = L"No app found to close";
      else if (alert.IsKilled) result.AppStatus = std::format(L"Killed {}", target);
      else if (alert.IsTargetGone) result.AppStatus = std::format(L"{} closed", target);
      else if (alert.IsCloseRequested) result.AppStatus = std::format(L"Asked {} to close", target);
      else result.AppStatus = std::format(L"Closing {} in {:.0f} s", target, max(ceil(alert.CloseAt - alert.Duration), 0.f));
    }

    //What comes next
    if (isClosing && !target.empty() && !alert.IsKilled && !alert.IsTargetGone) result.NextSteps = std::format(L"Kill at {} s", FormatNumber(alert.KillAt));
    if (!isnan(alert.ShutdownAt))
    {
      if (!result.NextSteps.empty()) result.NextSteps += L" · ";
      result.NextSteps += alert.IsShutdownStarted ? L"Shutting the PC down" : std::format(L"PC shutdown at {} s", FormatNumber(alert.ShutdownAt));
    }

    if (alert.IsSimulated) result.Simulation = L"Simulation: nothing is closed or shut down";
    return result;
  }
}

namespace WireBar::Alerts
{
  wstring FormatNumber(float value)
  {
    return value == floor(value) ? std::format(L"{:.0f}", value) : std::format(L"{:.1f}", value);
  }

  wstring FormatCauseValue(AlertCause cause, float value)
  {
    return cause == AlertCause::Power ? std::format(L"{:.0f} {}", value, GetUnit(cause)) : std::format(L"{:.1f} {}", value, GetUnit(cause));
  }

  vector<wstring> AlertText::Lines() const
  {
    vector<wstring> result;
    for (auto line : { &Detail, &AppStatus, &NextSteps, &Simulation })
    {
      if (!line->empty()) result.push_back(*line);
    }
    return result;
  }

  AlertText MakeAlertText(const AlertState& alert)
  {
    switch (alert.Level)
    {
    case AlertLevel::Warning:
      return MakeWarningText(alert);
    case AlertLevel::Alarm:
      return MakeAlarmText(alert);
    default:
      return {};
    }
  }
}
