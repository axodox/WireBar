#include "pch.h"
#include "SettingsPage.h"
#if __has_include("SettingsPage.g.cpp")
#include "SettingsPage.g.cpp"
#endif
#include "LiveText.h"
#include "Snapshot.h"

using namespace Axodox::Infrastructure;
using namespace std;
using namespace winrt;
using namespace winrt::Microsoft::Gaming::XboxGameBar;
using namespace winrt::Windows::UI::Xaml::Navigation;
using namespace ::WireBar::Ipc;

namespace winrt::WireBar::implementation
{
  void SettingsPage::OnNavigatedTo(NavigationEventArgs const& e)
  {
    _widget = e.Parameter().try_as<XboxGameBarWidget>();
    auto isInGameBar = bool(_widget);
    HostText().Text(isInGameBar ? L"Opened in Game Bar" : L"Opened as a window");
    _logger.log(log_severity::information, "Settings shown {}.", isInGameBar ? "in Game Bar" : "as a window");

    _liveBinding = make_unique<::WireBar::LiveBinding>(
      Dispatcher(),
      [weak = get_weak()](::WireBar::LiveState const& state) {
        if (auto self = weak.get()) self->Refresh(state);
      },
      [weak = get_weak(), isInGameBar] {
        if (auto self = weak.get()) ::WireBar::SaveSnapshotAsync(self->Root(), isInGameBar ? L"Snapshot-SettingsWidget" : L"Snapshot-SettingsWindow");
      });
  }

  void SettingsPage::OnNavigatedFrom(NavigationEventArgs const& /*e*/)
  {
    _liveBinding.reset();
  }

  void SettingsPage::Refresh(::WireBar::LiveState const& state)
  {
    PowerText().Text(::WireBar::FormatPower(state));
    StatusText().Text(::WireBar::FormatReadingSummary(state));
    DeviceText().Text(::WireBar::FormatDeviceSummary(state));
  }
}
