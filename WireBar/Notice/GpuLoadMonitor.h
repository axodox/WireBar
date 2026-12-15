#pragma once

namespace WireBar::Notice
{
  //Samples a GPU's load on its own thread, once a second, as Task Manager counts it: the busiest engine, summed over
  //the processes using it. Only runs while someone needs it, as the GPU engine counters are not free to read.
  class GpuLoadMonitor
  {
  public:
    //Called on the monitor's thread with the load in %
    using Handler = std::function<void(float load)>;

    GpuLoadMonitor(LUID gpuLuid, Handler handler);
    ~GpuLoadMonitor();

    GpuLoadMonitor(const GpuLoadMonitor&) = delete;
    GpuLoadMonitor& operator=(const GpuLoadMonitor&) = delete;

    const LUID& GpuLuid() const;

  private:
    inline static const Axodox::Infrastructure::logger _logger{ "GpuLoadMonitor" };
    static constexpr std::chrono::milliseconds _interval{ 1000 };

    LUID _gpuLuid;
    Handler _handler;
    winrt::handle _stopEvent;
    std::thread _thread;

    void Run();
  };
}
