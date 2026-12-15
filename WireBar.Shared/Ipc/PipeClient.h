#pragma once
#include "PipeChannel.h"

namespace WireBar::Ipc
{
  //Connects to a pipe server, and reconnects whenever the connection is lost, until destroyed
  class PipeClient
  {
    Axodox::Infrastructure::event_owner _events;

  public:
    explicit PipeClient(std::wstring path);
    ~PipeClient();

    PipeClient(const PipeClient&) = delete;
    PipeClient& operator=(const PipeClient&) = delete;

    //Starts connecting; subscribe to the events before
    void Open();

    bool IsConnected() const;
    bool Send(std::span<const uint8_t> message);

    //All raised on the client's threads
    Axodox::Infrastructure::event_publisher<PipeClient*> Connected;
    Axodox::Infrastructure::event_publisher<PipeClient*, std::span<const uint8_t>> MessageReceived;
    Axodox::Infrastructure::event_publisher<PipeClient*> Disconnected;

  private:
    inline static const Axodox::Infrastructure::logger _logger{ "PipeClient" };
    static constexpr DWORD _retryInterval = 1000;

    std::wstring _path;
    winrt::handle _exitEvent;
    winrt::handle _disconnectedEvent;
    mutable std::mutex _mutex;
    std::unique_ptr<PipeChannel> _channel;
    std::thread _thread;

    void Run();
    winrt::file_handle TryOpen(DWORD& error) const;
  };
}
