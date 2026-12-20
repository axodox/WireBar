#include "pch.h"
#include "UserSettings.h"

using namespace std;
using namespace WireBar::Device;

namespace
{
  float RoundTo(float value, float step)
  {
    return round(value / step) * step;
  }

  void Clamp(Axodox::Json::json_property<float>& value, float minimum, float maximum)
  {
    *value = isnan(*value) ? minimum : clamp(*value, minimum, maximum);
  }

  void Clamp(Axodox::Json::json_property<uint32_t>& value, uint32_t minimum, uint32_t maximum)
  {
    *value = clamp(*value, minimum, maximum);
  }

  void Clamp(Axodox::Json::json_property<optional<float>>& value, float minimum, float maximum)
  {
    if (!value->has_value()) return;

    if (isnan(**value)) value->reset();
    else **value = clamp(**value, minimum, maximum);
  }
}

namespace WireBar::Settings
{
  UserSettings::UserSettings() :
    Overlay(this, "Overlay", OverlayMode::Always),
    ShowProtectedNotice(this, "ShowProtectedNotice", true),
    NoticeGpuLoad(this, "NoticeGpuLoad", 30.f),
    NoticeLoadDuration(this, "NoticeLoadDuration", 3.f),
    NoticeShowDuration(this, "NoticeShowDuration", 5.f),
    NoticeRearmDuration(this, "NoticeRearmDuration", 60.f),
    OverlayOpacity(this, "OverlayOpacity", 45),
    WarningPower(this, "WarningPower"),
    WarningTotalCurrent(this, "WarningTotalCurrent"),
    WarningWireCurrent(this, "WarningWireCurrent"),
    WarningTemperature(this, "WarningTemperature"),
    WarningDelay(this, "WarningDelay", 3.f),
    AllowDismissingWarnings(this, "AllowDismissingWarnings", false),
    ShowToasts(this, "ShowToasts", true),
    WarnOnDisconnect(this, "WarnOnDisconnect", true),
    ReadInterval(this, "ReadInterval", 1000),
    AlertReadInterval(this, "AlertReadInterval", 250),
    DisplayInterval(this, "DisplayInterval", 1000),
    GpuVendorId(this, "GpuVendorId", 0),
    GpuDeviceId(this, "GpuDeviceId", 0),
    SoundAlarm(this, "SoundAlarm", true),
    CloseApp(this, "CloseApp", false),
    CloseDelay(this, "CloseDelay", 4.f),
    KillDelay(this, "KillDelay", 4.f),
    CloseTarget(this, "CloseTarget", AppToClose::HighestGpuUsage),
    ShutDown(this, "ShutDown", false),
    ShutdownDelay(this, "ShutdownDelay"),
    LogMeasurements(this, "LogMeasurements", false),
    AcceptedTerms(this, "AcceptedTerms", 0)
  { }

  void UserSettings::Validate()
  {
    if (*Overlay != OverlayMode::Always && *Overlay != OverlayMode::Ambient) *Overlay = OverlayMode::Always;
    if (*CloseTarget != AppToClose::HighestGpuUsage && *CloseTarget != AppToClose::ForegroundApp) *CloseTarget = AppToClose::HighestGpuUsage;

    Clamp(NoticeGpuLoad, RearmGpuLoad, 100.f);
    Clamp(NoticeLoadDuration, 0.f, 60.f);
    Clamp(NoticeShowDuration, 1.f, 60.f);
    Clamp(NoticeRearmDuration, 0.f, 3600.f);
    Clamp(OverlayOpacity, 0, 100);

    Clamp(WarningPower, 0.f, 2000.f);
    Clamp(WarningTotalCurrent, 0.f, 200.f);
    Clamp(WarningWireCurrent, 0.f, 50.f);
    Clamp(WarningTemperature, 0.f, 150.f);
    Clamp(WarningDelay, 0.f, 60.f);

    //Slower reads than the device's own reaction would make the actions pointless
    Clamp(ReadInterval, 100, 5000);
    Clamp(AlertReadInterval, 100, *ReadInterval);
    Clamp(DisplayInterval, 100, 5000);

    Clamp(CloseDelay, 0.f, 60.f);
    Clamp(KillDelay, 0.f, 60.f);
    Clamp(ShutdownDelay, 0.f, 120.f);
  }

  WarningThresholds GetDefaultWarningThresholds(const DeviceLimits& limits)
  {
    return {
      .Power = RoundTo(limits.Power * 0.95f, 10.f),
      .TotalCurrent = RoundTo(limits.TotalCurrent * 0.95f, 1.f),
      .WireCurrent = RoundTo(limits.WireCurrent * 0.9f, 0.5f),
      .Temperature = limits.Temperature > 10.f ? limits.Temperature - 10.f : 0.f
    };
  }

  WarningThresholds GetWarningThresholds(const UserSettings& settings, const DeviceLimits& limits)
  {
    auto defaults = GetDefaultWarningThresholds(limits);
    return {
      .Power = settings.WarningPower->value_or(defaults.Power),
      .TotalCurrent = settings.WarningTotalCurrent->value_or(defaults.TotalCurrent),
      .WireCurrent = settings.WarningWireCurrent->value_or(defaults.WireCurrent),
      .Temperature = settings.WarningTemperature->value_or(defaults.Temperature)
    };
  }

  float GetDefaultShutdownDelay(const DeviceLimits& limits)
  {
    return limits.PowerOffDelay > 0.f ? limits.PowerOffDelay : 10.f;
  }

  float GetShutdownDelay(const UserSettings& settings, const DeviceLimits& limits)
  {
    return settings.ShutdownDelay->value_or(GetDefaultShutdownDelay(limits));
  }
}
