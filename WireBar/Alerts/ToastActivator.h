#pragma once

namespace WireBar::Alerts
{
  //Receives the clicks on our toasts. It is the package's toast activator (see the manifest): Windows calls it in the
  //running tray app, or starts WireBar.exe with -ToastActivated to get one. The calls come in on the registering
  //thread, through its message loop, with the toast's or button's arguments.
  class ToastActivator
  {
  public:
    static constexpr GUID ClassId = { 0x3d243ed4, 0xd5d9, 0x463d, { 0xa0, 0xb0, 0xcf, 0x20, 0x29, 0x4a, 0xf0, 0xc2 } };

    using Handler = std::function<void(std::wstring_view arguments)>;

    explicit ToastActivator(Handler handler);
    ~ToastActivator();

    ToastActivator(const ToastActivator&) = delete;
    ToastActivator& operator=(const ToastActivator&) = delete;

    static void Log(std::wstring_view arguments);

  private:
    inline static const Axodox::Infrastructure::logger _logger{ "ToastActivator" };

    DWORD _registration = 0;
  };
}
