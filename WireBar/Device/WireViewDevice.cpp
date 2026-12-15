#include "pch.h"
#include "WireViewDevice.h"
#include "SerialPort.h"
#include "WireViewProtocol.h"

using namespace Axodox::Infrastructure;
using namespace std;
using namespace std::chrono;
using namespace winrt;

namespace
{
  constexpr milliseconds MutexTimeout = 2000ms;
  constexpr milliseconds ResponseTimeout = 1000ms;
}

namespace WireBar::Device
{
  WireViewDevice::WireViewDevice(SensorMutex& mutex, wstring port) :
    _mutex(mutex),
    _port(move(port))
  {
    _info.Port = to_string(_port);

    auto welcome = ReadWelcome();
    if (!welcome.starts_with(WelcomePrefix)) throw runtime_error(std::format("Not a WireView: '{}'.", welcome));

    auto vendorData = Transact(DeviceCommand::ReadVendorData, VendorDataSize);
    if (vendorData[0] != WireViewVendorId) throw runtime_error(std::format("Unknown vendor {}.", vendorData[0]));

    _info.Model = GetModel(vendorData[1]);
    if (_info.Model == DeviceModel::Unknown) throw runtime_error(std::format("Unknown product {}.", vendorData[1]));

    _info.FirmwareVersion = vendorData[2];
    _info.ConfigVersion = Transact(DeviceCommand::ReadConfig, ConfigHeaderSize)[2];

    _logger.log(log_severity::information, "{} on {}: '{}', firmware {}, configuration version {}.",
      GetModelName(_info.Model), _info.Port, welcome, _info.FirmwareVersion, _info.ConfigVersion);
  }

  const DeviceInfo& WireViewDevice::Info() const
  {
    return _info;
  }

  SensorReading WireViewDevice::ReadSensors()
  {
    return ParseSensorFrame(_info.Model, Transact(DeviceCommand::ReadSensorValues, GetSensorFrameSize(_info.Model)));
  }

  DeviceLimits WireViewDevice::ReadLimits()
  {
    return ParseConfig(_info.Model, Transact(DeviceCommand::ReadConfig, GetConfigSize(_info.Model, _info.ConfigVersion)));
  }

  string WireViewDevice::ReadWelcome()
  {
    //The device sends its name while RTS is high, without a command
    SensorMutexLock lock{ _mutex, MutexTimeout };
    SerialPort port{ _port };
    port.SetRts(true);
    auto result = port.ReadString(64, ResponseTimeout);
    port.SetRts(false);
    return result;
  }

  vector<uint8_t> WireViewDevice::Transact(DeviceCommand command, size_t responseSize)
  {
    SensorMutexLock lock{ _mutex, MutexTimeout };
    SerialPort port{ _port };

    auto commandByte = uint8_t(command);
    port.Write({ &commandByte, 1 });

    vector<uint8_t> result(responseSize);
    if (!port.ReadExact(result, ResponseTimeout))
    {
      throw runtime_error(std::format("No full answer to command {:#04x} on {}.", commandByte, _info.Port));
    }

    return result;
  }
}
