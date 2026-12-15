#include "pch.h"
#include "PortFinder.h"
#include <initguid.h>
#include <ntddser.h>

using namespace std;
using namespace winrt;

namespace
{
  bool HasWireViewHardwareId(HDEVINFO devices, SP_DEVINFO_DATA& device)
  {
    DWORD size = 0;
    SetupDiGetDeviceRegistryPropertyW(devices, &device, SPDRP_HARDWAREID, nullptr, nullptr, 0, &size);
    if (size == 0) return false;

    //A list of NUL-terminated strings, ending with an empty one
    vector<wchar_t> ids(size / sizeof(wchar_t) + 2, L'\0');
    if (!SetupDiGetDeviceRegistryPropertyW(devices, &device, SPDRP_HARDWAREID, nullptr, reinterpret_cast<PBYTE>(ids.data()), size, nullptr)) return false;

    for (auto id = ids.data(); *id; id += wcslen(id) + 1)
    {
      wstring upperId{ id };
      ranges::transform(upperId, upperId.begin(), [](wchar_t character) { return wchar_t(towupper(character)); });
      if (upperId.find(L"VID_0483&PID_5740") != wstring::npos) return true;
    }

    return false;
  }

  wstring GetPortName(HDEVINFO devices, SP_DEVINFO_DATA& device)
  {
    auto key = SetupDiOpenDevRegKey(devices, &device, DICS_FLAG_GLOBAL, 0, DIREG_DEV, KEY_READ);
    if (key == INVALID_HANDLE_VALUE) return {};

    wchar_t name[32]{};
    DWORD size = sizeof(name) - sizeof(wchar_t);
    auto result = RegQueryValueExW(key, L"PortName", nullptr, nullptr, reinterpret_cast<LPBYTE>(name), &size);
    RegCloseKey(key);

    return result == ERROR_SUCCESS ? wstring{ name } : wstring{};
  }
}

namespace WireBar::Device
{
  vector<wstring> FindWireViewPorts()
  {
    vector<wstring> results;

    auto devices = SetupDiGetClassDevsW(&GUID_DEVINTERFACE_COMPORT, nullptr, nullptr, DIGCF_PRESENT | DIGCF_DEVICEINTERFACE);
    if (devices == INVALID_HANDLE_VALUE) return results;

    SP_DEVINFO_DATA device{};
    device.cbSize = sizeof(device);
    for (DWORD index = 0; SetupDiEnumDeviceInfo(devices, index, &device); index++)
    {
      if (!HasWireViewHardwareId(devices, device)) continue;

      auto port = GetPortName(devices, device);
      if (!port.empty()) results.push_back(move(port));
    }

    SetupDiDestroyDeviceInfoList(devices);
    return results;
  }
}
