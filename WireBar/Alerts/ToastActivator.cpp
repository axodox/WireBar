#include "pch.h"
#include "ToastActivator.h"

using namespace Axodox::Infrastructure;
using namespace std;
using namespace winrt;

namespace
{
  using WireBar::Alerts::ToastActivator;

  struct ActivationCallback : implements<ActivationCallback, INotificationActivationCallback>
  {
    ToastActivator::Handler Handler;

    HRESULT __stdcall Activate(LPCWSTR /*appUserModelId*/, LPCWSTR invokedArgs, const NOTIFICATION_USER_INPUT_DATA* /*data*/, ULONG /*count*/) noexcept override
    {
      try
      {
        wstring_view arguments = invokedArgs ? invokedArgs : L"";
        ToastActivator::Log(arguments);
        Handler(arguments);
        return S_OK;
      }
      catch (...)
      {
        return to_hresult();
      }
    }
  };

  struct ActivationCallbackFactory : implements<ActivationCallbackFactory, IClassFactory>
  {
    ToastActivator::Handler Handler;

    HRESULT __stdcall CreateInstance(IUnknown* outer, REFIID interfaceId, void** result) noexcept override
    {
      if (!result) return E_POINTER;
      *result = nullptr;
      if (outer) return CLASS_E_NOAGGREGATION;

      try
      {
        auto callback = make_self<ActivationCallback>();
        callback->Handler = Handler;
        return callback->QueryInterface(interfaceId, result);
      }
      catch (...)
      {
        return to_hresult();
      }
    }

    HRESULT __stdcall LockServer(BOOL /*lock*/) noexcept override
    {
      return S_OK;
    }
  };
}

namespace WireBar::Alerts
{
  ToastActivator::ToastActivator(Handler handler)
  {
    auto factory = make_self<ActivationCallbackFactory>();
    factory->Handler = move(handler);

    auto result = CoRegisterClassObject(ClassId, factory.as<IUnknown>().get(), CLSCTX_LOCAL_SERVER, REGCLS_MULTIPLEUSE, &_registration);
    if (FAILED(result)) _logger.log(log_severity::warning, "Toast buttons will not work: error {:#010x}.", uint32_t(result));
  }

  void ToastActivator::Log(wstring_view arguments)
  {
    _logger.log(log_severity::information, L"Toast clicked: '{}'.", arguments);
  }

  ToastActivator::~ToastActivator()
  {
    if (_registration) CoRevokeClassObject(_registration);
  }
}
