//The WireView emulator's driver: a UMDF 2 virtual COM port. Programs open the port as they open a real WireView's
//(\\.\COMx, found by its VID_0483&PID_5740 hardware ID and the COM port interface); the emulator app opens the control
//interface and plays the device: it gets what is written to the port and the RTS and DTR lines as events, and sends
//the device's answers back. Reads follow the serial timeouts (COMMTIMEOUTS), as serial.sys and usbser.sys do.
//For tests only: it is test-signed and installed in a test VM, never on a PC with a real device.
#define WIN32_NO_STATUS
#include <windows.h>
#undef WIN32_NO_STATUS
#include <wdf.h>
#pragma warning(push)
#pragma warning(disable: 4005) //winioctl.h, which wdf.h includes, has some of its definitions
#include <ntddser.h>
#pragma warning(pop)

#include <chrono>
#include <condition_variable>
#include <deque>
#include <mutex>
#include <optional>
#include <string>
#include <string_view>
#include <thread>
#include <vector>

#include <initguid.h>
#include "EmulatorInterface.h"

using namespace std;
using namespace std::chrono;

namespace
{
  //GUID_DEVINTERFACE_COMPORT, defined here as winioctl.h and ntddser.h would both define it with initguid.h
  constexpr GUID ComPortInterface = { 0x86e0d1e0, 0x8089, 0x11d0, { 0x9c, 0xe4, 0x08, 0x00, 0x3e, 0x30, 0x1f, 0x73 } };

  class VirtualPort;

  struct DeviceContext
  {
    VirtualPort* Port;
  };

  WDF_DECLARE_CONTEXT_TYPE_WITH_NAME(DeviceContext, GetDeviceContext)

  VirtualPort* GetPort(WDFDEVICE device)
  {
    return GetDeviceContext(device)->Port;
  }

  VirtualPort* GetPort(WDFREQUEST request)
  {
    return GetPort(WdfIoQueueGetDevice(WdfRequestGetIoQueue(request)));
  }

  class VirtualPort
  {
  public:
    explicit VirtualPort(WDFDEVICE device) :
      _device(device)
    {
      _baudRate.BaudRate = 115200;
      _lineControl.WordLength = 8;
      _lineControl.Parity = NO_PARITY;
      _lineControl.StopBits = STOP_BIT_1;
    }

    NTSTATUS Initialize()
    {
      //Requests come in on the default queue; reads, waits and the emulator's event requests wait in manual ones
      WDF_IO_QUEUE_CONFIG queueConfig;
      WDF_IO_QUEUE_CONFIG_INIT_DEFAULT_QUEUE(&queueConfig, WdfIoQueueDispatchParallel);
      queueConfig.PowerManaged = WdfFalse;
      queueConfig.EvtIoRead = &OnRead;
      queueConfig.EvtIoWrite = &OnWrite;
      queueConfig.EvtIoDeviceControl = &OnDeviceControl;
      auto status = WdfIoQueueCreate(_device, &queueConfig, WDF_NO_OBJECT_ATTRIBUTES, nullptr);
      if (!NT_SUCCESS(status)) return status;

      for (auto queue : { &_readQueue, &_waitQueue, &_eventQueue })
      {
        WDF_IO_QUEUE_CONFIG_INIT(&queueConfig, WdfIoQueueDispatchManual);
        queueConfig.PowerManaged = WdfFalse;
        status = WdfIoQueueCreate(_device, &queueConfig, WDF_NO_OBJECT_ATTRIBUTES, queue);
        if (!NT_SUCCESS(status)) return status;
      }

      status = WdfDeviceCreateDeviceInterface(_device, &ComPortInterface, nullptr);
      if (!NT_SUCCESS(status)) return status;

      DECLARE_CONST_UNICODE_STRING(controlReference, WIREVIEW_EMULATOR_CONTROL_REFERENCE);
      status = WdfDeviceCreateDeviceInterface(_device, &GUID_DEVINTERFACE_WIREVIEW_EMULATOR, &controlReference);
      if (!NT_SUCCESS(status)) return status;

      //\\.\COMx: the name the Ports class installer gave the device
      WDFKEY key;
      status = WdfDeviceOpenRegistryKey(_device, PLUGPLAY_REGKEY_DEVICE, KEY_READ, WDF_NO_OBJECT_ATTRIBUTES, &key);
      if (!NT_SUCCESS(status)) return status;

      WCHAR portName[32]{};
      UNICODE_STRING portNameString{ 0, USHORT(sizeof(portName) - sizeof(WCHAR)), portName };
      DECLARE_CONST_UNICODE_STRING(portNameValue, L"PortName");
      status = WdfRegistryQueryUnicodeString(key, &portNameValue, nullptr, &portNameString);
      WdfRegistryClose(key);
      if (!NT_SUCCESS(status)) return status;

      //Global: the driver's host runs as LocalService, whose own DOS devices no other program sees
      wstring linkName = L"\\DosDevices\\Global\\";
      linkName.append(portName, portNameString.Length / sizeof(WCHAR));
      UNICODE_STRING link{ USHORT(linkName.size() * sizeof(WCHAR)), USHORT(linkName.size() * sizeof(WCHAR)), linkName.data() };
      status = WdfDeviceCreateSymbolicLink(_device, &link);
      if (!NT_SUCCESS(status)) return status;

      _reader = thread{ &VirtualPort::RunReader, this };
      return STATUS_SUCCESS;
    }

    //Once started: the port is unplugged until the emulator says otherwise
    void Start()
    {
      WdfDeviceSetDeviceInterfaceState(_device, &ComPortInterface, nullptr, FALSE);
    }

    void Stop()
    {
      {
        lock_guard lock(_mutex);
        _isStopping = true;
      }
      _changed.notify_all();
      if (_reader.joinable()) _reader.join();
    }

    //Files: the port, opened by programs, and the control interface, opened by the emulator
    void OnCreate(WDFREQUEST request, WDFFILEOBJECT file)
    {
      auto name = WdfFileObjectGetFileName(file);
      wstring_view nameView = name && name->Buffer ? wstring_view{ name->Buffer, name->Length / sizeof(WCHAR) } : wstring_view{};
      //SetupAPI gives the interface's path in lower case
      wstring_view control = WIREVIEW_EMULATOR_CONTROL_REFERENCE;
      auto isControl = nameView.size() >= control.size() &&
        CompareStringOrdinal(nameView.data() + nameView.size() - control.size(), int(control.size()), control.data(), int(control.size()), true) == CSTR_EQUAL;

      NTSTATUS status = STATUS_SUCCESS;
      {
        lock_guard lock(_mutex);
        if (isControl)
        {
          if (_controlFile) status = STATUS_SHARING_VIOLATION;
          else _controlFile = file;
        }
        else
        {
          //As a COM port: one program at a time, and nothing while unplugged
          if (!_isPresent) status = STATUS_NO_SUCH_DEVICE;
          else if (_portFile) status = STATUS_ACCESS_DENIED;
          else
          {
            _portFile = file;
            _received.clear();
            _history = 0;
          }
        }
      }

      if (NT_SUCCESS(status) && !isControl) PushEvent(WireViewEmulatorEventOpened, 0, {});
      WdfRequestComplete(request, status);
    }

    void OnCleanup(WDFFILEOBJECT file)
    {
      bool isPort, isControl;
      {
        lock_guard lock(_mutex);
        isPort = file == _portFile;
        isControl = file == _controlFile;
      }

      if (isPort)
      {
        AbortReads(STATUS_CANCELLED);
        CancelAll(_waitQueue, file);
        {
          lock_guard lock(_mutex);
          _portFile = nullptr;
          _waitMask = 0;
        }
        PushEvent(WireViewEmulatorEventClosed, 0, {});
      }

      if (isControl)
      {
        //The emulator is gone: as if unplugged
        CancelAll(_eventQueue, file);
        SetPresent(false);
        lock_guard lock(_mutex);
        _controlFile = nullptr;
        _events.clear();
      }
    }

  private:
    WDFDEVICE _device;
    WDFQUEUE _readQueue = nullptr;
    WDFQUEUE _waitQueue = nullptr;
    WDFQUEUE _eventQueue = nullptr;

    mutex _mutex;
    condition_variable _changed;
    bool _isStopping = false;
    bool _isPresent = false;
    WDFFILEOBJECT _portFile = nullptr;
    WDFFILEOBJECT _controlFile = nullptr;

    deque<uint8_t> _received;
    deque<vector<uint8_t>> _events;

    SERIAL_BAUD_RATE _baudRate{};
    SERIAL_LINE_CONTROL _lineControl{};
    SERIAL_CHARS _chars{};
    SERIAL_HANDFLOW _handflow{};
    SERIAL_TIMEOUTS _timeouts{};
    ULONG _lines = 0; //WIREVIEW_EMULATOR_DTR | WIREVIEW_EMULATOR_RTS
    ULONG _modemStatus = 0;
    ULONG _modemControl = 0;
    ULONG _waitMask = 0;
    ULONG _history = 0; //events in the wait mask which happened with no wait pending

    //The read being filled by the reader thread
    thread _reader;
    WDFREQUEST _read = nullptr;

    static VirtualPort* GetPortOf(WDFQUEUE queue)
    {
      return GetPort(WdfIoQueueGetDevice(queue));
    }

    bool IsControlRequest(WDFREQUEST request)
    {
      lock_guard lock(_mutex);
      auto file = WdfRequestGetFileObject(request);
      return file && file == _controlFile;
    }

    //Requests of a file still waiting in a manual queue, when it closes
    static void CancelAll(WDFQUEUE queue, WDFFILEOBJECT file)
    {
      WDFREQUEST request;
      while (NT_SUCCESS(WdfIoQueueRetrieveRequestByFileObject(queue, file, &request)))
      {
        WdfRequestComplete(request, STATUS_CANCELLED);
      }
    }

    static void CancelAll(WDFQUEUE queue, NTSTATUS status)
    {
      WDFREQUEST request;
      while (NT_SUCCESS(WdfIoQueueRetrieveNextRequest(queue, &request)))
      {
        WdfRequestComplete(request, status);
      }
    }

    //Events to the emulator
    void PushEvent(WireViewEmulatorEventType type, ULONG value, const uint8_t* data, size_t length)
    {
      {
        lock_guard lock(_mutex);
        if (!_controlFile) return;

        do
        {
          auto chunk = min<size_t>(length, WIREVIEW_EMULATOR_MAX_EVENT_DATA);
          vector<uint8_t> event(sizeof(WireViewEmulatorEvent) + chunk);
          auto header = reinterpret_cast<WireViewEmulatorEvent*>(event.data());
          header->Type = type;
          header->Value = value;
          header->Length = ULONG(chunk);
          if (chunk) memcpy(event.data() + sizeof(WireViewEmulatorEvent), data, chunk);
          _events.push_back(move(event));

          data += chunk;
          length -= chunk;
        } while (length > 0);

        //A stuck emulator should not take all the memory
        while (_events.size() > 4096) _events.pop_front();
      }

      DeliverEvents();
    }

    void PushEvent(WireViewEmulatorEventType type, ULONG value, initializer_list<uint8_t>)
    {
      PushEvent(type, value, nullptr, 0);
    }

    void DeliverEvents()
    {
      while (true)
      {
        vector<uint8_t> event;
        WDFREQUEST request;
        {
          lock_guard lock(_mutex);
          if (_events.empty()) return;
          if (!NT_SUCCESS(WdfIoQueueRetrieveNextRequest(_eventQueue, &request))) return;
          event = move(_events.front());
          _events.pop_front();
        }

        void* buffer;
        auto status = WdfRequestRetrieveOutputBuffer(request, event.size(), &buffer, nullptr);
        if (!NT_SUCCESS(status))
        {
          WdfRequestComplete(request, status);
          continue;
        }

        memcpy(buffer, event.data(), event.size());
        WdfRequestCompleteWithInformation(request, STATUS_SUCCESS, event.size());
      }
    }

    //Plugging in and out
    void SetPresent(bool isPresent)
    {
      {
        lock_guard lock(_mutex);
        if (_isPresent == isPresent) return;
        _isPresent = isPresent;
      }

      WdfDeviceSetDeviceInterfaceState(_device, &ComPortInterface, nullptr, isPresent);
      if (!isPresent)
      {
        AbortReads(STATUS_NO_SUCH_DEVICE);
        CancelAll(_waitQueue, STATUS_NO_SUCH_DEVICE);
      }

      _changed.notify_all();
    }

    bool IsPresent()
    {
      lock_guard lock(_mutex);
      return _isPresent;
    }

    //Events for WaitCommEvent
    void SignalEvents(ULONG events)
    {
      WDFREQUEST request;
      {
        lock_guard lock(_mutex);
        events &= _waitMask;
        if (!events) return;

        if (!NT_SUCCESS(WdfIoQueueRetrieveNextRequest(_waitQueue, &request)))
        {
          _history |= events;
          return;
        }
      }

      CompleteWait(request, events);
    }

    static void CompleteWait(WDFREQUEST request, ULONG events)
    {
      ULONG* result;
      auto status = WdfRequestRetrieveOutputBuffer(request, sizeof(ULONG), reinterpret_cast<void**>(&result), nullptr);
      if (NT_SUCCESS(status)) *result = events;
      WdfRequestCompleteWithInformation(request, status, NT_SUCCESS(status) ? sizeof(ULONG) : 0);
    }

    //Reads: one at a time, filled by the reader thread, which keeps the serial timeouts
    void AbortReads(NTSTATUS status)
    {
      WDFREQUEST read;
      {
        lock_guard lock(_mutex);
        read = _read;
        _read = nullptr;
      }

      //Else its cancel routine has it
      if (read && NT_SUCCESS(WdfRequestUnmarkCancelable(read))) WdfRequestCompleteWithInformation(read, status, 0);
      CancelAll(_readQueue, status);
      _changed.notify_all();
    }

    static void OnReadCanceled(WDFREQUEST request)
    {
      auto port = GetPort(request);
      {
        lock_guard lock(port->_mutex);
        if (port->_read == request) port->_read = nullptr;
      }
      WdfRequestCompleteWithInformation(request, STATUS_CANCELLED, 0);
    }

    void RunReader()
    {
      using clock = steady_clock;

      unique_lock lock(_mutex);
      uint8_t* buffer = nullptr;
      size_t length = 0, count = 0;
      SERIAL_TIMEOUTS timeouts{};
      clock::time_point totalDeadline, lastByte;
      bool hasTotalDeadline = false;

      while (!_isStopping)
      {
        if (!_read)
        {
          WDFREQUEST request;
          if (!NT_SUCCESS(WdfIoQueueRetrieveNextRequest(_readQueue, &request)))
          {
            _changed.wait(lock);
            continue;
          }

          void* output;
          if (!NT_SUCCESS(WdfRequestRetrieveOutputBuffer(request, 1, &output, &length)))
          {
            lock.unlock();
            WdfRequestCompleteWithInformation(request, STATUS_INVALID_PARAMETER, 0);
            lock.lock();
            continue;
          }

          if (!NT_SUCCESS(WdfRequestMarkCancelableEx(request, &OnReadCanceled)))
          {
            lock.unlock();
            WdfRequestCompleteWithInformation(request, STATUS_CANCELLED, 0);
            lock.lock();
            continue;
          }

          _read = request;
          buffer = static_cast<uint8_t*>(output);
          count = 0;
          timeouts = _timeouts;
          auto now = clock::now();
          lastByte = now;

          //MAXDWORD interval with no totals: whatever is there, now; MAXDWORD interval and multiplier: return as soon
          //as a byte is there, waiting for the constant at most
          auto total = uint64_t(timeouts.ReadTotalTimeoutMultiplier == MAXDWORD ? 0 : timeouts.ReadTotalTimeoutMultiplier) * length + timeouts.ReadTotalTimeoutConstant;
          hasTotalDeadline = timeouts.ReadTotalTimeoutMultiplier != 0 || timeouts.ReadTotalTimeoutConstant != 0;
          totalDeadline = now + milliseconds(total);
        }

        //Take what came in
        auto read = _read;
        while (count < length && !_received.empty())
        {
          buffer[count++] = _received.front();
          _received.pop_front();
          lastByte = clock::now();
        }

        auto now = clock::now();
        auto isImmediate = timeouts.ReadIntervalTimeout == MAXDWORD && timeouts.ReadTotalTimeoutMultiplier == 0 && timeouts.ReadTotalTimeoutConstant == 0;
        auto isFirstByte = timeouts.ReadIntervalTimeout == MAXDWORD && timeouts.ReadTotalTimeoutMultiplier == MAXDWORD;
        auto hasInterval = timeouts.ReadIntervalTimeout != 0 && timeouts.ReadIntervalTimeout != MAXDWORD;

        optional<NTSTATUS> result;
        if (!_isPresent) result = STATUS_NO_SUCH_DEVICE;
        else if (count == length) result = STATUS_SUCCESS;
        else if (isImmediate) result = STATUS_SUCCESS;
        else if (isFirstByte && count > 0) result = STATUS_SUCCESS;
        else if (hasTotalDeadline && now >= totalDeadline) result = STATUS_TIMEOUT;
        else if (hasInterval && count > 0 && now - lastByte >= milliseconds(timeouts.ReadIntervalTimeout)) result = STATUS_TIMEOUT;

        if (result)
        {
          _read = nullptr;
          lock.unlock();
          if (NT_SUCCESS(WdfRequestUnmarkCancelable(read))) WdfRequestCompleteWithInformation(read, *result, *result == STATUS_NO_SUCH_DEVICE ? 0 : count);
          lock.lock();
          continue;
        }

        //Wait for bytes, or the first deadline
        auto deadline = clock::time_point::max();
        if (hasTotalDeadline) deadline = totalDeadline;
        if (hasInterval && count > 0) deadline = min(deadline, lastByte + milliseconds(timeouts.ReadIntervalTimeout));
        if (deadline == clock::time_point::max()) _changed.wait(lock);
        else _changed.wait_until(lock, deadline);
      }

      if (_read)
      {
        auto read = _read;
        _read = nullptr;
        lock.unlock();
        if (NT_SUCCESS(WdfRequestUnmarkCancelable(read))) WdfRequestCompleteWithInformation(read, STATUS_CANCELLED, 0);
      }
    }

    //I/O
    static void OnRead(WDFQUEUE queue, WDFREQUEST request, size_t length)
    {
      auto port = GetPortOf(queue);
      if (port->IsControlRequest(request)) return WdfRequestComplete(request, STATUS_INVALID_DEVICE_REQUEST);
      if (!port->IsPresent()) return WdfRequestComplete(request, STATUS_NO_SUCH_DEVICE);
      if (length == 0) return WdfRequestCompleteWithInformation(request, STATUS_SUCCESS, 0);

      auto status = WdfRequestForwardToIoQueue(request, port->_readQueue);
      if (!NT_SUCCESS(status)) return WdfRequestComplete(request, status);

      //The reader looks at the queue and waits under the lock: taking it orders the wake-up after either
      {
        lock_guard lock(port->_mutex);
      }
      port->_changed.notify_all();
    }

    static void OnWrite(WDFQUEUE queue, WDFREQUEST request, size_t length)
    {
      auto port = GetPortOf(queue);
      if (port->IsControlRequest(request)) return WdfRequestComplete(request, STATUS_INVALID_DEVICE_REQUEST);
      if (!port->IsPresent()) return WdfRequestComplete(request, STATUS_NO_SUCH_DEVICE);

      void* buffer = nullptr;
      if (length > 0)
      {
        auto status = WdfRequestRetrieveInputBuffer(request, length, &buffer, nullptr);
        if (!NT_SUCCESS(status)) return WdfRequestComplete(request, status);
        port->PushEvent(WireViewEmulatorEventData, 0, static_cast<const uint8_t*>(buffer), length);
      }

      //A USB device takes it at once
      WdfRequestCompleteWithInformation(request, STATUS_SUCCESS, length);
      port->SignalEvents(SERIAL_EV_TXEMPTY);
    }

    template<typename T>
    static NTSTATUS GetInput(WDFREQUEST request, T& value)
    {
      void* buffer;
      auto status = WdfRequestRetrieveInputBuffer(request, sizeof(T), &buffer, nullptr);
      if (NT_SUCCESS(status)) memcpy(&value, buffer, sizeof(T));
      return status;
    }

    template<typename T>
    static void CompleteWith(WDFREQUEST request, const T& value)
    {
      void* buffer;
      auto status = WdfRequestRetrieveOutputBuffer(request, sizeof(T), &buffer, nullptr);
      if (!NT_SUCCESS(status)) return WdfRequestComplete(request, status);
      memcpy(buffer, &value, sizeof(T));
      WdfRequestCompleteWithInformation(request, STATUS_SUCCESS, sizeof(T));
    }

    static void OnDeviceControl(WDFQUEUE queue, WDFREQUEST request, size_t, size_t, ULONG code)
    {
      auto port = GetPortOf(queue);
      if (port->IsControlRequest(request)) port->OnControl(request, code);
      else port->OnSerialControl(request, code);
    }

    //From the emulator
    void OnControl(WDFREQUEST request, ULONG code)
    {
      switch (code)
      {
      case IOCTL_WIREVIEW_EMULATOR_GET_EVENT:
      {
        auto status = WdfRequestForwardToIoQueue(request, _eventQueue);
        if (!NT_SUCCESS(status)) return WdfRequestComplete(request, status);
        DeliverEvents();
        return;
      }
      case IOCTL_WIREVIEW_EMULATOR_SEND:
      {
        void* buffer;
        size_t length;
        auto status = WdfRequestRetrieveInputBuffer(request, 1, &buffer, &length);
        if (!NT_SUCCESS(status)) return WdfRequestComplete(request, status);

        {
          lock_guard lock(_mutex);
          if (_portFile)
          {
            auto bytes = static_cast<const uint8_t*>(buffer);
            _received.insert(_received.end(), bytes, bytes + length);
          }
        }

        _changed.notify_all();
        SignalEvents(SERIAL_EV_RXCHAR);
        return WdfRequestCompleteWithInformation(request, STATUS_SUCCESS, length);
      }
      case IOCTL_WIREVIEW_EMULATOR_SET_PRESENT:
      {
        ULONG value;
        auto status = GetInput(request, value);
        if (NT_SUCCESS(status)) SetPresent(value != 0);
        return WdfRequestComplete(request, status);
      }
      case IOCTL_WIREVIEW_EMULATOR_SET_MODEM_STATUS:
      {
        ULONG value;
        auto status = GetInput(request, value);
        if (!NT_SUCCESS(status)) return WdfRequestComplete(request, status);

        ULONG changed;
        {
          lock_guard lock(_mutex);
          changed = _modemStatus ^ value;
          _modemStatus = value;
        }

        ULONG events = 0;
        if (changed & SERIAL_CTS_STATE) events |= SERIAL_EV_CTS;
        if (changed & SERIAL_DSR_STATE) events |= SERIAL_EV_DSR;
        if (changed & SERIAL_DCD_STATE) events |= SERIAL_EV_RLSD;
        if (changed & value & SERIAL_RI_STATE) events |= SERIAL_EV_RING;
        SignalEvents(events);
        return WdfRequestComplete(request, STATUS_SUCCESS);
      }
      default:
        return WdfRequestComplete(request, STATUS_INVALID_DEVICE_REQUEST);
      }
    }

    void SetLines(ULONG set, ULONG clear)
    {
      ULONG lines;
      {
        lock_guard lock(_mutex);
        _lines = (_lines | set) & ~clear;
        lines = _lines;
      }
      PushEvent(WireViewEmulatorEventLines, lines, {});
    }

    //The serial port's requests, as programs make them through the Win32 Comm functions
    void OnSerialControl(WDFREQUEST request, ULONG code)
    {
      if (!IsPresent()) return WdfRequestComplete(request, STATUS_NO_SUCH_DEVICE);

      NTSTATUS status = STATUS_SUCCESS;
      switch (code)
      {
      case IOCTL_SERIAL_SET_BAUD_RATE:
      {
        lock_guard lock(_mutex);
        status = GetInput(request, _baudRate);
        break;
      }
      case IOCTL_SERIAL_GET_BAUD_RATE:
        return CompleteWith(request, Locked(_baudRate));
      case IOCTL_SERIAL_SET_LINE_CONTROL:
      {
        lock_guard lock(_mutex);
        status = GetInput(request, _lineControl);
        break;
      }
      case IOCTL_SERIAL_GET_LINE_CONTROL:
        return CompleteWith(request, Locked(_lineControl));
      case IOCTL_SERIAL_SET_CHARS:
      {
        lock_guard lock(_mutex);
        status = GetInput(request, _chars);
        break;
      }
      case IOCTL_SERIAL_GET_CHARS:
        return CompleteWith(request, Locked(_chars));
      case IOCTL_SERIAL_SET_HANDFLOW:
      {
        //As usbser.sys: the lines' control does not move the lines
        lock_guard lock(_mutex);
        status = GetInput(request, _handflow);
        break;
      }
      case IOCTL_SERIAL_GET_HANDFLOW:
        return CompleteWith(request, Locked(_handflow));
      case IOCTL_SERIAL_SET_TIMEOUTS:
      {
        SERIAL_TIMEOUTS timeouts;
        status = GetInput(request, timeouts);
        if (NT_SUCCESS(status) && timeouts.ReadIntervalTimeout == MAXDWORD && timeouts.ReadTotalTimeoutMultiplier == MAXDWORD && timeouts.ReadTotalTimeoutConstant == MAXDWORD)
        {
          status = STATUS_INVALID_PARAMETER;
        }
        if (NT_SUCCESS(status))
        {
          lock_guard lock(_mutex);
          _timeouts = timeouts;
        }
        break;
      }
      case IOCTL_SERIAL_GET_TIMEOUTS:
        return CompleteWith(request, Locked(_timeouts));
      case IOCTL_SERIAL_SET_DTR:
        SetLines(WIREVIEW_EMULATOR_DTR, 0);
        break;
      case IOCTL_SERIAL_CLR_DTR:
        SetLines(0, WIREVIEW_EMULATOR_DTR);
        break;
      case IOCTL_SERIAL_SET_RTS:
        SetLines(WIREVIEW_EMULATOR_RTS, 0);
        break;
      case IOCTL_SERIAL_CLR_RTS:
        SetLines(0, WIREVIEW_EMULATOR_RTS);
        break;
      case IOCTL_SERIAL_GET_DTRRTS:
      {
        auto lines = Locked(_lines);
        ULONG value = ((lines & WIREVIEW_EMULATOR_DTR) ? SERIAL_DTR_STATE : 0) | ((lines & WIREVIEW_EMULATOR_RTS) ? SERIAL_RTS_STATE : 0);
        return CompleteWith(request, value);
      }
      case IOCTL_SERIAL_GET_MODEMSTATUS:
        return CompleteWith(request, Locked(_modemStatus));
      case IOCTL_SERIAL_SET_MODEM_CONTROL:
      {
        lock_guard lock(_mutex);
        status = GetInput(request, _modemControl);
        break;
      }
      case IOCTL_SERIAL_GET_MODEM_CONTROL:
        return CompleteWith(request, Locked(_modemControl));
      case IOCTL_SERIAL_GET_COMMSTATUS:
      {
        SERIAL_STATUS value{};
        {
          lock_guard lock(_mutex);
          value.AmountInInQueue = ULONG(_received.size());
        }
        return CompleteWith(request, value);
      }
      case IOCTL_SERIAL_GET_PROPERTIES:
      {
        SERIAL_COMMPROP value{};
        value.PacketLength = sizeof(value);
        value.PacketVersion = 2;
        value.ServiceMask = SERIAL_SP_SERIALCOMM;
        value.MaxTxQueue = 0;
        value.MaxRxQueue = 0;
        value.MaxBaud = SERIAL_BAUD_USER;
        value.ProvSubType = SERIAL_SP_RS232;
        value.ProvCapabilities = SERIAL_PCF_DTRDSR | SERIAL_PCF_RTSCTS | SERIAL_PCF_CD | SERIAL_PCF_PARITY_CHECK | SERIAL_PCF_TOTALTIMEOUTS | SERIAL_PCF_INTTIMEOUTS;
        value.SettableParams = SERIAL_SP_PARITY | SERIAL_SP_BAUD | SERIAL_SP_DATABITS | SERIAL_SP_STOPBITS | SERIAL_SP_HANDSHAKING | SERIAL_SP_PARITY_CHECK | SERIAL_SP_CARRIER_DETECT;
        value.SettableBaud = SERIAL_BAUD_USER | SERIAL_BAUD_115200 | SERIAL_BAUD_57600 | SERIAL_BAUD_38400 | SERIAL_BAUD_19200 | SERIAL_BAUD_9600;
        value.SettableData = SERIAL_DATABITS_7 | SERIAL_DATABITS_8;
        value.SettableStopParity = SERIAL_STOPBITS_10 | SERIAL_STOPBITS_20 | SERIAL_PARITY_NONE | SERIAL_PARITY_ODD | SERIAL_PARITY_EVEN;
        value.CurrentTxQueue = 4096;
        value.CurrentRxQueue = 4096;
        return CompleteWith(request, value);
      }
      case IOCTL_SERIAL_SET_WAIT_MASK:
      {
        ULONG mask;
        status = GetInput(request, mask);
        if (!NT_SUCCESS(status)) break;

        //A pending wait ends with no events
        WDFREQUEST wait;
        while (NT_SUCCESS(WdfIoQueueRetrieveNextRequest(_waitQueue, &wait))) CompleteWait(wait, 0);

        lock_guard lock(_mutex);
        _waitMask = mask;
        _history = 0;
        break;
      }
      case IOCTL_SERIAL_GET_WAIT_MASK:
        return CompleteWith(request, Locked(_waitMask));
      case IOCTL_SERIAL_WAIT_ON_MASK:
      {
        ULONG history;
        {
          lock_guard lock(_mutex);
          if (_waitMask == 0)
          {
            status = STATUS_INVALID_PARAMETER;
            break;
          }
          history = _history;
          _history = 0;
        }

        if (history) return CompleteWait(request, history);

        status = WdfRequestForwardToIoQueue(request, _waitQueue);
        if (!NT_SUCCESS(status)) break;
        return;
      }
      case IOCTL_SERIAL_PURGE:
      {
        ULONG flags;
        status = GetInput(request, flags);
        if (!NT_SUCCESS(status)) break;

        if (flags & SERIAL_PURGE_RXABORT) AbortReads(STATUS_CANCELLED);
        if (flags & SERIAL_PURGE_RXCLEAR)
        {
          lock_guard lock(_mutex);
          _received.clear();
        }
        PushEvent(WireViewEmulatorEventPurge, flags, {});
        break;
      }
      case IOCTL_SERIAL_GET_STATS:
        return CompleteWith(request, SERIALPERF_STATS{});
      case IOCTL_SERIAL_CONFIG_SIZE:
        return CompleteWith(request, ULONG(0));
      case IOCTL_SERIAL_SET_QUEUE_SIZE:
      case IOCTL_SERIAL_SET_BREAK_ON:
      case IOCTL_SERIAL_SET_BREAK_OFF:
      case IOCTL_SERIAL_SET_XON:
      case IOCTL_SERIAL_SET_XOFF:
      case IOCTL_SERIAL_CLEAR_STATS:
      case IOCTL_SERIAL_IMMEDIATE_CHAR:
      case IOCTL_SERIAL_LSRMST_INSERT:
      case IOCTL_SERIAL_SET_FIFO_CONTROL:
      case IOCTL_SERIAL_RESET_DEVICE:
        break;
      default:
        status = STATUS_INVALID_PARAMETER;
        break;
      }

      WdfRequestComplete(request, status);
    }

    template<typename T>
    T Locked(const T& value)
    {
      lock_guard lock(_mutex);
      return value;
    }
  };

  //PnP
  NTSTATUS OnSelfManagedIoInit(WDFDEVICE device)
  {
    GetPort(device)->Start();
    return STATUS_SUCCESS;
  }

  void OnSelfManagedIoCleanup(WDFDEVICE device)
  {
    GetPort(device)->Stop();
  }

  void OnDeviceCleanup(WDFOBJECT object)
  {
    auto context = GetDeviceContext(object);
    if (!context->Port) return;

    context->Port->Stop();
    delete context->Port;
    context->Port = nullptr;
  }

  void OnFileCreate(WDFDEVICE device, WDFREQUEST request, WDFFILEOBJECT file)
  {
    GetPort(device)->OnCreate(request, file);
  }

  void OnFileCleanup(WDFFILEOBJECT file)
  {
    GetPort(WdfFileObjectGetDevice(file))->OnCleanup(file);
  }

  NTSTATUS OnDeviceAdd(WDFDRIVER, PWDFDEVICE_INIT init)
  {
    //The device type, FILE_DEVICE_SERIAL_PORT, is in the INF, as UMDF has no call for it
    WdfDeviceInitSetIoType(init, WdfDeviceIoBuffered);

    WDF_PNPPOWER_EVENT_CALLBACKS pnpCallbacks;
    WDF_PNPPOWER_EVENT_CALLBACKS_INIT(&pnpCallbacks);
    pnpCallbacks.EvtDeviceSelfManagedIoInit = &OnSelfManagedIoInit;
    pnpCallbacks.EvtDeviceSelfManagedIoCleanup = &OnSelfManagedIoCleanup;
    WdfDeviceInitSetPnpPowerEventCallbacks(init, &pnpCallbacks);

    WDF_FILEOBJECT_CONFIG fileConfig;
    WDF_FILEOBJECT_CONFIG_INIT(&fileConfig, &OnFileCreate, WDF_NO_EVENT_CALLBACK, &OnFileCleanup);
    WdfDeviceInitSetFileObjectConfig(init, &fileConfig, WDF_NO_OBJECT_ATTRIBUTES);

    WDF_OBJECT_ATTRIBUTES attributes;
    WDF_OBJECT_ATTRIBUTES_INIT_CONTEXT_TYPE(&attributes, DeviceContext);
    attributes.EvtCleanupCallback = &OnDeviceCleanup;

    WDFDEVICE device;
    auto status = WdfDeviceCreate(&init, &attributes, &device);
    if (!NT_SUCCESS(status)) return status;

    auto port = new (nothrow) VirtualPort(device);
    if (!port) return STATUS_INSUFFICIENT_RESOURCES;
    GetDeviceContext(device)->Port = port;

    return port->Initialize();
  }
}

extern "C" NTSTATUS DriverEntry(PDRIVER_OBJECT driverObject, PUNICODE_STRING registryPath)
{
  WDF_DRIVER_CONFIG config;
  WDF_DRIVER_CONFIG_INIT(&config, &OnDeviceAdd);
  return WdfDriverCreate(driverObject, registryPath, WDF_NO_OBJECT_ATTRIBUTES, &config, WDF_NO_HANDLE);
}
