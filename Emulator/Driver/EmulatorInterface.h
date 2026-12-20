#pragma once
//The interface between the WireView emulator's driver (WireViewEmulator.dll) and the emulator app (WireBar.Emulator.exe).
//The driver is a virtual COM port: what a program (WireBar, the official app) writes to the port comes to the emulator
//as events, and what the emulator sends comes out of the port. The port is present only while the emulator has the
//control interface open and says so, as a USB device is only present while plugged in.
//Include windows.h and winioctl.h first; initguid.h too, in the file which defines the GUID.

//The control interface, opened by the emulator; its reference string is ControlReference
// {B5C4C3E2-6F1A-4E57-9D61-2A4F0E7C8D13}
DEFINE_GUID(GUID_DEVINTERFACE_WIREVIEW_EMULATOR, 0xb5c4c3e2, 0x6f1a, 0x4e57, 0x9d, 0x61, 0x2a, 0x4f, 0x0e, 0x7c, 0x8d, 0x13);

#define WIREVIEW_EMULATOR_CONTROL_REFERENCE L"Control"

//Out: an EmulatorEvent and its data; completes when there is an event
#define IOCTL_WIREVIEW_EMULATOR_GET_EVENT CTL_CODE(FILE_DEVICE_UNKNOWN, 0x900, METHOD_BUFFERED, FILE_READ_ACCESS | FILE_WRITE_ACCESS)

//In: bytes the port receives, as if the device sent them
#define IOCTL_WIREVIEW_EMULATOR_SEND CTL_CODE(FILE_DEVICE_UNKNOWN, 0x901, METHOD_BUFFERED, FILE_READ_ACCESS | FILE_WRITE_ACCESS)

//In: a ULONG, 1 to plug the device in (the port appears), 0 to unplug it (the port goes, its open handle fails)
#define IOCTL_WIREVIEW_EMULATOR_SET_PRESENT CTL_CODE(FILE_DEVICE_UNKNOWN, 0x902, METHOD_BUFFERED, FILE_READ_ACCESS | FILE_WRITE_ACCESS)

//In: a ULONG of SERIAL_CTS_STATE, SERIAL_DSR_STATE, SERIAL_RI_STATE and SERIAL_DCD_STATE, the lines the port reads
#define IOCTL_WIREVIEW_EMULATOR_SET_MODEM_STATUS CTL_CODE(FILE_DEVICE_UNKNOWN, 0x903, METHOD_BUFFERED, FILE_READ_ACCESS | FILE_WRITE_ACCESS)

enum WireViewEmulatorEventType : ULONG
{
  WireViewEmulatorEventOpened = 1, //a program opened the port
  WireViewEmulatorEventClosed = 2, //and closed it
  WireViewEmulatorEventData = 3, //it wrote the event's data
  WireViewEmulatorEventLines = 4, //it set DTR or RTS; Value: WIREVIEW_EMULATOR_DTR | WIREVIEW_EMULATOR_RTS, as they are now
  WireViewEmulatorEventPurge = 5 //it purged the port; Value: the SERIAL_PURGE_* flags
};

#define WIREVIEW_EMULATOR_DTR 0x1
#define WIREVIEW_EMULATOR_RTS 0x2

//The most data one event carries; longer writes come as several events
#define WIREVIEW_EMULATOR_MAX_EVENT_DATA 4096

struct WireViewEmulatorEvent
{
  ULONG Type; //WireViewEmulatorEventType
  ULONG Value;
  ULONG Length; //of the data after this header
};
