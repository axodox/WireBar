#include "pch.h"
#include "Package.h"

using namespace std;
using namespace winrt;

namespace WireBar::Infrastructure
{
  wstring GetPackageFamilyName()
  {
    UINT32 length = 0;
    auto result = GetCurrentPackageFamilyName(&length, nullptr);
    if (result != ERROR_INSUFFICIENT_BUFFER) throw_hresult(HRESULT_FROM_WIN32(result));

    wstring name(length, L'\0');
    check_win32(GetCurrentPackageFamilyName(&length, name.data()));
    name.resize(length - 1);
    return name;
  }

  wstring GetApplicationId(wstring_view applicationName)
  {
    return std::format(L"{}!{}", GetPackageFamilyName(), applicationName);
  }
}
