#include "pch.h"
#include "WidgetModel.h"
#include "LiveText.h"

using namespace std;
using namespace WireBar::Device;

namespace
{
  using namespace WireBar;

  wstring GetShortSensorName(TemperatureSensor sensor)
  {
    switch (sensor)
    {
    case TemperatureSensor::In:
      return L"IN";
    case TemperatureSensor::Out:
      return L"OUT";
    case TemperatureSensor::Probe1:
      return L"P1";
    case TemperatureSensor::Probe2:
      return L"P2";
    default:
      return L"?";
    }
  }

  MetricModel MakeMetric(wstring label, float value, int decimals, int compactDecimals, wstring_view unit, float limit)
  {
    MetricModel result;
    result.Label = move(label);
    result.Value = std::vformat(decimals == 0 ? L"{:.0f}" : L"{:.1f}", make_wformat_args(value));
    result.CompactValue = std::vformat(compactDecimals == 0 ? L"{:.0f}" : L"{:.1f}", make_wformat_args(value));
    result.Unit = unit;

    if (limit > 0.f)
    {
      result.Limit = std::format(L"limit {} {}", FormatNumber(limit), unit);
      result.Ratio = clamp(value / limit, 0.f, 1.f);
      if (value > limit) result.Level = AlertLevel::Alarm;
    }

    return result;
  }

  BannerModel MakeAlertBanner(const Alerts::AlertState& alert)
  {
    auto text = Alerts::MakeAlertText(alert);
    return BannerModel{
      .Level = alert.Level,
      .Icon = alert.Level == AlertLevel::Alarm ? BannerIcon::Alarm : BannerIcon::Warning,
      .Title = text.Title,
      .Lines = text.Lines()
    };
  }

  //The column the alert is about, if any
  optional<size_t> GetMetricIndex(Alerts::AlertCause cause)
  {
    switch (cause)
    {
    case Alerts::AlertCause::Power:
      return 0;
    case Alerts::AlertCause::WireCurrent:
      return 1;
    case Alerts::AlertCause::Temperature:
      return 2;
    default:
      return nullopt;
    }
  }
}

namespace WireBar
{
  //The full view's model, which the pinned one starts from
  WidgetModel BuildFullModel(const LiveState& state)
  {
    WidgetModel result;

    if (!state.IsLinked)
    {
      result.Banner = BannerModel{ .Icon = BannerIcon::ProtectionOff, .Title = L"Monitoring off", .Lines = { L"WireBar is not running · starting it" } };
      return result;
    }

    if (!state.Device.IsConnected)
    {
      result.Banner = BannerModel{ .Icon = BannerIcon::ProtectionOff, .Title = L"Monitoring off", .Lines = { L"WireView not connected · retrying every 2 s" } };
      return result;
    }

    if (!state.Reading)
    {
      result.Footer = L"Reading the WireView…";
      return result;
    }

    auto& sensors = state.Reading->Sensors;
    auto& limits = state.Device.Limits;

    result.HasMetrics = true;
    result.Metrics[0] = MakeMetric(L"POWER", sensors.TotalPower, 0, 0, L"W", limits.Power);

    auto pin = sensors.HighestCurrentPin();
    result.Metrics[1] = MakeMetric(std::format(L"CURRENT · I{}", pin + 1), sensors.PinCurrents[pin], 1, 1, L"A", limits.WireCurrent);

    auto sensor = sensors.HottestSensor();
    if (sensor < TemperatureSensorCount)
    {
      result.Metrics[2] = MakeMetric(std::format(L"TEMP · {}", GetShortSensorName(TemperatureSensor(sensor))), sensors.Temperatures[sensor], 1, 0, L"°C", limits.Temperature);
    }
    else
    {
      result.Metrics[2] = MetricModel{ .Label = L"TEMP", .Value = L"—", .CompactValue = L"—", .Unit = L"°C" };
    }

    result.Footer = std::format(L"Connected · {}", winrt::to_hstring(GetModelName(state.Device.Device.Model)).c_str());
    result.FooterDetail = std::format(L"{:.2f} V · {:.1f} A", sensors.AverageVoltage, sensors.TotalCurrent);

    //The alert, as the tray app decided it
    auto& alert = state.Alert;
    if (alert.Level != AlertLevel::Normal)
    {
      if (auto index = GetMetricIndex(alert.Cause))
      {
        auto& metric = result.Metrics[*index];
        metric.Level = max(metric.Level, alert.Level);
      }

      result.Banner = MakeAlertBanner(alert);
      result.CanCloseNow = alert.Level == AlertLevel::Alarm && !alert.TargetName.empty() && !alert.IsCloseRequested && !isnan(alert.CloseAt);
      result.CanMute = alert.Level == AlertLevel::Alarm && alert.IsSoundOn && !alert.IsMuted;
      result.CanDismiss = alert.Level == AlertLevel::Warning && alert.CanDismiss;
    }

    return result;
  }

  WidgetModel BuildWidgetModel(const LiveState& state)
  {
    if (state.IsLinked && state.SettingsRevision > 0 && !Settings::HasAcceptedTerms(state.Settings))
    {
      return WidgetModel{ .NeedsTerms = true, .IsPinnedShown = false };
    }

    auto result = BuildFullModel(state);

    //Pinned: an alert or monitoring off before the splash screen
    result.PinnedBanner = result.Banner;
    if (!result.PinnedBanner && state.IsProtectedNoticeShown)
    {
      result.PinnedBanner = BannerModel{ .Level = AlertLevel::Normal, .Icon = BannerIcon::Protected, .Title = L"WireBar is monitoring" };
    }

    result.IsPinnedShown = *state.Settings.Overlay == Settings::OverlayMode::Always || result.PinnedBanner.has_value();
    return result;
  }
}
