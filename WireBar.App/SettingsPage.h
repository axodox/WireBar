#pragma once
#include "SettingsPage.g.h"
#include "LiveBinding.h"
#include "Gpu/GpuList.h"

namespace winrt::WireBar::implementation
{
  //The settings, shown both as Game Bar's settings widget and as a regular window. Changes go to the tray app, which
  //saves them and sends them back to every page.
  struct SettingsPage : SettingsPageT<SettingsPage>
  {
    SettingsPage() = default;

    void OnNavigatedTo(Windows::UI::Xaml::Navigation::NavigationEventArgs const& e);
    void OnNavigatedFrom(Windows::UI::Xaml::Navigation::NavigationEventArgs const& e);

    void OnRereadClicked(Windows::Foundation::IInspectable const& sender, Windows::UI::Xaml::RoutedEventArgs const& e);
    void OnOverlayModeClicked(Windows::Foundation::IInspectable const& sender, Windows::UI::Xaml::RoutedEventArgs const& e);
    void OnSettingClicked(Windows::Foundation::IInspectable const& sender, Windows::UI::Xaml::RoutedEventArgs const& e);
    void OnNumberChanged(Microsoft::UI::Xaml::Controls::NumberBox const& sender, Microsoft::UI::Xaml::Controls::NumberBoxValueChangedEventArgs const& e);
    void OnOpacityChanged(Windows::Foundation::IInspectable const& sender, Windows::UI::Xaml::Controls::Primitives::RangeBaseValueChangedEventArgs const& e);
    void OnSelectionChanged(Windows::Foundation::IInspectable const& sender, Windows::UI::Xaml::Controls::SelectionChangedEventArgs const& e);
    void OnTimelineSizeChanged(Windows::Foundation::IInspectable const& sender, Windows::UI::Xaml::SizeChangedEventArgs const& e);

  private:
    inline static const Axodox::Infrastructure::logger _logger{ "SettingsPage" };

    //Changes are sent once the user pauses, so dragging the slider does not save at every step
    static constexpr std::chrono::milliseconds _saveDelay{ 300 };

    struct TimelineMark
    {
      Windows::UI::Xaml::Controls::Border Tick{ nullptr };
      Windows::UI::Xaml::Controls::TextBlock Label{ nullptr };
    };

    Microsoft::Gaming::XboxGameBar::XboxGameBarWidget _widget{ nullptr };
    std::unique_ptr<::WireBar::LiveBinding> _liveBinding;
    Windows::UI::Xaml::DispatcherTimer _saveTimer;
    std::vector<::WireBar::Gpu::GpuInfo> _gpus;
    std::array<TimelineMark, 4> _timelineMarks;

    ::WireBar::LiveState _state;
    uint32_t _appliedRevision = 0;
    std::wstring _shownLimits;
    bool _isApplying = false;

    void Refresh(::WireBar::LiveState const& state);
    void ShowLimits();
    void ShowSettings(::WireBar::Settings::UserSettings const& settings);
    ::WireBar::Settings::UserSettings ReadSettings();

    void OnChanged();
    void Save();

    void ShowGpus();
    void CreateTimeline();
    void UpdateDependents(::WireBar::Settings::UserSettings const& settings);
    void UpdateTimeline(::WireBar::Settings::UserSettings const& settings);
    void ShowPreviews();
  };
}

namespace winrt::WireBar::factory_implementation
{
  struct SettingsPage : SettingsPageT<SettingsPage, implementation::SettingsPage>
  {
  };
}
