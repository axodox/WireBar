#pragma once
#include "AlarmSound.h"
#include "AlertEvaluator.h"
#include "ProcessControl.h"

namespace WireBar::Alerts
{
  //Carries out an alarm on the timeline set in the settings: sounds it, asks the GPU-heavy app to close, kills it if
  //still running, then shuts the PC down. Each step happens only while the alarm lasts. Simulated alarms only log the
  //steps (and still sound).
  class AlarmActions
  {
  public:
    //At each evaluation of an alarm; fills in the alarm's part of the state
    void Update(AlertState& state, const AlertEvaluation& evaluation, const Settings::UserSettings& settings, const Device::DeviceLimits& limits, bool isSimulated);

    //When the alarm is over, or the device gone
    void End();

    void Mute();
    void CloseNow();

  private:
    inline static const Axodox::Infrastructure::logger _logger{ "AlarmActions" };

    //Looking for an app to close takes seconds with the GPU counters, so it runs on its own thread, and is repeated
    //only this often while none is found
    static constexpr std::chrono::seconds _targetSearchInterval{ 2 };

    struct TargetSearch
    {
      std::atomic_bool IsDone = false;
      std::optional<ProcessInfo> Result; //set before IsDone
    };

    AlarmSound _sound;
    bool _isActive = false;
    bool _isSimulated = false;
    bool _isMuted = false;
    std::optional<ProcessInfo> _target;
    std::shared_ptr<TargetSearch> _targetSearch; //abandoned, not waited for, when the alarm ends
    std::chrono::steady_clock::time_point _lastTargetSearch;
    bool _isCloseRequested = false;
    bool _isKilled = false;
    bool _isTargetGone = false;
    bool _isShutdownStarted = false;

    void Start(bool isSimulated);
    void UpdateTarget(const Settings::UserSettings& settings);
    void Close();
  };
}
