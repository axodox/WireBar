#pragma once

namespace WireBar::Device
{
  //The COM ports of the present devices with the WireView's USB IDs (VID 0483, PID 5740); as these are ST's generic
  //virtual COM port IDs, other devices may have them too, so each port must be confirmed by its handshake
  std::vector<std::wstring> FindWireViewPorts();
}
