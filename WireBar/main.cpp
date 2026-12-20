#include "pch.h"
#include "TrayApp.h"

using namespace Axodox::Infrastructure;
using namespace std;
using namespace winrt;
using namespace winrt::Windows::ApplicationModel;
using namespace winrt::Windows::ApplicationModel::Activation;
using namespace winrt::Windows::Storage;
using namespace WireBar;

namespace
{
  const logger _logger{ "Main" };

  void StartLogging()
  {
#ifdef _DEBUG
    logger::severity(log_severity::debug);
#endif

    try
    {
      logger::file(filesystem::path(ApplicationData::Current().LocalFolder().Path().c_str()) / L"Tray.log");
    }
    catch (...)
    {
      //Without package identity there is no LocalState; the log still goes to the debugger
    }
  }

  //Started by the widget (FullTrustProcessLauncher's Background parameter group) to make sure protection is on
  bool IsBackgroundLaunch(wstring_view commandLine)
  {
    return commandLine.find(L"/background") != wstring_view::npos;
  }

  //Started by Windows for a click on one of our toasts, see the manifest: the click itself comes to the ToastActivator
  bool IsToastLaunch(wstring_view commandLine)
  {
    return commandLine.find(L"-ToastActivated") != wstring_view::npos;
  }

  //Started by the user (Start menu) rather than at sign-in, by the widget or for a toast
  bool IsUserLaunch(wstring_view commandLine)
  {
    if (IsBackgroundLaunch(commandLine) || IsToastLaunch(commandLine)) return false;

    try
    {
      auto arguments = AppInstance::GetActivatedEventArgs();
      if (!arguments) return true;

      _logger.log(log_severity::information, "Activation kind {}.", int(arguments.Kind()));
      return arguments.Kind() != ActivationKind::StartupTask;
    }
    catch (...)
    {
      return true;
    }
  }

  //Asks the running instance to open the settings, allowing it to take the foreground; or with /simulate:warning,
  ///simulate:alarm, /simulate:off or /simulate:splash, to simulate (it only does so with WIREBAR_DEBUG=1)
  void ForwardToRunningInstance(wstring_view commandLine)
  {
    auto window = FindWindowW(TrayApp::WindowClassName, nullptr);
    if (!window) return;

    DWORD processId = 0;
    GetWindowThreadProcessId(window, &processId);
    AllowSetForegroundWindow(processId);

    if (commandLine.find(L"/simulate:") != wstring_view::npos)
    {
      auto simulation = TrayApp::Simulation::None;
      if (commandLine.find(L"/simulate:warning") != wstring_view::npos) simulation = TrayApp::Simulation::Warning;
      if (commandLine.find(L"/simulate:alarm") != wstring_view::npos) simulation = TrayApp::Simulation::Alarm;
      if (commandLine.find(L"/simulate:splash") != wstring_view::npos) simulation = TrayApp::Simulation::Splash;
      PostMessageW(window, TrayApp::SimulateMessage, WPARAM(simulation), 0);
      return;
    }

    PostMessageW(window, TrayApp::OpenDashboardMessage, 0, 0);
  }
}

int WINAPI wWinMain(HINSTANCE, HINSTANCE, PWSTR commandLine, int)
{
  init_apartment(apartment_type::single_threaded);
  StartLogging();

  handle instanceMutex{ CreateMutexW(nullptr, false, L"Local\\WireBar.Tray") };
  if (GetLastError() == ERROR_ALREADY_EXISTS)
  {
    if (!IsBackgroundLaunch(commandLine) && !IsToastLaunch(commandLine))
    {
      _logger.log(log_severity::information, "Already running, forwarding.");
      ForwardToRunningInstance(commandLine);
    }
    return 0;
  }

  SetProcessDpiAwarenessContext(DPI_AWARENESS_CONTEXT_PER_MONITOR_AWARE_V2);
  _logger.log(log_severity::information, "WireBar {} started, process {}.", WIREBAR_VERSION, GetCurrentProcessId());

  try
  {
    TrayApp app{ IsUserLaunch(commandLine) };
    return app.Run();
  }
  catch (const hresult_error& error)
  {
    _logger.log(log_severity::fatal, L"Failed: {} ({:#x}).", error.message().c_str(), uint32_t(error.code()));
    return 1;
  }
  catch (const std::exception& error)
  {
    _logger.log(log_severity::fatal, "Failed: {}.", error.what());
    return 1;
  }
  catch (...)
  {
    _logger.log(log_severity::fatal, "Failed with an unknown error.");
    return 1;
  }
}
