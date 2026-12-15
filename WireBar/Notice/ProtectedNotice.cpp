#include "pch.h"
#include "ProtectedNotice.h"

using namespace Axodox::Infrastructure;
using namespace std;
using namespace std::chrono;
using namespace WireBar::Settings;

namespace
{
  duration<float> Seconds(float value)
  {
    return duration<float>(value);
  }
}

namespace WireBar::Notice
{
  bool ProtectedNotice::Update(float load, const UserSettings& settings, steady_clock::time_point now)
  {
    if (_isArmed)
    {
      if (load <= *settings.NoticeGpuLoad)
      {
        _since.reset();
        return false;
      }

      if (!_since) _since = now;
      if (now - *_since < Seconds(*settings.NoticeLoadDuration)) return false;

      _logger.log(log_severity::information, "GPU load {:.0f} % for {:.0f} s: a game started.", load, *settings.NoticeLoadDuration);
      _isArmed = false;
      _since.reset();
      return true;
    }
    else
    {
      if (load >= RearmGpuLoad)
      {
        _since.reset();
        return false;
      }

      if (!_since) _since = now;
      if (now - *_since < Seconds(*settings.NoticeRearmDuration)) return false;

      _logger.log(log_severity::information, "GPU load below {:.0f} % for {:.0f} s: armed again.", RearmGpuLoad, *settings.NoticeRearmDuration);
      _isArmed = true;
      _since.reset();
      return false;
    }
  }

  void ProtectedNotice::Reset()
  {
    _isArmed = true;
    _since.reset();
  }
}
