#pragma once
#include <array>
#include <chrono>
#include <cstdint>
#include <functional>
#include <mutex>
#include <optional>
#include <random>
#include <span>
#include <string>
#include <string_view>
#include <vector>

namespace WireBar::Emulator
{
  //The ProductId of the vendor data (docs\protocol.md)
  enum class Product : uint8_t
  {
    Pro2 = 5,
    Pro2Noctua = 6,
    WireView2 = 7,
    WireView2Phanteks = 8
  };

  bool IsPro(Product product);

  //The device's configuration: its limits and what it does over them, as read from a real WireView Pro II
  struct DeviceConfig
  {
    float Temperature = 80.f; //°C
    uint8_t TotalCurrent = 55; //A
    float WireCurrent = 10.5f; //A
    uint16_t Power = 660; //W
    uint8_t CurrentImbalance = 40; //%
    uint8_t CurrentImbalanceMinLoad = 6; //A
    uint8_t ShutdownWait = 10; //s
    uint8_t Average = 4;
    uint16_t DisplayFaults = 0x3e;
    uint16_t BuzzerFaults = 0x1e;
    uint16_t SoftPowerFaults = 0;
    uint16_t HardPowerFaults = 0x1e;
  };

  //What a scenario asks of the emulated PC at a moment
  struct Load
  {
    float Power = 37.5f; //W through the connector
    std::array<float, 6> Weights{ 1.00f, 1.04f, 0.98f, 1.02f, 0.97f, 0.99f }; //how the current shares the wires
    std::optional<std::pair<size_t, float>> Pin; //a wire forced to a current: index, A
    std::optional<float> Temperature; //°C forced on external probe 1 (the In sensor of a WireView II)
    uint16_t Faults = 0; //fault bits forced on, beyond those the limits give
  };

  struct Scenario
  {
    std::string_view Name;
    std::string_view Description;
    std::function<Load(double seconds)> At;
  };

  const std::vector<Scenario>& GetScenarios();

  //A WireView on the wire: answers the protocol's commands and the welcome on RTS, from a scenario's load. Thread-safe.
  //Commands which change a real device (writing its configuration, the bootloader, ...) are only reported: a program
  //sending them is a finding.
  class EmulatedDevice
  {
  public:
    using clock = std::chrono::steady_clock;

    struct Options
    {
      Product Product = Product::Pro2;
      uint8_t Firmware = 5;
      uint8_t ConfigVersion = 2;
      std::string Scenario = "idle";
    };

    explicit EmulatedDevice(const Options& options);

    //The port's events; each returns what the device sends back
    void OnOpened();
    void OnClosed();
    std::vector<uint8_t> OnLines(bool isDtr, bool isRts);
    std::vector<uint8_t> OnData(std::span<const uint8_t> data);

    //How long to wait before answering
    std::chrono::milliseconds Latency() const;

    //A console or pipe command for the device; nullopt if it is not one
    std::optional<std::string> Execute(std::string_view command, std::span<const std::string> arguments);

    std::string Status() const;
    static std::string Help();

  private:
    mutable std::mutex _mutex;
    Options _options;
    DeviceConfig _config;
    std::string _welcome;
    std::array<uint8_t, 12> _uid{};

    //The scenario and what the console forced on top of it
    const Scenario* _scenario;
    clock::time_point _scenarioStart;
    std::optional<float> _power;
    std::optional<std::pair<size_t, float>> _pin;
    std::optional<float> _temperature;
    uint16_t _faults = 0;

    //Misbehaving
    bool _isStalled = false;
    bool _isTruncating = false;
    std::chrono::milliseconds _latency{ 2 };

    //The wire
    bool _isRts = false;
    std::vector<uint8_t> _input;
    uint16_t _faultLog = 0;
    bool _isLogging = false;

    //What it was asked
    std::array<uint32_t, 256> _commandCounts{};
    uint32_t _welcomes = 0;
    uint32_t _opens = 0;
    std::vector<std::string> _violations;
    std::optional<clock::time_point> _lastRead;
    std::string _lastFrame;

    std::mt19937 _random{ std::random_device{}() };

    std::vector<uint8_t> SensorFrame();
    std::vector<uint8_t> Config();
    std::vector<uint8_t> BuildInfo() const;
    std::vector<uint8_t> Answer(std::vector<uint8_t> answer);
    void Violation(std::string text);
    float Noise(float amplitude);
  };
}
