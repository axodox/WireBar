#pragma once
#include "pch.h"

namespace WireBar::Ipc
{
  //Where and with what security the tray app creates its pipe, so the package's sandboxed processes can connect
  struct PipeSecurity
  {
    //In the package's named object directory, which those processes open as \\.\pipe\LOCAL\<name>
    std::wstring Path;

    //The current user and the package's AppContainer SID, and a low integrity label, as sandboxed processes run at low
    //integrity
    std::wstring Descriptor;
  };

  //Throws if the process has no package identity
  PipeSecurity GetPackagePipeSecurity(std::wstring_view name);
}
