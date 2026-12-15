#pragma once
#include "App.xaml.g.h"

namespace winrt::WireBar::implementation
{
  //One process hosts either the Game Bar widgets (the Widget application) or the settings window (the Settings
  //application): each is a separate application of the package, so they never share a process
  struct App : AppT<App>
  {
    static constexpr std::wstring_view WidgetId = L"WireBar";
    static constexpr std::wstring_view SettingsWidgetId = L"WireBar.Settings";

    App();

    void OnLaunched(Windows::ApplicationModel::Activation::LaunchActivatedEventArgs const& e);
    void OnActivated(Windows::ApplicationModel::Activation::IActivatedEventArgs const& e);

  private:
    inline static const Axodox::Infrastructure::logger _logger{ "App" };

    std::mutex _mutex;
    Microsoft::Gaming::XboxGameBar::XboxGameBarWidget _widget{ nullptr };
    Microsoft::Gaming::XboxGameBar::XboxGameBarWidget _settingsWidget{ nullptr };

    static void Start(std::string_view role);
    void ActivateWidget(Microsoft::Gaming::XboxGameBar::XboxGameBarWidgetActivatedEventArgs const& args);
    static fire_and_forget EnsureTrayApp();
  };
}
