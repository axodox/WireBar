#include "pch.h"
#include "DeviceData.h"

using namespace std;

namespace WireBar::Device
{
  size_t SensorReading::HighestCurrentPin() const
  {
    return size_t(ranges::max_element(PinCurrents) - PinCurrents.begin());
  }

  size_t SensorReading::HottestSensor() const
  {
    auto result = TemperatureSensorCount;
    for (size_t index = 0; index < TemperatureSensorCount; index++)
    {
      if (isnan(Temperatures[index])) continue;
      if (result == TemperatureSensorCount || Temperatures[index] > Temperatures[result]) result = index;
    }
    return result;
  }

  float SensorReading::HighestPinCurrent() const
  {
    return PinCurrents[HighestCurrentPin()];
  }

  float SensorReading::HighestTemperature() const
  {
    auto sensor = HottestSensor();
    return sensor < TemperatureSensorCount ? Temperatures[sensor] : numeric_limits<float>::quiet_NaN();
  }

  string_view GetModelName(DeviceModel model)
  {
    switch (model)
    {
    case DeviceModel::WireViewPro2:
      return "WireView Pro II";
    case DeviceModel::WireViewPro2Noctua:
      return "WireView Pro II Noctua Edition";
    case DeviceModel::WireView2:
      return "WireView II";
    case DeviceModel::WireView2Phanteks:
      return "WireView II Phanteks Edition";
    default:
      return "WireView";
    }
  }

  string_view GetSensorName(TemperatureSensor sensor)
  {
    switch (sensor)
    {
    case TemperatureSensor::In:
      return "In";
    case TemperatureSensor::Out:
      return "Out";
    case TemperatureSensor::Probe1:
      return "Probe 1";
    case TemperatureSensor::Probe2:
      return "Probe 2";
    default:
      return "?";
    }
  }
}
