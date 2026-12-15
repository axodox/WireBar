#include "pch.h"
#include "SettingsPage.h"
#if __has_include("SettingsPage.g.cpp")
#include "SettingsPage.g.cpp"
#endif
#include "LiveText.h"
#include "Snapshot.h"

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

    _saveTimer.Interval(_saveDelay);
    _saveTimer.Tick([weak = get_weak()](auto&&, auto&&) {
      if (auto self = weak.get()) self->Save();
    });

    CreateTimeline();
    ShowGpus();
    if (!isInGameBar) ShowPreviews();

    _liveBinding = make_unique<LiveBinding>(
      Dispatcher(),
      [weak = get_weak()](LiveState const& state) {
        if (auto self = weak.get()) self->Refresh(state);
      },
      [weak = get_weak(), isInGameBar] {
        if (auto self = weak.get()) SaveSnapshotAsync(self->Root(), isInGameBar ? L"Snapshot-SettingsWidget" : L"Snapshot-SettingsWindow");
      });
  }

  void SettingsPage::OnNavigatedFrom(NavigationEventArgs const& /*e*/)
  {
    //What the user typed last is not lost
    if (_saveTimer.IsEnabled()) Save();
    _liveBinding.reset();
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
    UnlinkedBanner().Visibility(state.IsLinked ? Visibility::Collapsed : Visibility::Visible);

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

  void SettingsPage::ShowPreviews()
  {
#ifdef _DEBUG
    auto widgetPage = xaml_typename<WireBar::WidgetPage>();
    PreviewFullNormal().Navigate(widgetPage, box_value(L"preview:full:normal"));
    PreviewFullAlarm().Navigate(widgetPage, box_value(L"preview:full:alarm"));
    PreviewFullDisconnected().Navigate(widgetPage, box_value(L"preview:full:disconnected"));
    PreviewPinnedNormal().Navigate(widgetPage, box_value(L"preview:pinned:normal"));
    PreviewPinnedAlarm().Navigate(widgetPage, box_value(L"preview:pinned:alarm"));
    PreviewPanel().Visibility(Visibility::Visible);
#endif
  }
}
