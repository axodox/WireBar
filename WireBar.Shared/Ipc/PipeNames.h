#pragma once
#include <string_view>

namespace WireBar::Ipc
{
  //The pipe of the tray app, which the widget and the settings window connect to
  inline constexpr std::wstring_view PipeName = L"WireBar";

  //A sandboxed (AppContainer) process sees its package's pipes under LOCAL\, which the tray app creates in the
  //package's named object directory (PipeSecurity.h)
  inline std::wstring GetLocalPipePath(std::wstring_view name)
  {
    return std::wstring(L"\\\\.\\pipe\\LOCAL\\") + std::wstring(name);
  }
}
