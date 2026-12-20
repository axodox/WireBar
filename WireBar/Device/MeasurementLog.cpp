#include "pch.h"
#include "MeasurementLog.h"
#include "Settings/UserSettings.h"

using namespace Axodox::Infrastructure;
using namespace std;
using namespace std::chrono;
using namespace winrt::Windows::Storage;
using namespace WireBar::Alerts;

namespace
{
  const char* GetLevelName(AlertLevel level)
  {
    switch (level)
    {
    case AlertLevel::Warning: return "Warning";
    case AlertLevel::Alarm: return "Alarm";
    default: return "Normal";
    }
  }

  //Empty for a sensor which is not fitted
  void AppendTemperature(string& row, float value)
  {
    row += ',';
    if (!isnan(value)) row += format("{:.1f}", value);
  }
}

namespace WireBar::Device
{
  MeasurementLog::MeasurementLog() :
    _folder(filesystem::path(ApplicationData::Current().LocalFolder().Path().c_str()) / Settings::MeasurementLogFolder)
  { }

  MeasurementLog::~MeasurementLog()
  {
    Close();
  }

  void MeasurementLog::Enable(bool isEnabled)
  {
    if (isEnabled == _isEnabled) return;

    _isEnabled = isEnabled;
    _hasFailed = false;
    if (!isEnabled) Close();
    _logger.log(log_severity::information, "Measurement log {}.", isEnabled ? "on" : "off");
  }

  void MeasurementLog::Write(const SensorReading& reading, AlertLevel level)
  {
    if (!_isEnabled || _hasFailed) return;

    SYSTEMTIME time;
    GetLocalTime(&time);
    auto day = time.wYear * 10000u + time.wMonth * 100u + time.wDay;
    if ((day != _day || !_file.is_open()) && !Open(time, day)) return;

    auto row = format("{:04}-{:02}-{:02} {:02}:{:02}:{:02}.{:03},{:.1f},{:.2f},{:.3f}",
      time.wYear, time.wMonth, time.wDay, time.wHour, time.wMinute, time.wSecond, time.wMilliseconds,
      reading.TotalPower, reading.TotalCurrent, reading.AverageVoltage);
    for (auto current : reading.PinCurrents) row += format(",{:.2f}", current);
    for (auto voltage : reading.PinVoltages) row += format(",{:.3f}", voltage);
    for (auto temperature : reading.Temperatures) AppendTemperature(row, temperature);
    row += format(",{},{:#06x},{:#06x},{}\n", reading.FanDuty, reading.FaultStatus, reading.FaultLog, GetLevelName(level));

    _file << row;

    auto now = steady_clock::now();
    if (level != AlertLevel::Normal || now - _lastFlush >= _flushInterval)
    {
      _file.flush();
      _lastFlush = now;
    }

    if (!_file) Fail("Writing the measurement log failed");
  }

  bool MeasurementLog::Open(const SYSTEMTIME& time, uint32_t day)
  {
    Close();

    error_code error;
    filesystem::create_directories(_folder, error);
    if (error)
    {
      Fail(format("Creating the measurement log's folder failed: {}", error.message()));
      return false;
    }

    auto path = _folder / format("WireBar-{:04}-{:02}-{:02}.csv", time.wYear, time.wMonth, time.wDay);
    auto isNew = !filesystem::exists(path, error) || filesystem::file_size(path, error) == 0;

    _file.open(path, ios::binary | ios::app);
    if (!_file)
    {
      Fail("Opening the measurement log failed");
      return false;
    }

    //UTF-8 with a byte order mark, so spreadsheets read the degree signs
    if (isNew)
    {
      _file << "\xEF\xBB\xBF" "Time,Power (W),Current (A),Voltage (V)";
      for (int pin = 1; pin <= int(PinCount); pin++) _file << format(",Wire {} current (A)", pin);
      for (int pin = 1; pin <= int(PinCount); pin++) _file << format(",Wire {} voltage (V)", pin);
      _file << ",In (\xC2\xB0" "C),Out (\xC2\xB0" "C),Probe 1 (\xC2\xB0" "C),Probe 2 (\xC2\xB0" "C),Fan (%),Faults,Fault log,Alert\n";
    }

    _day = day;
    _lastFlush = steady_clock::now();
    _logger.log(log_severity::information, "Logging measurements to {}.", path.filename().string());
    return true;
  }

  void MeasurementLog::Close()
  {
    if (_file.is_open()) _file.close();
    _file.clear();
    _day = 0;
  }

  void MeasurementLog::Fail(string_view what)
  {
    _logger.log(log_severity::error, "{}, measurements are not logged until it is turned on again.", what);
    _hasFailed = true;
    Close();
  }
}
