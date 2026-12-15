#pragma once
#include "SettingsPage.g.h"
#include "LiveBinding.h"

namespace winrt::WireBar::implementation
{
  //Spike: shown both as Game Bar's settings widget and as a regular window
  struct SettingsPage : SettingsPageT<SettingsPage>
  {
    SettingsPage() = default;

    void OnNavigatedTo(Windows::UI::Xaml::Navigation::NavigationEventArgs const& e);
    void OnNavigatedFrom(Windows::UI::Xaml::Navigation::NavigationEventArgs const& e);

  private:
    inline static const Axodox::Infrastructure::logger _logger{ "SettingsPage" };

    Microsoft::Gaming::XboxGameBar::XboxGameBarWidget _widget{ nullptr };
    std::unique_ptr<::WireBar::LiveBinding> _liveBinding;

    void Refresh(bool isConnected, std::optional<::WireBar::Ipc::ReadingMessage> const& reading);
  };
}

namespace winrt::WireBar::factory_implementation
{
  struct SettingsPage : SettingsPageT<SettingsPage, implementation::SettingsPage>
  {
  };
}
