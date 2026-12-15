#pragma once
#include "SharedIncludes.h"
#include "Device/DeviceData.h"

//Where the readings stand against the warning thresholds and the device's limits, and how far the alarm's actions got.
//The tray app decides it; the widget shows it.
namespace WireBar::Alerts
{
  enum class AlertLevel : uint8_t
  {
    Normal,
    Warning, //above a warning threshold for the warning delay
    Alarm //above a device limit, or the device reports a fault
  };

  enum class AlertCause : uint8_t
  {
    None,
    Power,
    TotalCurrent,
    WireCurrent,
    Temperature,
    CurrentImbalance, //only from the device's fault bits
    ChipTemperature //only from the device's fault bits
  };

  //Sent by a client, from the widget's buttons
  enum class AlertCommand : uint8_t
  {
    None,
    CloseNow,
    Mute,
    DismissWarning
  };

  struct AlertState
  {
    AlertLevel Level = AlertLevel::Normal;
    AlertCause Cause = AlertCause::None;
    uint8_t Pin = 0; //of the wire, for WireCurrent
    float Value = 0.f; //of the cause, in its unit
    float Threshold = 0.f; //the warning threshold or the limit it is above
    float Duration = 0.f; //s it has been above it

    //Alarm
    bool IsSoundOn = false;
    bool IsMuted = false;
    bool IsSimulated = false; //actions are only logged

    //The steps' times from when the limit was first exceeded, NaN for those turned off
    float CloseAt = std::numeric_limits<float>::quiet_NaN();
    float KillAt = std::numeric_limits<float>::quiet_NaN();
    float ShutdownAt = std::numeric_limits<float>::quiet_NaN();

    std::string TargetName; //"Cyberpunk2077.exe", empty if no app was found to close
    uint32_t TargetProcessId = 0;
    bool IsCloseRequested = false;
    bool IsKilled = false;
    bool IsTargetGone = false;
    bool IsShutdownStarted = false;

    //Warning
    bool CanDismiss = false;
  };

  //"W", "A", "°C"
  std::string_view GetCauseUnit(AlertCause cause);
}
