#pragma once
#include "Ipc/Messages.h"
#include "Ipc/PipeClient.h"

namespace WireBar
{
  //What the app knows: whether it is linked to the tray app, the device's state, and the last reading
  struct LiveState
  {
    bool IsLinked = false;
    Device::DeviceState Device;
    std::optional<Ipc::ReadingMessage> Reading;
  };

  //The app's connection to the tray app, shared by every widget and window of the process
  class LiveLink
  {
    Axodox::Infrastructure::event_owner _events;

  public:
    LiveLink();

    //Connects, telling the tray app what this process is (e.g. GameBar or Window); later calls are ignored
    void Start(std::string_view role);

    LiveState State() const;

    //All raised on the pipe's threads; StateChanged for the link and the device, ReadingReceived for each reading
    Axodox::Infrastructure::event_publisher<LiveLink*> StateChanged;
    Axodox::Infrastructure::event_publisher<LiveLink*> ReadingReceived;
    Axodox::Infrastructure::event_publisher<LiveLink*> SnapshotRequested;

  private:
    inline static const Axodox::Infrastructure::logger _logger{ "LiveLink" };

    std::string _role;
    mutable std::mutex _mutex;
    LiveState _state;
    std::unique_ptr<Ipc::PipeClient> _client;
    Axodox::Infrastructure::event_subscription _connectedSubscription;
    Axodox::Infrastructure::event_subscription _disconnectedSubscription;
    Axodox::Infrastructure::event_subscription _messageReceivedSubscription;

    void OnConnected(Ipc::PipeClient* sender);
    void OnDisconnected(Ipc::PipeClient* sender);
    void OnMessageReceived(Ipc::PipeClient* sender, std::span<const uint8_t> message);
  };
}
