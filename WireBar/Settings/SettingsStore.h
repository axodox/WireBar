#pragma once
#include "Settings/UserSettings.h"

namespace WireBar::Settings
{
  //Keeps the user's settings in settings.json in the package's local folder; thread-safe
  class SettingsStore
  {
  public:
    SettingsStore();

    UserSettings Get() const;

    //Validates and saves them; returns what was kept
    UserSettings Set(UserSettings settings);

  private:
    inline static const Axodox::Infrastructure::logger _logger{ "SettingsStore" };

    std::filesystem::path _path;
    mutable std::mutex _mutex;
    UserSettings _settings;

    void Load();
    void Save() const;
  };
}
