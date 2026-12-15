#include "pch.h"
#include "TrayApp.h"
#include "Infrastructure/Package.h"
#include "Ipc/Messages.h"
#include "Ipc/PipeNames.h"
#include "Ipc/PipeSecurity.h"

using namespace Axodox::Infrastructure;
using namespace std;
using namespace std::chrono;
using namespace winrt;
using namespace WireBar::Device;
using namespace WireBar::Infrastructure;
using namespace WireBar::Ipc;
using namespace WireBar::Settings;

namespace WireBar
{
  TrayApp::TrayApp(bool isUserLaunch)
  {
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

    AddIcon();
    UpdateTip();
    _monitor->Open();

    if (isUserLaunch) OpenSettings();
  }

  TrayApp::~TrayApp()
  {
    //The server first, as its threads read the monitor's state
    _server.reset();
    _monitor.reset();
    if (_window)
    {
      RemoveIcon();
      DestroyWindow(_window);
    }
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
    if (app && app->_window == window) return app->HandleMessage(message, wParam, lParam);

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
        OpenSettings();
        break;
      case WM_CONTEXTMENU:
        ShowMenu();
        break;
      }
      return 0;
    case OpenSettingsMessage:
      OpenSettings();
      return 0;
    case SnapshotMessage:
      RequestSnapshots();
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
    case WM_TIMER:
      if (wParam == _snapshotTimer)
      {
        KillTimer(_window, _snapshotTimer);
        RequestSnapshots();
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
    data.hIcon = HICON(LoadImageW(GetModuleHandleW(nullptr), MAKEINTRESOURCEW(1), IMAGE_ICON, GetSystemMetrics(SM_CXSMICON), GetSystemMetrics(SM_CYSMICON), 0));
    wcscpy_s(data.szTip, L"WireBar");
    Shell_NotifyIconW(NIM_ADD, &data);

    data.uVersion = NOTIFYICON_VERSION_4;
    Shell_NotifyIconW(NIM_SETVERSION, &data);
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
    auto menu = CreatePopupMenu();
    AppendMenuW(menu, MF_STRING, UINT_PTR(MenuCommand::Settings), L"Settings");
    AppendMenuW(menu, MF_STRING, UINT_PTR(MenuCommand::Snapshot), L"Save snapshots (debug)");
    AppendMenuW(menu, MF_STRING, UINT_PTR(MenuCommand::DelayedSnapshot), L"Save snapshots in 10 seconds (debug)");
    AppendMenuW(menu, MF_SEPARATOR, 0, nullptr);
    AppendMenuW(menu, MF_STRING, UINT_PTR(MenuCommand::Exit), L"Exit");
    SetMenuDefaultItem(menu, UINT(MenuCommand::Settings), false);

    POINT cursor;
    GetCursorPos(&cursor);

    //Without being the foreground window, the menu would not close when clicking elsewhere
    SetForegroundWindow(_window);
    auto command = MenuCommand(TrackPopupMenu(menu, TPM_RETURNCMD | TPM_NONOTIFY | TPM_RIGHTBUTTON, cursor.x, cursor.y, 0, _window, nullptr));
    DestroyMenu(menu);

    switch (command)
    {
    case MenuCommand::Settings:
      OpenSettings();
      break;
    case MenuCommand::Snapshot:
      RequestSnapshots();
      break;
    case MenuCommand::DelayedSnapshot:
      SetTimer(_window, _snapshotTimer, _snapshotDelay, nullptr);
      _logger.log(log_severity::information, "Snapshots in {} s.", _snapshotDelay / 1000);
      break;
    case MenuCommand::Exit:
      RemoveIcon();
      DestroyWindow(_window);
      _window = nullptr;
      break;
    }
  }

  void TrayApp::OpenSettings()
  {
    try
    {
      auto manager = create_instance<IApplicationActivationManager>(CLSID_ApplicationActivationManager, CLSCTX_LOCAL_SERVER);

      DWORD processId = 0;
      check_hresult(manager->ActivateApplication(GetApplicationId(L"Settings").c_str(), nullptr, AO_NONE, &processId));
      _logger.log(log_severity::information, "Opened the settings, process {}.", processId);
    }
    catch (...)
    {
      _logger.log(log_severity::error, L"Opening the settings failed: {}.", to_message().c_str());
    }
  }

  void TrayApp::RequestSnapshots()
  {
    _server->Broadcast(SerializeSnapshotRequest());
    _logger.log(log_severity::information, "Snapshot requested from {} clients.", _server->ClientCount());
  }

  void TrayApp::OnDeviceStateChanged()
  {
    _server->Broadcast(Serialize(_monitor->State()));
    UpdateTip();
  }

  void TrayApp::OnReadingReceived()
  {
    auto reading = _monitor->LastReading();
    if (!reading) return;

    ++_sequence;
    UpdateTip();

    //The clients only show the readings, at the display rate; within half a read of it, so jitter skips none
    auto settings = _settingsStore.Get();
    auto now = steady_clock::now();
    if (now - _lastReadingBroadcast + milliseconds(*settings.ReadInterval / 2) < milliseconds(*settings.DisplayInterval)) return;

    _lastReadingBroadcast = now;
    _server->Broadcast(Serialize(ReadingMessage{ .Sequence = _sequence, .Sensors = *reading }));
  }

  void TrayApp::UpdateTip()
  {
    auto state = _monitor->State();
    auto reading = _monitor->LastReading();

    if (!state.IsConnected)
    {
      UpdateTip(L"WireBar\nWireView not connected: protection off");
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
  }

  void TrayApp::ApplySettings(const UserSettings& settings)
  {
    _monitor->ReadInterval(milliseconds(*settings.ReadInterval));
  }

  void TrayApp::OnMessageReceived(PipeChannel* sender, span<const uint8_t> message)
  {
    switch (GetMessageType(message))
    {
    case MessageType::Hello:
    {
      auto hello = DeserializeHello(message);
      _logger.log(log_severity::information, "Hello from {} (process {}).", hello.Role, hello.ProcessId);

      //What it missed: the settings, the device's state, and the last reading
      sender->Send(Serialize(_settingsStore.Get()));
      sender->Send(Serialize(_monitor->State()));
      if (auto reading = _monitor->LastReading()) sender->Send(Serialize(ReadingMessage{ .Sequence = _sequence, .Sensors = *reading }));
      break;
    }
    case MessageType::Settings:
      //Saved here, applied and shared on the window's thread
      _settingsStore.Set(DeserializeSettings(message));
      PostMessageW(_window, _settingsMessage, 0, 0);
      break;
    case MessageType::LimitsRequest:
      _logger.log(log_severity::information, "Limits requested.");
      _monitor->RequestLimits();
      break;
    default:
      break;
    }
  }
}
