#pragma once
#include "Device/DeviceData.h"

//The WireView's USB protocol (docs\protocol.md): only what WireBar uses, which is read-only. Commands which change the
//device (writing its configuration, the bootloader) are deliberately left out.
namespace WireBar::Device
{
  enum class DeviceCommand : uint8_t
  {
    ReadVendorData = 0x01,
    ReadSensorValues = 0x04,
    ReadConfig = 0x05
  };

  constexpr uint8_t WireViewVendorId = 0xEF;
  constexpr std::string_view WelcomePrefix = "Thermal Grizzly WireView";
  constexpr size_t VendorDataSize = 3;
  constexpr size_t ConfigHeaderSize = 4;

  DeviceModel GetModel(uint8_t productId);
  bool IsProModel(DeviceModel model);

  size_t GetSensorFrameSize(DeviceModel model);
  size_t GetConfigSize(DeviceModel model, uint8_t configVersion);

  //A frame of GetSensorFrameSize bytes
  SensorReading ParseSensorFrame(DeviceModel model, std::span<const uint8_t> frame);

  //A configuration of GetConfigSize bytes
  DeviceLimits ParseConfig(DeviceModel model, std::span<const uint8_t> config);
}
