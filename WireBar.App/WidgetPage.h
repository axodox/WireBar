#pragma once
#include "WidgetPage.g.h"
#include "LiveBinding.h"
#include "WidgetModel.h"

namespace winrt::WireBar::implementation
{
  //The Game Bar widget: the full view while Game Bar is open, the compact strip when pinned over a game. Navigated to
  //with the XboxGameBarWidget.
  struct WidgetPage : WidgetPageT<WidgetPage>
  {
    WidgetPage() = default;

    void OnNavigatedTo(Windows::UI::Xaml::Navigation::NavigationEventArgs const& e);
    void OnNavigatedFrom(Windows::UI::Xaml::Navigation::NavigationEventArgs const& e);

    void OnCloseNowClicked(Windows::Foundation::IInspectable const& sender, Windows::UI::Xaml::RoutedEventArgs const& e);
    void OnMuteClicked(Windows::Foundation::IInspectable const& sender, Windows::UI::Xaml::RoutedEventArgs const& e);
    void OnDismissClicked(Windows::Foundation::IInspectable const& sender, Windows::UI::Xaml::RoutedEventArgs const& e);
    void OnShowTermsClicked(Windows::Foundation::IInspectable const& sender, Windows::UI::Xaml::RoutedEventArgs const& e);

  private:
    inline static const Axodox::Infrastructure::logger _logger{ "WidgetPage" };

    struct MetricView
    {
      Windows::UI::Xaml::Controls::TextBlock Label{ nullptr };
      Windows::UI::Xaml::Documents::Run Value{ nullptr };
      Windows::UI::Xaml::Documents::Run Unit{ nullptr };
      Windows::UI::Xaml::Controls::Border Bar{ nullptr };
      Windows::UI::Xaml::Media::ScaleTransform Scale{ nullptr };
      Windows::UI::Xaml::Controls::TextBlock Limit{ nullptr };
      Windows::UI::Xaml::Documents::Run CompactValue{ nullptr };
      Windows::UI::Xaml::Documents::Run CompactUnit{ nullptr };
    };

    struct BannerView
    {
      Windows::UI::Xaml::Controls::Border Panel{ nullptr };
      Windows::UI::Xaml::Controls::Grid Content{ nullptr };
      Windows::UI::Xaml::Shapes::Path Icon{ nullptr };
      Windows::UI::Xaml::Controls::TextBlock Title{ nullptr };
      Windows::UI::Xaml::Controls::TextBlock Lines{ nullptr };
      bool IsTranslucent = false;
      std::optional<::WireBar::BannerIcon> ShownIcon; //a geometry is parsed only when it changes
    };

    Microsoft::Gaming::XboxGameBar::XboxGameBarWidget _widget{ nullptr };
    std::unique_ptr<::WireBar::LiveBinding> _liveBinding;
    std::array<MetricView, 3> _metricViews;
    std::array<BannerView, 2> _bannerViews;
    bool _isPinnedShown = true;
    std::optional<Windows::Foundation::Size> _requestedSize;
    std::optional<uint8_t> _stripOpacity;

    Microsoft::Gaming::XboxGameBar::XboxGameBarWidget::SettingsClicked_revoker _settingsClickedRevoker;
    Microsoft::Gaming::XboxGameBar::XboxGameBarWidget::VisibleChanged_revoker _visibleChangedRevoker;
    Microsoft::Gaming::XboxGameBar::XboxGameBarWidget::GameBarDisplayModeChanged_revoker _displayModeChangedRevoker;
    Microsoft::Gaming::XboxGameBar::XboxGameBarWidget::RequestedOpacityChanged_revoker _requestedOpacityChangedRevoker;
    Microsoft::Gaming::XboxGameBar::XboxGameBarWidget::ClickThroughEnabledChanged_revoker _clickThroughEnabledChangedRevoker;
    Microsoft::Gaming::XboxGameBar::XboxGameBarWidget::WindowStateChanged_revoker _windowStateChangedRevoker;

    void FindViews();
    void SubscribeToWidget();

    void UpdateLayout();
    void Refresh(::WireBar::LiveState const& state);
    void ApplyMetric(MetricView const& view, ::WireBar::MetricModel const& model, bool hasMetrics);
    void ApplyButtons(::WireBar::WidgetModel const& model);
    void FitWindow();
    fire_and_forget ResizeAsync(Windows::Foundation::Size size);
    void SendAlertCommand(::WireBar::Alerts::AlertCommand command);
    void ApplyBanner(BannerView& view, std::optional<::WireBar::BannerModel> const& model);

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
