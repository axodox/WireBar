//WireBar.Emulator.exe: a WireView on the emulator's virtual COM port, for tests in the test VM (docs\emulator.md).
//  WireBar.Emulator.exe [--scenario <name>] [--model pro|noctua|basic|phanteks] [--firmware <n>] [--config-version <n>] [--log]
//    runs the device and reads commands from the console ("help" lists them); quitting unplugs it
//  WireBar.Emulator.exe --send <command...>
//    sends a command to the running emulator and prints its answer, for scripts (also through PowerShell Direct)
#include "Console.h"
#include "DriverLink.h"
#include "EmulatedDevice.h"
#include <iostream>
#include <sstream>

using namespace std;
using namespace std::chrono;
using namespace WireBar::Emulator;

namespace
{
  const wchar_t PipeName[] = L"\\\\.\\pipe\\WireBar.Emulator";

  vector<string> Split(string_view line)
  {
    vector<string> words;
    istringstream stream{ string(line) };
    for (string word; stream >> word;) words.push_back(word);
    return words;
  }

  string Narrow(wstring_view text)
  {
    string result;
    for (auto character : text) result.push_back(char(character));
    return result;
  }

  //Holds the sensor mutex, as HWiNFO or the official app do while they have the device
  void HoldSensorMutex(seconds duration)
  {
    thread{ [duration] {
      auto mutex = CreateMutexW(nullptr, false, L"Global\\Access_USB_Sensors");
      if (!mutex && GetLastError() == ERROR_ACCESS_DENIED) mutex = OpenMutexW(SYNCHRONIZE | MUTEX_MODIFY_STATE, false, L"Global\\Access_USB_Sensors");
      if (!mutex)
      {
        Log("Cannot open the sensor mutex: error {}.", GetLastError());
        return;
      }

      auto result = WaitForSingleObject(mutex, 10000);
      if (result != WAIT_OBJECT_0 && result != WAIT_ABANDONED)
      {
        Log("The sensor mutex stayed taken.");
        CloseHandle(mutex);
        return;
      }

      Log("Holding the sensor mutex for {} s.", duration.count());
      this_thread::sleep_for(duration);
      ReleaseMutex(mutex);
      CloseHandle(mutex);
      Log("Released the sensor mutex.");
    } }.detach();
  }

  class Emulator
  {
  public:
    Emulator(const EmulatedDevice::Options& options) :
      _device(options),
      _link(_device)
    {
      _link.SetPresent(true);
    }

    bool IsQuitting() const
    {
      return _isQuitting;
    }

    string Execute(string_view line)
    {
      auto words = Split(line);
      if (words.empty()) return {};

      auto& command = words[0];
      span<const string> arguments{ words.begin() + 1, words.end() };

      try
      {
        if (command == "help" || command == "?")
        {
          return "  plug / unplug              connect or disconnect the device (the COM port comes and goes)\n"
            "  busy <s>                   hold Global\\Access_USB_Sensors, as another sensor program would\n"
            "  modem <hex>|off            the lines the port reads: 10 CTS, 20 DSR, 40 RI, 80 DCD\n"
            "  quit                       unplug and exit\n" +
            EmulatedDevice::Help();
        }

        if (command == "status")
        {
          return std::format("{} on {}, {}\n{}", _link.IsPresent() ? "Plugged in" : "Unplugged", Narrow(_link.PortName()), "emulated", _device.Status());
        }

        if (command == "plug" || command == "unplug")
        {
          _link.SetPresent(command == "plug");
          return command == "plug" ? "Plugged in." : "Unplugged.";
        }

        if (command == "busy")
        {
          auto duration = arguments.size() == 1 ? atoi(arguments[0].c_str()) : 0;
          if (duration <= 0) return "error: busy <s>";
          HoldSensorMutex(seconds(duration));
          return std::format("Taking the sensor mutex for {} s.", duration);
        }

        if (command == "modem")
        {
          auto value = arguments.size() == 1 && arguments[0] != "off" ? strtoul(arguments[0].c_str(), nullptr, 16) : 0ul;
          _link.SetModemStatus(value);
          return std::format("Modem status {:02X}.", value);
        }

        if (command == "quit" || command == "exit")
        {
          _isQuitting = true;
          return "Unplugging.";
        }

        if (auto result = _device.Execute(command, arguments)) return *result;
        return std::format("error: no command {} (help lists them)", command);
      }
      catch (const exception& error)
      {
        return std::format("error: {}", error.what());
      }
    }

  private:
    EmulatedDevice _device;
    DriverLink _link;
    atomic_bool _isQuitting = false;
  };

  //Commands from scripts: one per connection, a line in, the answer back
  void ServeCommands(Emulator& emulator)
  {
    while (!emulator.IsQuitting())
    {
      auto pipe = CreateNamedPipeW(PipeName, PIPE_ACCESS_DUPLEX | FILE_FLAG_FIRST_PIPE_INSTANCE, PIPE_TYPE_BYTE | PIPE_READMODE_BYTE | PIPE_WAIT | PIPE_REJECT_REMOTE_CLIENTS,
        1, 4096, 4096, 0, nullptr);
      if (pipe == INVALID_HANDLE_VALUE)
      {
        Log("No command pipe: error {}.", GetLastError());
        return;
      }

      if (ConnectNamedPipe(pipe, nullptr) || GetLastError() == ERROR_PIPE_CONNECTED)
      {
        string line;
        char character;
        DWORD read;
        while (ReadFile(pipe, &character, 1, &read, nullptr) && read == 1 && character != '\n') line.push_back(character);

        auto answer = emulator.Execute(line);
        Log("> {}\n{}", line, answer);
        answer += "\n";
        DWORD written;
        WriteFile(pipe, answer.data(), DWORD(answer.size()), &written, nullptr);
        FlushFileBuffers(pipe);

        //The console may be waiting for a line
        if (emulator.IsQuitting())
        {
          Log("Unplugged.");
          ExitProcess(0);
        }
      }

      DisconnectNamedPipe(pipe);
      CloseHandle(pipe);
    }
  }

  int Send(const string& command)
  {
    if (!WaitNamedPipeW(PipeName, 5000))
    {
      cerr << "No emulator is running.\n";
      return 2;
    }

    auto pipe = CreateFileW(PipeName, GENERIC_READ | GENERIC_WRITE, 0, nullptr, OPEN_EXISTING, 0, nullptr);
    if (pipe == INVALID_HANDLE_VALUE)
    {
      cerr << std::format("Cannot reach the emulator: error {}.\n", GetLastError());
      return 2;
    }

    auto line = command + "\n";
    DWORD written;
    WriteFile(pipe, line.data(), DWORD(line.size()), &written, nullptr);

    string answer;
    char buffer[4096];
    DWORD read;
    while (ReadFile(pipe, buffer, sizeof(buffer), &read, nullptr) && read > 0) answer.append(buffer, read);
    CloseHandle(pipe);

    cout << answer;
    return answer.starts_with("error") ? 1 : 0;
  }
}

int main(int argc, char* argv[])
{
  SetConsoleOutputCP(CP_UTF8);

  EmulatedDevice::Options options;
  bool isLogging = false;
  for (int index = 1; index < argc; index++)
  {
    string_view argument = argv[index];
    auto next = [&] { return index + 1 < argc ? string(argv[++index]) : string{}; };

    if (argument == "--send")
    {
      string command;
      while (++index < argc) command += (command.empty() ? "" : " ") + string(argv[index]);
      return Send(command);
    }
    else if (argument == "--scenario") options.Scenario = next();
    else if (argument == "--model")
    {
      auto model = next();
      options.Product = model == "noctua" ? Product::Pro2Noctua : model == "basic" ? Product::WireView2 : model == "phanteks" ? Product::WireView2Phanteks : Product::Pro2;
    }
    else if (argument == "--firmware") options.Firmware = uint8_t(atoi(next().c_str()));
    else if (argument == "--config-version") options.ConfigVersion = uint8_t(atoi(next().c_str()));
    else if (argument == "--log") isLogging = true;
    else
    {
      cerr << "WireBar.Emulator.exe [--scenario <name>] [--model pro|noctua|basic|phanteks] [--firmware <n>] [--config-version <n>] [--log]\n"
        "WireBar.Emulator.exe --send <command...>\n";
      return 2;
    }
  }

  try
  {
    Emulator emulator{ options };
    if (isLogging) emulator.Execute("log on");
    Log("WireView emulator plugged in.\n{}", emulator.Execute("status"));
    Log("Commands: help. Scripts: WireBar.Emulator.exe --send <command>.");

    thread{ [&] { ServeCommands(emulator); } }.detach();

    //The console's commands, until quit; without a console (stdin closed), the pipe's
    string line;
    while (!emulator.IsQuitting())
    {
      if (!getline(cin, line))
      {
        while (!emulator.IsQuitting()) this_thread::sleep_for(200ms);
        break;
      }

      auto answer = emulator.Execute(line);
      if (!answer.empty()) WriteLine(answer);
    }

    Log("Unplugged.");
    //The command pipe's thread may be waiting for a client
    fflush(stdout);
    ExitProcess(0);
  }
  catch (const exception& error)
  {
    cerr << error.what() << "\n";
    return 1;
  }
}
