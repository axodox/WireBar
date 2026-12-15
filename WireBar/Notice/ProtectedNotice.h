#pragma once
#include "Settings/UserSettings.h"

namespace WireBar::Notice
{
  //When to show the "Protected" splash screen, from the GPU's load: once it stays above the setting for long enough,
  //which is a game starting. Then not again until the load has stayed below the re-arm level for a while, so loading
  //screens and alt-tabbing do not bring it back.
  class ProtectedNotice
  {
  public:
    //True when the splash screen is due now
    bool Update(float load, const Settings::UserSettings& settings, std::chrono::steady_clock::time_point now);

    //Armed again, as at startup
    void Reset();

  private:
    inline static const Axodox::Infrastructure::logger _logger{ "ProtectedNotice" };

    bool _isArmed = true;
    std::optional<std::chrono::steady_clock::time_point> _since; //armed: above the load; disarmed: below the re-arm level
  };
}
