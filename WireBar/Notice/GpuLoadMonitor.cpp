#include "pch.h"
#include "GpuLoadMonitor.h"

using namespace Axodox::Infrastructure;
using namespace Axodox::Threading;
using namespace std;
using namespace winrt;

namespace
{
  //"pid_1234_luid_0x00000000_0x0000D1E4_phys_0_eng_3_engtype_3D": the engine is the part from "luid_"
  wstring_view GetEngine(wstring_view instance)
  {
    auto start = instance.find(L"_luid_");
    return start == wstring_view::npos ? wstring_view{} : instance.substr(start + 1);
  }

  bool StartsWithIgnoringCase(wstring_view text, wstring_view prefix)
  {
    return text.size() >= prefix.size() && CompareStringOrdinal(text.data(), int(prefix.size()), prefix.data(), int(prefix.size()), true) == CSTR_EQUAL;
  }
}

namespace WireBar::Notice
{
  GpuLoadMonitor::GpuLoadMonitor(LUID gpuLuid, Handler handler) :
    _gpuLuid(gpuLuid),
    _handler(move(handler)),
    _stopEvent(check_pointer(CreateEventW(nullptr, true, false, nullptr)))
  {
    _thread = thread{ &GpuLoadMonitor::Run, this };
  }

  GpuLoadMonitor::~GpuLoadMonitor()
  {
    SetEvent(_stopEvent.get());
    if (_thread.joinable()) _thread.join();
  }

  const LUID& GpuLoadMonitor::GpuLuid() const
  {
    return _gpuLuid;
  }

  void GpuLoadMonitor::Run()
  {
    set_thread_name("* gpu load");
    _logger.log(log_severity::information, "Watching the GPU's load.");

    PDH_HQUERY query = nullptr;
    if (PdhOpenQueryW(nullptr, 0, &query) != ERROR_SUCCESS)
    {
      _logger.log(log_severity::warning, "Opening the GPU counters failed.");
      return;
    }

    //The wildcard is expanded at each collection, so apps started later count too
    PDH_HCOUNTER counter = nullptr;
    auto status = PdhAddEnglishCounterW(query, L"\\GPU Engine(*)\\Utilization Percentage", 0, &counter);
    if (status == ERROR_SUCCESS) status = PdhCollectQueryData(query);
    if (status != ERROR_SUCCESS) _logger.log(log_severity::warning, "Reading the GPU counters failed: {:#x}.", uint32_t(status));

    auto luid = std::format(L"luid_0x{:08X}_0x{:08X}", uint32_t(_gpuLuid.HighPart), _gpuLuid.LowPart);
    vector<uint8_t> buffer;
    unordered_map<wstring_view, double> engines;
    auto lastStatus = status;
    uint32_t sampleCount = 0;

    while (status == ERROR_SUCCESS && WaitForSingleObject(_stopEvent.get(), DWORD(_interval.count())) == WAIT_TIMEOUT)
    {
      DWORD bufferSize = 0, count = 0;
      auto sampleStatus = PdhCollectQueryData(query);
      if (sampleStatus == ERROR_SUCCESS) sampleStatus = PdhGetFormattedCounterArrayW(counter, PDH_FMT_DOUBLE | PDH_FMT_NOCAP100, &bufferSize, &count, nullptr);
      if (sampleStatus == PDH_MORE_DATA)
      {
        buffer.resize(bufferSize);
        sampleStatus = PdhGetFormattedCounterArrayW(counter, PDH_FMT_DOUBLE | PDH_FMT_NOCAP100, &bufferSize, &count, reinterpret_cast<PDH_FMT_COUNTERVALUE_ITEM_W*>(buffer.data()));
      }

      //No GPU work at all may leave no instances; that is no load, not a failure
      if (sampleStatus != ERROR_SUCCESS && sampleStatus != PDH_CSTATUS_NO_INSTANCE && sampleStatus != PDH_NO_DATA)
      {
        if (sampleStatus != lastStatus) _logger.log(log_severity::warning, "Sampling the GPU counters failed: {:#x}.", uint32_t(sampleStatus));
        lastStatus = sampleStatus;
        continue;
      }
      lastStatus = sampleStatus;

      engines.clear();
      if (sampleStatus == ERROR_SUCCESS)
      {
        for (auto& item : span(reinterpret_cast<PDH_FMT_COUNTERVALUE_ITEM_W*>(buffer.data()), count))
        {
          if (item.FmtValue.CStatus != PDH_CSTATUS_VALID_DATA && item.FmtValue.CStatus != PDH_CSTATUS_NEW_DATA) continue;

          auto engine = GetEngine(item.szName);
          if (!StartsWithIgnoringCase(engine, luid)) continue;

          engines[engine] += item.FmtValue.doubleValue;
        }
      }

      double load = 0.0;
      for (auto& [engine, value] : engines) load = max(load, value);
      if (++sampleCount % 10 == 0) _logger.log(log_severity::debug, "GPU load {:.1f} %.", load);
      _handler(float(min(load, 100.0)));
    }

    PdhCloseQuery(query);
    _logger.log(log_severity::information, "Stopped watching the GPU's load.");
  }
}
