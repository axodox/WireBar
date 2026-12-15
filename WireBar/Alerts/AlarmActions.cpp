#include "pch.h"
#include "AlarmActions.h"

using namespace Axodox::Infrastructure;
using namespace std;
using namespace std::chrono;
using namespace WireBar::Device;
using namespace WireBar::Settings;

namespace
{
  constexpr float Nan = numeric_limits<float>::quiet_NaN();
}

namespace WireBar::Alerts
{
  void AlarmActions::Update(AlertState& state, const AlertEvaluation& evaluation, const UserSettings& settings, const DeviceLimits& limits, bool isSimulated)
  {
    if (!_isActive || evaluation.IsNewAlarm) Start(isSimulated);

    auto isClosing = *settings.CloseApp;
    state.CloseAt = isClosing ? *settings.CloseDelay : Nan;
    state.KillAt = isClosing ? *settings.CloseDelay + *settings.KillDelay : Nan;
    state.ShutdownAt = *settings.ShutDown ? GetShutdownDelay(settings, limits) : Nan;
    auto duration = evaluation.Duration;

    //Sound
    if (*settings.SoundAlarm && !_isMuted) _sound.Play();
    else _sound.Stop();

    //Close, then kill
    if (isClosing)
    {
      if (!_isCloseRequested) UpdateTarget(settings);

      if (_target && !_isCloseRequested && duration >= state.CloseAt) Close();

      if (_target && _isCloseRequested && !_isKilled && !_isTargetGone)
      {
        if (!_isSimulated && !IsRunning(_target->Id))
        {
          _isTargetGone = true;
          _logger.log(log_severity::information, L"{} closed.", _target->Name);
        }
        else if (duration >= state.KillAt)
        {
          if (_isSimulated) _logger.log(log_severity::warning, L"Simulated: would kill {} ({}).", _target->Name, _target->Id);
          else Kill(_target->Id);
          _isKilled = true;
        }
      }
    }

    //Shut down
    if (*settings.ShutDown && !_isShutdownStarted && duration >= state.ShutdownAt)
    {
      _isShutdownStarted = true;
      if (_isSimulated) _logger.log(log_severity::warning, "Simulated: would shut the PC down.");
      else ShutDownPc();
    }

    state.IsSoundOn = _sound.IsPlaying();
    state.IsMuted = _isMuted;
    state.IsSimulated = _isSimulated;
    state.TargetName = _target ? winrt::to_string(_target->Name) : "";
    state.TargetProcessId = _target ? _target->Id : 0;
    state.IsCloseRequested = _isCloseRequested;
    state.IsKilled = _isKilled;
    state.IsTargetGone = _isTargetGone;
    state.IsShutdownStarted = _isShutdownStarted;
  }

  void AlarmActions::End()
  {
    if (!_isActive) return;

    _sound.Stop();
    _isActive = false;
    _target.reset();
    _targetSearch.reset();
    _logger.log(log_severity::information, "Alarm actions ended.");
  }

  void AlarmActions::Mute()
  {
    if (!_isActive) return;

    _isMuted = true;
    _sound.Stop();
    _logger.log(log_severity::information, "Alarm muted.");
  }

  void AlarmActions::CloseNow()
  {
    if (!_isActive || !_target || _isCloseRequested) return;

    _logger.log(log_severity::information, "Closing now, as asked.");
    Close();
  }

  void AlarmActions::Start(bool isSimulated)
  {
    _isActive = true;
    _isSimulated = isSimulated;
    _isMuted = false;
    _target.reset();
    _targetSearch.reset();
    _lastTargetSearch = {};
    _isCloseRequested = false;
    _isKilled = false;
    _isTargetGone = false;
    _isShutdownStarted = false;
    _logger.log(log_severity::warning, "Alarm actions started{}.", isSimulated ? ", simulated" : "");
  }

  void AlarmActions::UpdateTarget(const UserSettings& settings)
  {
    //A search finished
    if (_targetSearch && _targetSearch->IsDone)
    {
      _target = _targetSearch->Result;
      _targetSearch.reset();
    }

    //Else start one, unless one is running or the last was just now
    auto now = steady_clock::now();
    if (_target || _targetSearch || now - _lastTargetSearch < _targetSearchInterval) return;
    _lastTargetSearch = now;

    auto search = make_shared<TargetSearch>();
    _targetSearch = search;

    thread([search, isForeground = *settings.CloseTarget == AppToClose::ForegroundApp, vendorId = *settings.GpuVendorId, deviceId = *settings.GpuDeviceId] {
      Axodox::Threading::set_thread_name("* target search");
      search->Result = isForeground ? FindForegroundApp() : FindGpuHeavyApp(vendorId, deviceId);
      search->IsDone = true;
    }).detach();
  }

  void AlarmActions::Close()
  {
    _isCloseRequested = true;
    if (_isSimulated)
    {
      _logger.log(log_severity::warning, L"Simulated: would ask {} ({}) to close.", _target->Name, _target->Id);
      return;
    }

    //Without a window to close, it is killed at once
    if (!AskToClose(_target->Id))
    {
      Kill(_target->Id);
      _isKilled = true;
    }
  }
}
