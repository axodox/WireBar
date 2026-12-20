#include "pch.h"
#include "SerialPort.h"

using namespace std;
using namespace std::chrono;
using namespace winrt;

namespace WireBar::Device
{
  SerialPort::SerialPort(wstring_view name)
  {
    auto path = std::format(L"\\\\.\\{}", name);
    _handle.attach(CreateFileW(path.c_str(), GENERIC_READ | GENERIC_WRITE, 0, nullptr, OPEN_EXISTING, 0, nullptr));
    if (!_handle) throw_last_error();

    DCB settings{};
    settings.DCBlength = sizeof(settings);
    check_bool(GetCommState(_handle.get(), &settings));
    settings.BaudRate = CBR_115200;
    settings.ByteSize = 8;
    settings.Parity = NOPARITY;
    settings.StopBits = ONESTOPBIT;
    settings.fBinary = true;
    settings.fParity = false;
    settings.fOutxCtsFlow = false;
    settings.fOutxDsrFlow = false;
    settings.fDtrControl = DTR_CONTROL_DISABLE;
    settings.fDsrSensitivity = false;
    settings.fOutX = false;
    settings.fInX = false;
    settings.fNull = false;
    settings.fRtsControl = RTS_CONTROL_DISABLE;
    settings.fAbortOnError = false;
    check_bool(SetCommState(_handle.get(), &settings));

    //Setting the lines' control does not change them: they stay as the last program left them. Lowered explicitly, as
    //.NET's SerialPort does, so that raising RTS is an edge, which the device answers with its welcome message.
    check_bool(EscapeCommFunction(_handle.get(), CLRDTR));
    check_bool(EscapeCommFunction(_handle.get(), CLRRTS));

    check_bool(PurgeComm(_handle.get(), PURGE_RXCLEAR | PURGE_TXCLEAR));
  }

  void SerialPort::SetRts(bool isHigh)
  {
    //As .NET's SerialPort.RtsEnable: the line's control, then the line
    DCB settings{};
    settings.DCBlength = sizeof(settings);
    check_bool(GetCommState(_handle.get(), &settings));
    settings.fRtsControl = isHigh ? RTS_CONTROL_ENABLE : RTS_CONTROL_DISABLE;
    check_bool(SetCommState(_handle.get(), &settings));

    check_bool(EscapeCommFunction(_handle.get(), isHigh ? SETRTS : CLRRTS));
  }

  void SerialPort::SendCommand(DeviceCommand command)
  {
    //The only place WireBar writes to the device: one byte, and only a read command
    auto commandByte = uint8_t(command);
    if (!IsReadCommand(command)) throw logic_error(std::format("Refused to send command {:#04x}: WireBar only reads the device.", commandByte));

    COMMTIMEOUTS timeouts{};
    timeouts.WriteTotalTimeoutConstant = 1000;
    check_bool(SetCommTimeouts(_handle.get(), &timeouts));

    DWORD written = 0;
    check_bool(WriteFile(_handle.get(), &commandByte, 1, &written, nullptr));
    if (written != 1) throw runtime_error("The device did not take the command.");
  }

  bool SerialPort::ReadExact(span<uint8_t> buffer, milliseconds timeout)
  {
    auto deadline = steady_clock::now() + timeout;

    size_t length = 0;
    while (length < buffer.size())
    {
      auto remaining = duration_cast<milliseconds>(deadline - steady_clock::now());
      if (remaining <= 0ms) break;

      auto count = ReadSome(buffer.subspan(length), remaining);
      if (count == 0) break;
      length += count;
    }

    return length == buffer.size();
  }

  string SerialPort::ReadString(size_t maxLength, milliseconds timeout)
  {
    auto deadline = steady_clock::now() + timeout;

    string result;
    array<uint8_t, 64> buffer;
    while (result.size() < maxLength)
    {
      auto remaining = duration_cast<milliseconds>(deadline - steady_clock::now());
      if (remaining <= 0ms) break;

      auto count = ReadSome(span(buffer).first(min(buffer.size(), maxLength - result.size())), remaining);
      if (count == 0) break;

      auto end = find(buffer.begin(), buffer.begin() + count, uint8_t(0));
      result.append(buffer.begin(), end);
      if (end != buffer.begin() + count) break;
    }

    return result;
  }

  size_t SerialPort::ReadSome(span<uint8_t> buffer, milliseconds timeout)
  {
    //Returns as soon as a byte is in, or after the timeout
    COMMTIMEOUTS timeouts{};
    timeouts.ReadIntervalTimeout = MAXDWORD;
    timeouts.ReadTotalTimeoutMultiplier = MAXDWORD;
    timeouts.ReadTotalTimeoutConstant = DWORD(max(timeout.count(), 1ll));
    check_bool(SetCommTimeouts(_handle.get(), &timeouts));

    DWORD count = 0;
    check_bool(ReadFile(_handle.get(), buffer.data(), DWORD(buffer.size()), &count, nullptr));
    return count;
  }
}
