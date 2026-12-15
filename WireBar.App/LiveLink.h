#pragma once
#include "Ipc/Messages.h"
#include "Ipc/PipeClient.h"

namespace WireBar
{
  //The app's connection to the tray app, shared by every widget and window of the process
  class LiveLink
  {
    Axodox::Infrastructure::event_owner _events;

  public:
    LiveLink();

    //Connects, telling the tray app what this process is (e.g. GameBar or Window); later calls are ignored
    void Start(std::string_view role);

    bool IsConnected() const;
    std::optional<Ipc::ReadingMessage> LastReading() const;

    //All raised on the pipe's threads
    Axodox::Infrastructure::event_publisher<LiveLink*, bool> ConnectionChanged;
    Axodox::Infrastructure::event_publisher<LiveLink*, Ipc::ReadingMessage> ReadingReceived;
    Axodox::Infrastructure::event_publisher<LiveLink*> SnapshotRequested;

  private:
    inline static const Axodox::Infrastructure::logger _logger{ "LiveLink" };

    std::string _role;
    mutable std::mutex _mutex;
    std::optional<Ipc::ReadingMessage> _lastReading;
    std::unique_ptr<Ipc::PipeClient> _client;
    Axodox::Infrastructure::event_subscription _connectedSubscription;
    Axodox::Infrastructure::event_subscription _disconnectedSubscription;
    Axodox::Infrastructure::event_subscription _messageReceivedSubscription;

    void OnConnected(Ipc::PipeClient* sender);
    void OnDisconnected(Ipc::PipeClient* sender);
    void OnMessageReceived(Ipc::PipeClient* sender, std::span<const uint8_t> message);
  };
}
