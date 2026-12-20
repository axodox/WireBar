#pragma once
#include "Alerts/AlarmActions.h"
#include "Alerts/AlertEvaluator.h"
#include "Alerts/AlertToasts.h"
#include "Alerts/ToastActivator.h"
#include "Device/DeviceMonitor.h"
#include "Device/MeasurementLog.h"
#include "Ipc/Messages.h"
#include "Ipc/PipeServer.h"
#include "Notice/GpuLoadMonitor.h"
#include "Notice/ProtectedNotice.h"
#include "Settings/SettingsStore.h"

namespace WireBar
{
  //The notification area icon and its hidden window, which owns the device monitor and the pipe server, and passes the
  //device's state and readings on to the widget and the settings
  class TrayApp
  {
  public:
    static constexpr wchar_t WindowClassName[] = L"WireBar.Tray";

    //Posted to the running instance by a second one, to open the dashboard
    static constexpr UINT OpenDashboardMessage = WM_APP + 2;

    //Testing, with the WIREBAR_DEBUG environment variable set to 1: posted by a second instance started with
    ///simulate:warning, /simulate:alarm or /simulate:off (or picked from the tray menu), to change the readings as if
    //over a threshold, a simulated alarm's actions being only logged; or with /simulate:splash, to show the protected
    //splash screen as if a game started
    static constexpr UINT SimulateMessage = WM_APP + 7;

    enum class Simulation : uint8_t
    {
      None,
      Warning,
      Alarm,
      Splash //shows the protected splash screen, as if a game started
    };

    explicit TrayApp(bool isUserLaunch);
    ~TrayApp();

    TrayApp(const TrayApp&) = delete;
    TrayApp& operator=(const TrayApp&) = delete;

    int Run();

  private:
    inline static const Axodox::Infrastructure::logger _logger{ "TrayApp" };
    static constexpr UINT _iconMessage = WM_APP + 1;
    static constexpr UINT _deviceStateMessage = WM_APP + 4;
    static constexpr UINT _readingMessage = WM_APP + 5;
    static constexpr UINT _settingsMessage = WM_APP + 6;
    static constexpr UINT _alertCommandMessage = WM_APP + 8;
    static constexpr UINT _toastMessage = WM_APP + 9;
    static constexpr UINT _gpuLoadMessage = WM_APP + 10; //wParam: the load in tenths of %
    static constexpr UINT _termsCommandMessage = WM_APP + 11; //wParam: the Ipc::TermsCommand
    static constexpr UINT_PTR _protectionOffTimer = 1;
    static constexpr UINT_PTR _noticeTimer = 2;

    //How long after startup a missing WireView counts as disconnected, as finding it takes a moment
    static constexpr UINT _protectionOffDelay = 10000;

    //What the window opened from the desktop shows first
    enum class WindowView : uint8_t
    {
      Dashboard,
      Settings,
      Terms
    };

    enum class MenuCommand : UINT
    {
      None,
      Dashboard,
      Settings,
      SimulateWarning,
      SimulateAlarm,
      StopSimulation,
      ShowSplash,
      ShowTerms,
      Exit
    };

    HWND _window = nullptr;
    HICON _icon = nullptr;
    HICON _grayIcon = nullptr; //until the terms are accepted
    bool _isMonitoring = false; //the device is read only once the terms are accepted
    Settings::SettingsStore _settingsStore;
    UINT _taskbarCreatedMessage = 0;
    std::unique_ptr<Device::DeviceMonitor> _monitor;
    std::unique_ptr<Ipc::PipeServer> _server;
    Axodox::Infrastructure::event_subscription _stateChangedSubscription;
    Axodox::Infrastructure::event_subscription _readingReceivedSubscription;
    Axodox::Infrastructure::event_subscription _clientConnectedSubscription;
    Axodox::Infrastructure::event_subscription _messageReceivedSubscription;
    std::atomic<uint32_t> _sequence = 0;
    std::chrono::steady_clock::time_point _lastReadingBroadcast;

    Alerts::AlertEvaluator _alertEvaluator;
    Alerts::AlarmActions _alarmActions;
    mutable std::mutex _alertMutex;
    Alerts::AlertState _alertState; //read by the pipe's threads too
    bool _isDebug = false; //WIREBAR_DEBUG=1: simulating is allowed
    Simulation _simulation = Simulation::None;
    Alerts::AlertToasts _toasts;
    std::unique_ptr<Alerts::ToastActivator> _toastActivator;
    bool _wasConnected = false;
    Device::MeasurementLog _measurementLog;

    //The protected splash screen, in ambient mode
    std::unique_ptr<Notice::GpuLoadMonitor> _gpuLoadMonitor;
    Notice::ProtectedNotice _protectedNotice;
    std::atomic_bool _isNoticeShown = false; //read by the pipe's threads too

    static LRESULT CALLBACK WindowProc(HWND window, UINT message, WPARAM wParam, LPARAM lParam);
    LRESULT HandleMessage(UINT message, WPARAM wParam, LPARAM lParam);

    void AddIcon();
    void RemoveIcon();
    void UpdateIcon();
    HICON CurrentIcon();
    void Exit();

    bool HasAcceptedTerms() const;
    void StartMonitoring();
    void OnTermsCommand(Ipc::TermsCommand command);
    void UpdateTip(std::wstring_view text);
    void ShowMenu();

    void OpenWindow(WindowView view);
    void OnDeviceStateChanged();
    void OnReadingReceived();
    void UpdateTip();
    void EvaluateAlert(Device::SensorReading& reading, const Settings::UserSettings& settings);
    void EndAlert();
    void SetAlertState(const Alerts::AlertState& state);
    Alerts::AlertState AlertState() const;
    void OnAlertCommand(Alerts::AlertCommand command);
    void OnToastCommand(Alerts::AlertToasts::Command command);
    void UpdateProtectionOff();
    void Simulate(Simulation simulation);
    void OnSettingsChanged();
    void ApplySettings(const Settings::UserSettings& settings);
    void UpdateGpuLoadMonitor(const Settings::UserSettings& settings);
    void OnGpuLoad(float load);
    void ShowNotice();
    void HideNotice();
    void OnMessageReceived(Ipc::PipeChannel* sender, std::span<const uint8_t> message);
  };
}
