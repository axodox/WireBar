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
    LUID Luid{}; //for this boot only
  };

  //The GPUs with memory of their own, the most first; integrated and software ones are left out, except WARP, last,
  //with WIREBAR_DEBUG=1 (for a VM without a GPU)
  std::vector<GpuInfo> GetDedicatedGpus();

  //The one with these PCI IDs, or else the one with the most memory
  std::optional<GpuInfo> FindGpu(uint32_t vendorId, uint32_t deviceId);
}
