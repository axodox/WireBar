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

  vector<uint8_t> Serialize(const AlertStateMessage& message)
  {
    memory_stream stream;
    stream.write(MessageType::AlertState);
    stream.write(message.Level);
    stream.write(message.Cause);
    stream.write(message.Pin);
    stream.write(message.Value);
    stream.write(message.Threshold);
    stream.write(message.Duration);
    stream.write(message.IsSoundOn);
    stream.write(message.IsMuted);
    stream.write(message.IsSimulated);
    stream.write(message.CloseAt);
    stream.write(message.KillAt);
    stream.write(message.ShutdownAt);
    stream.write(message.TargetName);
    stream.write(message.TargetProcessId);
    stream.write(message.IsCloseRequested);
    stream.write(message.IsKilled);
    stream.write(message.IsTargetGone);
    stream.write(message.IsShutdownStarted);
    stream.write(message.CanDismiss);
    return move(stream).as_vector();
  }

  vector<uint8_t> Serialize(AlertCommandMessage message)
  {
    memory_stream stream;
    stream.write(MessageType::AlertCommand);
    stream.write(message);
    return move(stream).as_vector();
  }

  vector<uint8_t> Serialize(const NoticeMessage& message)
  {
    memory_stream stream;
    stream.write(MessageType::Notice);
    stream.write(message.IsProtectedShown);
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

  AlertStateMessage DeserializeAlertState(span<const uint8_t> message)
  {
    auto stream = OpenMessage(message);

    AlertStateMessage result;
    stream.read(result.Level);
    stream.read(result.Cause);
    stream.read(result.Pin);
    stream.read(result.Value);
    stream.read(result.Threshold);
    stream.read(result.Duration);
    stream.read(result.IsSoundOn);
    stream.read(result.IsMuted);
    stream.read(result.IsSimulated);
    stream.read(result.CloseAt);
    stream.read(result.KillAt);
    stream.read(result.ShutdownAt);
    stream.read(result.TargetName);
    stream.read(result.TargetProcessId);
    stream.read(result.IsCloseRequested);
    stream.read(result.IsKilled);
    stream.read(result.IsTargetGone);
    stream.read(result.IsShutdownStarted);
    stream.read(result.CanDismiss);
    return result;
  }

  vector<uint8_t> Serialize(TermsCommand message)
  {
    memory_stream stream;
    stream.write(MessageType::TermsCommand);
    stream.write(message);
    return move(stream).as_vector();
  }

  TermsCommand DeserializeTermsCommand(span<const uint8_t> message)
  {
    auto stream = OpenMessage(message);

    TermsCommand result = TermsCommand::None;
    stream.read(result);
    return result;
  }

  AlertCommandMessage DeserializeAlertCommand(span<const uint8_t> message)
  {
    auto stream = OpenMessage(message);

    AlertCommandMessage result;
    stream.read(result);
    return result;
  }

  NoticeMessage DeserializeNotice(span<const uint8_t> message)
  {
    auto stream = OpenMessage(message);

    NoticeMessage result;
    stream.read(result.IsProtectedShown);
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
