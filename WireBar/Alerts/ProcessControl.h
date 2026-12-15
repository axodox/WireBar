#pragma once
#include "pch.h"

//What the alarm does to apps and to the PC
namespace WireBar::Alerts
{
  struct ProcessInfo
  {
    uint32_t Id = 0;
    std::wstring Name; //"Cyberpunk2077.exe"
  };

  //Only apps of this session with a window count, and never the shell, Windows' own processes or WireBar
  std::optional<ProcessInfo> FindForegroundApp();

  //The app using the GPU the most, by Windows' GPU engine counters; samples for a moment, so it blocks that long
  std::optional<ProcessInfo> FindGpuHeavyApp(uint32_t gpuVendorId, uint32_t gpuDeviceId);

  //Posts WM_CLOSE to its top-level windows, as clicking their close buttons would; false if it has none
  bool AskToClose(uint32_t processId);

  bool Kill(uint32_t processId);
  bool IsRunning(uint32_t processId);

  //Forced: apps cannot hold it up
  bool ShutDownPc();
}
