#pragma once
#include "Device/DeviceData.h"
#include "SensorMutex.h"
#include "WireViewProtocol.h"

namespace WireBar::Device
{
  //A WireView on a COM port. As the official app does, each transaction holds the sensor mutex and opens the port only
  //for its own duration, so that the official app and HWiNFO can use the device in between. Not thread-safe: the
  //sensor mutex belongs to the thread which locks it.
  class WireViewDevice
  {
  public:
    //Checks the device's welcome message and reads what it is; throws if the port has no WireView
    WireViewDevice(SensorMutex& mutex, std::wstring port);

    const DeviceInfo& Info() const;

    SensorReading ReadSensors();
    DeviceLimits ReadLimits();

  private:
    inline static const Axodox::Infrastructure::logger _logger{ "WireViewDevice" };

    SensorMutex& _mutex;
    std::wstring _port;
    DeviceInfo _info;

    std::string ReadWelcome();
    std::vector<uint8_t> Transact(DeviceCommand command, size_t responseSize);
  };
}
