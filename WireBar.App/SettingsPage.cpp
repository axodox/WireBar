#include "pch.h"
#include "SettingsPage.h"
#if __has_include("SettingsPage.g.cpp")
#include "SettingsPage.g.cpp"
#endif
#include "DashboardView.h"
#include "TermsDialog.h"
#include "GridLayout.h"
#include "LiveText.h"

using namespace Axodox::Infrastructure;
using namespace std;
using namespace std::chrono;
using namespace winrt;
using namespace winrt::Microsoft::Gaming::XboxGameBar;
using namespace winrt::Windows::Foundation;
using namespace winrt::Windows::UI;
using namespace winrt::Windows::UI::Xaml;
using namespace winrt::Windows::UI::Xaml::Controls;
using namespace winrt::Windows::UI::Xaml::Controls::Primitives;
using namespace winrt::Windows::UI::Xaml::Media;
using namespace winrt::Windows::UI::Xaml::Navigation;
using namespace ::WireBar;
using namespace ::WireBar::Device;
using namespace ::WireBar::Settings;

namespace muxc = winrt::Microsoft::UI::Xaml::Controls;

namespace
{
  constexpr float Nan = numeric_limits<float>::quiet_NaN();

  void ShowNumber(const muxc::NumberBox& box, float value)
  {
    box.Value(value);
  }

  //Empty when following the default, which the placeholder shows
  void ShowOptionalNumber(const muxc::NumberBox& box, const std::optional<float>& value, float defaultValue)
  {
    box.Value(value.value_or(Nan));
    box.PlaceholderText(defaultValue > 0.f ? FormatNumber(defaultValue) : L"");
  }

  float ReadNumber(const muxc::NumberBox& box, float fallback)
  {
    auto value = float(box.Value());
    return isnan(value) ? fallback : value;
  }

  uint32_t ReadInterval(const muxc::NumberBox& box, uint32_t fallback)
  {
    auto value = box.Value();
    return isnan(value) ? fallback : uint32_t(lround(value));
  }

  std::optional<float> ReadOptionalNumber(const muxc::NumberBox& box)
  {
    auto value = float(box.Value());
    return isnan(value) ? nullopt : std::optional(value);
  }

  bool IsChecked(const ToggleButton& button)
  {
    auto value = button.IsChecked();
    return value && value.Value();
  }

  struct TimelineStep
  {
    const wchar_t* Name;
    Color Color;
  };

  constexpr Color MakeColor(uint32_t rgb)
  {
    return Color{ 0xFF, uint8_t(rgb >> 16), uint8_t(rgb >> 8), uint8_t(rgb) };
  }

  const array<TimelineStep, 4> TimelineSteps{ {
    { L"", MakeColor(0xA3A3A3) },
    { L"close", MakeColor(0xF5B041) },
    { L"kill", MakeColor(0xFF8A80) },
    { L"off", MakeColor(0xF2F2F2) }
  } };
}

namespace winrt::WireBar::implementation
{
  void SettingsPage::OnNavigatedTo(NavigationEventArgs const& e)
  {
    _widget = e.Parameter().try_as<XboxGameBarWidget>();
    auto isInGameBar = bool(_widget);
    _logger.log(log_severity::information, "Settings shown {}.", isInGameBar ? "in Game Bar" : "as a window");
    if (!isInGameBar)
    {
      ShowAsWindow();
      Open(unbox_value_or<hstring>(e.Parameter(), L""));

      //The window's first focus would otherwise land on the switch as if by keyboard, framing it; the scroll viewer
      //takes it instead, which also lets the keys scroll the page
      Scroller().IsTabStop(true);
      Scroller().UseSystemFocusVisuals(false);
      Loaded([weak = get_weak()](auto&&, auto&&) {
        if (auto self = weak.get()) self->Scroller().Focus(FocusState::Programmatic);
      });
    }

    _saveTimer.Interval(_saveDelay);
    _saveTimer.Tick([weak = get_weak()](auto&&, auto&&) {
      if (auto self = weak.get()) self->Save();
    });

    //Once the settings or the room for them change size: the scroll bar, and the window's size
    auto onLayoutChanged = [weak = get_weak()](auto&&, auto&&) {
      if (auto self = weak.get()) self->OnLayoutChanged();
    };
    _contentSizeChangedRevoker = Root().SizeChanged(auto_revoke, onLayoutChanged);
    _viewportSizeChangedRevoker = Scroller().SizeChanged(auto_revoke, onLayoutChanged);

    ShowUnitFocus(SettingsGrid());
    CreateTimeline();
    ShowGpus();
    ShowVersion();

    _liveBinding = make_unique<LiveBinding>(
      Dispatcher(),
      [weak = get_weak()](LiveState const& state) {
        if (auto self = weak.get()) self->Refresh(state);
      });
  }

  void SettingsPage::ShowAsWindow()
  {
    //The page reaches under the title bar and draws it, with the app's icon, which Windows does not show for apps
    auto coreTitleBar = Windows::ApplicationModel::Core::CoreApplication::GetCurrentView().TitleBar();
    coreTitleBar.ExtendViewIntoTitleBar(true);

    auto titleBar = Windows::UI::ViewManagement::ApplicationView::GetForCurrentView().TitleBar();
    titleBar.ButtonBackgroundColor(Colors::Transparent());
    titleBar.ButtonInactiveBackgroundColor(Colors::Transparent());
    titleBar.ButtonForegroundColor(Colors::White());
    titleBar.ButtonInactiveForegroundColor(Color{ 0xFF, 0x80, 0x80, 0x80 });
    titleBar.ButtonHoverBackgroundColor(Color{ 0x19, 0xFF, 0xFF, 0xFF });
    titleBar.ButtonPressedBackgroundColor(Color{ 0x33, 0xFF, 0xFF, 0xFF });

    TitleBar().Visibility(Visibility::Visible);

    //The icon is centered in the title bar, 8 above its bottom: the settings move up by that, so the gap under the
    //icon is as wide as the ones between the cards
    Root().Margin(ThicknessHelper::FromLengths(0, -8, 0, 0));
    Window::Current().SetTitleBar(TitleBarDragArea());

    //As tall as Windows' own, and clear of the window's buttons
    auto fit = [weak = get_weak()](auto const& bar) {
      auto self = weak.get();
      if (!self) return;

      if (bar.Height() > 0) self->TitleBar().Height(bar.Height());
      self->TitleBar().Padding(ThicknessHelper::FromLengths(bar.SystemOverlayLeftInset(), 0, bar.SystemOverlayRightInset(), 0));
      self->ViewSwitch().Margin(ThicknessHelper::FromLengths(-bar.SystemOverlayLeftInset(), 0, -bar.SystemOverlayRightInset(), 0));
    };
    fit(coreTitleBar);
    _titleBarChangedRevoker = coreTitleBar.LayoutMetricsChanged(auto_revoke, [fit](auto const& bar, auto&&) { fit(bar); });

    //Dimmed while the window is not active, as Windows' own titles are
    _windowActivatedRevoker = Window::Current().Activated(auto_revoke, [weak = get_weak()](auto&&, Windows::UI::Core::WindowActivatedEventArgs const& args) {
      if (auto self = weak.get()) self->TitleBarContent().Opacity(args.WindowActivationState() == Windows::UI::Core::CoreWindowActivationState::Deactivated ? 0.5 : 1.0);
    });

    //The window is as large as its content, which it follows as long as the user has not resized it. The size it
    //gets for a resize asked for is what it is fitted at, which may not be exactly the size asked for
    _isWindow = true;
    _settledAt = steady_clock::now() + _windowSettleTime;

    //Windows takes no larger minimum than 500x500; narrower than the settings, they are shown in one column
    Windows::UI::ViewManagement::ApplicationView::GetForCurrentView().SetPreferredMinSize(Size(500, 500));
    _windowSizeChangedRevoker = Window::Current().SizeChanged(auto_revoke, [weak = get_weak()](auto&&, Windows::UI::Core::WindowSizeChangedEventArgs const& args) {
      auto self = weak.get();
      if (!self || !self->_isFitting) return;

      auto bounds = Window::Current().Bounds();
      self->_isFitting = false;
      self->_fittedSize = Size(bounds.Width, bounds.Height);
      _logger.log(log_severity::information, "The settings window is {:.0f}x{:.0f} ({:.0f}x{:.0f} reported).", bounds.Width, bounds.Height, args.Size().Width, args.Size().Height);
    });
  }

  WindowView SettingsPage::ParseView(wstring_view argument)
  {
    return argument == L"settings" ? WindowView::Settings : WindowView::Dashboard;
  }

  void SettingsPage::Open(wstring_view argument)
  {
    ShowView(ParseView(argument));

    //Before they are accepted the terms are shown anyway; afterwards, they are read again
    if (argument == L"terms" && _appliedRevision > 0 && !_isTermsRequired) ShowTerms(true);
  }

  void SettingsPage::ShowView(WindowView view)
  {
    //Only the window has the dashboard
    if (!_isWindow && view == WindowView::Dashboard) return;

    _view = view;
    UpdateView();
  }

  void SettingsPage::UpdateView()
  {
    auto view = _view;
    if (view != _shownView)
    {
      _shownView = view;
      _logger.log(log_severity::information, "Showing the {}.", view == WindowView::Dashboard ? "dashboard" : "settings");
    }

    Dashboard().Visibility(view == WindowView::Dashboard ? Visibility::Visible : Visibility::Collapsed);
    SettingsHost().Visibility(view == WindowView::Settings ? Visibility::Visible : Visibility::Collapsed);

    UnlinkedBanner().Visibility(view != WindowView::Dashboard && !_state.IsLinked ? Visibility::Visible : Visibility::Collapsed);
    DashboardButton().IsChecked(view == WindowView::Dashboard);
    SettingsButton().IsChecked(view == WindowView::Settings);
    ViewSwitch().Visibility(_isTermsRequired ? Visibility::Collapsed : Visibility::Visible);
  }

  fire_and_forget SettingsPage::CloseWindow()
  {
    co_await Windows::UI::ViewManagement::ApplicationView::GetForCurrentView().TryConsolidateAsync();
  }

  void SettingsPage::OnTermsClicked(IInspectable const& /*sender*/, RoutedEventArgs const& /*e*/)
  {
    ShowTerms(true);
  }

  void SettingsPage::OnIntroClicked(IInspectable const& /*sender*/, RoutedEventArgs const& /*e*/)
  {
    ShowIntro();
  }

  fire_and_forget SettingsPage::OnShutDownClicked(IInspectable const& /*sender*/, RoutedEventArgs const& /*e*/)
  {
    //Turning it off needs no confirmation
    if (!IsChecked(ShutDownCheckBox()))
    {
      OnChanged();
      co_return;
    }

    //Turning it on is asked each time, and it stays off unless confirmed
    ShutDownCheckBox().IsChecked(false);
    if (IsDialogShown()) co_return;

    auto strong = get_strong();
    _isShutdownShown = true;
    auto result = ContentDialogResult::None;
    try
    {
      if (!_shutdownDialog) _shutdownDialog = WireBar::ShutdownDialog();
      result = co_await _shutdownDialog.ShowAsync();
    }
    catch (...)
    {
      _logger.log(log_severity::error, L"Asking to turn on the shutdown failed: {}.", to_message().c_str());
    }

    _isShutdownShown = false;

    if (result == ContentDialogResult::Primary)
    {
      _logger.log(log_severity::information, "Automatic shutdown confirmed.");
      ShutDownCheckBox().IsChecked(true);
      OnChanged();
    }
    else
    {
      _logger.log(log_severity::information, "Automatic shutdown kept off.");
    }
  }

  bool SettingsPage::IsDialogShown() const
  {
    return _isTermsShown || _isIntroShown || _isShutdownShown;
  }

  void SettingsPage::UpdateTerms()
  {
    if (!_state.IsLinked) _isQuitting = false;

    //Until they are accepted, the terms stay up while the tray app is there to take the answer
    if (_isTermsRequired && _state.IsLinked && !_isTermsShown && !_isQuitting) ShowTerms(false);
    if (!_isTermsShown || !_termsDialog) return;

    auto dialog = get_self<TermsDialog>(_termsDialog);
    dialog->SetLinked(_state.IsLinked);

    //Accepted: the tray app saved it and sent the settings back
    if (!_isTermsRequired && !_isTermsReadOnly) dialog->Dismiss();
  }

  fire_and_forget SettingsPage::ShowTerms(bool isReadOnly)
  {
    if (IsDialogShown()) co_return;

    auto strong = get_strong();
    _isTermsShown = true;
    _isTermsReadOnly = isReadOnly;
    _logger.log(log_severity::information, "Showing the terms{}.", isReadOnly ? " to read again" : "");

    auto result = ContentDialogResult::None;
    try
    {
      if (!_termsDialog) _termsDialog = WireBar::TermsDialog();
      get_self<TermsDialog>(_termsDialog)->Prepare(isReadOnly, _state.IsLinked);
      result = co_await _termsDialog.ShowAsync();
    }
    catch (...)
    {
      _logger.log(log_severity::error, L"Showing the terms failed: {}.", to_message().c_str());
    }

    _isTermsShown = false;

    //Quit WireBar: the tray app exits, and the window closes with it
    if (result == ContentDialogResult::Secondary)
    {
      _isQuitting = true;
      if (_isWindow) CloseWindow();
    }

    //Just accepted: the intro follows, once
    else if (!isReadOnly && !_isTermsRequired && _appliedRevision > 0) ShowIntro();
  }

  fire_and_forget SettingsPage::ShowIntro()
  {
    if (IsDialogShown()) co_return;

    auto strong = get_strong();
    _isIntroShown = true;
    _logger.log(log_severity::information, "Showing the intro.");

    try
    {
      if (!_introDialog) _introDialog = WireBar::IntroDialog();
      co_await _introDialog.ShowAsync();
    }
    catch (...)
    {
      _logger.log(log_severity::error, L"Showing the intro failed: {}.", to_message().c_str());
    }

    _isIntroShown = false;
  }

  void SettingsPage::OnViewClicked(IInspectable const& sender, RoutedEventArgs const& /*e*/)
  {
    //A pair of toggles acting as one choice
    ShowView(sender == DashboardButton() ? WindowView::Dashboard : WindowView::Settings);
  }

  void SettingsPage::ShowUnitFocus(UIElement const& element)
  {
    //A number field's unit segment sits on the field's underline, which thickens while the field has focus
    if (auto panel = element.try_as<Panel>())
    {
      auto children = panel.Children();
      if (children.Size() == 2)
      {
        auto box = children.GetAt(0).try_as<muxc::NumberBox>();
        auto segment = children.GetAt(1).try_as<Border>();
        if (box && segment)
        {
          auto setMargin = [weak = make_weak(segment)](double bottom) {
            if (auto segment = weak.get()) segment.Margin(ThicknessHelper::FromLengths(0, 1, 1, bottom));
          };
          box.GotFocus([setMargin](auto&&, auto&&) { setMargin(2); });
          box.LostFocus([setMargin](auto&&, auto&&) { setMargin(1); });
          return;
        }
      }

      for (auto const& child : children) ShowUnitFocus(child);
    }
    else if (auto border = element.try_as<Border>())
    {
      if (auto child = border.Child()) ShowUnitFocus(child);
    }
    else if (auto control = element.try_as<ContentControl>())
    {
      if (auto content = control.Content().try_as<UIElement>()) ShowUnitFocus(content);
    }
  }

  void SettingsPage::OnLayoutChanged()
  {
    if (_isWindow)
    {
      //Fitted to the pixel, the window can be a fraction narrower than the settings
      auto isSingleColumn = Scroller().ActualWidth() < _wideWidth - 1.0;
      if (isSingleColumn != _isSingleColumn) ShowColumns(isSingleColumn);
    }

    UpdateScrollBar();
    if (_isWindow && !_isSingleColumn) FitWindow();
  }

  void SettingsPage::ShowColumns(bool isSingleColumn)
  {
    _isSingleColumn = isSingleColumn;
    _logger.log(log_severity::information, "Settings shown in {}.", isSingleColumn ? "one column" : "three columns");

    //The three columns side by side, or stacked
    ArrangeColumns(SettingsGrid(), isSingleColumn);
    get_self<DashboardView>(Dashboard())->ShowColumns(isSingleColumn);

    //As wide as designed, or as the window, up to a width that still reads well
    auto root = Root();
    root.Width(isSingleColumn ? std::numeric_limits<double>::quiet_NaN() : _wideWidth);
    root.MaxWidth(isSingleColumn ? _narrowMaxWidth : std::numeric_limits<double>::infinity());
    root.HorizontalAlignment(isSingleColumn ? HorizontalAlignment::Stretch : HorizontalAlignment::Center);
  }

  void SettingsPage::UpdateScrollBar()
  {
    //A window fitted to the settings can still be a fraction of a pixel shorter than them, which would show the bar
    auto overflow = Root().ActualHeight() + Root().Margin().Top + Root().Margin().Bottom - Scroller().ActualHeight();
    auto isScrolling = overflow > 1.0;
    Scroller().VerticalScrollBarVisibility(isScrolling ? ScrollBarVisibility::Auto : ScrollBarVisibility::Hidden);
    Scroller().VerticalScrollMode(isScrolling ? ScrollMode::Auto : ScrollMode::Disabled);
  }

  void SettingsPage::FitWindow()
  {
    if (_isFitting) return;

    //What the settings lack, or have spare, in the room under the title bar: measured, as the title bar's height may not
    //be known yet, and the window's size may not count it
    auto margin = Root().Margin();
    auto missingWidth = float(margin.Left + Root().ActualWidth() + margin.Right - Scroller().ActualWidth());
    auto missingHeight = float(margin.Top + Root().ActualHeight() + margin.Bottom - Scroller().ActualHeight());

    //Resized by the user: the size is the user's, the content is centered in it or scrolls. Until the window settles,
    //Windows changes its size as well, e.g. once it puts the page under the title bar, which is corrected
    auto bounds = Window::Current().Bounds();
    auto isSettling = steady_clock::now() < _settledAt;
    if (!isSettling && _fittedSize && (abs(bounds.Width - _fittedSize->Width) >= 1.f || abs(bounds.Height - _fittedSize->Height) >= 1.f)) return;
    if (abs(missingWidth) < 1.f && abs(missingHeight) < 1.f) return;

    auto size = Size(ceil(bounds.Width + missingWidth), ceil(bounds.Height + missingHeight));
    _isFitting = Windows::UI::ViewManagement::ApplicationView::GetForCurrentView().TryResizeView(size);
    _logger.log(_isFitting ? log_severity::information : log_severity::warning, "{} the settings window to {:.0f}x{:.0f} from {:.0f}x{:.0f}.", _isFitting ? "Fitting" : "Could not fit", size.Width, size.Height, bounds.Width, bounds.Height);
  }

  void SettingsPage::OnNavigatedFrom(NavigationEventArgs const& /*e*/)
  {
    //What the user typed last is not lost
    if (_saveTimer.IsEnabled()) Save();
    _liveBinding.reset();
  }

  fire_and_forget SettingsPage::OnReportIssueClicked(IInspectable const& /*sender*/, RoutedEventArgs const& /*e*/)
  {
    //In the browser; nothing is sent from here
    auto uri = Uri(L"https://github.com/axodox/WireBar/issues");
    if (!co_await Windows::System::Launcher::LaunchUriAsync(uri)) _logger.log(log_severity::warning, "Could not open the issues page.");
  }

  fire_and_forget SettingsPage::OnOpenLogFolderClicked(Windows::UI::Xaml::Documents::Hyperlink const& /*sender*/, Windows::UI::Xaml::Documents::HyperlinkClickEventArgs const& /*e*/)
  {
    //The tray app writes there, in the package's local folder; created here too, so it opens before the first file
    try
    {
      auto folder = co_await Windows::Storage::ApplicationData::Current().LocalFolder().CreateFolderAsync(MeasurementLogFolder, Windows::Storage::CreationCollisionOption::OpenIfExists);
      if (!co_await Windows::System::Launcher::LaunchFolderAsync(folder)) _logger.log(log_severity::warning, "Could not open the measurement log's folder.");
    }
    catch (...)
    {
      _logger.log(log_severity::error, L"Opening the measurement log's folder failed: {}.", to_message().c_str());
    }
  }

  void SettingsPage::OnRereadClicked(IInspectable const& /*sender*/, RoutedEventArgs const& /*e*/)
  {
    dependencies.resolve<LiveLink>()->RequestLimits();
  }

  void SettingsPage::OnOverlayModeClicked(IInspectable const& sender, RoutedEventArgs const& /*e*/)
  {
    //A pair of toggles acting as one choice
    auto isAlways = sender == OverlayAlwaysButton();
    OverlayAlwaysButton().IsChecked(isAlways);
    OverlayAmbientButton().IsChecked(!isAlways);
    OnChanged();
  }

  void SettingsPage::OnSettingClicked(IInspectable const& /*sender*/, RoutedEventArgs const& /*e*/)
  {
    OnChanged();
  }

  void SettingsPage::OnNumberChanged(muxc::NumberBox const& /*sender*/, muxc::NumberBoxValueChangedEventArgs const& /*e*/)
  {
    OnChanged();
  }

  void SettingsPage::OnOpacityChanged(IInspectable const& /*sender*/, RangeBaseValueChangedEventArgs const& e)
  {
    OverlayOpacityText().Text(std::format(L"{:.0f} %", e.NewValue()));
    OnChanged();
  }

  void SettingsPage::OnSelectionChanged(IInspectable const& /*sender*/, SelectionChangedEventArgs const& /*e*/)
  {
    OnChanged();
  }

  void SettingsPage::OnTimelineSizeChanged(IInspectable const& /*sender*/, SizeChangedEventArgs const& /*e*/)
  {
    UpdateTimeline(_isApplying ? _state.Settings : ReadSettings());
  }

  void SettingsPage::Refresh(LiveState const& state)
  {
    _state = state;

    //Nothing can be saved without the tray app, nor shown before it sent the settings
    auto canEdit = state.IsLinked && state.SettingsRevision > 0;
    SettingsHost().IsEnabled(canEdit);

    _isTermsRequired = state.SettingsRevision > 0 && !HasAcceptedTerms(state.Settings);
    UpdateView();
    UpdateTerms();

    //The dashboard keeps the power of the last minute, so it follows the readings while the settings are shown too
    if (_isWindow) get_self<DashboardView>(Dashboard())->Refresh(state);

    ShowLimits();

    //Each version once, so a reading arriving does not undo what is being typed
    if (state.SettingsRevision != _appliedRevision)
    {
      _appliedRevision = state.SettingsRevision;
      _saveTimer.Stop();
      ShowSettings(state.Settings);
    }
  }

  void SettingsPage::ShowLimits()
  {
    auto& limits = _state.Device.Limits;
    auto hasLimits = _state.Device.HasDevice;

    auto source = FormatLimitsSource(_state);
    auto imbalance = !hasLimits ? L"—" : limits.CurrentImbalance > 0
      ? std::format(L"{} % above {}", limits.CurrentImbalance, FormatQuantity(limits.CurrentImbalanceMinLoad, L"A"))
      : L"Off";
    auto actions = hasLimits ? FormatDeviceActions(limits) : L"—";

    //Only when they change, as this runs at every reading
    auto shown = std::format(L"{}|{}|{}|{}|{}|{}|{}|{}", source, limits.Power, limits.TotalCurrent, limits.WireCurrent, limits.Temperature, imbalance, actions, limits.PowerOffDelay);
    if (shown == _shownLimits) return;
    _shownLimits = shown;

    LimitsSourceText().Text(source);
    LimitPowerText().Text(FormatQuantity(limits.Power, L"W"));
    LimitTotalCurrentText().Text(FormatQuantity(limits.TotalCurrent, L"A"));
    LimitWireCurrentText().Text(FormatQuantity(limits.WireCurrent, L"A"));
    LimitTemperatureText().Text(FormatQuantity(limits.Temperature, L"°C"));
    LimitImbalanceText().Text(imbalance);
    LimitActionText().Text(actions);
    LimitPowerOffText().Text(FormatQuantity(limits.PowerOffDelay, L"s"));

    //The defaults follow the limits
    _isApplying = true;
    auto defaults = GetDefaultWarningThresholds(limits);
    WarningPowerBox().PlaceholderText(defaults.Power > 0.f ? FormatNumber(defaults.Power) : L"");
    WarningTotalCurrentBox().PlaceholderText(defaults.TotalCurrent > 0.f ? FormatNumber(defaults.TotalCurrent) : L"");
    WarningWireCurrentBox().PlaceholderText(defaults.WireCurrent > 0.f ? FormatNumber(defaults.WireCurrent) : L"");
    WarningTemperatureBox().PlaceholderText(defaults.Temperature > 0.f ? FormatNumber(defaults.Temperature) : L"");
    ShutdownDelayBox().PlaceholderText(FormatNumber(GetDefaultShutdownDelay(limits)));
    UpdateTimeline(ReadSettings());
    _isApplying = false;
  }

  void SettingsPage::ShowSettings(UserSettings const& settings)
  {
    _isApplying = true;

    auto isAmbient = *settings.Overlay == OverlayMode::Ambient;
    OverlayAlwaysButton().IsChecked(!isAmbient);
    OverlayAmbientButton().IsChecked(isAmbient);
    ShowNoticeCheckBox().IsChecked(*settings.ShowProtectedNotice);
    ShowNumber(NoticeGpuLoadBox(), *settings.NoticeGpuLoad);
    ShowNumber(NoticeLoadDurationBox(), *settings.NoticeLoadDuration);
    ShowNumber(NoticeShowDurationBox(), *settings.NoticeShowDuration);
    ShowNumber(NoticeRearmDurationBox(), *settings.NoticeRearmDuration);
    OverlayOpacitySlider().Value(*settings.OverlayOpacity);
    OverlayOpacityText().Text(std::format(L"{} %", *settings.OverlayOpacity));

    auto& limits = _state.Device.Limits;
    auto defaults = GetDefaultWarningThresholds(limits);
    ShowOptionalNumber(WarningPowerBox(), *settings.WarningPower, defaults.Power);
    ShowOptionalNumber(WarningTotalCurrentBox(), *settings.WarningTotalCurrent, defaults.TotalCurrent);
    ShowOptionalNumber(WarningWireCurrentBox(), *settings.WarningWireCurrent, defaults.WireCurrent);
    ShowOptionalNumber(WarningTemperatureBox(), *settings.WarningTemperature, defaults.Temperature);
    ShowNumber(WarningDelayBox(), *settings.WarningDelay);
    AllowDismissCheckBox().IsChecked(*settings.AllowDismissingWarnings);

    ShowToastsCheckBox().IsChecked(*settings.ShowToasts);
    WarnOnDisconnectCheckBox().IsChecked(*settings.WarnOnDisconnect);

    ShowNumber(ReadIntervalBox(), float(*settings.ReadInterval));
    ShowNumber(AlertReadIntervalBox(), float(*settings.AlertReadInterval));
    ShowNumber(DisplayIntervalBox(), float(*settings.DisplayInterval));

    //Zero IDs follow the GPU listed first, which has the most memory
    auto gpu = ranges::find_if(_gpus, [&](const Gpu::GpuInfo& gpu) { return gpu.VendorId == *settings.GpuVendorId && gpu.DeviceId == *settings.GpuDeviceId; });
    GpuComboBox().SelectedIndex(gpu == _gpus.end() ? (_gpus.empty() ? -1 : 0) : int32_t(distance(_gpus.begin(), gpu)));

    SoundAlarmCheckBox().IsChecked(*settings.SoundAlarm);
    CloseAppCheckBox().IsChecked(*settings.CloseApp);
    ShowNumber(CloseDelayBox(), *settings.CloseDelay);
    ShowNumber(KillDelayBox(), *settings.KillDelay);
    CloseTargetComboBox().SelectedIndex(*settings.CloseTarget == AppToClose::ForegroundApp ? 1 : 0);
    ShutDownCheckBox().IsChecked(*settings.ShutDown);
    ShowOptionalNumber(ShutdownDelayBox(), *settings.ShutdownDelay, GetDefaultShutdownDelay(limits));

    LogMeasurementsCheckBox().IsChecked(*settings.LogMeasurements);

    UpdateDependents(settings);
    UpdateTimeline(settings);
    _isApplying = false;
  }

  UserSettings SettingsPage::ReadSettings()
  {
    //Starting from the last ones received, so a box left empty keeps its value
    auto settings = _state.Settings;

    *settings.Overlay = IsChecked(OverlayAlwaysButton()) ? OverlayMode::Always : OverlayMode::Ambient;
    *settings.ShowProtectedNotice = IsChecked(ShowNoticeCheckBox());
    *settings.NoticeGpuLoad = ReadNumber(NoticeGpuLoadBox(), *settings.NoticeGpuLoad);
    *settings.NoticeLoadDuration = ReadNumber(NoticeLoadDurationBox(), *settings.NoticeLoadDuration);
    *settings.NoticeShowDuration = ReadNumber(NoticeShowDurationBox(), *settings.NoticeShowDuration);
    *settings.NoticeRearmDuration = ReadNumber(NoticeRearmDurationBox(), *settings.NoticeRearmDuration);
    *settings.OverlayOpacity = uint32_t(lround(OverlayOpacitySlider().Value()));

    *settings.WarningPower = ReadOptionalNumber(WarningPowerBox());
    *settings.WarningTotalCurrent = ReadOptionalNumber(WarningTotalCurrentBox());
    *settings.WarningWireCurrent = ReadOptionalNumber(WarningWireCurrentBox());
    *settings.WarningTemperature = ReadOptionalNumber(WarningTemperatureBox());
    *settings.WarningDelay = ReadNumber(WarningDelayBox(), *settings.WarningDelay);
    *settings.AllowDismissingWarnings = IsChecked(AllowDismissCheckBox());

    *settings.ShowToasts = IsChecked(ShowToastsCheckBox());
    *settings.WarnOnDisconnect = IsChecked(WarnOnDisconnectCheckBox());

    *settings.ReadInterval = ReadInterval(ReadIntervalBox(), *settings.ReadInterval);
    *settings.AlertReadInterval = ReadInterval(AlertReadIntervalBox(), *settings.AlertReadInterval);
    *settings.DisplayInterval = ReadInterval(DisplayIntervalBox(), *settings.DisplayInterval);

    auto gpuIndex = GpuComboBox().SelectedIndex();
    if (gpuIndex >= 0 && size_t(gpuIndex) < _gpus.size())
    {
      *settings.GpuVendorId = _gpus[gpuIndex].VendorId;
      *settings.GpuDeviceId = _gpus[gpuIndex].DeviceId;
    }

    *settings.SoundAlarm = IsChecked(SoundAlarmCheckBox());
    *settings.CloseApp = IsChecked(CloseAppCheckBox());
    *settings.CloseDelay = ReadNumber(CloseDelayBox(), *settings.CloseDelay);
    *settings.KillDelay = ReadNumber(KillDelayBox(), *settings.KillDelay);
    *settings.CloseTarget = CloseTargetComboBox().SelectedIndex() == 1 ? AppToClose::ForegroundApp : AppToClose::HighestGpuUsage;
    *settings.ShutDown = IsChecked(ShutDownCheckBox());
    *settings.ShutdownDelay = ReadOptionalNumber(ShutdownDelayBox());

    *settings.LogMeasurements = IsChecked(LogMeasurementsCheckBox());

    return settings;
  }

  void SettingsPage::OnChanged()
  {
    //Before the tray app's settings are shown, the controls hold nothing worth saving over them
    if (_isApplying || _appliedRevision == 0) return;

    auto settings = ReadSettings();
    UpdateDependents(settings);
    UpdateTimeline(settings);

    _saveTimer.Stop();
    _saveTimer.Start();
  }

  void SettingsPage::Save()
  {
    _saveTimer.Stop();

    auto settings = ReadSettings();
    if (dependencies.resolve<LiveLink>()->ChangeSettings(settings))
    {
      _logger.log(log_severity::information, "Settings sent.");
    }
    else
    {
      _logger.log(log_severity::warning, "Settings could not be sent, the tray app is not linked.");
    }
  }

  void SettingsPage::ShowGpus()
  {
    //The choice matters only with more than one
    _gpus = Gpu::GetDedicatedGpus();
    for (auto& gpu : _gpus) GpuComboBox().Items().Append(box_value(gpu.Name));
    GpuCard().Visibility(_gpus.size() > 1 ? Visibility::Visible : Visibility::Collapsed);
  }

  void SettingsPage::ShowVersion()
  {
    auto version = Windows::ApplicationModel::Package::Current().Id().Version();
    VersionText().Text(std::format(L"WireBar {}.{}.{} · open source", version.Major, version.Minor, version.Build));
  }

  void SettingsPage::UpdateDependents(UserSettings const& settings)
  {
    auto isAmbient = *settings.Overlay == OverlayMode::Ambient;
    ShowNoticeCheckBox().IsEnabled(isAmbient);

    auto isNoticeShown = isAmbient && *settings.ShowProtectedNotice;
    NoticeGpuLoadBox().IsEnabled(isNoticeShown);
    NoticeLoadDurationBox().IsEnabled(isNoticeShown);
    NoticeShowDurationBox().IsEnabled(isNoticeShown);
    NoticeRearmDurationBox().IsEnabled(isNoticeShown);

    CloseDelayBox().IsEnabled(*settings.CloseApp);
    KillDelayBox().IsEnabled(*settings.CloseApp);
    CloseTargetComboBox().IsEnabled(*settings.CloseApp);
    ShutdownDelayBox().IsEnabled(*settings.ShutDown);
  }

  void SettingsPage::CreateTimeline()
  {
    auto canvas = TimelineCanvas();
    for (size_t index = 0; index < _timelineMarks.size(); index++)
    {
      auto& mark = _timelineMarks[index];

      mark.Tick = Border();
      mark.Tick.Width(2);
      mark.Tick.Height(12);
      mark.Tick.Background(SolidColorBrush(TimelineSteps[index].Color));
      Canvas::SetTop(mark.Tick, 3);
      canvas.Children().Append(mark.Tick);

      mark.Label = TextBlock();
      mark.Label.FontSize(11);
      mark.Label.Foreground(SolidColorBrush(TimelineSteps[index].Color));
      Canvas::SetTop(mark.Label, 22);
      canvas.Children().Append(mark.Label);
    }
  }

  void SettingsPage::UpdateTimeline(UserSettings const& settings)
  {
    auto& limits = _state.Device.Limits;

    //The steps' times from when the limit is first exceeded; disabled ones are not shown
    array<std::optional<float>, 4> times{
      0.f,
      *settings.CloseApp ? std::optional(*settings.CloseDelay) : nullopt,
      *settings.CloseApp ? std::optional(*settings.CloseDelay + *settings.KillDelay) : nullopt,
      *settings.ShutDown ? std::optional(GetShutdownDelay(settings, limits)) : nullopt
    };

    auto span = 0.f;
    for (auto& time : times) if (time) span = max(span, *time);
    if (span <= 0.f) span = 1.f;

    auto width = float(TimelineCanvas().ActualWidth());
    TimelineBar().Width(width);

    //Labels centred on their ticks, the first and last flush with the ends, none overlapping the one before
    auto previousRight = -numeric_limits<float>::infinity();
    for (size_t index = 0; index < _timelineMarks.size(); index++)
    {
      auto& mark = _timelineMarks[index];
      auto& time = times[index];

      auto visibility = time ? Visibility::Visible : Visibility::Collapsed;
      mark.Tick.Visibility(visibility);
      mark.Label.Visibility(visibility);
      if (!time) continue;

      auto x = width * *time / span;
      Canvas::SetLeft(mark.Tick, clamp(x - 1.f, 0.f, max(width - 2.f, 0.f)));

      auto name = TimelineSteps[index].Name;
      mark.Label.Text(*name ? std::format(L"{} s {}", FormatNumber(*time), name) : std::format(L"{} s", FormatNumber(*time)));
      mark.Label.Measure(Size(numeric_limits<float>::infinity(), numeric_limits<float>::infinity()));
      auto labelWidth = mark.Label.DesiredSize().Width;

      auto left = clamp(x - labelWidth / 2.f, 0.f, max(width - labelWidth, 0.f));
      left = max(left, previousRight + 6.f);
      Canvas::SetLeft(mark.Label, left);
      previousRight = left + labelWidth;
    }

    auto hasDevicePowerOff = limits.SoftPowerFaults || limits.HardPowerFaults;
    TimelineNoteText().Text(hasDevicePowerOff && limits.PowerOffDelay > 0.f
      ? std::format(L"Each step is skipped if readings are back under the limit. The device can still cut power at {} s on its own.", FormatNumber(limits.PowerOffDelay))
      : L"Each step is skipped if readings are back under the limit.");
  }
}
