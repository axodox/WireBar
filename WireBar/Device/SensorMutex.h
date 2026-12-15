#pragma once

namespace WireBar::Device
{
  //The device is busy: another program (the official app, HWiNFO) is talking to it
  class DeviceBusyError : public std::runtime_error
  {
  public:
    DeviceBusyError() : std::runtime_error("Another program is using the device.") { }
  };

  //Global\Access_USB_Sensors, which the official app, HWiNFO and other sensor tools hold while they have a sensor's port
  //open, so that they can take turns; owned by the thread which locks it
  class SensorMutex
  {
  public:
    SensorMutex();

    //Throws DeviceBusyError if the mutex is not free within the timeout
    void Lock(std::chrono::milliseconds timeout);
    void Unlock();

  private:
    inline static const Axodox::Infrastructure::logger _logger{ "SensorMutex" };

    winrt::handle _mutex;
  };

  //Holds the sensor mutex for its lifetime
  class SensorMutexLock
  {
  public:
    SensorMutexLock(SensorMutex& mutex, std::chrono::milliseconds timeout);
    ~SensorMutexLock();

    SensorMutexLock(const SensorMutexLock&) = delete;
    SensorMutexLock& operator=(const SensorMutexLock&) = delete;

  private:
    SensorMutex& _mutex;
  };
}
