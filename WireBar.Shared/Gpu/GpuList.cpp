#include "pch.h"
#include "GpuList.h"
#include <dxgi1_6.h>

#pragma comment(lib, "dxgi.lib")

using namespace Axodox::Infrastructure;
using namespace std;
using namespace winrt;

namespace
{
  //Integrated GPUs reserve some memory too, but far less than this
  constexpr uint64_t DedicatedMemoryThreshold = 1ull << 30;

  const logger _logger{ "GpuList" };
}

namespace WireBar::Gpu
{
  vector<GpuInfo> GetDedicatedGpus()
  {
    vector<GpuInfo> result;

    try
    {
      auto factory = capture<IDXGIFactory1>(CreateDXGIFactory1);

      com_ptr<IDXGIAdapter1> adapter;
      for (UINT index = 0; factory->EnumAdapters1(index, adapter.put()) != DXGI_ERROR_NOT_FOUND; index++, adapter = nullptr)
      {
        DXGI_ADAPTER_DESC1 description;
        check_hresult(adapter->GetDesc1(&description));

        if (description.Flags & DXGI_ADAPTER_FLAG_SOFTWARE) continue;
        if (description.DedicatedVideoMemory < DedicatedMemoryThreshold) continue;

        //The same GPU may be listed once per output
        auto isListed = ranges::any_of(result, [&](const GpuInfo& gpu) {
          return gpu.VendorId == description.VendorId && gpu.DeviceId == description.DeviceId && gpu.DedicatedMemory == description.DedicatedVideoMemory;
        });
        if (isListed) continue;

        result.push_back({ description.Description, description.VendorId, description.DeviceId, description.DedicatedVideoMemory, description.AdapterLuid });
      }
    }
    catch (...)
    {
      _logger.log(log_severity::warning, L"Listing the GPUs failed: {}.", to_message().c_str());
    }

    ranges::stable_sort(result, greater{}, &GpuInfo::DedicatedMemory);
    return result;
  }

  std::optional<GpuInfo> FindGpu(uint32_t vendorId, uint32_t deviceId)
  {
    auto gpus = GetDedicatedGpus();
    if (gpus.empty()) return std::nullopt;

    auto gpu = ranges::find_if(gpus, [&](const GpuInfo& gpu) { return gpu.VendorId == vendorId && gpu.DeviceId == deviceId; });
    return gpu != gpus.end() ? *gpu : gpus.front();
  }
}
