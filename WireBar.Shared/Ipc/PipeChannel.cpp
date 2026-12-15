#include "pch.h"
#include "PipeChannel.h"

using namespace Axodox::Infrastructure;
using namespace std;
using namespace winrt;

namespace WireBar::Ipc
{
  PipeChannel::PipeChannel(file_handle&& pipe) :
    MessageReceived(_events),
    Disconnected(_events),
    _pipe(move(pipe)),
    _exitEvent(check_pointer(CreateEventW(nullptr, true, false, nullptr))),
    _writeEvent(check_pointer(CreateEventW(nullptr, true, false, nullptr))),
    _reader([this] { Read(); })
  { }

  PipeChannel::~PipeChannel()
  {
    SetEvent(_exitEvent.get());
    if (_reader.joinable()) _reader.join();

    lock_guard lock(_writeMutex);
    _pipe.close();
  }

  bool PipeChannel::IsConnected() const
  {
    return _isConnected;
  }

  bool PipeChannel::Send(span<const uint8_t> message)
  {
    lock_guard lock(_writeMutex);
    if (!_isConnected) return false;

    OVERLAPPED overlapped{};
    overlapped.hEvent = _writeEvent.get();
    ResetEvent(_writeEvent.get());

    if (!WriteFile(_pipe.get(), message.data(), DWORD(message.size()), nullptr, &overlapped) && GetLastError() != ERROR_IO_PENDING)
    {
      _logger.log(log_severity::warning, "Writing failed: {}.", GetLastError());
      Disconnect();
      return false;
    }

    //A reader which stopped reading must not block the writer forever
    if (WaitForSingleObject(_writeEvent.get(), _writeTimeout) != WAIT_OBJECT_0)
    {
      CancelIoEx(_pipe.get(), &overlapped);
      DWORD ignored;
      GetOverlappedResult(_pipe.get(), &overlapped, &ignored, true);
      _logger.log(log_severity::warning, "Writing timed out.");
      Disconnect();
      return false;
    }

    DWORD written = 0;
    if (!GetOverlappedResult(_pipe.get(), &overlapped, &written, false) || written != message.size())
    {
      _logger.log(log_severity::warning, "Writing failed: {}.", GetLastError());
      Disconnect();
      return false;
    }

    return true;
  }

  void PipeChannel::Read()
  {
    handle readEvent{ check_pointer(CreateEventW(nullptr, true, false, nullptr)) };

    vector<uint8_t> message;
    while (ReadMessage(message, readEvent.get()))
    {
      //Empty messages are not delivered
      if (message.empty()) continue;

      try
      {
        _events.raise(MessageReceived, this, span<const uint8_t>(message));
      }
      catch (...)
      {
        _logger.log(log_severity::error, "Handling a message failed.");
      }
    }

    Disconnect();
    _events.raise(Disconnected, this);
  }

  bool PipeChannel::ReadMessage(vector<uint8_t>& message, HANDLE readEvent)
  {
    message.clear();

    vector<uint8_t> buffer(_bufferSize);
    while (true)
    {
      OVERLAPPED overlapped{};
      overlapped.hEvent = readEvent;
      ResetEvent(readEvent);

      DWORD length = 0;
      auto isRead = ReadFile(_pipe.get(), buffer.data(), DWORD(buffer.size()), nullptr, &overlapped);
      auto error = isRead ? ERROR_SUCCESS : GetLastError();

      if (error == ERROR_IO_PENDING || error == ERROR_SUCCESS || error == ERROR_MORE_DATA)
      {
        HANDLE handles[] = { readEvent, _exitEvent.get() };
        if (WaitForMultipleObjects(2, handles, false, INFINITE) != WAIT_OBJECT_0)
        {
          CancelIoEx(_pipe.get(), &overlapped);
          GetOverlappedResult(_pipe.get(), &overlapped, &length, true);
          return false;
        }

        error = GetOverlappedResult(_pipe.get(), &overlapped, &length, false) ? ERROR_SUCCESS : GetLastError();
      }

      switch (error)
      {
      case ERROR_SUCCESS:
        message.insert(message.end(), buffer.begin(), buffer.begin() + length);
        return true;
      case ERROR_MORE_DATA:
        message.insert(message.end(), buffer.begin(), buffer.begin() + length);
        break;
      case ERROR_BROKEN_PIPE:
      case ERROR_PIPE_NOT_CONNECTED:
      case ERROR_OPERATION_ABORTED:
        return false;
      default:
        _logger.log(log_severity::warning, "Reading failed: {}.", error);
        return false;
      }
    }
  }

  void PipeChannel::Disconnect()
  {
    if (_isConnected.exchange(false))
    {
      SetEvent(_exitEvent.get());
      CancelIoEx(_pipe.get(), nullptr);
    }
  }
}
