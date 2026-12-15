#include "pch.h"
#include "PipeSecurity.h"
#include "Infrastructure/Package.h"

using namespace Axodox::Infrastructure;
using namespace std;
using namespace winrt;
using namespace WireBar::Infrastructure;

namespace
{
  const logger _logger{ "PipeSecurity" };

  wstring ToString(PSID sid)
  {
    wchar_t* text = nullptr;
    check_bool(ConvertSidToStringSidW(sid, &text));
    wstring result{ text };
    LocalFree(text);
    return result;
  }

  wstring GetUserSid()
  {
    DWORD size = 0;
    GetTokenInformation(GetCurrentProcessToken(), TokenUser, nullptr, 0, &size);

    vector<uint8_t> buffer(size);
    check_bool(GetTokenInformation(GetCurrentProcessToken(), TokenUser, buffer.data(), size, &size));
    return ToString(reinterpret_cast<TOKEN_USER*>(buffer.data())->User.Sid);
  }

  //A packaged app's AppContainer is named after its package family, in lowercase
  wstring GetAppContainerSid(wstring_view familyName)
  {
    wstring containerName{ familyName };
    ranges::transform(containerName, containerName.begin(), [](wchar_t character) { return wchar_t(towlower(character)); });

    //Inside a packaged process this succeeds without returning a SID
    PSID sid = nullptr;
    if (SUCCEEDED(DeriveAppContainerSidFromAppContainerName(containerName.c_str(), &sid)) && sid)
    {
      unique_ptr<void, decltype(&FreeSid)> sidOwner{ sid, &FreeSid };
      return ToString(sid);
    }

    //So it is derived the way that function does: S-1-15-2 and the first 7 words of the SHA-256 of the name
    array<uint32_t, 8> hash{};
    check_nt(BCryptHash(BCRYPT_SHA256_ALG_HANDLE, nullptr, 0,
      PUCHAR(containerName.data()), ULONG(containerName.size() * sizeof(wchar_t)),
      PUCHAR(hash.data()), ULONG(hash.size() * sizeof(uint32_t))));

    _logger.log(log_severity::debug, "Derived the AppContainer SID from its name's hash.");
    return std::format(L"S-1-15-2-{}-{}-{}-{}-{}-{}-{}", hash[0], hash[1], hash[2], hash[3], hash[4], hash[5], hash[6]);
  }
}

namespace WireBar::Ipc
{
  PipeSecurity GetPackagePipeSecurity(wstring_view name)
  {
    auto familyName = GetPackageFamilyName();
    auto packageSid = GetAppContainerSid(familyName);

    //GetAppContainerNamedObjectPath would give this, but only inside an AppContainer
    DWORD sessionId = 0;
    check_bool(ProcessIdToSessionId(GetCurrentProcessId(), &sessionId));

    PipeSecurity result{
      .Path = std::format(L"\\\\.\\pipe\\Sessions\\{}\\AppContainerNamedObjects\\{}\\{}", sessionId, packageSid, name),
      .Descriptor = std::format(L"D:P(A;;GA;;;{})(A;;GA;;;{})(A;;GA;;;SY)S:(ML;;NW;;;LW)", GetUserSid(), packageSid)
    };

    _logger.log(log_severity::information, L"Pipe {}, security {}.", result.Path, result.Descriptor);
    return result;
  }
}
