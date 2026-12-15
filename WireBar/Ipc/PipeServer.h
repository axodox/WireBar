#pragma once
#include "Ipc/PipeChannel.h"

namespace WireBar::Ipc
{
  //Accepts any number of clients on a message-mode pipe, created with the given security descriptor (SDDL)
  class PipeServer
  {
    Axodox::Infrastructure::event_owner _events;

  public:
    PipeServer(std::wstring path, std::wstring_view descriptor);
    ~PipeServer();

    PipeServer(const PipeServer&) = delete;
    PipeServer& operator=(const PipeServer&) = delete;

    //Starts listening; subscribe to the events before
    void Open();

    size_t ClientCount() const;
    void Broadcast(std::span<const uint8_t> message);

    //Raised on the listener thread
    Axodox::Infrastructure::event_publisher<PipeServer*, PipeChannel*> ClientConnected;

    //Raised on the client's reader thread; the span is only valid during the handler
    Axodox::Infrastructure::event_publisher<PipeChannel*, std::span<const uint8_t>> MessageReceived;

  private:
    inline static const Axodox::Infrastructure::logger _logger{ "PipeServer" };
    static constexpr DWORD _bufferSize = 64 * 1024;
    static constexpr DWORD _retryInterval = 1000;

    std::wstring _path;
    std::unique_ptr<void, decltype(&LocalFree)> _descriptor;
    SECURITY_ATTRIBUTES _attributes{};
    winrt::handle _exitEvent;
    mutable std::mutex _mutex;
    std::vector<std::unique_ptr<PipeChannel>> _clients;
    std::thread _thread;

    void Listen();
    winrt::file_handle CreateInstance(bool isFirst);
    std::vector<std::unique_ptr<PipeChannel>> TakeDisconnectedClients();
  };
}
