#include "pch.h"
#include "LiveLink.h"
#include "Ipc/PipeNames.h"

using namespace Axodox::Infrastructure;
using namespace std;
using namespace WireBar::Ipc;

namespace WireBar
{
  LiveLink::LiveLink() :
    ConnectionChanged(_events),
    ReadingReceived(_events),
    SnapshotRequested(_events)
  { }

  void LiveLink::Start(string_view role)
  {
    lock_guard lock(_mutex);
    if (_client) return;

    _role = role;
    _client = make_unique<PipeClient>(GetLocalPipePath(PipeName));
    _connectedSubscription = _client->Connected({ this, &LiveLink::OnConnected });
    _disconnectedSubscription = _client->Disconnected({ this, &LiveLink::OnDisconnected });
    _messageReceivedSubscription = _client->MessageReceived({ this, &LiveLink::OnMessageReceived });
    _client->Open();
  }

  bool LiveLink::IsConnected() const
  {
    lock_guard lock(_mutex);
    return _client && _client->IsConnected();
  }

  optional<ReadingMessage> LiveLink::LastReading() const
  {
    lock_guard lock(_mutex);
    return _lastReading;
  }

  void LiveLink::OnConnected(PipeClient* sender)
  {
    sender->Send(Serialize(HelloMessage{ .ProcessId = GetCurrentProcessId(), .Role = _role }));
    _events.raise(ConnectionChanged, this, true);
  }

  void LiveLink::OnDisconnected(PipeClient* /*sender*/)
  {
    _events.raise(ConnectionChanged, this, false);
  }

  void LiveLink::OnMessageReceived(PipeClient* /*sender*/, span<const uint8_t> message)
  {
    switch (GetMessageType(message))
    {
    case MessageType::Reading:
    {
      auto reading = DeserializeReading(message);
      {
        lock_guard lock(_mutex);
        _lastReading = reading;
      }
      _events.raise(ReadingReceived, this, reading);
      break;
    }
    case MessageType::SnapshotRequest:
      _logger.log(log_severity::information, "Snapshot requested.");
      _events.raise(SnapshotRequested, this);
      break;
    default:
      break;
    }
  }
}
