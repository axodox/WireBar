#pragma once
#include <chrono>
#include <cstdio>
#include <format>
#include <mutex>
#include <string>

namespace WireBar::Emulator
{
  //Timestamped lines on the console, from any thread
  inline std::mutex& ConsoleMutex()
  {
    static std::mutex mutex;
    return mutex;
  }

  inline void WriteLine(std::string_view text)
  {
    auto now = std::chrono::current_zone()->to_local(std::chrono::system_clock::now());
    auto line = std::format("{:%H:%M:%S} {}\n", std::chrono::floor<std::chrono::milliseconds>(now), text);

    std::lock_guard lock(ConsoleMutex());
    fputs(line.c_str(), stdout);
    fflush(stdout);
  }

  template<typename... TArgs>
  void Log(std::format_string<TArgs...> format, TArgs&&... args)
  {
    WriteLine(std::format(format, std::forward<TArgs>(args)...));
  }
}
