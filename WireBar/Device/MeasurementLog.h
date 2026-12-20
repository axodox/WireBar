#pragma once
#include "Alerts/AlertData.h"
#include "Device/DeviceData.h"

namespace WireBar::Device
{
  //Every reading as a row of a CSV file, one file a day, in the Measurements folder of the package's local folder; only
  //while the user has it turned on (UserSettings::LogMeasurements). Nothing leaves the PC.
  class MeasurementLog
  {
  public:
    MeasurementLog();
    ~MeasurementLog();

    MeasurementLog(const MeasurementLog&) = delete;
    MeasurementLog& operator=(const MeasurementLog&) = delete;

    void Enable(bool isEnabled);

    //The reading as the alarm saw it, and the alert it was at
    void Write(const SensorReading& reading, Alerts::AlertLevel level);

  private:
    inline static const Axodox::Infrastructure::logger _logger{ "MeasurementLog" };

    //Rows reach the disk at least this often, and at once during a warning or alarm
    static constexpr std::chrono::seconds _flushInterval{ 5 };

    std::filesystem::path _folder;
    bool _isEnabled = false;
    bool _hasFailed = false; //until turned on again, so a full disk is not retried at every reading
    std::ofstream _file;
    uint32_t _day = 0; //of the open file, as yyyymmdd
    std::chrono::steady_clock::time_point _lastFlush;

    bool Open(const SYSTEMTIME& time, uint32_t day);
    void Close();
    void Fail(std::string_view what);
  };
}
