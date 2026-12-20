#pragma once
#include "EmulatedDevice.h"
#include <atomic>
#include <thread>
#include <windows.h>

namespace WireBar::Emulator
{
  //The driver's control interface: plugs the emulated device into the virtual COM port and plays it there
  class DriverLink
  {
  public:
    //Throws if the driver is not installed or another emulator has it
    explicit DriverLink(EmulatedDevice& device);
    ~DriverLink();

    DriverLink(const DriverLink&) = delete;
    DriverLink& operator=(const DriverLink&) = delete;

    void SetPresent(bool isPresent);
    bool IsPresent() const;

    void SetModemStatus(uint32_t status);

    //The port's name, COMx
    const std::wstring& PortName() const;

  private:
    EmulatedDevice& _device;
    HANDLE _handle = INVALID_HANDLE_VALUE;
    HANDLE _stopEvent = nullptr;
    std::wstring _portName;
    std::atomic_bool _isPresent = false;
    std::thread _thread;

    void Run();
    void Send(const std::vector<uint8_t>& data);
    void Control(DWORD code, const void* input, DWORD inputSize);
  };
}
