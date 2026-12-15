#include "pch.h"
#include "DeviceMonitor.h"
#include "PortFinder.h"

using namespace Axodox::Infrastructure;
using namespace Axodox::Threading;
using namespace std;
using namespace std::chrono;
using namespace winrt;

namespace WireBar::Device
{
  DeviceMonitor::DeviceMonitor() :
    StateChanged(_events),
    ReadingReceived(_events),
    _stopEvent(check_pointer(CreateEventW(nullptr, true, false, nullptr)))
  { }

  DeviceMonitor::~DeviceMonitor()
  {
    SetEvent(_stopEvent.get());
    if (_thread.joinable()) _thread.join();
  }

  void DeviceMonitor::Open()
  {
    if (!_thread.joinable()) _thread = thread{ &DeviceMonitor::Run, this };
  }

  void DeviceMonitor::ReadInterval(milliseconds value)
  {
    _readInterval = value;
  }

  void DeviceMonitor::RequestLimits()
  {
    _isLimitsRequested = true;
  }

  DeviceState DeviceMonitor::State() const
  {
    lock_guard lock(_mutex);
    return _state;
  }

  std::optional<SensorReading> DeviceMonitor::LastReading() const
  {
    lock_guard lock(_mutex);
    return _lastReading;
  }

  void DeviceMonitor::Run()
  {
    set_thread_name("* device monitor");

    while (true)
    {
      if (!_device)
      {
        Search();
        if (!_device)
        {
          if (!Wait(_searchInterval)) break;
          continue;
        }
      }

      auto started = steady_clock::now();
      Read();
      if (_device && _isLimitsRequested.exchange(false)) ReadLimits();

      auto elapsed = duration_cast<milliseconds>(steady_clock::now() - started);
      if (!Wait(max(_readInterval.load() - elapsed, 0ms))) break;
    }

    _device.reset();
  }

  bool DeviceMonitor::Wait(milliseconds duration)
  {
    return WaitForSingleObject(_stopEvent.get(), DWORD(duration.count())) == WAIT_TIMEOUT;
  }

  void DeviceMonitor::Search()
  {
    auto ports = FindWireViewPorts();
    string error = ports.empty() ? "No WireView is plugged in." : "";

    for (auto& port : ports)
    {
      try
      {
        auto device = make_unique<WireViewDevice>(_sensorMutex, port);
        auto limits = device->ReadLimits();

        {
          lock_guard lock(_mutex);
          _state = { .IsConnected = true, .HasDevice = true, .Device = device->Info(), .Limits = limits };
        }

        _logger.log(log_severity::information, "Limits: power {} W, current {} A, wire current {} A, temperature {} °C, imbalance {} % above {} A, power-off delay {} s.",
          limits.Power, limits.TotalCurrent, limits.WireCurrent, limits.Temperature, limits.CurrentImbalance, limits.CurrentImbalanceMinLoad, limits.PowerOffDelay);

        _device = move(device);
        _failureCount = 0;
        _lastSearchError.clear();
        _events.raise(StateChanged, this);
        return;
      }
      catch (const DeviceBusyError&)
      {
        error = std::format("{} is busy with another program.", to_string(port));
      }
      catch (...)
      {
        error = std::format("{}: {}", to_string(port), to_string(to_message()));
      }
    }

    //Once per change, as the search repeats every few seconds
    if (error != _lastSearchError)
    {
      _logger.log(log_severity::information, "No device: {}", error);
      _lastSearchError = error;
    }
  }

  void DeviceMonitor::Read()
  {
    try
    {
      auto start = steady_clock::now();
      auto reading = _device->ReadSensors();
      _failureCount = 0;

      auto elapsed = steady_clock::now() - start;
      if (elapsed > 500ms) _logger.log(log_severity::warning, "Reading the sensors took {} ms.", duration_cast<milliseconds>(elapsed).count());

      {
        lock_guard lock(_mutex);
        _lastReading = reading;
      }

      _events.raise(ReadingReceived, this);
    }
    catch (const DeviceBusyError&)
    {
      //Another program has the device for now: not a failure
      _logger.log(log_severity::debug, "The device is busy, skipping a read.");
    }
    catch (...)
    {
      auto message = to_string(to_message());
      _logger.log(log_severity::warning, "Reading the sensors failed ({} of {}): {}", _failureCount + 1, _failureLimit, message);
      if (++_failureCount >= _failureLimit) Disconnect(message);
    }
  }

  void DeviceMonitor::ReadLimits()
  {
    try
    {
      auto limits = _device->ReadLimits();
      {
        lock_guard lock(_mutex);
        _state.Limits = limits;
      }

      _logger.log(log_severity::information, "Limits read again.");
      _events.raise(StateChanged, this);
    }
    catch (...)
    {
      _logger.log(log_severity::warning, "Reading the limits failed: {}", to_string(to_message()));
      _isLimitsRequested = true;
    }
  }

  void DeviceMonitor::Disconnect(string_view reason)
  {
    _logger.log(log_severity::warning, "The device is gone: {}", reason);
    _device.reset();

    {
      lock_guard lock(_mutex);
      _state.IsConnected = false;
      _lastReading.reset();
    }

    _events.raise(StateChanged, this);
  }
}
