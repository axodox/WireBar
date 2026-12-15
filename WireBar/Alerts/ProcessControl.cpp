#include "pch.h"
#include "ProcessControl.h"
#include "Gpu/GpuList.h"

using namespace Axodox::Infrastructure;
using namespace std;
using namespace std::chrono;
using namespace winrt;

namespace
{
  const logger _logger{ "ProcessControl" };

  //Long enough for a utilization counter to mean something
  constexpr milliseconds GpuSampleDuration{ 300 };

  //Windows' own, which an alarm must never close
  constexpr array<wstring_view, 22> ProtectedNames{
    L"ApplicationFrameHost.exe", L"audiodg.exe", L"csrss.exe", L"ctfmon.exe", L"dwm.exe", L"explorer.exe",
    L"GameBar.exe", L"GameBarFTServer.exe", L"LockApp.exe", L"LogonUI.exe", L"SearchHost.exe", L"ShellExperienceHost.exe",
    L"sihost.exe", L"StartMenuExperienceHost.exe", L"svchost.exe", L"SystemSettings.exe", L"Taskmgr.exe",
    L"TextInputHost.exe", L"winlogon.exe", L"XboxGameBarWidgets.exe", L"XboxPcAppFT.exe", L"Widgets.exe"
  };

  std::optional<wstring> GetProcessName(uint32_t processId)
  {
    handle process{ OpenProcess(PROCESS_QUERY_LIMITED_INFORMATION, false, processId) };
    if (!process) return nullopt;

    wchar_t path[MAX_PATH];
    DWORD size = DWORD(std::size(path));
    if (!QueryFullProcessImageNameW(process.get(), 0, path, &size)) return nullopt;

    return filesystem::path(path).filename().wstring();
  }

  bool IsSameName(wstring_view a, wstring_view b)
  {
    return CompareStringOrdinal(a.data(), int(a.size()), b.data(), int(b.size()), true) == CSTR_EQUAL;
  }

  bool IsOwnPackage(uint32_t processId)
  {
    handle process{ OpenProcess(PROCESS_QUERY_LIMITED_INFORMATION, false, processId) };
    if (!process) return false;

    wchar_t familyName[PACKAGE_FAMILY_NAME_MAX_LENGTH + 1];
    UINT32 length = UINT32(size(familyName));
    if (GetPackageFamilyName(process.get(), &length, familyName) != ERROR_SUCCESS) return false;

    wchar_t ownFamilyName[PACKAGE_FAMILY_NAME_MAX_LENGTH + 1];
    UINT32 ownLength = UINT32(size(ownFamilyName));
    if (GetCurrentPackageFamilyName(&ownLength, ownFamilyName) != ERROR_SUCCESS) return false;

    return wstring_view(familyName) == wstring_view(ownFamilyName);
  }

  bool HasVisibleWindow(uint32_t processId)
  {
    struct Search
    {
      uint32_t ProcessId;
      bool IsFound = false;
    } search{ processId };

    EnumWindows([](HWND window, LPARAM parameter) -> BOOL {
      auto& search = *reinterpret_cast<Search*>(parameter);

      DWORD processId = 0;
      GetWindowThreadProcessId(window, &processId);
      if (processId == search.ProcessId && IsWindowVisible(window) && !GetWindow(window, GW_OWNER))
      {
        search.IsFound = true;
        return false;
      }
      return true;
    }, LPARAM(&search));

    return search.IsFound;
  }

  //An app the alarm may close: of this session, with a window, not Windows' own nor WireBar
  std::optional<WireBar::Alerts::ProcessInfo> GetEligibleApp(uint32_t processId)
  {
    if (processId == 0 || processId == GetCurrentProcessId()) return nullopt;

    DWORD sessionId = 0, ownSessionId = 0;
    if (!ProcessIdToSessionId(processId, &sessionId) || !ProcessIdToSessionId(GetCurrentProcessId(), &ownSessionId) || sessionId != ownSessionId) return nullopt;

    auto name = GetProcessName(processId);
    if (!name) return nullopt;
    if (ranges::any_of(ProtectedNames, [&](wstring_view protectedName) { return IsSameName(*name, protectedName); })) return nullopt;
    if (IsOwnPackage(processId)) return nullopt;
    if (!HasVisibleWindow(processId)) return nullopt;

    return WireBar::Alerts::ProcessInfo{ processId, *name };
  }

  //"pid_1234_luid_0x00000000_0x0000D1B7_phys_0_eng_0_engtype_3D"
  bool TryParseEngineInstance(wstring_view instance, uint32_t& processId, wstring_view& luid)
  {
    if (!instance.starts_with(L"pid_")) return false;

    auto luidStart = instance.find(L"_luid_");
    if (luidStart == wstring_view::npos) return false;

    auto pidText = instance.substr(4, luidStart - 4);
    processId = 0;
    for (auto character : pidText)
    {
      if (character < L'0' || character > L'9') return false;
      processId = processId * 10 + (character - L'0');
    }

    luid = instance.substr(luidStart + 6, 21); //0x........_0x........
    return luid.size() == 21;
  }

  //The busiest engine of each process on the GPU, in %
  unordered_map<uint32_t, double> SampleGpuUsage(const LUID& gpuLuid)
  {
    unordered_map<uint32_t, double> result;

    PDH_HQUERY query = nullptr;
    if (PdhOpenQueryW(nullptr, 0, &query) != ERROR_SUCCESS) return result;

    PDH_HCOUNTER counter = nullptr;
    auto status = PdhAddEnglishCounterW(query, L"\\GPU Engine(*)\\Utilization Percentage", 0, &counter);
    if (status == ERROR_SUCCESS) status = PdhCollectQueryData(query);
    if (status == ERROR_SUCCESS)
    {
      this_thread::sleep_for(GpuSampleDuration);
      status = PdhCollectQueryData(query);
    }

    DWORD bufferSize = 0, count = 0;
    if (status == ERROR_SUCCESS) status = PdhGetFormattedCounterArrayW(counter, PDH_FMT_DOUBLE, &bufferSize, &count, nullptr);

    vector<uint8_t> buffer;
    if (status == PDH_MORE_DATA)
    {
      buffer.resize(bufferSize);
      status = PdhGetFormattedCounterArrayW(counter, PDH_FMT_DOUBLE, &bufferSize, &count, reinterpret_cast<PDH_FMT_COUNTERVALUE_ITEM_W*>(buffer.data()));
    }

    if (status == ERROR_SUCCESS)
    {
      auto luid = std::format(L"0x{:08X}_0x{:08X}", uint32_t(gpuLuid.HighPart), gpuLuid.LowPart);
      auto items = span(reinterpret_cast<PDH_FMT_COUNTERVALUE_ITEM_W*>(buffer.data()), count);
      for (auto& item : items)
      {
        uint32_t processId;
        wstring_view instanceLuid;
        if (!TryParseEngineInstance(item.szName, processId, instanceLuid)) continue;
        if (!IsSameName(instanceLuid, luid)) continue;
        if (item.FmtValue.CStatus != PDH_CSTATUS_VALID_DATA && item.FmtValue.CStatus != PDH_CSTATUS_NEW_DATA) continue;

        auto& usage = result[processId];
        usage = max(usage, item.FmtValue.doubleValue);
      }
    }
    else
    {
      _logger.log(log_severity::warning, "Reading the GPU counters failed: {:#x}.", uint32_t(status));
    }

    PdhCloseQuery(query);
    return result;
  }
}

namespace WireBar::Alerts
{
  std::optional<ProcessInfo> FindForegroundApp()
  {
    DWORD processId = 0;
    GetWindowThreadProcessId(GetForegroundWindow(), &processId);

    auto result = GetEligibleApp(processId);
    _logger.log(log_severity::information, L"Foreground app: {}.", result ? std::format(L"{} ({})", result->Name, result->Id) : L"none that may be closed");
    return result;
  }

  std::optional<ProcessInfo> FindGpuHeavyApp(uint32_t gpuVendorId, uint32_t gpuDeviceId)
  {
    auto gpu = Gpu::FindGpu(gpuVendorId, gpuDeviceId);
    if (!gpu)
    {
      _logger.log(log_severity::warning, "No dedicated GPU found to watch.");
      return nullopt;
    }

    auto usages = SampleGpuUsage(gpu->Luid);

    vector<pair<uint32_t, double>> ranking{ usages.begin(), usages.end() };
    ranges::sort(ranking, greater{}, &pair<uint32_t, double>::second);

    for (auto& [processId, usage] : ranking)
    {
      if (usage < 1.0) break;

      if (auto app = GetEligibleApp(processId))
      {
        _logger.log(log_severity::information, L"GPU-heavy app on {}: {} ({}) at {:.0f} %.", gpu->Name, app->Name, app->Id, usage);
        return app;
      }
    }

    if (ranking.empty()) _logger.log(log_severity::information, L"No app found using {}: no GPU counters for it.", gpu->Name);
    else _logger.log(log_severity::information, L"No app found using {}; the busiest was process {} at {:.1f} %.", gpu->Name, ranking.front().first, ranking.front().second);
    return nullopt;
  }

  bool AskToClose(uint32_t processId)
  {
    struct Search
    {
      uint32_t ProcessId;
      uint32_t Count = 0;
    } search{ processId };

    EnumWindows([](HWND window, LPARAM parameter) -> BOOL {
      auto& search = *reinterpret_cast<Search*>(parameter);

      DWORD processId = 0;
      GetWindowThreadProcessId(window, &processId);
      if (processId == search.ProcessId && IsWindowVisible(window) && !GetWindow(window, GW_OWNER))
      {
        PostMessageW(window, WM_CLOSE, 0, 0);
        search.Count++;
      }
      return true;
    }, LPARAM(&search));

    _logger.log(log_severity::warning, "Asked process {} to close, {} windows.", processId, search.Count);
    return search.Count > 0;
  }

  bool Kill(uint32_t processId)
  {
    handle process{ OpenProcess(PROCESS_TERMINATE, false, processId) };
    auto result = process && TerminateProcess(process.get(), 1);
    _logger.log(result ? log_severity::warning : log_severity::error, "Killing process {} {}.", processId, result ? "succeeded" : "failed");
    return result;
  }

  bool IsRunning(uint32_t processId)
  {
    handle process{ OpenProcess(SYNCHRONIZE, false, processId) };
    return process && WaitForSingleObject(process.get(), 0) == WAIT_TIMEOUT;
  }

  bool ShutDownPc()
  {
    handle token;
    if (OpenProcessToken(GetCurrentProcess(), TOKEN_ADJUST_PRIVILEGES | TOKEN_QUERY, token.put()))
    {
      TOKEN_PRIVILEGES privileges{ .PrivilegeCount = 1 };
      privileges.Privileges[0].Attributes = SE_PRIVILEGE_ENABLED;
      if (LookupPrivilegeValueW(nullptr, SE_SHUTDOWN_NAME, &privileges.Privileges[0].Luid))
      {
        AdjustTokenPrivileges(token.get(), false, &privileges, 0, nullptr, nullptr);
      }
    }

    wchar_t message[] = L"WireBar: a power limit of the GPU's power connector was exceeded.";
    auto error = InitiateShutdownW(nullptr, message, 0, SHUTDOWN_POWEROFF | SHUTDOWN_FORCE_OTHERS | SHUTDOWN_FORCE_SELF,
      SHTDN_REASON_MAJOR_HARDWARE | SHTDN_REASON_MINOR_ENVIRONMENT);

    _logger.log(error == ERROR_SUCCESS ? log_severity::fatal : log_severity::error, "Shutting down the PC {} ({}).", error == ERROR_SUCCESS ? "started" : "failed", error);
    return error == ERROR_SUCCESS;
  }
}
