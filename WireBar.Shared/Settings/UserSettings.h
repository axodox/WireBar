#pragma once
#include "SharedIncludes.h"
#include "Device/DeviceData.h"

//The user's choices. The tray app keeps them in settings.json, acts on them, and shares them with the widget and the
//settings pages, which send it their changes.
namespace WireBar::Settings
{
  named_enum(OverlayMode,
    Always,
    Ambient //hidden until a warning or alarm, or briefly when a game starts
  );

  named_enum(AppToClose,
    HighestGpuUsage,
    ForegroundApp
  );

  struct UserSettings : public Axodox::Json::json_object_base
  {
    //Pinned overlay
    Axodox::Json::json_property<OverlayMode> Overlay;
    Axodox::Json::json_property<bool> ShowProtectedNotice;
    Axodox::Json::json_property<float> NoticeGpuLoad; //%
    Axodox::Json::json_property<float> NoticeLoadDuration; //s
    Axodox::Json::json_property<float> NoticeShowDuration; //s
    Axodox::Json::json_property<float> NoticeRearmDuration; //s below RearmGpuLoad
    Axodox::Json::json_property<uint32_t> OverlayOpacity; //of its background, %

    //Warnings, below the device's limits; empty ones follow the limits, see GetWarningThresholds
    Axodox::Json::json_property<std::optional<float>> WarningPower; //W
    Axodox::Json::json_property<std::optional<float>> WarningTotalCurrent; //A
    Axodox::Json::json_property<std::optional<float>> WarningWireCurrent; //A
    Axodox::Json::json_property<std::optional<float>> WarningTemperature; //°C
    Axodox::Json::json_property<float> WarningDelay; //s a reading must stay above to warn
    Axodox::Json::json_property<bool> AllowDismissingWarnings;

    //Notifications
    Axodox::Json::json_property<bool> ShowToasts;
    Axodox::Json::json_property<bool> WarnOnDisconnect;

    //Refresh rates, ms
    Axodox::Json::json_property<uint32_t> ReadInterval;
    Axodox::Json::json_property<uint32_t> AlertReadInterval;
    Axodox::Json::json_property<uint32_t> DisplayInterval;

    //The GPU whose load counts, by its PCI IDs; zeros pick the one with the most memory
    Axodox::Json::json_property<uint32_t> GpuVendorId;
    Axodox::Json::json_property<uint32_t> GpuDeviceId;

    //When a device limit is exceeded
    Axodox::Json::json_property<bool> SoundAlarm;
    Axodox::Json::json_property<bool> CloseApp; //off by default, like ShutDown: closing or killing an app loses its unsaved work
    Axodox::Json::json_property<float> CloseDelay; //s after the limit is exceeded
    Axodox::Json::json_property<float> KillDelay; //s after asking it to close
    Axodox::Json::json_property<AppToClose> CloseTarget;
    Axodox::Json::json_property<bool> ShutDown; //off by default: a forced shutdown loses unsaved work, so the user opts in
    Axodox::Json::json_property<std::optional<float>> ShutdownDelay; //s after the limit is exceeded; empty follows the device

    //Every reading saved to a CSV file on this PC (MeasurementLog); off by default
    Axodox::Json::json_property<bool> LogMeasurements;

    //The version of the terms the user accepted, 0 for none; only the tray app changes it, see TermsVersion
    Axodox::Json::json_property<uint32_t> AcceptedTerms;

    UserSettings();

    //Brings every value in range, so a hand-edited file or a client cannot set anything unsafe
    void Validate();
  };

  //The terms' version: raise it when their text changes, so everyone is asked to accept them again. Until they are
  //accepted, WireBar does not read the device nor act on anything.
  constexpr uint32_t TermsVersion = 1;

  inline bool HasAcceptedTerms(const UserSettings& settings)
  {
    return *settings.AcceptedTerms >= TermsVersion;
  }

  //The measurement log's folder, in the package's local folder
  constexpr wchar_t MeasurementLogFolder[] = L"Measurements";

  //Below this GPU load the "Protected" notice re-arms
  constexpr float RearmGpuLoad = 15.f;

  struct WarningThresholds
  {
    float Power = 0.f;
    float TotalCurrent = 0.f;
    float WireCurrent = 0.f;
    float Temperature = 0.f;
  };

  //The thresholds the device's limits suggest: zero where the limit is unknown
  WarningThresholds GetDefaultWarningThresholds(const Device::DeviceLimits& limits);

  //The thresholds in effect: the user's, or else the defaults
  WarningThresholds GetWarningThresholds(const UserSettings& settings, const Device::DeviceLimits& limits);

  float GetDefaultShutdownDelay(const Device::DeviceLimits& limits);
  float GetShutdownDelay(const UserSettings& settings, const Device::DeviceLimits& limits);
}
