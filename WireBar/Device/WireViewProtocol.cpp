#include "pch.h"
#include "WireViewProtocol.h"

using namespace std;

namespace
{
  //Little-endian fields
  template<typename T>
  T ReadField(span<const uint8_t> data, size_t offset)
  {
    if (offset + sizeof(T) > data.size()) throw out_of_range("The device's data is shorter than expected.");

    T result;
    memcpy(&result, data.data() + offset, sizeof(T));
    return result;
  }

  //Tenths of a °C; -100 °C (-1000) or less means the sensor is not fitted, as the official app reads it
  float ToTemperature(int16_t value)
  {
    return value <= -1000 ? numeric_limits<float>::quiet_NaN() : value / 10.f;
  }

  uint16_t ToPowerCapability(uint8_t value)
  {
    switch (value)
    {
    case 0:
      return 600;
    case 1:
      return 450;
    case 2:
      return 300;
    case 3:
      return 150;
    default:
      return 0;
    }
  }
}

namespace WireBar::Device
{
  DeviceModel GetModel(uint8_t productId)
  {
    switch (productId)
    {
    case 5:
      return DeviceModel::WireViewPro2;
    case 6:
      return DeviceModel::WireViewPro2Noctua;
    case 7:
      return DeviceModel::WireView2;
    case 8:
      return DeviceModel::WireView2Phanteks;
    default:
      return DeviceModel::Unknown;
    }
  }

  bool IsProModel(DeviceModel model)
  {
    return model == DeviceModel::WireViewPro2 || model == DeviceModel::WireViewPro2Noctua;
  }

  size_t GetSensorFrameSize(DeviceModel model)
  {
    return IsProModel(model) ? 100 : 104;
  }

  size_t GetConfigSize(DeviceModel model, uint8_t configVersion)
  {
    if (!IsProModel(model)) return 52;

    switch (configVersion)
    {
    case 0:
      return 72;
    case 1:
      return 74;
    default:
      //Version 2, and later ones, which are expected to keep the limits where they are
      return 96;
    }
  }

  SensorReading ParseSensorFrame(DeviceModel model, span<const uint8_t> frame)
  {
    SensorReading result;

    for (size_t index = 0; index < TemperatureSensorCount; index++)
    {
      result.Temperatures[index] = ToTemperature(ReadField<int16_t>(frame, 2 * index));
    }

    result.SupplyVoltage = ReadField<uint16_t>(frame, 8) / 1000.f;
    result.FanDuty = ReadField<uint8_t>(frame, 10);

    //The WireView II has a fan speed after the duty, which moves everything after it
    auto isPro = IsProModel(model);
    size_t shift = isPro ? 0 : 4;
    if (!isPro)
    {
      result.Temperatures[size_t(TemperatureSensor::Probe1)] = numeric_limits<float>::quiet_NaN();
      result.Temperatures[size_t(TemperatureSensor::Probe2)] = numeric_limits<float>::quiet_NaN();
    }

    for (size_t pin = 0; pin < PinCount; pin++)
    {
      auto offset = 12 + shift + 12 * pin;
      result.PinVoltages[pin] = ReadField<int16_t>(frame, offset) / 1000.f;
      result.PinCurrents[pin] = ReadField<uint32_t>(frame, offset + 4) / 1000.f;
      result.PinPowers[pin] = ReadField<uint32_t>(frame, offset + 8) / 1000.f;
    }

    result.TotalPower = ReadField<uint32_t>(frame, 84 + shift) / 1000.f;
    result.TotalCurrent = ReadField<uint32_t>(frame, 88 + shift) / 1000.f;
    result.AverageVoltage = ReadField<uint16_t>(frame, 92 + shift) / 1000.f;
    result.PowerCapability = ToPowerCapability(ReadField<uint8_t>(frame, 94 + shift));
    result.FaultStatus = ReadField<uint16_t>(frame, 96 + shift);
    result.FaultLog = ReadField<uint16_t>(frame, 98 + shift);
    return result;
  }

  DeviceLimits ParseConfig(DeviceModel model, span<const uint8_t> config)
  {
    DeviceLimits result;

    //The same in every Pro II configuration version
    if (IsProModel(model))
    {
      result.DisplayFaults = ReadField<uint16_t>(config, 46);
      result.BuzzerFaults = ReadField<uint16_t>(config, 48);
      result.SoftPowerFaults = ReadField<uint16_t>(config, 50);
      result.HardPowerFaults = ReadField<uint16_t>(config, 52);
      result.Temperature = ReadField<int16_t>(config, 54) / 10.f;
      result.TotalCurrent = ReadField<uint8_t>(config, 56);
      result.WireCurrent = ReadField<uint8_t>(config, 57) / 10.f;
      result.Power = ReadField<uint16_t>(config, 58);
      result.CurrentImbalance = ReadField<uint8_t>(config, 60);
      result.CurrentImbalanceMinLoad = ReadField<uint8_t>(config, 61);
      result.PowerOffDelay = ReadField<uint8_t>(config, 62);
    }
    else
    {
      result.BuzzerFaults = ReadField<uint16_t>(config, 36);
      result.SoftPowerFaults = ReadField<uint16_t>(config, 38);
      result.HardPowerFaults = ReadField<uint16_t>(config, 40);
      result.Temperature = ReadField<int16_t>(config, 42) / 10.f;
      result.TotalCurrent = ReadField<uint8_t>(config, 44);
      result.WireCurrent = ReadField<uint8_t>(config, 45) / 10.f;
      result.Power = ReadField<uint16_t>(config, 46);
      result.CurrentImbalance = ReadField<uint8_t>(config, 48);
      result.CurrentImbalanceMinLoad = ReadField<uint8_t>(config, 49);
      result.PowerOffDelay = ReadField<uint8_t>(config, 50);
    }

    return result;
  }
}
