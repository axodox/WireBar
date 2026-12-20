#pragma once
#include "Device/DeviceData.h"

//The WireView's USB protocol (docs\protocol.md): only what WireBar uses, which is read-only. Commands which change the
//device (writing its configuration, clearing faults, the screen, the flash, a reset, the bootloader) are deliberately
//left out: WireBar must never be able to leave the WireView unable to protect the PC.
namespace WireBar::Device
{
  enum class DeviceCommand : uint8_t
  {
    ReadVendorData = 0x01,
    ReadSensorValues = 0x04,
    ReadConfig = 0x05
  };

  //The commands WireBar may send, all of which the official app sends too and none of which changes the device.
  //SerialPort::SendCommand refuses every other byte, even one cast to a DeviceCommand.
  constexpr bool IsReadCommand(DeviceCommand command)
  {
    switch (command)
    {
    case DeviceCommand::ReadVendorData:
    case DeviceCommand::ReadSensorValues:
    case DeviceCommand::ReadConfig:
      return true;
    default:
      return false;
    }
  }

  static_assert(!IsReadCommand(DeviceCommand(0x06)), "write config");
  static_assert(!IsReadCommand(DeviceCommand(0x0E)), "clear faults");
  static_assert(!IsReadCommand(DeviceCommand(0xF0)), "reset");
  static_assert(!IsReadCommand(DeviceCommand(0xF1)), "bootloader");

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
