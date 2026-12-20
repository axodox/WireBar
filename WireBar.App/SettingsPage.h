#pragma once
#include "SettingsPage.g.h"
#include "TermsDialog.h"
#include "IntroDialog.h"
#include "ShutdownDialog.h"
#include "LiveBinding.h"
#include "Gpu/GpuList.h"

namespace winrt::WireBar::implementation
{
  //What the window shows; Game Bar's settings widget shows only the settings
  enum class WindowView : uint8_t
  {
    Dashboard,
    Settings
  };

  //The settings, shown both as Game Bar's settings widget and as a regular window, where the dashboard is beside them.
  //Changes go to the tray app, which saves them and sends them back to every page.
  struct SettingsPage : SettingsPageT<SettingsPage>
  {
    SettingsPage() = default;

    //"dashboard" or "settings", as the tray app opens the window; anything else is the dashboard
    static WindowView ParseView(std::wstring_view argument);

    //As the tray app opens the window: "dashboard", "settings", or "terms", over the dashboard
    void Open(std::wstring_view argument);

    void ShowView(WindowView view);

    void OnNavigatedTo(Windows::UI::Xaml::Navigation::NavigationEventArgs const& e);
    void OnNavigatedFrom(Windows::UI::Xaml::Navigation::NavigationEventArgs const& e);

    void OnRereadClicked(Windows::Foundation::IInspectable const& sender, Windows::UI::Xaml::RoutedEventArgs const& e);
    void OnOverlayModeClicked(Windows::Foundation::IInspectable const& sender, Windows::UI::Xaml::RoutedEventArgs const& e);
    void OnSettingClicked(Windows::Foundation::IInspectable const& sender, Windows::UI::Xaml::RoutedEventArgs const& e);
    void OnNumberChanged(Microsoft::UI::Xaml::Controls::NumberBox const& sender, Microsoft::UI::Xaml::Controls::NumberBoxValueChangedEventArgs const& e);
    void OnOpacityChanged(Windows::Foundation::IInspectable const& sender, Windows::UI::Xaml::Controls::Primitives::RangeBaseValueChangedEventArgs const& e);
    void OnSelectionChanged(Windows::Foundation::IInspectable const& sender, Windows::UI::Xaml::Controls::SelectionChangedEventArgs const& e);
    void OnTimelineSizeChanged(Windows::Foundation::IInspectable const& sender, Windows::UI::Xaml::SizeChangedEventArgs const& e);
    void OnViewClicked(Windows::Foundation::IInspectable const& sender, Windows::UI::Xaml::RoutedEventArgs const& e);
    void OnTermsClicked(Windows::Foundation::IInspectable const& sender, Windows::UI::Xaml::RoutedEventArgs const& e);
    void OnIntroClicked(Windows::Foundation::IInspectable const& sender, Windows::UI::Xaml::RoutedEventArgs const& e);
    fire_and_forget OnShutDownClicked(Windows::Foundation::IInspectable const& sender, Windows::UI::Xaml::RoutedEventArgs const& e);
    fire_and_forget OnReportIssueClicked(Windows::Foundation::IInspectable const& sender, Windows::UI::Xaml::RoutedEventArgs const& e);
    fire_and_forget OnOpenLogFolderClicked(Windows::UI::Xaml::Documents::Hyperlink const& sender, Windows::UI::Xaml::Documents::HyperlinkClickEventArgs const& e);

  private:
    inline static const Axodox::Infrastructure::logger _logger{ "SettingsPage" };

    //Changes are sent once the user pauses, so dragging the slider does not save at every step
    static constexpr std::chrono::milliseconds _saveDelay{ 300 };

    //How long after it opens the settings window's size is still changed by Windows
    static constexpr std::chrono::seconds _windowSettleTime{ 2 };

    //The settings' width in three columns, and at most in one, in a window narrower than that
    static constexpr double _wideWidth = 1096;
    static constexpr double _narrowMaxWidth = 560;

    struct TimelineMark
    {
      Windows::UI::Xaml::Controls::Border Tick{ nullptr };
      Windows::UI::Xaml::Controls::TextBlock Label{ nullptr };
    };

    Microsoft::Gaming::XboxGameBar::XboxGameBarWidget _widget{ nullptr };
    std::unique_ptr<::WireBar::LiveBinding> _liveBinding;
    Windows::ApplicationModel::Core::CoreApplicationViewTitleBar::LayoutMetricsChanged_revoker _titleBarChangedRevoker;
    Windows::UI::Xaml::Window::Activated_revoker _windowActivatedRevoker;
    Windows::UI::Xaml::FrameworkElement::SizeChanged_revoker _contentSizeChangedRevoker;
    Windows::UI::Xaml::FrameworkElement::SizeChanged_revoker _viewportSizeChangedRevoker;
    Windows::UI::Xaml::Window::SizeChanged_revoker _windowSizeChangedRevoker;
    bool _isWindow = false;
    WindowView _view = WindowView::Settings;
    std::optional<WindowView> _shownView;
    bool _isTermsRequired = false; //not accepted yet: the terms' dialog stays up
    WireBar::TermsDialog _termsDialog{ nullptr };
    bool _isTermsShown = false;
    bool _isTermsReadOnly = false;
    bool _isQuitting = false; //Quit WireBar pressed, until the tray app is gone
    WireBar::IntroDialog _introDialog{ nullptr };
    bool _isIntroShown = false;
    WireBar::ShutdownDialog _shutdownDialog{ nullptr };
    bool _isShutdownShown = false;
    bool _isFitting = false;
    bool _isSingleColumn = false;
    std::chrono::steady_clock::time_point _settledAt;
    std::optional<Windows::Foundation::Size> _fittedSize;
    Windows::UI::Xaml::DispatcherTimer _saveTimer;
    std::vector<::WireBar::Gpu::GpuInfo> _gpus;
    std::array<TimelineMark, 4> _timelineMarks;

    ::WireBar::LiveState _state;
    uint32_t _appliedRevision = 0;
    std::wstring _shownLimits;
    bool _isApplying = false;

    void ShowAsWindow();
    void UpdateView();
    void UpdateTerms();
    fire_and_forget ShowTerms(bool isReadOnly);
    fire_and_forget ShowIntro();

    //Only one ContentDialog can be open at a time
    bool IsDialogShown() const;
    fire_and_forget CloseWindow();
    void ShowUnitFocus(Windows::UI::Xaml::UIElement const& element);
    void FitWindow();
    void ShowColumns(bool isSingleColumn);
    void UpdateScrollBar();
    void OnLayoutChanged();
    void Refresh(::WireBar::LiveState const& state);
    void ShowLimits();
    void ShowSettings(::WireBar::Settings::UserSettings const& settings);
    ::WireBar::Settings::UserSettings ReadSettings();

    void OnChanged();
    void Save();

    void ShowGpus();
    void ShowVersion();
    void CreateTimeline();
    void UpdateDependents(::WireBar::Settings::UserSettings const& settings);
    void UpdateTimeline(::WireBar::Settings::UserSettings const& settings);
  };
}

namespace winrt::WireBar::factory_implementation
{
  struct SettingsPage : SettingsPageT<SettingsPage, implementation::SettingsPage>
  {
  };
}
