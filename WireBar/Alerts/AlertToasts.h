#pragma once
#include "Alerts/AlertData.h"

namespace WireBar::Alerts
{
  //The toasts: one for the warning or alarm, kept up to date and cleared once readings are normal, and one while the
  //WireView is disconnected. They reach the user when the pinned overlay is not showing, e.g. until Game Bar is
  //first opened after a restart.
  //
  //Clicks on them reach the ToastActivator, with the arguments ParseArguments reads.
  class AlertToasts
  {
  public:
    enum class Command : uint8_t
    {
      None,
      OpenDashboard,
      CloseNow,
      Mute,
      DismissWarning
    };

    //What a click on a toast or one of its buttons asks for
    static Command ParseArguments(std::wstring_view arguments);

    //Shows, updates or clears the alert's toast; isEnabled is the ShowToasts setting
    void Update(const AlertState& state, bool isEnabled);

    void ShowProtectionOff();
    void HideProtectionOff();

  private:
    inline static const Axodox::Infrastructure::logger _logger{ "AlertToasts" };

    //What needs a new toast when it changes; anything else is updated in place
    struct AlertShape
    {
      AlertLevel Level = AlertLevel::Normal;
      bool HasProgress = false;
      bool CanCloseNow = false;
      bool CanMute = false;
      bool CanDismiss = false;

      bool operator==(const AlertShape&) const = default;
    };

    winrt::Windows::UI::Notifications::ToastNotifier _notifier{ nullptr };
    AlertShape _shape;
    uint32_t _sequence = 0;
    bool _isProtectionOffShown = false;
    bool _hasNotifierFailed = false;

    //Made when first needed, and tried again until it works: at sign-in the tray may start before the notification
    //platform is up
    bool EnsureNotifier();
    void ShowAlert(const AlertState& state, const AlertShape& shape);
    void UpdateAlert(const AlertState& state);
    void Remove(std::wstring_view tag);
    bool Show(const std::wstring& xml, std::wstring_view tag, const winrt::Windows::UI::Notifications::NotificationData& data = nullptr);
  };
}
