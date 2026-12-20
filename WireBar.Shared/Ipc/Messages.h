#pragma once
#include "SharedIncludes.h"
#include "Alerts/AlertData.h"
#include "Device/DeviceData.h"
#include "Settings/UserSettings.h"

//The pipe's messages: a type byte, then the fields. Both ends are built together into the same package, so the
//trivially copyable structs travel as they are in memory.
namespace WireBar::Ipc
{
  enum class MessageType : uint8_t
  {
    Unknown,
    Hello,
    DeviceState,
    Reading,
    Settings,
    LimitsRequest,
    AlertState,
    AlertCommand,
    Notice,
    TermsCommand
  };

  //Sent by a client about the terms: to have the tray app show them, or for the terms window's buttons
  enum class TermsCommand : uint8_t
  {
    None,
    Show,
    Accept,
    Quit //only before they are accepted
  };

  //Sent by a client once it is connected; the tray app answers with the device's state and its last reading
  struct HelloMessage
  {
    uint32_t ProcessId = 0;
    std::string Role;
  };

  //Sent when the device connects or disconnects, and when its limits are read
  using DeviceStateMessage = Device::DeviceState;

  //Sent at each sensor read
  struct ReadingMessage
  {
    uint32_t Sequence = 0;
    Device::SensorReading Sensors;
  };

  //Sent by the tray app on hello and on every change; sent by a client to change them, as a whole
  using SettingsMessage = Settings::UserSettings;

  //Sent by the tray app when the alert changes, at every read while there is one, and on hello
  using AlertStateMessage = Alerts::AlertState;

  //Sent by a client for the widget's buttons
  using AlertCommandMessage = Alerts::AlertCommand;

  //Sent by the tray app when the "Protected" splash screen comes and goes, and on hello: in ambient mode, the pinned
  //widget shows itself briefly when a game starts
  struct NoticeMessage
  {
    bool IsProtectedShown = false;
  };

  MessageType GetMessageType(std::span<const uint8_t> message);

  std::vector<uint8_t> Serialize(const HelloMessage& message);
  std::vector<uint8_t> Serialize(const DeviceStateMessage& message);
  std::vector<uint8_t> Serialize(const ReadingMessage& message);
  std::vector<uint8_t> Serialize(const SettingsMessage& message);
  std::vector<uint8_t> Serialize(const AlertStateMessage& message);
  std::vector<uint8_t> Serialize(AlertCommandMessage message);
  std::vector<uint8_t> Serialize(const NoticeMessage& message);
  std::vector<uint8_t> Serialize(TermsCommand message);
  std::vector<uint8_t> SerializeLimitsRequest(); //by a client, to have the device's limits read again

  HelloMessage DeserializeHello(std::span<const uint8_t> message);
  DeviceStateMessage DeserializeDeviceState(std::span<const uint8_t> message);
  ReadingMessage DeserializeReading(std::span<const uint8_t> message);

  AlertStateMessage DeserializeAlertState(std::span<const uint8_t> message);
  AlertCommandMessage DeserializeAlertCommand(std::span<const uint8_t> message);
  NoticeMessage DeserializeNotice(std::span<const uint8_t> message);
  TermsCommand DeserializeTermsCommand(std::span<const uint8_t> message);

  //Values out of range are corrected, see UserSettings::Validate
  SettingsMessage DeserializeSettings(std::span<const uint8_t> message);
}
