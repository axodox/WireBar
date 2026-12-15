#include "pch.h"
#include "Messages.h"

using namespace Axodox::Storage;
using namespace std;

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

  vector<uint8_t> Serialize(const ReadingMessage& message)
  {
    memory_stream stream;
    stream.write(MessageType::Reading);
    stream.write(message.Sequence);
    stream.write(message.Power);
    return move(stream).as_vector();
  }

  vector<uint8_t> SerializeSnapshotRequest()
  {
    memory_stream stream;
    stream.write(MessageType::SnapshotRequest);
    return move(stream).as_vector();
  }

  HelloMessage DeserializeHello(span<const uint8_t> message)
  {
    array_stream stream{ message };
    MessageType type;
    stream.read(type);

    HelloMessage result;
    stream.read(result.ProcessId);
    stream.read(result.Role);
    return result;
  }

  ReadingMessage DeserializeReading(span<const uint8_t> message)
  {
    array_stream stream{ message };
    MessageType type;
    stream.read(type);

    ReadingMessage result;
    stream.read(result.Sequence);
    stream.read(result.Power);
    return result;
  }
}
