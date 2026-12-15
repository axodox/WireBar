#pragma once
#include "SharedIncludes.h"

namespace WireBar::Ipc
{
  //A connected end of a message-mode pipe opened for overlapped I/O: it reads on its own thread and writes from any
  //thread. It does not reconnect: once disconnected, it stays so.
  class PipeChannel
  {
    Axodox::Infrastructure::event_owner _events;

  public:
    explicit PipeChannel(winrt::file_handle&& pipe);
    ~PipeChannel();

    PipeChannel(const PipeChannel&) = delete;
    PipeChannel& operator=(const PipeChannel&) = delete;

    bool IsConnected() const;

    //Returns false if the message could not be written in time, which disconnects the channel
    bool Send(std::span<const uint8_t> message);

    //Raised on the reader thread; the span is only valid during the handler
    Axodox::Infrastructure::event_publisher<PipeChannel*, std::span<const uint8_t>> MessageReceived;

    //Raised on the reader thread when the other end goes away; the handler must not destroy the channel
    Axodox::Infrastructure::event_publisher<PipeChannel*> Disconnected;

  private:
    inline static const Axodox::Infrastructure::logger _logger{ "PipeChannel" };
    static constexpr size_t _bufferSize = 64 * 1024;
    static constexpr DWORD _writeTimeout = 1000;

    winrt::file_handle _pipe;
    winrt::handle _exitEvent;
    winrt::handle _writeEvent;
    std::mutex _writeMutex;
    std::atomic_bool _isConnected = true;
    std::thread _reader;

    void Read();
    bool ReadMessage(std::vector<uint8_t>& message, HANDLE readEvent);
    void Disconnect();
  };
}
