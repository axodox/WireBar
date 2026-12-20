#include "pch.h"
#include "TrayApp.h"
#include "Infrastructure/Package.h"
#include "Ipc/Messages.h"
#include "Ipc/PipeNames.h"
#include "Ipc/PipeSecurity.h"
#include "Gpu/GpuList.h"

using namespace Axodox::Infrastructure;
using namespace std;
using namespace std::chrono;
using namespace winrt;
using namespace WireBar::Alerts;
using namespace WireBar::Device;
using namespace WireBar::Infrastructure;
using namespace WireBar::Ipc;
using namespace WireBar::Notice;
using namespace WireBar::Settings;

namespace
{
  //The icon in grey, for while WireBar is not monitoring
  HICON CreateGrayIcon(HICON icon)
  {
    ICONINFO info{};
    if (!GetIconInfo(icon, &info)) return nullptr;

    HICON result = nullptr;
    BITMAP bitmap{};
    if (info.hbmColor && GetObjectW(info.hbmColor, sizeof(bitmap), &bitmap) && bitmap.bmBitsPixel == 32)
    {
      BITMAPINFO bitmapInfo{};
      bitmapInfo.bmiHeader = { .biSize = sizeof(BITMAPINFOHEADER), .biWidth = bitmap.bmWidth, .biHeight = -bitmap.bmHeight, .biPlanes = 1, .biBitCount = 32, .biCompression = BI_RGB };

      vector<uint32_t> pixels(size_t(bitmap.bmWidth) * bitmap.bmHeight);
      auto context = GetDC(nullptr);
      if (GetDIBits(context, info.hbmColor, 0, bitmap.bmHeight, pixels.data(), &bitmapInfo, DIB_RGB_COLORS))
      {
        for (auto& pixel : pixels)
        {
          uint32_t red = (pixel >> 16) & 0xFF, green = (pixel >> 8) & 0xFF, blue = pixel & 0xFF;
          auto gray = (red * 30 + green * 59 + blue * 11) / 100 * 3 / 4;
          pixel = (pixel & 0xFF000000) | (gray << 16) | (gray << 8) | gray;
        }
        SetDIBits(context, info.hbmColor, 0, bitmap.bmHeight, pixels.data(), &bitmapInfo, DIB_RGB_COLORS);
        result = CreateIconIndirect(&info);
      }
      ReleaseDC(nullptr, context);
    }

    if (info.hbmColor) DeleteObject(info.hbmColor);
    if (info.hbmMask) DeleteObject(info.hbmMask);
    return result;
  }
}

namespace WireBar
{
  TrayApp::TrayApp(bool isUserLaunch)
  {
    array<wchar_t, 8> debug{};
    _isDebug = GetEnvironmentVariableW(L"WIREBAR_DEBUG", debug.data(), DWORD(debug.size())) == 1 && debug[0] == L'1';
    if (_isDebug) _logger.log(log_severity::information, "WIREBAR_DEBUG is set: simulating is allowed.");

    auto instance = GetModuleHandleW(nullptr);

    WNDCLASSEXW windowClass{};
    windowClass.cbSize = sizeof(windowClass);
    windowClass.lpfnWndProc = &WindowProc;
    windowClass.hInstance = instance;
    windowClass.lpszClassName = WindowClassName;
    check_bool(RegisterClassExW(&windowClass));

    //A hidden top-level window rather than a message-only one, as only those receive TaskbarCreated
    _window = check_pointer(CreateWindowExW(0, WindowClassName, L"WireBar", WS_OVERLAPPED, 0, 0, 0, 0, nullptr, nullptr, instance, this));
    _taskbarCreatedMessage = RegisterWindowMessageW(L"TaskbarCreated");

    //Its events are passed to the window's thread, which owns the pipe's broadcasts and the icon
    _monitor = make_unique<DeviceMonitor>();
    ApplySettings(_settingsStore.Get());
    _stateChangedSubscription = _monitor->StateChanged([window = _window](DeviceMonitor*) { PostMessageW(window, _deviceStateMessage, 0, 0); });
    _readingReceivedSubscription = _monitor->ReadingReceived([window = _window](DeviceMonitor*) { PostMessageW(window, _readingMessage, 0, 0); });

    auto security = GetPackagePipeSecurity(PipeName);
    _server = make_unique<PipeServer>(security.Path, security.Descriptor);
    _clientConnectedSubscription = _server->ClientConnected([](PipeServer*, PipeChannel*) {
      _logger.log(log_severity::information, "A client connected.");
    });
    _messageReceivedSubscription = _server->MessageReceived({ this, &TrayApp::OnMessageReceived });
    _server->Open();

    //Clicks on the toasts come in through the window's message loop
    _toastActivator = make_unique<ToastActivator>([window = _window](wstring_view arguments) {
      PostMessageW(window, _toastMessage, WPARAM(AlertToasts::ParseArguments(arguments)), 0);
    });

    AddIcon();
    UpdateTip();

    //Until the terms are accepted nothing is read nor done, and they are shown at every start, however it started
    if (HasAcceptedTerms())
    {
      StartMonitoring();
      if (isUserLaunch) OpenWindow(WindowView::Dashboard);
    }
    else
    {
      _logger.log(log_severity::warning, "The terms are not accepted yet: not monitoring.");
      OpenWindow(WindowView::Terms);
    }
  }

  bool TrayApp::HasAcceptedTerms() const
  {
    return Settings::HasAcceptedTerms(_settingsStore.Get());
  }

  void TrayApp::StartMonitoring()
  {
    if (_isMonitoring) return;

    _isMonitoring = true;
    _monitor->Open();
    SetTimer(_window, _protectionOffTimer, _protectionOffDelay, nullptr);
    UpdateGpuLoadMonitor(_settingsStore.Get());

    //The icon was added grey, before the terms were checked
    UpdateIcon();
    UpdateTip();
  }

  TrayApp::~TrayApp()
  {
    _gpuLoadMonitor.reset();

    //The server first, as its threads read the monitor's state
    _server.reset();
    _monitor.reset();
    if (_window)
    {
      RemoveIcon();
      DestroyWindow(_window);
    }

    if (_icon) DestroyIcon(_icon);
    if (_grayIcon) DestroyIcon(_grayIcon);
  }

  int TrayApp::Run()
  {
    MSG message;
    while (GetMessageW(&message, nullptr, 0, 0))
    {
      TranslateMessage(&message);
      DispatchMessageW(&message);
    }

    return int(message.wParam);
  }

  LRESULT CALLBACK TrayApp::WindowProc(HWND window, UINT message, WPARAM wParam, LPARAM lParam)
  {
    if (message == WM_NCCREATE)
    {
      auto createStruct = reinterpret_cast<CREATESTRUCTW*>(lParam);
      SetWindowLongPtrW(window, GWLP_USERDATA, LONG_PTR(createStruct->lpCreateParams));
    }

    auto app = reinterpret_cast<TrayApp*>(GetWindowLongPtrW(window, GWLP_USERDATA));
    if (app && app->_window == window)
    {
      //The alarm's timeline runs on this thread, so anything holding it up is worth knowing
      auto start = steady_clock::now();
      auto result = app->HandleMessage(message, wParam, lParam);
      auto elapsed = steady_clock::now() - start;
      if (elapsed > 200ms) _logger.log(log_severity::warning, "Message {:#x} took {} ms.", message, duration_cast<milliseconds>(elapsed).count());
      return result;
    }

    return DefWindowProcW(window, message, wParam, lParam);
  }

  LRESULT TrayApp::HandleMessage(UINT message, WPARAM wParam, LPARAM lParam)
  {
    if (message == _taskbarCreatedMessage)
    {
      AddIcon();
      return 0;
    }

    switch (message)
    {
    case _iconMessage:
      switch (LOWORD(lParam))
      {
      case NIN_SELECT:
      case NIN_KEYSELECT:
        OpenWindow(WindowView::Dashboard);
        break;
      case WM_CONTEXTMENU:
        ShowMenu();
        break;
      }
      return 0;
    case OpenDashboardMessage:
      OpenWindow(WindowView::Dashboard);
      return 0;
    case _deviceStateMessage:
      OnDeviceStateChanged();
      return 0;
    case _readingMessage:
      OnReadingReceived();
      return 0;
    case _settingsMessage:
      OnSettingsChanged();
      return 0;
    case _alertCommandMessage:
      OnAlertCommand(AlertCommand(wParam));
      return 0;
    case _toastMessage:
      OnToastCommand(AlertToasts::Command(wParam));
      return 0;
    case SimulateMessage:
      if (!_isDebug || !_isMonitoring) return 0;
      if (Simulation(wParam) == Simulation::Splash) ShowNotice();
      else Simulate(Simulation(wParam));
      return 0;
    case _gpuLoadMessage:
      OnGpuLoad(float(wParam) / 10.f);
      return 0;
    case _termsCommandMessage:
      OnTermsCommand(TermsCommand(wParam));
      return 0;
    case WM_TIMER:
      if (wParam == _protectionOffTimer)
      {
        //A WireView missing since startup counts as disconnected from now on
        KillTimer(_window, _protectionOffTimer);
        _wasConnected = true;
        UpdateProtectionOff();
      }
      else if (wParam == _noticeTimer)
      {
        HideNotice();
      }
      return 0;
    case WM_DESTROY:
      PostQuitMessage(0);
      return 0;
    }

    return DefWindowProcW(_window, message, wParam, lParam);
  }

  void TrayApp::AddIcon()
  {
    NOTIFYICONDATAW data{};
    data.cbSize = sizeof(data);
    data.hWnd = _window;
    data.uID = 1;
    data.uFlags = NIF_MESSAGE | NIF_ICON | NIF_TIP | NIF_SHOWTIP;
    data.uCallbackMessage = _iconMessage;
    data.hIcon = CurrentIcon();
    wcscpy_s(data.szTip, L"WireBar");
    Shell_NotifyIconW(NIM_ADD, &data);

    data.uVersion = NOTIFYICON_VERSION_4;
    Shell_NotifyIconW(NIM_SETVERSION, &data);
  }

  HICON TrayApp::CurrentIcon()
  {
    if (!_icon) _icon = HICON(LoadImageW(GetModuleHandleW(nullptr), MAKEINTRESOURCEW(1), IMAGE_ICON, GetSystemMetrics(SM_CXSMICON), GetSystemMetrics(SM_CYSMICON), 0));
    if (_isMonitoring) return _icon;

    if (!_grayIcon && _icon) _grayIcon = CreateGrayIcon(_icon);
    return _grayIcon ? _grayIcon : _icon;
  }

  void TrayApp::UpdateIcon()
  {
    NOTIFYICONDATAW data{};
    data.cbSize = sizeof(data);
    data.hWnd = _window;
    data.uID = 1;
    data.uFlags = NIF_ICON;
    data.hIcon = CurrentIcon();
    Shell_NotifyIconW(NIM_MODIFY, &data);
  }

  void TrayApp::Exit()
  {
    _logger.log(log_severity::information, "Exiting.");
    RemoveIcon();
    DestroyWindow(_window);
    _window = nullptr;
  }

  void TrayApp::RemoveIcon()
  {
    NOTIFYICONDATAW data{};
    data.cbSize = sizeof(data);
    data.hWnd = _window;
    data.uID = 1;
    Shell_NotifyIconW(NIM_DELETE, &data);
  }

  void TrayApp::UpdateTip(wstring_view text)
  {
    NOTIFYICONDATAW data{};
    data.cbSize = sizeof(data);
    data.hWnd = _window;
    data.uID = 1;
    data.uFlags = NIF_TIP | NIF_SHOWTIP;
    wcsncpy_s(data.szTip, text.data(), min(text.size(), size(data.szTip) - 1));
    Shell_NotifyIconW(NIM_MODIFY, &data);
  }

  void TrayApp::ShowMenu()
  {
    //Before the terms are accepted, only they can be shown
    auto isAccepted = HasAcceptedTerms();
    auto menu = CreatePopupMenu();
    if (!isAccepted)
    {
      AppendMenuW(menu, MF_STRING, UINT_PTR(MenuCommand::ShowTerms), L"Show the terms");
    }
    else
    {
      AppendMenuW(menu, MF_STRING, UINT_PTR(MenuCommand::Dashboard), L"Dashboard");
      AppendMenuW(menu, MF_STRING, UINT_PTR(MenuCommand::Settings), L"Settings");
    }
    if (_isDebug && isAccepted)
    {
      AppendMenuW(menu, MF_SEPARATOR, 0, nullptr);
      AppendMenuW(menu, MF_STRING | (_simulation == Simulation::Warning ? MF_CHECKED : 0), UINT_PTR(MenuCommand::SimulateWarning), L"Simulate a power warning");
      AppendMenuW(menu, MF_STRING | (_simulation == Simulation::Alarm ? MF_CHECKED : 0), UINT_PTR(MenuCommand::SimulateAlarm), L"Simulate a wire over its limit (actions only logged)");
      AppendMenuW(menu, MF_STRING | (_simulation == Simulation::None ? MF_GRAYED : 0), UINT_PTR(MenuCommand::StopSimulation), L"Stop simulating");
      AppendMenuW(menu, MF_STRING, UINT_PTR(MenuCommand::ShowSplash), L"Show the monitoring splash screen");
    }
    AppendMenuW(menu, MF_SEPARATOR, 0, nullptr);
    AppendMenuW(menu, MF_STRING, UINT_PTR(MenuCommand::Exit), L"Exit");
    SetMenuDefaultItem(menu, UINT(isAccepted ? MenuCommand::Dashboard : MenuCommand::ShowTerms), false);

    POINT cursor;
    GetCursorPos(&cursor);

    //Without being the foreground window, the menu would not close when clicking elsewhere
    SetForegroundWindow(_window);
    auto command = MenuCommand(TrackPopupMenu(menu, TPM_RETURNCMD | TPM_NONOTIFY | TPM_RIGHTBUTTON, cursor.x, cursor.y, 0, _window, nullptr));
    DestroyMenu(menu);

    switch (command)
    {
    case MenuCommand::Dashboard:
      OpenWindow(WindowView::Dashboard);
      break;
    case MenuCommand::Settings:
      OpenWindow(WindowView::Settings);
      break;
    case MenuCommand::SimulateWarning:
      Simulate(Simulation::Warning);
      break;
    case MenuCommand::SimulateAlarm:
      Simulate(Simulation::Alarm);
      break;
    case MenuCommand::StopSimulation:
      Simulate(Simulation::None);
      break;
    case MenuCommand::ShowSplash:
      ShowNotice();
      break;
    case MenuCommand::ShowTerms:
      OpenWindow(WindowView::Terms);
      break;
    case MenuCommand::Exit:
      Exit();
      break;
    }
  }

  void TrayApp::OpenWindow(WindowView view)
  {
    //The window is the package's Settings application; the argument picks its view, also when it is already open.
    //Before the terms are accepted, it shows only them
    if (!HasAcceptedTerms()) view = WindowView::Terms;
    auto argument = view == WindowView::Dashboard ? L"dashboard" : view == WindowView::Settings ? L"settings" : L"terms";
    try
    {
      auto manager = create_instance<IApplicationActivationManager>(CLSID_ApplicationActivationManager, CLSCTX_LOCAL_SERVER);

      DWORD processId = 0;
      check_hresult(manager->ActivateApplication(GetApplicationId(L"Settings").c_str(), argument, AO_NONE, &processId));
      _logger.log(log_severity::information, L"Opened the {}, process {}.", argument, processId);
    }
    catch (...)
    {
      _logger.log(log_severity::error, L"Opening the {} failed: {}.", argument, to_message().c_str());
    }
  }

  void TrayApp::OnDeviceStateChanged()
  {
    //Without readings nothing can be told, nor done safely
    auto state = _monitor->State();
    if (!state.IsConnected) EndAlert();

    _server->Broadcast(Serialize(state));
    UpdateTip();
    UpdateProtectionOff();
  }

  void TrayApp::OnReadingReceived()
  {
    auto reading = _monitor->LastReading();
    if (!reading) return;

    ++_sequence;
    auto settings = _settingsStore.Get();
    EvaluateAlert(*reading, settings);
    _measurementLog.Write(*reading, AlertState().Level);
    UpdateTip();

    //The clients only show the readings: at the display rate, within half a read of it so jitter skips none, or at
    //every read during an alert
    auto isAlert = AlertState().Level != AlertLevel::Normal;
    auto now = steady_clock::now();
    if (!isAlert && now - _lastReadingBroadcast + milliseconds(*settings.ReadInterval / 2) < milliseconds(*settings.DisplayInterval)) return;

    _lastReadingBroadcast = now;
    _server->Broadcast(Serialize(ReadingMessage{ .Sequence = _sequence, .Sensors = *reading }));
  }

  void TrayApp::EvaluateAlert(SensorReading& reading, const UserSettings& settings)
  {
    auto limits = _monitor->State().Limits;

    //Testing: as if over a threshold
    switch (_simulation)
    {
    case Simulation::Warning:
    {
      //Between the warning and the limit
      auto warning = GetWarningThresholds(settings, limits).Power;
      reading.TotalPower = limits.Power > 0.f ? (warning + limits.Power) / 2.f : 638.f;
      break;
    }
    case Simulation::Alarm:
    {
      auto current = limits.WireCurrent > 0.f ? limits.WireCurrent + 0.7f : 11.2f;
      reading.TotalCurrent += current - reading.PinCurrents[4];
      reading.PinCurrents[4] = current;
      break;
    }
    default:
      break;
    }

    auto evaluation = _alertEvaluator.Evaluate(reading, limits, settings, steady_clock::now());

    Alerts::AlertState state{
      .Level = evaluation.Level,
      .Cause = evaluation.Cause,
      .Pin = evaluation.Pin,
      .Value = evaluation.Value,
      .Threshold = evaluation.Threshold,
      .Duration = evaluation.Duration
    };

    if (evaluation.Level == AlertLevel::Alarm) _alarmActions.Update(state, evaluation, settings, limits, _simulation != Simulation::None);
    else _alarmActions.End();

    state.CanDismiss = evaluation.Level == AlertLevel::Warning && *settings.AllowDismissingWarnings;

    //Faster reads while it matters
    _monitor->ReadInterval(milliseconds(evaluation.Level == AlertLevel::Normal ? *settings.ReadInterval : *settings.AlertReadInterval));

    if (state.Level != AlertLevel::Normal) _logger.log(log_severity::debug, "Alert level {}, cause {}, {:.2f} s.", int(state.Level), int(state.Cause), state.Duration);

    auto wasAlert = AlertState().Level != AlertLevel::Normal;
    SetAlertState(state);
    if (wasAlert || state.Level != AlertLevel::Normal) _server->Broadcast(Serialize(state));
    _toasts.Update(state, *settings.ShowToasts);
  }

  void TrayApp::EndAlert()
  {
    _alertEvaluator.Reset();
    _alarmActions.End();

    if (AlertState().Level == AlertLevel::Normal) return;

    _logger.log(log_severity::warning, "Alert ended, the device is gone.");
    Alerts::AlertState state;
    SetAlertState(state);
    _server->Broadcast(Serialize(state));
    _toasts.Update(state, false);
  }

  void TrayApp::SetAlertState(const Alerts::AlertState& state)
  {
    lock_guard lock(_alertMutex);
    _alertState = state;
  }

  Alerts::AlertState TrayApp::AlertState() const
  {
    lock_guard lock(_alertMutex);
    return _alertState;
  }

  void TrayApp::OnAlertCommand(AlertCommand command)
  {
    switch (command)
    {
    case AlertCommand::CloseNow:
      _alarmActions.CloseNow();
      break;
    case AlertCommand::Mute:
      _alarmActions.Mute();
      break;
    case AlertCommand::DismissWarning:
      if (*_settingsStore.Get().AllowDismissingWarnings) _alertEvaluator.DismissWarning();
      break;
    default:
      break;
    }
  }

  void TrayApp::OnToastCommand(AlertToasts::Command command)
  {
    switch (command)
    {
    case AlertToasts::Command::OpenDashboard:
      OpenWindow(WindowView::Dashboard);
      break;
    case AlertToasts::Command::CloseNow:
      OnAlertCommand(AlertCommand::CloseNow);
      break;
    case AlertToasts::Command::Mute:
      OnAlertCommand(AlertCommand::Mute);
      break;
    case AlertToasts::Command::DismissWarning:
      OnAlertCommand(AlertCommand::DismissWarning);
      break;
    default:
      break;
    }
  }

  void TrayApp::OnTermsCommand(TermsCommand command)
  {
    switch (command)
    {
    case TermsCommand::Show:
      OpenWindow(WindowView::Terms);
      break;
    case TermsCommand::Accept:
    {
      if (HasAcceptedTerms()) break;

      //Kept with the terms' version, so a later change to them asks again
      auto settings = _settingsStore.Get();
      *settings.AcceptedTerms = Settings::TermsVersion;
      _settingsStore.Set(settings);
      _logger.log(log_severity::information, "Terms version {} accepted: monitoring.", Settings::TermsVersion);

      StartMonitoring();
      OnSettingsChanged();
      break;
    }
    case TermsCommand::Quit:
      //Only the terms window's Quit, before they are accepted
      if (!HasAcceptedTerms()) Exit();
      break;
    default:
      break;
    }
  }

  void TrayApp::UpdateProtectionOff()
  {
    if (!_isMonitoring)
    {
      _toasts.HideProtectionOff();
      return;
    }

    //Once per disconnect, and not before it had a chance to find the WireView at startup
    auto isConnected = _monitor->State().IsConnected;
    if (isConnected)
    {
      _wasConnected = true;
      _toasts.HideProtectionOff();
    }
    else if (_wasConnected && *_settingsStore.Get().WarnOnDisconnect)
    {
      _toasts.ShowProtectionOff();
    }
    else
    {
      _toasts.HideProtectionOff();
    }
  }

  void TrayApp::Simulate(Simulation simulation)
  {
    _simulation = simulation;
    _logger.log(log_severity::warning, "Simulating: {}.", simulation == Simulation::Warning ? "a power warning" : simulation == Simulation::Alarm ? "a wire over its limit" : "nothing");
  }

  void TrayApp::UpdateTip()
  {
    auto state = _monitor->State();
    auto reading = _monitor->LastReading();

    if (!_isMonitoring)
    {
      UpdateTip(L"WireBar\nNot monitoring: accept the terms first");
    }
    else if (!state.IsConnected)
    {
      UpdateTip(L"WireBar\nWireView not connected: monitoring off");
    }
    else if (reading)
    {
      auto temperature = reading->HighestTemperature();
      UpdateTip(std::format(L"WireBar\n{:.0f} W · {:.1f} A · {}", reading->TotalPower, reading->HighestPinCurrent(),
        isnan(temperature) ? L"no temperature" : std::format(L"{:.1f} °C", temperature)));
    }
    else
    {
      UpdateTip(L"WireBar\nConnected");
    }
  }

  void TrayApp::OnSettingsChanged()
  {
    auto settings = _settingsStore.Get();
    ApplySettings(settings);
    _server->Broadcast(Serialize(settings));
    UpdateProtectionOff();
  }

  void TrayApp::ApplySettings(const UserSettings& settings)
  {
    _monitor->ReadInterval(milliseconds(*settings.ReadInterval));
    _measurementLog.Enable(*settings.LogMeasurements);
    UpdateGpuLoadMonitor(settings);
  }

  void TrayApp::UpdateGpuLoadMonitor(const UserSettings& settings)
  {
    //The load is only watched for the splash screen, which only ambient mode shows
    auto isNeeded = _isMonitoring && *settings.Overlay == OverlayMode::Ambient && *settings.ShowProtectedNotice;
    auto gpu = isNeeded ? Gpu::FindGpu(*settings.GpuVendorId, *settings.GpuDeviceId) : nullopt;
    if (!gpu)
    {
      if (isNeeded) _logger.log(log_severity::warning, "No dedicated GPU found for the protected splash screen.");
      _gpuLoadMonitor.reset();
      _protectedNotice.Reset();
      HideNotice();
      return;
    }

    auto& luid = gpu->Luid;
    if (_gpuLoadMonitor && _gpuLoadMonitor->GpuLuid().LowPart == luid.LowPart && _gpuLoadMonitor->GpuLuid().HighPart == luid.HighPart) return;

    _logger.log(log_severity::information, L"Protected splash screen on: watching {}.", gpu->Name);
    _gpuLoadMonitor.reset();
    _protectedNotice.Reset();
    _gpuLoadMonitor = make_unique<GpuLoadMonitor>(luid, [window = _window](float load) {
      PostMessageW(window, _gpuLoadMessage, WPARAM(lround(load * 10.f)), 0);
    });
  }

  void TrayApp::OnGpuLoad(float load)
  {
    if (!_gpuLoadMonitor) return;
    if (_protectedNotice.Update(load, _settingsStore.Get(), steady_clock::now())) ShowNotice();
  }

  void TrayApp::ShowNotice()
  {
    auto duration = *_settingsStore.Get().NoticeShowDuration;
    _logger.log(log_severity::information, "Showing the protected splash screen for {:.0f} s.", duration);

    _isNoticeShown = true;
    _server->Broadcast(Serialize(NoticeMessage{ .IsProtectedShown = true }));
    SetTimer(_window, _noticeTimer, UINT(duration * 1000.f), nullptr);
  }

  void TrayApp::HideNotice()
  {
    if (!_isNoticeShown) return;

    KillTimer(_window, _noticeTimer);
    _isNoticeShown = false;
    if (_server) _server->Broadcast(Serialize(NoticeMessage{ .IsProtectedShown = false }));
  }

  void TrayApp::OnMessageReceived(PipeChannel* sender, span<const uint8_t> message)
  {
    switch (GetMessageType(message))
    {
    case MessageType::Hello:
    {
      auto hello = DeserializeHello(message);
      _logger.log(log_severity::information, "Hello from {} (process {}).", hello.Role, hello.ProcessId);

      //What it missed: the settings, the device's state, the alert, and the last reading
      sender->Send(Serialize(_settingsStore.Get()));
      sender->Send(Serialize(_monitor->State()));
      sender->Send(Serialize(AlertState()));
      sender->Send(Serialize(NoticeMessage{ .IsProtectedShown = _isNoticeShown }));
      if (auto reading = _monitor->LastReading()) sender->Send(Serialize(ReadingMessage{ .Sequence = _sequence, .Sensors = *reading }));
      break;
    }
    case MessageType::AlertCommand:
      //Acted on on the window's thread, which owns the alarm
      PostMessageW(_window, _alertCommandMessage, WPARAM(DeserializeAlertCommand(message)), 0);
      break;
    case MessageType::Settings:
    {
      //Saved here, applied and shared on the window's thread; the terms are accepted only by their own command
      auto settings = DeserializeSettings(message);
      *settings.AcceptedTerms = *_settingsStore.Get().AcceptedTerms;
      _settingsStore.Set(settings);
      PostMessageW(_window, _settingsMessage, 0, 0);
      break;
    }
    case MessageType::LimitsRequest:
      _logger.log(log_severity::information, "Limits requested.");
      _monitor->RequestLimits();
      break;
    case MessageType::TermsCommand:
      PostMessageW(_window, _termsCommandMessage, WPARAM(DeserializeTermsCommand(message)), 0);
      break;
    default:
      break;
    }
  }
}
