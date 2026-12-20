#include "pch.h"
#include "App.h"
#include "LiveLink.h"
#include "SettingsPage.h"
#include "WidgetPage.h"

using namespace Axodox::Infrastructure;
using namespace Axodox::Threading;
using namespace std;
using namespace winrt;
using namespace winrt::Microsoft::Gaming::XboxGameBar;
using namespace winrt::Windows::ApplicationModel;
using namespace winrt::Windows::ApplicationModel::Activation;
using namespace winrt::Windows::Foundation;
using namespace winrt::Windows::Storage;
using namespace winrt::Windows::UI::Xaml;
using namespace winrt::Windows::UI::Xaml::Controls;

namespace winrt::WireBar::implementation
{
  App::App()
  {
#if defined _DEBUG && !defined DISABLE_XAML_GENERATED_BREAK_ON_UNHANDLED_EXCEPTION
    UnhandledException([](IInspectable const&, UnhandledExceptionEventArgs const& e) {
      _logger.log(log_severity::fatal, L"Unhandled exception: {}.", e.Message().c_str());
      if (IsDebuggerPresent()) __debugbreak();
    });
#endif
  }

  void App::OnLaunched(LaunchActivatedEventArgs const& e)
  {
    Start("Window");
    _logger.log(log_severity::information, L"Launched as a window ({}).", e.Arguments().empty() ? L"no arguments" : e.Arguments().c_str());

    //The tray app says which view to show: "dashboard" or "settings"
    auto window = Window::Current();
    if (auto shown = window.Content().try_as<Frame>())
    {
      if (auto page = shown.Content().try_as<WireBar::SettingsPage>())
      {
        get_self<SettingsPage>(page)->ShowView(SettingsPage::ParseView(e.Arguments()));
      }
    }
    else
    {
      //About the settings' size; once their layout is known, the page fits the window to them
      winrt::Windows::UI::ViewManagement::ApplicationView::PreferredLaunchViewSize(Size(1096, 620));
      winrt::Windows::UI::ViewManagement::ApplicationView::PreferredLaunchWindowingMode(winrt::Windows::UI::ViewManagement::ApplicationViewWindowingMode::PreferredLaunchViewSize);

      Frame frame;
      frame.Navigate(xaml_typename<WireBar::SettingsPage>(), box_value(e.Arguments()));
      window.Content(frame);
    }
    window.Activate();
  }

  void App::OnActivated(IActivatedEventArgs const& e)
  {
    if (e.Kind() != ActivationKind::Protocol) return;

    auto protocolArgs = e.try_as<IProtocolActivatedEventArgs>();
    if (!protocolArgs || protocolArgs.Uri().SchemeName() != L"ms-gamebarwidget") return;

    auto widgetArgs = e.try_as<XboxGameBarWidgetActivatedEventArgs>();
    if (!widgetArgs) return;

    Start("GameBar");
    _logger.log(log_severity::information, L"Activated as {} (launch: {}).", widgetArgs.AppExtensionId().c_str(), widgetArgs.IsLaunchActivation());

    //Repeated activations of a widget must not create it again
    if (widgetArgs.IsLaunchActivation()) ActivateWidget(widgetArgs);
  }

  void App::Start(string_view role)
  {
    static once_flag isStarted;
    call_once(isStarted, [role] {
      set_thread_name(role == "Window" ? "* settings ui" : "* widget ui");

      try
      {
        logger::file(filesystem::path(ApplicationData::Current().LocalFolder().Path().c_str()) / std::format("App-{}.log", role));
      }
      catch (...)
      {
      }

      _logger.log(log_severity::information, "WireBar {} app started as {}, process {}, package {}.",
        WIREBAR_VERSION, role, GetCurrentProcessId(), to_string(Package::Current().Id().FamilyName()));

      dependencies.resolve<::WireBar::LiveLink>()->Start(role);
    });
  }

  void App::ActivateWidget(XboxGameBarWidgetActivatedEventArgs const& args)
  {
    auto window = Window::Current();

    Frame frame;
    window.Content(frame);

    XboxGameBarWidget widget{ args, window.CoreWindow(), frame };
    auto isSettings = args.AppExtensionId() == SettingsWidgetId;
    {
      lock_guard lock(_mutex);
      (isSettings ? _settingsWidget : _widget) = widget;
    }

    //Released when its window closes; the last one's never does, the process is suspended instead
    window.Closed([weak = get_weak(), isSettings](auto&&, auto&&) {
      if (auto self = weak.get())
      {
        lock_guard lock(self->_mutex);
        (isSettings ? self->_settingsWidget : self->_widget) = nullptr;
      }
    });

    if (isSettings)
    {
      frame.Navigate(xaml_typename<WireBar::SettingsPage>(), widget);
    }
    else
    {
      frame.Navigate(xaml_typename<WireBar::WidgetPage>(), widget);
      EnsureTrayApp();
    }

    window.Activate();
  }

  fire_and_forget App::EnsureTrayApp()
  {
    try
    {
      //Starts the tray app if it is not running, e.g. after the user exited it; it does not open the settings. As the
      //Tray app: started as the widget's own full-trust process, it would toast as the widget and could not take
      //the toasts' clicks
      co_await FullTrustProcessLauncher::LaunchFullTrustProcessForAppAsync(L"Tray", L"Background");
    }
    catch (...)
    {
      _logger.log(log_severity::warning, L"Starting the tray app failed: {}.", to_message().c_str());
    }
  }
}
