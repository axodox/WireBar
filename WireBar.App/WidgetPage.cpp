#include "pch.h"
#include "WidgetPage.h"
#if __has_include("WidgetPage.g.cpp")
#include "WidgetPage.g.cpp"
#endif
#include "Snapshot.h"

using namespace Axodox::Infrastructure;
using namespace std;
using namespace winrt;
using namespace winrt::Microsoft::Gaming::XboxGameBar;
using namespace winrt::Windows::Foundation;
using namespace winrt::Windows::UI;
using namespace winrt::Windows::UI::Xaml;
using namespace winrt::Windows::UI::Xaml::Markup;
using namespace winrt::Windows::UI::Xaml::Media;
using namespace winrt::Windows::UI::Xaml::Navigation;
using namespace ::WireBar;

namespace
{
  //The mocks' colors
  struct LevelColors
  {
    Color Accent; //label, value, icon, banner title
    Color Bar;
    Color BannerBackground;
    Color BannerBorder;
    Color BannerText;
  };

  constexpr Color MakeColor(uint32_t rgb, uint8_t alpha = 0xFF)
  {
    return Color{ alpha, uint8_t(rgb >> 16), uint8_t(rgb >> 8), uint8_t(rgb) };
  }

  const LevelColors NormalColors{ MakeColor(0xF2F2F2), MakeColor(0xE6E6E6), {}, {}, {} };
  const LevelColors WarningColors{ MakeColor(0xF5B041), MakeColor(0xF5B041), MakeColor(0x33290F), MakeColor(0x5E4A17), MakeColor(0xFFE2A8) };
  const LevelColors AlarmColors{ MakeColor(0xFF8A80), MakeColor(0xFF6B61), MakeColor(0x3A1614), MakeColor(0x6E2A25), MakeColor(0xFFD0CC) };
  const Color LabelColor = MakeColor(0xA3A3A3);
  const Color CompactValueColor = MakeColor(0xFFFFFF);

  const LevelColors& GetColors(AlertLevel level)
  {
    switch (level)
    {
    case AlertLevel::Warning:
      return WarningColors;
    case AlertLevel::Alarm:
      return AlarmColors;
    default:
      return NormalColors;
    }
  }

  const wchar_t* GetIconGeometry(BannerIcon icon)
  {
    switch (icon)
    {
    case BannerIcon::ProtectionOff:
      return L"M8,1.5 L13.5,3.5 L13.5,7.7 C13.5,11 11.1,13.3 8,14.5 C4.9,13.3 2.5,11 2.5,7.7 L2.5,3.5 Z M2,2 L14,14";
    case BannerIcon::Alarm:
      return L"M5.2,1.5 L10.8,1.5 L14.5,5.2 L14.5,10.8 L10.8,14.5 L5.2,14.5 L1.5,10.8 L1.5,5.2 Z M8,4.5 L8,8.7 M8,10.8 L8,11.2";
    default:
      return L"M8,1.8 L15,14 L1,14 Z M8,6 L8,10 M8,11.8 L8,12.2";
    }
  }

  SolidColorBrush MakeBrush(Color color)
  {
    return SolidColorBrush{ color };
  }

  //The units sit right after the values, a hair apart
  hstring FormatUnit(wstring_view unit)
  {
    return hstring{ std::format(L" {}", unit) };
  }
}

namespace winrt::WireBar::implementation
{
  void WidgetPage::OnNavigatedTo(NavigationEventArgs const& e)
  {
    FindViews();

    if (TryStartPreview(e.Parameter())) return;

    _widget = e.Parameter().try_as<XboxGameBarWidget>();
    if (_widget)
    {
      SubscribeToWidget();
      LogWidgetState("navigated to");
    }

    UpdateLayout();

    _liveBinding = make_unique<LiveBinding>(
      Dispatcher(),
      [weak = get_weak()](LiveState const& state) {
        if (auto self = weak.get()) self->Refresh(state);
      },
      [weak = get_weak()] {
        if (auto self = weak.get()) SaveSnapshotAsync(self->Root(), L"Snapshot-Widget");
      });
  }

  void WidgetPage::OnNavigatedFrom(NavigationEventArgs const& /*e*/)
  {
    _liveBinding.reset();
  }

  void WidgetPage::FindViews()
  {
    _metricViews = { {
      { Metric0Label(), Metric0Value(), Metric0Unit(), Metric0Bar(), Metric0Scale(), Metric0Limit(), Compact0Value(), Compact0Unit() },
      { Metric1Label(), Metric1Value(), Metric1Unit(), Metric1Bar(), Metric1Scale(), Metric1Limit(), Compact1Value(), Compact1Unit() },
      { Metric2Label(), Metric2Value(), Metric2Unit(), Metric2Bar(), Metric2Scale(), Metric2Limit(), Compact2Value(), Compact2Unit() }
    } };

    _bannerViews = { {
      { AlertPanel(), AlertIcon(), AlertTitle(), AlertLines(), false },
      { PinnedAlertPanel(), PinnedAlertIcon(), PinnedAlertTitle(), PinnedAlertLines(), true }
    } };
  }

  void WidgetPage::SubscribeToWidget()
  {
    _settingsClickedRevoker = _widget.SettingsClicked(auto_revoke, { get_weak(), &WidgetPage::OnSettingsClicked });
    _visibleChangedRevoker = _widget.VisibleChanged(auto_revoke, [weak = get_weak()](auto&&, auto&&) {
      if (auto self = weak.get()) self->LogWidgetState("visibility changed");
    });

    //Game Bar's events come on its threads
    _displayModeChangedRevoker = _widget.GameBarDisplayModeChanged(auto_revoke, [weak = get_weak()](auto&&, auto&&) {
      auto self = weak.get();
      if (!self) return;

      self->LogWidgetState("display mode changed");
      self->Dispatcher().RunAsync(Core::CoreDispatcherPriority::Normal, [weak] {
        if (auto self = weak.get()) self->UpdateLayout();
      });
    });
    _requestedOpacityChangedRevoker = _widget.RequestedOpacityChanged(auto_revoke, [weak = get_weak()](auto&&, auto&&) {
      auto self = weak.get();
      if (!self) return;

      self->LogWidgetState("requested opacity changed");
      self->Dispatcher().RunAsync(Core::CoreDispatcherPriority::Normal, [weak] {
        if (auto self = weak.get()) self->UpdateLayout();
      });
    });
    _clickThroughEnabledChangedRevoker = _widget.ClickThroughEnabledChanged(auto_revoke, [weak = get_weak()](auto&&, auto&&) {
      if (auto self = weak.get()) self->LogWidgetState("click-through changed");
    });
    _windowStateChangedRevoker = _widget.WindowStateChanged(auto_revoke, [weak = get_weak()](auto&&, auto&&) {
      if (auto self = weak.get()) self->LogWidgetState("window state changed");
    });
  }

  bool WidgetPage::TryStartPreview(IInspectable const& parameter)
  {
#ifdef _DEBUG
    auto text = unbox_value_or<hstring>(parameter, L"");
    if (!text.starts_with(L"preview:")) return false;

    wstring_view view{ text };
    _isPinnedPreview = view.find(L":pinned") != wstring_view::npos;

    auto preview = PreviewState::Normal;
    if (view.ends_with(L":alarm")) preview = PreviewState::Alarm;
    if (view.ends_with(L":disconnected")) preview = PreviewState::Disconnected;

    UpdateLayout();
    Refresh(MakePreviewState(preview));
    return true;
#else
    (void)parameter;
    return false;
#endif
  }

  void WidgetPage::UpdateLayout()
  {
    //Outside Game Bar (the previews) the full view, unless asked otherwise
    auto isPinned = _widget ? _widget.GameBarDisplayMode() == XboxGameBarDisplayMode::PinnedOnly : _isPinnedPreview;

    FullView().Visibility(isPinned ? Visibility::Collapsed : Visibility::Visible);
    PinnedView().Visibility(isPinned ? Visibility::Visible : Visibility::Collapsed);
    PinnedView().Opacity(_widget && isPinned ? _widget.RequestedOpacity() : 1.0);
  }

  void WidgetPage::Refresh(LiveState const& state)
  {
    auto model = BuildWidgetModel(state);

    MetricsPanel().Visibility(model.HasMetrics ? Visibility::Visible : Visibility::Collapsed);
    CompactPanel().Visibility(model.HasMetrics ? Visibility::Visible : Visibility::Collapsed);
    for (size_t index = 0; index < _metricViews.size(); index++)
    {
      ApplyMetric(_metricViews[index], model.Metrics[index], model.HasMetrics);
    }

    auto hasFooter = !model.Banner && !model.Footer.empty();
    FooterPanel().Visibility(hasFooter ? Visibility::Visible : Visibility::Collapsed);
    FooterIcon().Visibility(model.HasMetrics ? Visibility::Visible : Visibility::Collapsed);
    FooterText().Text(model.Footer);
    FooterDetailText().Text(model.FooterDetail);

    auto icon = model.Banner ? std::optional(model.Banner->Icon) : std::nullopt;
    auto isIconChanged = icon != _bannerIcon;
    _bannerIcon = icon;
    for (auto& view : _bannerViews) ApplyBanner(view, model.Banner, isIconChanged);
  }

  void WidgetPage::ApplyMetric(MetricView const& view, MetricModel const& model, bool hasMetrics)
  {
    if (!hasMetrics) return;

    auto& colors = GetColors(model.Level);
    auto isNormal = model.Level == AlertLevel::Normal;

    view.Label.Text(model.Label);
    view.Label.Foreground(MakeBrush(isNormal ? LabelColor : colors.Accent));
    view.Label.FontWeight(isNormal ? Text::FontWeights::Medium() : Text::FontWeights::SemiBold());

    view.Value.Text(model.Value);
    view.Value.Foreground(MakeBrush(colors.Accent));
    view.Unit.Text(FormatUnit(model.Unit));
    view.Unit.Foreground(MakeBrush(isNormal ? LabelColor : colors.Accent));

    view.Bar.Background(MakeBrush(colors.Bar));
    view.Scale.ScaleX(model.Ratio);
    view.Limit.Text(model.Limit);

    view.CompactValue.Text(model.CompactValue);
    view.CompactValue.Foreground(MakeBrush(isNormal ? CompactValueColor : colors.Accent));
    view.CompactValue.FontWeight(isNormal ? Text::FontWeights::SemiBold() : Text::FontWeights::Bold());
    view.CompactUnit.Text(FormatUnit(model.Unit));
  }

  void WidgetPage::ApplyBanner(BannerView const& view, std::optional<BannerModel> const& model, bool isIconChanged)
  {
    view.Panel.Visibility(model ? Visibility::Visible : Visibility::Collapsed);
    if (!model) return;

    auto& colors = GetColors(model->Level);
    auto background = colors.BannerBackground;
    if (view.IsTranslucent) background.A = 0xEB;

    view.Panel.Background(MakeBrush(background));
    view.Panel.BorderBrush(MakeBrush(colors.BannerBorder));

    //A geometry belongs to one path, so each banner parses its own
    if (isIconChanged) view.Icon.Data(XamlBindingHelper::ConvertValue(xaml_typename<Geometry>(), box_value(GetIconGeometry(model->Icon))).as<Geometry>());
    view.Icon.Stroke(MakeBrush(colors.Accent));

    view.Title.Text(model->Title);
    view.Title.Foreground(MakeBrush(colors.Accent));

    wstring lines;
    for (auto& line : model->Lines)
    {
      if (!lines.empty()) lines += L"\n";
      lines += line;
    }
    view.Lines.Text(lines);
    view.Lines.Foreground(MakeBrush(colors.BannerText));
    view.Lines.Visibility(lines.empty() ? Visibility::Collapsed : Visibility::Visible);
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
