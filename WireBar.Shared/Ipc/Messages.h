#pragma once
#include "SharedIncludes.h"

namespace WireBar::Ipc
{
  enum class MessageType : uint8_t
  {
    Unknown,
    Hello,
    Reading,
    SnapshotRequest
  };

  //Sent by a client once it is connected
  struct HelloMessage
  {
    uint32_t ProcessId = 0;
    std::string Role;
  };

  //Spike: a stand-in for the device readings
  struct ReadingMessage
  {
    uint32_t Sequence = 0;
    float Power = 0.f;
  };

  MessageType GetMessageType(std::span<const uint8_t> message);

  std::vector<uint8_t> Serialize(const HelloMessage& message);
  std::vector<uint8_t> Serialize(const ReadingMessage& message);
  std::vector<uint8_t> SerializeSnapshotRequest();

  HelloMessage DeserializeHello(std::span<const uint8_t> message);
  ReadingMessage DeserializeReading(std::span<const uint8_t> message);
}
