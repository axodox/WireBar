#pragma once
#include "SharedIncludes.h"

namespace WireBar::Gpu
{
  struct GpuInfo
  {
    std::wstring Name;
    uint32_t VendorId = 0;
    uint32_t DeviceId = 0;
    uint64_t DedicatedMemory = 0; //bytes
  };

  //The GPUs with memory of their own, the most first; integrated and software ones are left out
  std::vector<GpuInfo> GetDedicatedGpus();
}
