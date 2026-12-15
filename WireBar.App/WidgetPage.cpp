#include "pch.h"
#include "WidgetPage.h"
#if __has_include("WidgetPage.g.cpp")
#include "WidgetPage.g.cpp"
#endif
#include "LiveText.h"
#include "Snapshot.h"

using namespace Axodox::Infrastructure;
using namespace std;
using namespace winrt;
using namespace winrt::Microsoft::Gaming::XboxGameBar;
using namespace winrt::Windows::Foundation;
using namespace winrt::Windows::UI::Xaml::Navigation;
using namespace ::WireBar::Ipc;

namespace winrt::WireBar::implementation
{
  void WidgetPage::OnNavigatedTo(NavigationEventArgs const& e)
  {
    _widget = e.Parameter().try_as<XboxGameBarWidget>();
    if (_widget)
    {
      _settingsClickedRevoker = _widget.SettingsClicked(auto_revoke, { get_weak(), &WidgetPage::OnSettingsClicked });
      _visibleChangedRevoker = _widget.VisibleChanged(auto_revoke, [weak = get_weak()](auto&&, auto&&) {
        if (auto self = weak.get()) self->LogWidgetState("visibility changed");
      });
      _displayModeChangedRevoker = _widget.GameBarDisplayModeChanged(auto_revoke, [weak = get_weak()](auto&&, auto&&) {
        if (auto self = weak.get()) self->LogWidgetState("display mode changed");
      });
      _requestedOpacityChangedRevoker = _widget.RequestedOpacityChanged(auto_revoke, [weak = get_weak()](auto&&, auto&&) {
        if (auto self = weak.get()) self->LogWidgetState("requested opacity changed");
      });
      _clickThroughEnabledChangedRevoker = _widget.ClickThroughEnabledChanged(auto_revoke, [weak = get_weak()](auto&&, auto&&) {
        if (auto self = weak.get()) self->LogWidgetState("click-through changed");
      });
      _windowStateChangedRevoker = _widget.WindowStateChanged(auto_revoke, [weak = get_weak()](auto&&, auto&&) {
        if (auto self = weak.get()) self->LogWidgetState("window state changed");
      });

      HostText().Text(L"Hosted in Game Bar");
      LogWidgetState("navigated to");
    }
    else
    {
      HostText().Text(L"Hosted in a window");
    }

    _liveBinding = make_unique<::WireBar::LiveBinding>(
      Dispatcher(),
      [weak = get_weak()](::WireBar::LiveState const& state) {
        if (auto self = weak.get()) self->Refresh(state);
      },
      [weak = get_weak()] {
        if (auto self = weak.get()) ::WireBar::SaveSnapshotAsync(self->Root(), L"Snapshot-Widget");
      });
  }

  void WidgetPage::OnNavigatedFrom(NavigationEventArgs const& /*e*/)
  {
    _liveBinding.reset();
  }

  void WidgetPage::Refresh(::WireBar::LiveState const& state)
  {
    PowerText().Text(::WireBar::FormatPower(state));
    StatusText().Text(::WireBar::FormatReadingSummary(state));
  }

  void WidgetPage::LogWidgetState(string_view reason) const
  {
    _logger.log(log_severity::information,
      "Widget {}: visible {}, pinned {}, display mode {}, window state {}, requested opacity {}, click-through {}.",
      reason,
      _widget.Visible(),
      _widget.Pinned(),
      int(_widget.GameBarDisplayMode()),
      int(_widget.WindowState()),
      _widget.RequestedOpacity(),
      _widget.ClickThroughEnabled());
  }

  fire_and_forget WidgetPage::OnSettingsClicked(XboxGameBarWidget sender, IInspectable /*args*/)
  {
    _logger.log(log_severity::information, "Settings clicked.");
    co_await sender.ActivateSettingsAsync();
  }
}
