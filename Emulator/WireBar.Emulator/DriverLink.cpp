#include "DriverLink.h"
#include "Console.h"
#include <initguid.h>
#include <devpkey.h>
#include <setupapi.h>
#include <stdexcept>
#include <winioctl.h>
#include "..\Driver\EmulatorInterface.h"

using namespace std;
using namespace std::chrono;

namespace
{
  string LastError(string_view what)
  {
    return std::format("{} failed: error {}.", what, GetLastError());
  }

  //The control interface's path and the COM port's name, of the first emulator device
  pair<wstring, wstring> FindDevice()
  {
    auto devices = SetupDiGetClassDevsW(&GUID_DEVINTERFACE_WIREVIEW_EMULATOR, nullptr, nullptr, DIGCF_PRESENT | DIGCF_DEVICEINTERFACE);
    if (devices == INVALID_HANDLE_VALUE) throw runtime_error(LastError("Listing the emulator's devices"));

    pair<wstring, wstring> result;
    SP_DEVICE_INTERFACE_DATA interfaceData{ sizeof(interfaceData) };
    if (SetupDiEnumDeviceInterfaces(devices, nullptr, &GUID_DEVINTERFACE_WIREVIEW_EMULATOR, 0, &interfaceData))
    {
      DWORD size = 0;
      SetupDiGetDeviceInterfaceDetailW(devices, &interfaceData, nullptr, 0, &size, nullptr);
      vector<uint8_t> buffer(size);
      auto detail = reinterpret_cast<SP_DEVICE_INTERFACE_DETAIL_DATA_W*>(buffer.data());
      detail->cbSize = sizeof(SP_DEVICE_INTERFACE_DETAIL_DATA_W);
      SP_DEVINFO_DATA device{ sizeof(device) };
      if (SetupDiGetDeviceInterfaceDetailW(devices, &interfaceData, detail, size, nullptr, &device))
      {
        result.first = detail->DevicePath;

        auto key = SetupDiOpenDevRegKey(devices, &device, DICS_FLAG_GLOBAL, 0, DIREG_DEV, KEY_READ);
        if (key != INVALID_HANDLE_VALUE)
        {
          wchar_t name[32]{};
          DWORD nameSize = sizeof(name) - sizeof(wchar_t);
          if (RegQueryValueExW(key, L"PortName", nullptr, nullptr, reinterpret_cast<LPBYTE>(name), &nameSize) == ERROR_SUCCESS) result.second = name;
          RegCloseKey(key);
        }
      }
    }

    SetupDiDestroyDeviceInfoList(devices);
    if (result.first.empty()) throw runtime_error("The emulator's driver is not installed (Emulator\\VM\\Install-Emulator.ps1 installs it).");
    return result;
  }
}

namespace WireBar::Emulator
{
  DriverLink::DriverLink(EmulatedDevice& device) :
    _device(device)
  {
    auto [path, portName] = FindDevice();
    _portName = portName;

    _handle = CreateFileW(path.c_str(), GENERIC_READ | GENERIC_WRITE, 0, nullptr, OPEN_EXISTING, FILE_FLAG_OVERLAPPED, nullptr);
    if (_handle == INVALID_HANDLE_VALUE)
    {
      if (GetLastError() == ERROR_SHARING_VIOLATION) throw runtime_error("Another emulator is running.");
      throw runtime_error(LastError("Opening the emulator's driver"));
    }

    _stopEvent = CreateEventW(nullptr, true, false, nullptr);
    _thread = thread{ &DriverLink::Run, this };
  }

  DriverLink::~DriverLink()
  {
    SetEvent(_stopEvent);
    if (_thread.joinable()) _thread.join();

    //Closing it unplugs the device
    CloseHandle(_handle);
    CloseHandle(_stopEvent);
  }

  void DriverLink::SetPresent(bool isPresent)
  {
    ULONG value = isPresent;
    Control(IOCTL_WIREVIEW_EMULATOR_SET_PRESENT, &value, sizeof(value));
    _isPresent = isPresent;
  }

  bool DriverLink::IsPresent() const
  {
    return _isPresent;
  }

  void DriverLink::SetModemStatus(uint32_t status)
  {
    ULONG value = status;
    Control(IOCTL_WIREVIEW_EMULATOR_SET_MODEM_STATUS, &value, sizeof(value));
  }

  const wstring& DriverLink::PortName() const
  {
    return _portName;
  }

  void DriverLink::Control(DWORD code, const void* input, DWORD inputSize)
  {
    OVERLAPPED overlapped{};
    overlapped.hEvent = CreateEventW(nullptr, true, false, nullptr);

    DWORD transferred;
    auto isDone = DeviceIoControl(_handle, code, const_cast<void*>(input), inputSize, nullptr, 0, &transferred, &overlapped);
    if (!isDone && GetLastError() == ERROR_IO_PENDING) isDone = GetOverlappedResult(_handle, &overlapped, &transferred, true);
    auto error = GetLastError();
    CloseHandle(overlapped.hEvent);

    if (!isDone) throw runtime_error(std::format("Control {:#x} failed: error {}.", code, error));
  }

  void DriverLink::Send(const vector<uint8_t>& data)
  {
    if (data.empty()) return;

    auto latency = _device.Latency();
    if (latency > 0ms && WaitForSingleObject(_stopEvent, DWORD(latency.count())) == WAIT_OBJECT_0) return;

    try
    {
      Control(IOCTL_WIREVIEW_EMULATOR_SEND, data.data(), DWORD(data.size()));
    }
    catch (const exception& error)
    {
      Log("Sending failed: {}", error.what());
    }
  }

  void DriverLink::Run()
  {
    vector<uint8_t> buffer(sizeof(WireViewEmulatorEvent) + WIREVIEW_EMULATOR_MAX_EVENT_DATA);
    OVERLAPPED overlapped{};
    overlapped.hEvent = CreateEventW(nullptr, true, false, nullptr);

    while (true)
    {
      ResetEvent(overlapped.hEvent);
      DWORD transferred = 0;
      auto isDone = DeviceIoControl(_handle, IOCTL_WIREVIEW_EMULATOR_GET_EVENT, nullptr, 0, buffer.data(), DWORD(buffer.size()), &transferred, &overlapped);
      if (!isDone && GetLastError() == ERROR_IO_PENDING)
      {
        HANDLE handles[]{ overlapped.hEvent, _stopEvent };
        if (WaitForMultipleObjects(2, handles, false, INFINITE) != WAIT_OBJECT_0)
        {
          CancelIoEx(_handle, &overlapped);
          GetOverlappedResult(_handle, &overlapped, &transferred, true);
          break;
        }
        isDone = GetOverlappedResult(_handle, &overlapped, &transferred, false);
      }

      if (!isDone)
      {
        Log("Reading the driver's events failed: error {}.", GetLastError());
        if (WaitForSingleObject(_stopEvent, 1000) == WAIT_OBJECT_0) break;
        continue;
      }

      if (transferred < sizeof(WireViewEmulatorEvent)) continue;
      auto event = reinterpret_cast<const WireViewEmulatorEvent*>(buffer.data());
      span<const uint8_t> data{ buffer.data() + sizeof(WireViewEmulatorEvent), min<size_t>(event->Length, transferred - sizeof(WireViewEmulatorEvent)) };

      switch (event->Type)
      {
      case WireViewEmulatorEventOpened:
        _device.OnOpened();
        break;
      case WireViewEmulatorEventClosed:
        _device.OnClosed();
        break;
      case WireViewEmulatorEventData:
        Send(_device.OnData(data));
        break;
      case WireViewEmulatorEventLines:
        Send(_device.OnLines(event->Value & WIREVIEW_EMULATOR_DTR, event->Value & WIREVIEW_EMULATOR_RTS));
        break;
      default:
        break;
      }
    }

    CloseHandle(overlapped.hEvent);
  }
}
