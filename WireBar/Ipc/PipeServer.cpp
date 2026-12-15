#include "pch.h"
#include "PipeServer.h"

using namespace Axodox::Infrastructure;
using namespace Axodox::Threading;
using namespace std;
using namespace winrt;

namespace
{
  PSECURITY_DESCRIPTOR ParseDescriptor(wstring_view descriptor)
  {
    PSECURITY_DESCRIPTOR result = nullptr;
    check_bool(ConvertStringSecurityDescriptorToSecurityDescriptorW(wstring(descriptor).c_str(), SDDL_REVISION_1, &result, nullptr));
    return result;
  }
}

namespace WireBar::Ipc
{
  PipeServer::PipeServer(wstring path, wstring_view descriptor) :
    ClientConnected(_events),
    MessageReceived(_events),
    _path(move(path)),
    _descriptor(ParseDescriptor(descriptor), &LocalFree),
    _exitEvent(check_pointer(CreateEventW(nullptr, true, false, nullptr)))
  {
    _attributes.nLength = sizeof(_attributes);
    _attributes.lpSecurityDescriptor = _descriptor.get();
    _attributes.bInheritHandle = false;
  }

  void PipeServer::Open()
  {
    if (_thread.joinable()) return;
    _thread = thread([this] { Listen(); });
  }

  PipeServer::~PipeServer()
  {
    SetEvent(_exitEvent.get());
    if (_thread.joinable()) _thread.join();

    vector<unique_ptr<PipeChannel>> clients;
    {
      lock_guard lock(_mutex);
      clients = move(_clients);
    }
  }

  size_t PipeServer::ClientCount() const
  {
    lock_guard lock(_mutex);
    return size_t(ranges::count_if(_clients, [](auto& client) { return client->IsConnected(); }));
  }

  void PipeServer::Broadcast(span<const uint8_t> message)
  {
    //Destroying a channel waits for its reader, which may itself be waiting for the lock, so it happens after unlocking
    auto disconnectedClients = TakeDisconnectedClients();

    lock_guard lock(_mutex);
    for (auto& client : _clients)
    {
      client->Send(message);
    }
  }

  void PipeServer::Listen()
  {
    set_thread_name("* pipe server");

    handle connectEvent{ check_pointer(CreateEventW(nullptr, true, false, nullptr)) };

    auto isFirst = true;
    while (WaitForSingleObject(_exitEvent.get(), 0) != WAIT_OBJECT_0)
    {
      auto pipe = CreateInstance(isFirst);
      if (!pipe)
      {
        _logger.log(log_severity::error, "Creating the pipe failed: {}.", GetLastError());
        WaitForSingleObject(_exitEvent.get(), _retryInterval);
        continue;
      }

      if (isFirst) _logger.log(log_severity::information, L"Listening on {}.", _path);
      isFirst = false;

      OVERLAPPED overlapped{};
      overlapped.hEvent = connectEvent.get();
      ResetEvent(connectEvent.get());

      auto error = ConnectNamedPipe(pipe.get(), &overlapped) ? ERROR_SUCCESS : GetLastError();
      if (error == ERROR_IO_PENDING)
      {
        HANDLE handles[] = { connectEvent.get(), _exitEvent.get() };
        if (WaitForMultipleObjects(2, handles, false, INFINITE) != WAIT_OBJECT_0)
        {
          DWORD ignored;
          CancelIoEx(pipe.get(), &overlapped);
          GetOverlappedResult(pipe.get(), &overlapped, &ignored, true);
          break;
        }

        DWORD ignored;
        error = GetOverlappedResult(pipe.get(), &overlapped, &ignored, false) ? ERROR_SUCCESS : GetLastError();
      }
      else if (error == ERROR_PIPE_CONNECTED)
      {
        error = ERROR_SUCCESS;
      }

      if (error != ERROR_SUCCESS)
      {
        _logger.log(log_severity::warning, "Accepting a client failed: {}.", error);
        continue;
      }

      ULONG processId = 0;
      GetNamedPipeClientProcessId(pipe.get(), &processId);
      _logger.log(log_severity::information, "Client connected, process {}.", processId);

      auto channel = make_unique<PipeChannel>(move(pipe));
      channel->MessageReceived(no_revoke, [this](PipeChannel* sender, span<const uint8_t> message) {
        _events.raise(MessageReceived, sender, message);
      });

      auto client = channel.get();
      auto disconnectedClients = TakeDisconnectedClients();
      {
        lock_guard lock(_mutex);
        _clients.push_back(move(channel));
      }

      _events.raise(ClientConnected, this, client);
    }
  }

  file_handle PipeServer::CreateInstance(bool isFirst)
  {
    DWORD openMode = PIPE_ACCESS_DUPLEX | FILE_FLAG_OVERLAPPED;
    if (isFirst) openMode |= FILE_FLAG_FIRST_PIPE_INSTANCE;

    return file_handle{ CreateNamedPipeW(
      _path.c_str(),
      openMode,
      PIPE_TYPE_MESSAGE | PIPE_READMODE_MESSAGE | PIPE_WAIT | PIPE_REJECT_REMOTE_CLIENTS,
      PIPE_UNLIMITED_INSTANCES,
      _bufferSize,
      _bufferSize,
      0,
      &_attributes) };
  }

  vector<unique_ptr<PipeChannel>> PipeServer::TakeDisconnectedClients()
  {
    vector<unique_ptr<PipeChannel>> result;

    lock_guard lock(_mutex);
    for (auto& client : _clients)
    {
      if (!client->IsConnected()) result.push_back(move(client));
    }
    erase(_clients, nullptr);
    return result;
  }
}
