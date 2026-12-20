#include "pch.h"
#include "LiveLink.h"
#include "Ipc/PipeNames.h"

using namespace Axodox::Infrastructure;
using namespace std;
using namespace WireBar::Ipc;

namespace WireBar
{
  LiveLink::LiveLink() :
    StateChanged(_events),
    ReadingReceived(_events)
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

  LiveState LiveLink::State() const
  {
    lock_guard lock(_mutex);
    return _state;
  }

  bool LiveLink::ChangeSettings(const Settings::UserSettings& settings)
  {
    auto client = Client();
    return client && client->Send(Serialize(settings));
  }

  void LiveLink::RequestLimits()
  {
    if (auto client = Client()) client->Send(SerializeLimitsRequest());
  }

  void LiveLink::SendAlertCommand(Alerts::AlertCommand command)
  {
    if (auto client = Client()) client->Send(Serialize(command));
  }

  void LiveLink::SendTermsCommand(TermsCommand command)
  {
    if (auto client = Client()) client->Send(Serialize(command));
  }

  PipeClient* LiveLink::Client() const
  {
    //Set once and kept for the process's life; sent to without the lock, which the client's events take
    lock_guard lock(_mutex);
    return _client.get();
  }

  void LiveLink::OnConnected(PipeClient* sender)
  {
    {
      lock_guard lock(_mutex);
      _state.IsLinked = true;
    }

    sender->Send(Serialize(HelloMessage{ .ProcessId = GetCurrentProcessId(), .Role = _role }));
    _events.raise(StateChanged, this);
  }

  void LiveLink::OnDisconnected(PipeClient* /*sender*/)
  {
    //Without the tray app, nothing is known of the device
    {
      lock_guard lock(_mutex);
      _state.IsLinked = false;
      _state.Device.IsConnected = false;
      _state.Reading.reset();
      _state.Alert = {};
      _state.IsProtectedNoticeShown = false;
    }

    _events.raise(StateChanged, this);
  }

  void LiveLink::OnMessageReceived(PipeClient* /*sender*/, span<const uint8_t> message)
  {
    switch (GetMessageType(message))
    {
    case MessageType::DeviceState:
    {
      auto device = DeserializeDeviceState(message);
      {
        lock_guard lock(_mutex);
        _state.Device = device;
        if (!device.IsConnected) _state.Reading.reset();
      }
      _events.raise(StateChanged, this);
      break;
    }
    case MessageType::Reading:
    {
      auto reading = DeserializeReading(message);
      {
        lock_guard lock(_mutex);
        _state.Reading = reading;
      }
      _events.raise(ReadingReceived, this);
      break;
    }
    case MessageType::AlertState:
    {
      auto alert = DeserializeAlertState(message);
      {
        lock_guard lock(_mutex);
        _state.Alert = alert;
      }
      _events.raise(StateChanged, this);
      break;
    }
    case MessageType::Notice:
    {
      auto notice = DeserializeNotice(message);
      {
        lock_guard lock(_mutex);
        _state.IsProtectedNoticeShown = notice.IsProtectedShown;
      }
      _events.raise(StateChanged, this);
      break;
    }
    case MessageType::Settings:
    {
      auto settings = DeserializeSettings(message);
      {
        lock_guard lock(_mutex);
        _state.Settings = settings;
        _state.SettingsRevision++;
      }
      _events.raise(StateChanged, this);
      break;
    }
    default:
      break;
    }
  }
}
