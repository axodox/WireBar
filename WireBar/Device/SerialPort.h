#pragma once

namespace WireBar::Device
{
  //A COM port opened for one transaction: 115200 baud, 8N1, no flow control, DTR and RTS low, as the official app opens it
  class SerialPort
  {
  public:
    explicit SerialPort(std::wstring_view name);

    void SetRts(bool isHigh);
    void Write(std::span<const uint8_t> data);

    //Reads until the buffer is full or the time is up; false on a short read
    bool ReadExact(std::span<uint8_t> buffer, std::chrono::milliseconds timeout);

    //Reads a NUL-terminated string of at most maxLength characters; empty if nothing came in time
    std::string ReadString(size_t maxLength, std::chrono::milliseconds timeout);

  private:
    winrt::file_handle _handle;

    //Waits for at least one byte, up to the timeout; the number of bytes read
    size_t ReadSome(std::span<uint8_t> buffer, std::chrono::milliseconds timeout);
  };
}
