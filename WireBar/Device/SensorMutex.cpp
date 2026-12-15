#include "pch.h"
#include "SensorMutex.h"

using namespace Axodox::Infrastructure;
using namespace std;
using namespace std::chrono;
using namespace winrt;

namespace
{
  const wchar_t* const SensorMutexName = L"Global\\Access_USB_Sensors";
}

namespace WireBar::Device
{
  SensorMutex::SensorMutex()
  {
    _mutex.attach(CreateMutexW(nullptr, false, SensorMutexName));

    //A copy created by an elevated program may only be opened
    if (!_mutex && GetLastError() == ERROR_ACCESS_DENIED)
    {
      _mutex.attach(OpenMutexW(SYNCHRONIZE | MUTEX_MODIFY_STATE, false, SensorMutexName));
    }

    if (!_mutex)
    {
      _logger.log(log_severity::warning, "Cannot use {}, error {}: other sensor tools may collide with WireBar.", to_string(SensorMutexName), GetLastError());
    }
  }

  void SensorMutex::Lock(milliseconds timeout)
  {
    if (!_mutex) return;

    switch (WaitForSingleObject(_mutex.get(), DWORD(timeout.count())))
    {
    case WAIT_OBJECT_0:
      return;
    case WAIT_ABANDONED:
      //Its last owner exited without releasing it: it is ours now
      return;
    case WAIT_TIMEOUT:
      throw DeviceBusyError();
    default:
      throw_last_error();
    }
  }

  void SensorMutex::Unlock()
  {
    if (_mutex) ReleaseMutex(_mutex.get());
  }

  SensorMutexLock::SensorMutexLock(SensorMutex& mutex, milliseconds timeout) :
    _mutex(mutex)
  {
    _mutex.Lock(timeout);
  }

  SensorMutexLock::~SensorMutexLock()
  {
    _mutex.Unlock();
  }
}
