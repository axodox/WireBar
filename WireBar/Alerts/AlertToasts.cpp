#include "pch.h"
#include "AlertToasts.h"
#include "Alerts/AlertText.h"

using namespace Axodox::Infrastructure;
using namespace std;
using namespace winrt;
using namespace winrt::Windows::Data::Xml::Dom;
using namespace winrt::Windows::UI::Notifications;

namespace
{
  using namespace WireBar::Alerts;

  constexpr wstring_view _group = L"WireBar";
  constexpr wstring_view _alertTag = L"alert";
  constexpr wstring_view _deviceTag = L"device";

  //The Tray app's, named outright: started by the widget, this process would otherwise toast as the widget
  wstring GetApplicationId()
  {
    array<wchar_t, PACKAGE_FAMILY_NAME_MAX_LENGTH + 1> buffer{};
    auto length = UINT32(buffer.size());
    return GetCurrentPackageFamilyName(&length, buffer.data()) == ERROR_SUCCESS ? std::format(L"{}!Tray", buffer.data()) : wstring();
  }

  //The countdown to the alarm's next step: how far along, and the seconds left
  struct Countdown
  {
    float Value = 1.f;
    wstring Remaining;
  };

  Countdown GetCountdown(const AlertState& alert)
  {
    auto hasTarget = !alert.TargetName.empty() && !alert.IsKilled && !alert.IsTargetGone;

    auto next = numeric_limits<float>::quiet_NaN();
    if (!isnan(alert.CloseAt) && hasTarget) next = alert.IsCloseRequested ? alert.KillAt : alert.CloseAt;
    else if (!isnan(alert.ShutdownAt) && !alert.IsShutdownStarted) next = alert.ShutdownAt;

    if (isnan(next) || next <= 0.f) return {};
    return { clamp(alert.Duration / next, 0.f, 1.f), std::format(L"{:.0f} s", max(ceil(next - alert.Duration), 0.f)) };
  }

  bool HasCountdown(const AlertState& alert)
  {
    return alert.Level == AlertLevel::Alarm && (!isnan(alert.CloseAt) || !isnan(alert.ShutdownAt));
  }

  //The bound values of the alert's toast: its texts and the countdown
  NotificationData MakeData(const AlertState& alert, uint32_t sequence)
  {
    auto text = MakeAlertText(alert);

    wstring detail;
    if (alert.Level == AlertLevel::Warning)
    {
      detail = text.Detail;
    }
    else
    {
      if (alert.Threshold > 0.f) detail = std::format(L"Limit {} {}.", FormatNumber(alert.Threshold), to_hstring(GetCauseUnit(alert.Cause)).c_str());

      //Without a countdown the steps go in the text
      if (!HasCountdown(alert))
      {
        for (auto line : { &text.AppStatus, &text.NextSteps })
        {
          if (line->empty()) continue;
          if (!detail.empty()) detail += L" ";
          detail += *line;
        }
      }
    }

    auto countdown = GetCountdown(alert);

    NotificationData result;
    auto values = result.Values();
    values.Insert(L"title", text.Title);
    values.Insert(L"detail", detail);
    values.Insert(L"simulation", text.Simulation);
    values.Insert(L"progressTitle", text.AppStatus);
    values.Insert(L"progressValue", std::format(L"{:.3f}", countdown.Value));
    values.Insert(L"progressValueString", countdown.Remaining);
    values.Insert(L"progressStatus", text.NextSteps);
    result.SequenceNumber(sequence);
    return result;
  }
}

namespace WireBar::Alerts
{
  AlertToasts::Command AlertToasts::ParseArguments(wstring_view arguments)
  {
    //"settings": toasts shown by a version without the dashboard
    if (arguments == L"dashboard" || arguments == L"settings") return Command::OpenDashboard;
    if (arguments == L"close-now") return Command::CloseNow;
    if (arguments == L"mute") return Command::Mute;
    if (arguments == L"dismiss-warning") return Command::DismissWarning;
    return Command::None;
  }

  bool AlertToasts::EnsureNotifier()
  {
    if (_notifier) return true;

    try
    {
      auto applicationId = GetApplicationId();
      _notifier = applicationId.empty() ? ToastNotificationManager::CreateToastNotifier() : ToastNotificationManager::CreateToastNotifier(applicationId);
      if (_hasNotifierFailed) _logger.log(log_severity::information, "Toasts are available now.");
      return true;
    }
    catch (...)
    {
      //Logged once, as it is tried at every read during an alert
      if (!_hasNotifierFailed) _logger.log(log_severity::warning, "No toasts for now: {}", to_string(to_message()));
      _hasNotifierFailed = true;
      return false;
    }
  }

  void AlertToasts::Update(const AlertState& state, bool isEnabled)
  {
    if (!isEnabled || state.Level == AlertLevel::Normal)
    {
      if (_shape.Level != AlertLevel::Normal) Remove(_alertTag);
      _shape = {};
      return;
    }

    if (!EnsureNotifier()) return;

    AlertShape shape{
      .Level = state.Level,
      .HasProgress = HasCountdown(state),
      .CanCloseNow = state.Level == AlertLevel::Alarm && !state.TargetName.empty() && !state.IsCloseRequested && !isnan(state.CloseAt),
      .CanMute = state.Level == AlertLevel::Alarm && state.IsSoundOn && !state.IsMuted,
      .CanDismiss = state.Level == AlertLevel::Warning && state.CanDismiss
    };

    if (shape != _shape)
    {
      ShowAlert(state, shape);
    }
    else
    {
      UpdateAlert(state);
    }
  }

  void AlertToasts::ShowProtectionOff()
  {
    if (_isProtectionOffShown || !EnsureNotifier()) return;

    wstring xml = LR"(<toast scenario="urgent" launch="dashboard">
  <visual>
    <binding template="ToastGeneric">
      <text>Protection off</text>
      <text>The WireView is not connected. WireBar can't watch the 12V-2x6 cable until it is back.</text>
    </binding>
  </visual>
  <actions>
    <action content="OK" activationType="system" arguments="dismiss" />
  </actions>
</toast>)";

    _isProtectionOffShown = Show(xml, _deviceTag);
  }

  void AlertToasts::HideProtectionOff()
  {
    if (!_isProtectionOffShown) return;

    Remove(_deviceTag);
    _isProtectionOffShown = false;
  }

  void AlertToasts::ShowAlert(const AlertState& state, const AlertShape& shape)
  {
    auto isAlarm = shape.Level == AlertLevel::Alarm;

    wstring actions;
    auto addAction = [&](wstring_view content, wstring_view command) {
      actions += std::format(LR"(    <action content="{}" arguments="{}" />
)", content, command);
    };
    if (shape.CanCloseNow) addAction(L"Close now", L"close-now");
    if (shape.CanMute) addAction(L"Mute sound", L"mute");
    if (shape.CanDismiss) addAction(L"Dismiss", L"dismiss-warning");

    //An alarm toast stays on screen, which needs a button
    if (isAlarm && actions.empty()) actions = LR"(    <action content="OK" activationType="system" arguments="dismiss" />
)";

    auto progress = shape.HasProgress ? LR"(      <progress title="{progressTitle}" value="{progressValue}" valueStringOverride="{progressValueString}" status="{progressStatus}" />
)" : L"";

    //The alarm has its own siren; a warning chimes once
    auto audio = isAlarm ? LR"(<audio silent="true" />)" : LR"(<audio src="ms-winsoundevent:Notification.Default" />)";

    auto xml = std::format(LR"(<toast scenario="{}" launch="dashboard">
  <visual>
    <binding template="ToastGeneric">
      <text>{{title}}</text>
      <text>{{detail}}</text>
      <text>{{simulation}}</text>
{}    </binding>
  </visual>
  <actions>
{}  </actions>
  {}
</toast>)", isAlarm ? L"alarm" : L"urgent", progress, actions, audio);

    if (Show(xml, _alertTag, MakeData(state, ++_sequence)))
    {
      _shape = shape;
      _logger.log(log_severity::information, "Showing the {} toast.", isAlarm ? "alarm" : "warning");
    }
  }

  void AlertToasts::UpdateAlert(const AlertState& state)
  {
    try
    {
      _notifier.Update(MakeData(state, ++_sequence), _alertTag, _group);
    }
    catch (...)
    {
      _logger.log(log_severity::warning, "Updating the toast failed: {}", to_string(to_message()));
    }
  }

  void AlertToasts::Remove(wstring_view tag)
  {
    try
    {
      auto applicationId = GetApplicationId();
      if (applicationId.empty()) ToastNotificationManager::History().Remove(tag, _group);
      else ToastNotificationManager::History().Remove(tag, _group, applicationId);
    }
    catch (...)
    {
      _logger.log(log_severity::warning, "Removing the toast failed: {}", to_string(to_message()));
    }
  }

  bool AlertToasts::Show(const wstring& xml, wstring_view tag, const NotificationData& data)
  {
    try
    {
      XmlDocument document;
      document.LoadXml(xml);

      ToastNotification toast{ document };
      toast.Tag(tag);
      toast.Group(_group);
      if (data) toast.Data(data);

      _notifier.Show(toast);
      return true;
    }
    catch (...)
    {
      _logger.log(log_severity::warning, "Showing a toast failed: {}", to_string(to_message()));
      return false;
    }
  }
}
