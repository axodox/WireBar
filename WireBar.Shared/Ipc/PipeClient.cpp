#include "pch.h"
#include "PipeClient.h"

using namespace Axodox::Infrastructure;
using namespace Axodox::Threading;
using namespace std;
using namespace winrt;

namespace WireBar::Ipc
{
  PipeClient::PipeClient(wstring path) :
    Connected(_events),
    MessageReceived(_events),
    Disconnected(_events),
    _path(move(path)),
    _exitEvent(check_pointer(CreateEventW(nullptr, true, false, nullptr))),
    _disconnectedEvent(check_pointer(CreateEventW(nullptr, false, false, nullptr)))
  { }

  void PipeClient::Open()
  {
    if (_thread.joinable()) return;
    _thread = thread([this] { Run(); });
  }

  PipeClient::~PipeClient()
  {
    SetEvent(_exitEvent.get());
    if (_thread.joinable()) _thread.join();
  }

  bool PipeClient::IsConnected() const
  {
    lock_guard lock(_mutex);
    return _channel && _channel->IsConnected();
  }

  bool PipeClient::Send(span<const uint8_t> message)
  {
    lock_guard lock(_mutex);
    return _channel && _channel->Send(message);
  }

  void PipeClient::Run()
  {
    set_thread_name("* pipe client");

    DWORD lastError = ERROR_SUCCESS;
    while (WaitForSingleObject(_exitEvent.get(), 0) != WAIT_OBJECT_0)
    {
      DWORD error;
      auto pipe = TryOpen(error);
      if (!pipe)
      {
        //Logged once per kind of failure, as it repeats every second while the server is away
        if (error != lastError)
        {
          _logger.log(log_severity::information, L"Connecting to {} failed: {}.", _path, error);
          lastError = error;
        }

        if (error == ERROR_PIPE_BUSY) WaitNamedPipeW(_path.c_str(), _retryInterval);
        else WaitForSingleObject(_exitEvent.get(), _retryInterval);
        continue;
      }

      lastError = ERROR_SUCCESS;
      _logger.log(log_severity::information, L"Connected to {}.", _path);

      {
        auto channel = make_unique<PipeChannel>(move(pipe));
        channel->MessageReceived(no_revoke, [this](PipeChannel*, span<const uint8_t> message) {
          _events.raise(MessageReceived, this, message);
        });
        channel->Disconnected(no_revoke, [this](PipeChannel*) {
          SetEvent(_disconnectedEvent.get());
        });

        lock_guard lock(_mutex);
        _channel = move(channel);
      }
      _events.raise(Connected, this);

      HANDLE handles[] = { _disconnectedEvent.get(), _exitEvent.get() };
      WaitForMultipleObjects(2, handles, false, INFINITE);

      unique_ptr<PipeChannel> channel;
      {
        lock_guard lock(_mutex);
        channel = move(_channel);
      }
      channel.reset();

      _logger.log(log_severity::information, "Disconnected.");
      _events.raise(Disconnected, this);
    }
  }

  file_handle PipeClient::TryOpen(DWORD& error) const
  {
    CREATEFILE2_EXTENDED_PARAMETERS parameters{};
    parameters.dwSize = sizeof(parameters);
    parameters.dwFileFlags = FILE_FLAG_OVERLAPPED;
    parameters.dwSecurityQosFlags = SECURITY_SQOS_PRESENT | SECURITY_IDENTIFICATION;

    file_handle pipe{ CreateFile2(_path.c_str(), GENERIC_READ | GENERIC_WRITE, 0, OPEN_EXISTING, &parameters) };
    if (!pipe)
    {
      error = GetLastError();
      return {};
    }

    DWORD mode = PIPE_READMODE_MESSAGE;
    if (!SetNamedPipeHandleState(pipe.get(), &mode, nullptr, nullptr))
    {
      error = GetLastError();
      return {};
    }

    error = ERROR_SUCCESS;
    return pipe;
  }
}
