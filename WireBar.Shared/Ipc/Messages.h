#pragma once
#include "SharedIncludes.h"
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
    SnapshotRequest,
    Settings,
    LimitsRequest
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

  MessageType GetMessageType(std::span<const uint8_t> message);

  std::vector<uint8_t> Serialize(const HelloMessage& message);
  std::vector<uint8_t> Serialize(const DeviceStateMessage& message);
  std::vector<uint8_t> Serialize(const ReadingMessage& message);
  std::vector<uint8_t> Serialize(const SettingsMessage& message);
  std::vector<uint8_t> SerializeSnapshotRequest();
  std::vector<uint8_t> SerializeLimitsRequest(); //by a client, to have the device's limits read again

  HelloMessage DeserializeHello(std::span<const uint8_t> message);
  DeviceStateMessage DeserializeDeviceState(std::span<const uint8_t> message);
  ReadingMessage DeserializeReading(std::span<const uint8_t> message);

  //Values out of range are corrected, see UserSettings::Validate
  SettingsMessage DeserializeSettings(std::span<const uint8_t> message);
}
