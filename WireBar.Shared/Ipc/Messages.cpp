#include "pch.h"
#include "Messages.h"

using namespace Axodox::Json;
using namespace Axodox::Storage;
using namespace std;
using namespace WireBar::Device;

namespace
{
  using namespace WireBar::Ipc;

  array_stream OpenMessage(span<const uint8_t> message)
  {
    array_stream stream{ message };
    MessageType type;
    stream.read(type);
    return stream;
  }
}

namespace WireBar::Ipc
{
  MessageType GetMessageType(span<const uint8_t> message)
  {
    return message.empty() ? MessageType::Unknown : MessageType(message[0]);
  }

  vector<uint8_t> Serialize(const HelloMessage& message)
  {
    memory_stream stream;
    stream.write(MessageType::Hello);
    stream.write(message.ProcessId);
    stream.write(message.Role);
    return move(stream).as_vector();
  }

  vector<uint8_t> Serialize(const DeviceStateMessage& message)
  {
    memory_stream stream;
    stream.write(MessageType::DeviceState);
    stream.write(message.IsConnected);
    stream.write(message.HasDevice);
    stream.write(message.Device.Model);
    stream.write(message.Device.FirmwareVersion);
    stream.write(message.Device.ConfigVersion);
    stream.write(message.Device.Port);
    stream.write(message.Limits);
    return move(stream).as_vector();
  }

  vector<uint8_t> Serialize(const ReadingMessage& message)
  {
    memory_stream stream;
    stream.write(MessageType::Reading);
    stream.write(message.Sequence);
    stream.write(message.Sensors);
    return move(stream).as_vector();
  }

  vector<uint8_t> Serialize(const SettingsMessage& message)
  {
    memory_stream stream;
    stream.write(MessageType::Settings);
    stream.write(stringify_json(message));
    return move(stream).as_vector();
  }

  vector<uint8_t> SerializeSnapshotRequest()
  {
    memory_stream stream;
    stream.write(MessageType::SnapshotRequest);
    return move(stream).as_vector();
  }

  vector<uint8_t> SerializeLimitsRequest()
  {
    memory_stream stream;
    stream.write(MessageType::LimitsRequest);
    return move(stream).as_vector();
  }

  HelloMessage DeserializeHello(span<const uint8_t> message)
  {
    auto stream = OpenMessage(message);

    HelloMessage result;
    stream.read(result.ProcessId);
    stream.read(result.Role);
    return result;
  }

  DeviceStateMessage DeserializeDeviceState(span<const uint8_t> message)
  {
    auto stream = OpenMessage(message);

    DeviceStateMessage result;
    stream.read(result.IsConnected);
    stream.read(result.HasDevice);
    stream.read(result.Device.Model);
    stream.read(result.Device.FirmwareVersion);
    stream.read(result.Device.ConfigVersion);
    stream.read(result.Device.Port);
    stream.read(result.Limits);
    return result;
  }

  ReadingMessage DeserializeReading(span<const uint8_t> message)
  {
    auto stream = OpenMessage(message);

    ReadingMessage result;
    stream.read(result.Sequence);
    stream.read(result.Sensors);
    return result;
  }

  SettingsMessage DeserializeSettings(span<const uint8_t> message)
  {
    auto stream = OpenMessage(message);

    string json;
    stream.read(json);

    auto result = try_parse_json<SettingsMessage>(json).value_or(SettingsMessage{});
    result.Validate();
    return result;
  }
}
