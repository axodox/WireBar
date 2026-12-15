#pragma once
#include "WidgetPage.g.h"
#include "LiveBinding.h"

namespace winrt::WireBar::implementation
{
  struct WidgetPage : WidgetPageT<WidgetPage>
  {
    WidgetPage() = default;

    void OnNavigatedTo(Windows::UI::Xaml::Navigation::NavigationEventArgs const& e);
    void OnNavigatedFrom(Windows::UI::Xaml::Navigation::NavigationEventArgs const& e);

  private:
    inline static const Axodox::Infrastructure::logger _logger{ "WidgetPage" };

    Microsoft::Gaming::XboxGameBar::XboxGameBarWidget _widget{ nullptr };
    std::unique_ptr<::WireBar::LiveBinding> _liveBinding;

    Microsoft::Gaming::XboxGameBar::XboxGameBarWidget::SettingsClicked_revoker _settingsClickedRevoker;
    Microsoft::Gaming::XboxGameBar::XboxGameBarWidget::VisibleChanged_revoker _visibleChangedRevoker;
    Microsoft::Gaming::XboxGameBar::XboxGameBarWidget::GameBarDisplayModeChanged_revoker _displayModeChangedRevoker;
    Microsoft::Gaming::XboxGameBar::XboxGameBarWidget::RequestedOpacityChanged_revoker _requestedOpacityChangedRevoker;
    Microsoft::Gaming::XboxGameBar::XboxGameBarWidget::ClickThroughEnabledChanged_revoker _clickThroughEnabledChangedRevoker;
    Microsoft::Gaming::XboxGameBar::XboxGameBarWidget::WindowStateChanged_revoker _windowStateChangedRevoker;

    void Refresh(bool isConnected, std::optional<::WireBar::Ipc::ReadingMessage> const& reading);
    void LogWidgetState(std::string_view reason) const;
    fire_and_forget OnSettingsClicked(Microsoft::Gaming::XboxGameBar::XboxGameBarWidget sender, Windows::Foundation::IInspectable args);
  };
}

namespace winrt::WireBar::factory_implementation
{
  struct WidgetPage : WidgetPageT<WidgetPage, implementation::WidgetPage>
  {
  };
}
