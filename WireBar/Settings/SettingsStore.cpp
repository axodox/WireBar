#include "pch.h"
#include "SettingsStore.h"

using namespace Axodox::Infrastructure;
using namespace Axodox::Json;
using namespace std;
using namespace winrt;
using namespace winrt::Windows::Storage;

namespace WireBar::Settings
{
  SettingsStore::SettingsStore() :
    _path(filesystem::path(ApplicationData::Current().LocalFolder().Path().c_str()) / "settings.json")
  {
    Load();
  }

  UserSettings SettingsStore::Get() const
  {
    lock_guard lock(_mutex);
    return _settings;
  }

  UserSettings SettingsStore::Set(UserSettings settings)
  {
    settings.Validate();

    lock_guard lock(_mutex);
    _settings = settings;
    Save();
    return settings;
  }

  void SettingsStore::Load()
  {
    error_code error;
    if (!filesystem::exists(_path, error))
    {
      _logger.log(log_severity::information, "No settings saved yet, using the defaults.");
      return;
    }

    ifstream file(_path, ios::binary);
    string text{ istreambuf_iterator<char>(file), istreambuf_iterator<char>() };

    auto settings = try_parse_json<UserSettings>(text);
    if (!settings)
    {
      _logger.log(log_severity::warning, "The settings could not be read, using the defaults.");
      return;
    }

    settings->Validate();
    _settings = *settings;
    _logger.log(log_severity::information, "Settings loaded.");
  }

  void SettingsStore::Save() const
  {
    //Written aside then swapped in, so a crash cannot leave half a file
    auto temporaryPath = _path;
    temporaryPath += L".tmp";

    try
    {
      {
        ofstream file(temporaryPath, ios::binary | ios::trunc);
        file << stringify_json(_settings);
        if (!file) throw runtime_error("Writing the file failed.");
      }

      check_bool(MoveFileExW(temporaryPath.c_str(), _path.c_str(), MOVEFILE_REPLACE_EXISTING | MOVEFILE_WRITE_THROUGH));
      _logger.log(log_severity::information, "Settings saved.");
    }
    catch (...)
    {
      _logger.log(log_severity::error, L"Saving the settings failed: {}.", to_message().c_str());
    }
  }
}
