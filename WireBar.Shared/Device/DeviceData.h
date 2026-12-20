#pragma once
#include "SharedIncludes.h"

//What the WireView tells, in SI units (V, A, W, °C, s) unless noted; the protocol is in docs\protocol.md
namespace WireBar::Device
{
  constexpr size_t PinCount = 6;
  constexpr size_t TemperatureSensorCount = 4;

  //By the product ID of the device's vendor data
  enum class DeviceModel : uint8_t
  {
    Unknown,
    WireViewPro2,
    WireViewPro2Noctua,
    WireView2,
    WireView2Phanteks
  };

  //The bits of the device's fault masks
  enum class DeviceFaults : uint16_t
  {
    None = 0,
    ChipOverTemperature = 1 << 0,
    SensorOverTemperature = 1 << 1,
    OverCurrent = 1 << 2,
    WireOverCurrent = 1 << 3,
    OverPower = 1 << 4,
    CurrentImbalance = 1 << 5
  };

  //The temperature sensors, in the order of SensorReading::Temperatures
  enum class TemperatureSensor : uint8_t
  {
    In,
    Out,
    Probe1,
    Probe2
  };

  //One sensor frame; a temperature sensor which is not fitted reads NaN
  struct SensorReading
  {
    std::array<float, TemperatureSensorCount> Temperatures{};
    std::array<float, PinCount> PinVoltages{};
    std::array<float, PinCount> PinCurrents{};
    std::array<float, PinCount> PinPowers{};
    float TotalPower = 0.f;
    float TotalCurrent = 0.f;
    float AverageVoltage = 0.f;
    float SupplyVoltage = 0.f; //the device's own, Vdd
    uint16_t PowerCapability = 0;
    uint8_t FanDuty = 0; //%
    uint16_t FaultStatus = 0; //DeviceFaults, live
    uint16_t FaultLog = 0; //DeviceFaults, latched until cleared

    size_t HighestCurrentPin() const;

    //TemperatureSensorCount if no sensor is fitted
    size_t HottestSensor() const;

    float HighestPinCurrent() const;
    float HighestTemperature() const;
  };

  //The limits the device's configuration holds, and what the device itself does when one is exceeded
  struct DeviceLimits
  {
    float Power = 0.f;
    float TotalCurrent = 0.f;
    float WireCurrent = 0.f;
    float Temperature = 0.f;
    uint8_t CurrentImbalance = 0; //%
    float CurrentImbalanceMinLoad = 0.f;
    float PowerOffDelay = 0.f;
    uint16_t DisplayFaults = 0; //DeviceFaults the device's screen shows; none on the WireView II
    uint16_t BuzzerFaults = 0; //DeviceFaults the device beeps for
    uint16_t SoftPowerFaults = 0; //DeviceFaults the device taps the PC's power button for
    uint16_t HardPowerFaults = 0; //DeviceFaults the device holds the PC's power button for
  };

  struct DeviceInfo
  {
    DeviceModel Model = DeviceModel::Unknown;
    uint8_t FirmwareVersion = 0;
    uint8_t ConfigVersion = 0;
    std::string Port;
  };

  //The device's connection; Device and Limits stay those of the last device once it is gone
  struct DeviceState
  {
    bool IsConnected = false;
    bool HasDevice = false;
    DeviceInfo Device;
    DeviceLimits Limits;
  };

  std::string_view GetModelName(DeviceModel model);
  std::string_view GetSensorName(TemperatureSensor sensor);
}
