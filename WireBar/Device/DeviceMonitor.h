#pragma once
#include "WireViewDevice.h"

namespace WireBar::Device
{
  //Finds the WireView and reads it on its own thread: its sensors at the read interval, its limits once connected and
  //when asked. While no device answers, it looks for one every 2 seconds.
  class DeviceMonitor
  {
    Axodox::Infrastructure::event_owner _events;

  public:
    DeviceMonitor();
    ~DeviceMonitor();

    DeviceMonitor(const DeviceMonitor&) = delete;
    DeviceMonitor& operator=(const DeviceMonitor&) = delete;

    //Starts the thread; call it after subscribing to the events
    void Open();

    void ReadInterval(std::chrono::milliseconds value);
    void RequestLimits();

    DeviceState State() const;
    std::optional<SensorReading> LastReading() const;

    //Raised on the monitor's thread
    Axodox::Infrastructure::event_publisher<DeviceMonitor*> StateChanged;
    Axodox::Infrastructure::event_publisher<DeviceMonitor*> ReadingReceived;

  private:
    inline static const Axodox::Infrastructure::logger _logger{ "DeviceMonitor" };
    static constexpr std::chrono::milliseconds _searchInterval{ 2000 };

    //Failed reads in a row before the device counts as gone: a single one may be a glitch
    static constexpr uint32_t _failureLimit = 3;

    mutable std::mutex _mutex;
    DeviceState _state;
    std::optional<SensorReading> _lastReading;
    std::atomic<std::chrono::milliseconds> _readInterval{ std::chrono::milliseconds(1000) };
    std::atomic_bool _isLimitsRequested = false;

    winrt::handle _stopEvent;
    std::thread _thread;

    //Only for the thread
    SensorMutex _sensorMutex;
    std::unique_ptr<WireViewDevice> _device;
    uint32_t _failureCount = 0;
    std::string _lastSearchError;

    void Run();
    bool Wait(std::chrono::milliseconds duration);
    void Search();
    void Read();
    void ReadLimits();
    void Disconnect(std::string_view reason);
  };
}
