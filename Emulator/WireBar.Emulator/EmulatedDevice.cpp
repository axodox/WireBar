#include "EmulatedDevice.h"
#include "Console.h"
#include <algorithm>
#include <charconv>
#include <cmath>
#include <cstring>
#include <numbers>

using namespace std;
using namespace std::chrono;

namespace
{
  using namespace WireBar::Emulator;

  //The commands (docs\protocol.md)
  enum Command : uint8_t
  {
    ReadVendorData = 0x01,
    ReadUid = 0x02,
    ReadDeviceData = 0x03,
    ReadSensorValues = 0x04,
    ReadConfig = 0x05,
    WriteConfig = 0x06,
    ReadCalibration = 0x07,
    WriteCalibration = 0x08,
    FlashWrite = 0x09,
    FlashRead = 0x0a,
    FlashErase = 0x0b,
    ScreenCommand = 0x0c,
    ReadBuildInfo = 0x0d,
    ClearFaults = 0x0e,
    Reset = 0xf0,
    Bootloader = 0xf1,
    NvmConfig = 0xf2
  };

  constexpr uint8_t VendorId = 0xef;

  //Fault bits
  constexpr uint16_t ChipOverTemperature = 1 << 0;
  constexpr uint16_t SensorOverTemperature = 1 << 1;
  constexpr uint16_t OverCurrent = 1 << 2;
  constexpr uint16_t WireOverCurrent = 1 << 3;
  constexpr uint16_t OverPower = 1 << 4;
  constexpr uint16_t CurrentImbalance = 1 << 5;

  template<typename T>
  void Put(vector<uint8_t>& data, size_t offset, T value)
  {
    memcpy(data.data() + offset, &value, sizeof(T));
  }

  void PutText(vector<uint8_t>& data, size_t offset, string_view text, size_t size)
  {
    memcpy(data.data() + offset, text.data(), min(text.size(), size - 1));
  }

  string_view GetProductName(Product product)
  {
    switch (product)
    {
    case Product::Pro2:
      return "WireView Pro II";
    case Product::Pro2Noctua:
      return "WireView Pro II Noctua Edition";
    case Product::WireView2:
      return "WireView II";
    case Product::WireView2Phanteks:
      return "WireView II Phanteks Edition";
    default:
      return "unknown";
    }
  }

  string GetWelcome(Product product)
  {
    return IsPro(product) ? "Thermal Grizzly WireView Pro II" : "Thermal Grizzly WireView II";
  }

  optional<float> ParseNumber(string_view text)
  {
    float value;
    auto [end, error] = from_chars(text.data(), text.data() + text.size(), value);
    if (error != errc{} || end != text.data() + text.size()) return nullopt;
    return value;
  }

  optional<uint16_t> ParseMask(string_view text)
  {
    if (text.starts_with("0x") || text.starts_with("0X")) text.remove_prefix(2);
    uint16_t value;
    auto [end, error] = from_chars(text.data(), text.data() + text.size(), value, 16);
    if (error != errc{} || end != text.data() + text.size()) return nullopt;
    return value;
  }

  optional<bool> ParseSwitch(span<const string> arguments)
  {
    if (arguments.empty()) return true;
    if (arguments[0] == "on") return true;
    if (arguments[0] == "off") return false;
    return nullopt;
  }

  //A game's typical load on an RTX 5090, about 575 W sustained, 585 W peaks, 8.3 A on the busiest wire
  float GamingPower(double seconds)
  {
    return float(575. + 6. * sin(seconds * 0.9) + 4. * sin(seconds * 2.3 + 1.));
  }

  Load Gaming(double seconds)
  {
    return { .Power = GamingPower(seconds) };
  }

  Load WithPin(Load load, size_t pin, float current)
  {
    load.Pin = { pin, current };
    return load;
  }

  Load WithTemperature(Load load, float temperature)
  {
    load.Temperature = temperature;
    return load;
  }
}

namespace WireBar::Emulator
{
  bool IsPro(Product product)
  {
    return product == Product::Pro2 || product == Product::Pro2Noctua;
  }

  //With the test device's limits: 660 W, 55 A, 10.5 A a wire, 80 °C, imbalance 40 % above 6 A. WireBar's default
  //warnings are 630 W, 52 A, 9.5 A a wire and 70 °C.
  const vector<Scenario>& GetScenarios()
  {
    static const vector<Scenario> scenarios{
      { "idle", "the desktop: 37 W", [](double) { return Load{}; } },
      { "gaming", "a game: about 575 W, 8.3 A on the busiest wire", &Gaming },
      { "power-warning", "640 W: over WireBar's warning, under the device's limit", [](double seconds) { return Load{ .Power = 640.f + float(3. * sin(seconds)) }; } },
      { "power-alarm", "690 W: over the device's limit", [](double seconds) { return Load{ .Power = 690.f + float(3. * sin(seconds)) }; } },
      { "wire-warning", "a game with wire 5 at 9.8 A", [](double seconds) { return WithPin(Gaming(seconds), 4, 9.8f); } },
      { "wire-alarm", "a game with wire 5 at 11.2 A, over the device's limit", [](double seconds) { return WithPin(Gaming(seconds), 4, 11.2f); } },
      { "temperature-warning", "a game with probe 1 at 74 °C", [](double seconds) { return WithTemperature(Gaming(seconds), 74.f); } },
      { "temperature-alarm", "a game with probe 1 at 86 °C, over the device's limit", [](double seconds) { return WithTemperature(Gaming(seconds), 86.f); } },
      { "imbalance", "a game with the current uneven (wire 2 low, wire 5 at 10.2 A): the device's imbalance fault, no limit over", [](double seconds) {
        auto load = Gaming(seconds);
        load.Weights = { 1.f, 0.72f, 1.f, 1.f, 1.28f, 1.f };
        return load;
      } },
      { "chip-fault", "a game, with the device's chip over-temperature fault", [](double seconds) {
        auto load = Gaming(seconds);
        load.Faults = ChipOverTemperature;
        return load;
      } },
      { "spike", "a game with wire 5 spiking to 11.2 A for 1.5 s every 20 s", [](double seconds) {
        auto load = Gaming(seconds);
        if (fmod(seconds, 20.) >= 10. && fmod(seconds, 20.) < 11.5) load.Pin = { 4, 11.2f };
        return load;
      } },
      { "cycle", "every 70 s: idle, a game, a power warning, a wire alarm, idle", [](double seconds) {
        auto phase = fmod(seconds, 70.);
        if (phase < 10.) return Load{};
        if (phase < 25.) return Gaming(seconds);
        if (phase < 40.) return Load{ .Power = 640.f };
        if (phase < 55.) return WithPin(Gaming(seconds), 4, 11.2f);
        return Load{};
      } }
    };
    return scenarios;
  }

  EmulatedDevice::EmulatedDevice(const Options& options) :
    _options(options),
    _welcome(GetWelcome(options.Product)),
    _scenario(&GetScenarios()[0]),
    _scenarioStart(clock::now())
  {
    for (auto& scenario : GetScenarios())
    {
      if (scenario.Name == options.Scenario) _scenario = &scenario;
    }

    //An STM32 unique ID
    for (size_t index = 0; index < _uid.size(); index++) _uid[index] = uint8_t(0x20 + index * 7);
  }

  void EmulatedDevice::OnOpened()
  {
    lock_guard lock(_mutex);
    _input.clear();
    _opens++;
    if (_isLogging) Log("Port opened.");
  }

  void EmulatedDevice::OnClosed()
  {
    lock_guard lock(_mutex);
    if (!_input.empty() && _isLogging) Log("Port closed with {} unparsed bytes.", _input.size());
    _input.clear();
    if (_isLogging) Log("Port closed.");
  }

  vector<uint8_t> EmulatedDevice::OnLines(bool isDtr, bool isRts)
  {
    lock_guard lock(_mutex);
    auto isEdge = isRts && !_isRts;
    _isRts = isRts;
    if (_isLogging) Log("Lines: DTR {}, RTS {}{}.", isDtr ? "high" : "low", isRts ? "high" : "low", isEdge ? " (edge: welcome)" : "");

    //The device greets on RTS going high, with its name and a NUL
    if (!isEdge) return {};
    _welcomes++;
    vector<uint8_t> welcome(_welcome.begin(), _welcome.end());
    welcome.push_back(0);
    return Answer(move(welcome));
  }

  vector<uint8_t> EmulatedDevice::OnData(span<const uint8_t> data)
  {
    lock_guard lock(_mutex);
    _input.insert(_input.end(), data.begin(), data.end());

    vector<uint8_t> result;
    while (!_input.empty())
    {
      auto command = _input[0];
      size_t length = 1;
      vector<uint8_t> answer;

      switch (command)
      {
      case ReadVendorData:
        answer = { VendorId, uint8_t(_options.Product), _options.Firmware };
        break;
      case ReadUid:
        answer.assign(_uid.begin(), _uid.end());
        break;
      case ReadSensorValues:
        answer = SensorFrame();
        _lastRead = clock::now();
        break;
      case ReadConfig:
        answer = Config();
        break;
      case ReadBuildInfo:
        answer = BuildInfo();
        break;
      case ClearFaults:
      {
        //Status mask (live, nothing to clear) and log mask
        if (_input.size() < 5) return result;
        length = 5;
        uint16_t logMask;
        memcpy(&logMask, _input.data() + 3, sizeof(logMask));
        _faultLog &= ~logMask;
        Log("Fault log cleared ({:04X}): now {:04X}.", logMask, _faultLog);
        break;
      }
      case ScreenCommand:
        if (_input.size() < 2) return result;
        length = 2;
        Log("Screen command {:#04x}: not one WireBar should send.", _input[1]);
        break;
      case ReadDeviceData:
        Log("Command 0x03 (device data): unused, no answer.");
        break;
      case WriteConfig:
      case WriteCalibration:
      case FlashWrite:
      case FlashErase:
      case Reset:
      case Bootloader:
      case NvmConfig:
      case ReadCalibration:
      case FlashRead:
        //The rest of the input is the command's payload
        Violation(std::format("command {:#04x} with {} more bytes: it changes or resets the device", command, _input.size() - 1));
        length = _input.size();
        break;
      default:
        Violation(std::format("unknown command {:#04x}", command));
        break;
      }

      _commandCounts[command]++;
      if (_isLogging) Log("Command {:#04x}: {} bytes back.", command, answer.size());
      _input.erase(_input.begin(), _input.begin() + length);

      auto sent = Answer(move(answer));
      result.insert(result.end(), sent.begin(), sent.end());
    }

    return result;
  }

  milliseconds EmulatedDevice::Latency() const
  {
    lock_guard lock(_mutex);
    return _latency;
  }

  vector<uint8_t> EmulatedDevice::Answer(vector<uint8_t> answer)
  {
    if (_isStalled) return {};
    if (_isTruncating) answer.resize(answer.size() / 2);
    return answer;
  }

  void EmulatedDevice::Violation(string text)
  {
    Log("VIOLATION: {}.", text);
    _violations.push_back(move(text));
  }

  float EmulatedDevice::Noise(float amplitude)
  {
    return uniform_real_distribution<float>(-amplitude, amplitude)(_random);
  }

  vector<uint8_t> EmulatedDevice::SensorFrame()
  {
    auto seconds = duration<double>(clock::now() - _scenarioStart).count();
    auto load = _scenario->At(seconds);
    if (_power) load.Power = *_power;
    if (_pin) load.Pin = _pin;
    if (_temperature) load.Temperature = _temperature;
    load.Faults |= _faults;

    //12 V sagging a little under load, the current shared by the wires' weights
    auto isPro = IsPro(_options.Product);
    auto power = max(0.f, load.Power + Noise(load.Power * 0.004f));
    auto voltage = 12.08f - power * 0.0003f;
    auto weightSum = 0.f;
    for (auto weight : load.Weights) weightSum += weight;

    array<float, 6> voltages, currents;
    for (size_t pin = 0; pin < 6; pin++)
    {
      voltages[pin] = voltage + (float(pin) - 2.5f) * 0.003f + Noise(0.004f);
      currents[pin] = power / voltage * load.Weights[pin] / weightSum * (1.f + Noise(0.003f));
    }
    if (load.Pin) currents[load.Pin->first] = load.Pin->second + Noise(0.02f);

    auto totalPower = 0.f, totalCurrent = 0.f, voltageSum = 0.f;
    for (size_t pin = 0; pin < 6; pin++)
    {
      totalPower += voltages[pin] * currents[pin];
      totalCurrent += currents[pin];
      voltageSum += voltages[pin];
    }

    //The board's sensors warm with the load, the probes on the GPU's connector more
    array<float, 4> temperatures{
      24.f + power * 0.013f + Noise(0.1f),
      24.7f + power * 0.014f + Noise(0.1f),
      26.f + power * 0.019f + Noise(0.1f),
      27.f + power * 0.021f + Noise(0.1f)
    };
    if (load.Temperature) temperatures[isPro ? 2 : 0] = *load.Temperature + Noise(0.1f);

    //The device's own faults, from its limits
    auto maxCurrent = *ranges::max_element(currents);
    auto minCurrent = *ranges::min_element(currents);
    auto maxTemperature = isPro ? *ranges::max_element(temperatures) : max(temperatures[0], temperatures[1]);
    uint16_t faults = load.Faults;
    if (maxTemperature > _config.Temperature) faults |= SensorOverTemperature;
    if (totalCurrent > _config.TotalCurrent) faults |= OverCurrent;
    if (maxCurrent > _config.WireCurrent) faults |= WireOverCurrent;
    if (totalPower > _config.Power) faults |= OverPower;
    if (totalCurrent > _config.CurrentImbalanceMinLoad && (maxCurrent - minCurrent) / (totalCurrent / 6.f) * 100.f > _config.CurrentImbalance) faults |= CurrentImbalance;
    _faultLog |= faults;

    vector<uint8_t> frame(isPro ? 100 : 104);
    for (size_t index = 0; index < 4; index++)
    {
      auto isFitted = isPro || index < 2;
      Put(frame, 2 * index, int16_t(isFitted ? lround(temperatures[index] * 10.f) : -1000));
    }
    Put(frame, 8, uint16_t(3300)); //Vdd
    frame[10] = uint8_t(power > 100.f ? 40 : 0); //fan duty

    size_t shift = 0;
    if (!isPro)
    {
      Put(frame, 12, uint16_t(power > 100.f ? 1450 : 0)); //fan speed
      shift = 4;
    }

    for (size_t pin = 0; pin < 6; pin++)
    {
      auto offset = 12 + shift + 12 * pin;
      Put(frame, offset, int16_t(lround(voltages[pin] * 1000.f)));
      Put(frame, offset + 4, uint32_t(lround(currents[pin] * 1000.f)));
      Put(frame, offset + 8, uint32_t(lround(voltages[pin] * currents[pin] * 1000.f)));
    }

    Put(frame, 84 + shift, uint32_t(lround(totalPower * 1000.f)));
    Put(frame, 88 + shift, uint32_t(lround(totalCurrent * 1000.f)));
    Put(frame, 92 + shift, uint16_t(lround(voltageSum / 6.f * 1000.f)));
    frame[94 + shift] = 0; //600 W cable
    Put(frame, 96 + shift, faults);
    Put(frame, 98 + shift, _faultLog);

    _lastFrame = std::format("{:.0f} W, {:.1f} A, wires {:.2f}-{:.2f} A, {:.1f} °C, faults {:04X}, log {:04X}",
      totalPower, totalCurrent, minCurrent, maxCurrent, maxTemperature, faults, _faultLog);
    if (_isLogging) Log("Sensors: {}.", _lastFrame);
    return frame;
  }

  vector<uint8_t> EmulatedDevice::Config()
  {
    auto name = std::format("{} (emulated)", GetProductName(_options.Product));
    if (!IsPro(_options.Product))
    {
      //Version 0 of the WireView II, 52 bytes
      vector<uint8_t> config(52);
      config[2] = 0;
      PutText(config, 3, name, 32);
      Put(config, 36, _config.BuzzerFaults);
      Put(config, 38, _config.SoftPowerFaults);
      Put(config, 40, _config.HardPowerFaults);
      Put(config, 42, int16_t(lround(_config.Temperature * 10.f)));
      config[44] = _config.TotalCurrent;
      config[45] = uint8_t(lround(_config.WireCurrent * 10.f));
      Put(config, 46, _config.Power);
      config[48] = _config.CurrentImbalance;
      config[49] = _config.CurrentImbalanceMinLoad;
      config[50] = _config.ShutdownWait;
      config[51] = _config.Average;
      return config;
    }

    //Pro II: 72 bytes in version 0, 74 in version 1, 96 in version 2; the limits are at the same offsets in each
    auto version = _options.ConfigVersion;
    vector<uint8_t> config(version == 0 ? 72 : version == 1 ? 74 : 96);
    config[2] = version;
    PutText(config, 3, name, 32);
    config[36] = 1; //fan: automatic
    config[37] = 0; //from the In sensor
    config[38] = 20;
    config[39] = 100;
    Put(config, 40, int16_t(300));
    Put(config, 42, int16_t(600));
    config[44] = 80; //backlight
    Put(config, 46, _config.DisplayFaults);
    Put(config, 48, _config.BuzzerFaults);
    Put(config, 50, _config.SoftPowerFaults);
    Put(config, 52, _config.HardPowerFaults);
    Put(config, 54, int16_t(lround(_config.Temperature * 10.f)));
    config[56] = _config.TotalCurrent;
    config[57] = uint8_t(lround(_config.WireCurrent * 10.f));
    Put(config, 58, _config.Power);
    config[60] = _config.CurrentImbalance;
    config[61] = _config.CurrentImbalanceMinLoad;
    config[62] = _config.ShutdownWait;
    config[63] = 1; //logging interval
    if (version >= 1) config[64] = _config.Average;
    return config;
  }

  vector<uint8_t> EmulatedDevice::BuildInfo() const
  {
    vector<uint8_t> info(68);
    info[0] = VendorId;
    info[1] = uint8_t(_options.Product);
    info[2] = _options.Firmware;
    auto name = GetProductName(_options.Product);
    PutText(info, 3, name, 32);
    PutText(info, 35, "WIREBAR-EMULATOR", 32);
    info[67] = uint8_t(name.size());
    return info;
  }

  optional<string> EmulatedDevice::Execute(string_view command, span<const string> arguments)
  {
    lock_guard lock(_mutex);

    if (command == "scenario")
    {
      if (arguments.empty()) return "error: which scenario? (scenarios lists them)";
      for (auto& scenario : GetScenarios())
      {
        if (scenario.Name != arguments[0]) continue;
        _scenario = &scenario;
        _scenarioStart = clock::now();
        _power.reset();
        _pin.reset();
        _temperature.reset();
        _faults = 0;
        return std::format("Scenario {}: {}.", scenario.Name, scenario.Description);
      }
      return std::format("error: no scenario {}", arguments[0]);
    }

    if (command == "scenarios")
    {
      string result;
      for (auto& scenario : GetScenarios()) result += std::format("  {:<20} {}\n", scenario.Name, scenario.Description);
      return result;
    }

    if (command == "power")
    {
      if (arguments.size() == 1 && arguments[0] == "off")
      {
        _power.reset();
        return "Power from the scenario.";
      }
      auto value = arguments.size() == 1 ? ParseNumber(arguments[0]) : nullopt;
      if (!value || *value < 0.f) return "error: power <W>|off";
      _power = *value;
      return std::format("Power {} W.", *value);
    }

    if (command == "pin" || command == "wire")
    {
      if (arguments.size() == 1 && arguments[0] == "off")
      {
        _pin.reset();
        return "Wires from the scenario.";
      }
      auto pin = arguments.size() == 2 ? ParseNumber(arguments[0]) : nullopt;
      auto value = arguments.size() == 2 ? ParseNumber(arguments[1]) : nullopt;
      if (!pin || !value || *pin < 1.f || *pin > 6.f || *value < 0.f) return "error: pin <1-6> <A>|off";
      _pin = { size_t(*pin) - 1, *value };
      return std::format("Wire {} at {} A.", size_t(*pin), *value);
    }

    if (command == "temp" || command == "temperature")
    {
      if (arguments.size() == 1 && arguments[0] == "off")
      {
        _temperature.reset();
        return "Temperature from the scenario.";
      }
      auto value = arguments.size() == 1 ? ParseNumber(arguments[0]) : nullopt;
      if (!value) return "error: temp <°C>|off";
      _temperature = *value;
      return std::format("Probe at {} °C.", *value);
    }

    if (command == "fault")
    {
      if (arguments.size() == 1 && arguments[0] == "off")
      {
        _faults = 0;
        return "No forced faults.";
      }
      auto value = arguments.size() == 1 ? ParseMask(arguments[0]) : nullopt;
      if (!value) return "error: fault <hex mask>|off (1 chip temperature, 2 sensor temperature, 4 current, 8 wire current, 10 power, 20 imbalance)";
      _faults = *value;
      return std::format("Faults {:04X} forced on.", *value);
    }

    if (command == "clear")
    {
      _faultLog = 0;
      return "Fault log cleared.";
    }

    if (command == "limit")
    {
      auto value = arguments.size() == 2 ? ParseNumber(arguments[1]) : nullopt;
      if (!value || *value < 0.f) return "error: limit <power|current|wire|temp|imbalance|minload|delay> <value>";

      auto& name = arguments[0];
      if (name == "power") _config.Power = uint16_t(*value);
      else if (name == "current") _config.TotalCurrent = uint8_t(*value);
      else if (name == "wire") _config.WireCurrent = *value;
      else if (name == "temp") _config.Temperature = *value;
      else if (name == "imbalance") _config.CurrentImbalance = uint8_t(*value);
      else if (name == "minload") _config.CurrentImbalanceMinLoad = uint8_t(*value);
      else if (name == "delay") _config.ShutdownWait = uint8_t(*value);
      else return std::format("error: no limit {}", name);
      return std::format("Limit {} is {}: programs see it when they read the configuration again.", name, *value);
    }

    if (command == "model")
    {
      static const pair<string_view, Product> models[]{
        { "pro", Product::Pro2 }, { "noctua", Product::Pro2Noctua }, { "basic", Product::WireView2 }, { "phanteks", Product::WireView2Phanteks }
      };

      for (auto& [name, product] : models)
      {
        if (arguments.size() != 1 || arguments[0] != name) continue;
        _options.Product = product;
        _welcome = GetWelcome(product);
        return std::format("Now a {}: unplug and plug it in for programs to notice.", GetProductName(product));
      }
      return "error: model pro|noctua|basic|phanteks";
    }

    if (command == "config-version")
    {
      auto value = arguments.size() == 1 ? ParseNumber(arguments[0]) : nullopt;
      if (!value || *value < 0.f || *value > 255.f) return "error: config-version <0-2>";
      _options.ConfigVersion = uint8_t(*value);
      return std::format("Configuration version {}: unplug and plug it in for programs to notice.", _options.ConfigVersion);
    }

    if (command == "welcome")
    {
      if (arguments.empty()) return "error: welcome <text>|default";
      if (arguments.size() == 1 && arguments[0] == "default") _welcome = GetWelcome(_options.Product);
      else
      {
        _welcome.clear();
        for (auto& argument : arguments) _welcome += (_welcome.empty() ? "" : " ") + argument;
      }
      return std::format("Welcome: '{}'.", _welcome);
    }

    if (command == "stall")
    {
      auto value = ParseSwitch(arguments);
      if (!value) return "error: stall on|off";
      _isStalled = *value;
      return _isStalled ? "Stalled: no answers." : "Answering.";
    }

    if (command == "truncate")
    {
      auto value = ParseSwitch(arguments);
      if (!value) return "error: truncate on|off";
      _isTruncating = *value;
      return _isTruncating ? "Answers cut in half." : "Whole answers.";
    }

    if (command == "latency")
    {
      auto value = arguments.size() == 1 ? ParseNumber(arguments[0]) : nullopt;
      if (!value || *value < 0.f) return "error: latency <ms>";
      _latency = milliseconds(lround(*value));
      return std::format("Answers after {} ms.", _latency.count());
    }

    if (command == "log")
    {
      auto value = ParseSwitch(arguments);
      if (!value) return "error: log on|off";
      _isLogging = *value;
      return _isLogging ? "Logging every transaction." : "Logging only findings.";
    }

    return nullopt;
  }

  string EmulatedDevice::Status() const
  {
    lock_guard lock(_mutex);

    auto overrides = string{};
    if (_power) overrides += std::format(", power {} W", *_power);
    if (_pin) overrides += std::format(", wire {} at {} A", _pin->first + 1, _pin->second);
    if (_temperature) overrides += std::format(", probe {} °C", *_temperature);
    if (_faults) overrides += std::format(", faults {:04X}", _faults);

    auto behaviour = string{};
    if (_isStalled) behaviour += ", stalled";
    if (_isTruncating) behaviour += ", truncating";
    if (_latency > 2ms) behaviour += std::format(", {} ms latency", _latency.count());

    auto lastRead = _lastRead ? std::format("{:.1f} s ago", duration<double>(clock::now() - *_lastRead).count()) : string{ "never" };

    return std::format(
      "{}, firmware {}, configuration version {}\n"
      "Scenario: {}{}{}\n"
      "Last frame: {}\n"
      "Opens {}, welcomes {}, vendor data {}, sensors {} (last {}), configuration {}, fault clears {}\n"
      "Violations: {}{}",
      GetProductName(_options.Product), _options.Firmware, _options.ConfigVersion,
      _scenario->Name, overrides, behaviour,
      _lastFrame.empty() ? "none yet" : _lastFrame,
      _opens, _welcomes, _commandCounts[ReadVendorData], _commandCounts[ReadSensorValues], lastRead, _commandCounts[ReadConfig], _commandCounts[ClearFaults],
      _violations.size(), _violations.empty() ? "" : " (last: " + _violations.back() + ")");
  }

  string EmulatedDevice::Help()
  {
    return
      "  status                     what the device is and was asked\n"
      "  scenarios                  the load scenarios\n"
      "  scenario <name>            switch scenario (clears the overrides below)\n"
      "  power <W>|off              force the total power\n"
      "  pin <1-6> <A>|off          force a wire's current\n"
      "  temp <°C>|off              force external probe 1 (the In sensor on a WireView II)\n"
      "  fault <hex>|off            force fault bits: 1 chip temp, 2 sensor temp, 4 current, 8 wire, 10 power, 20 imbalance\n"
      "  clear                      clear the latched fault log\n"
      "  limit <name> <value>       power, current, wire, temp, imbalance, minload, delay\n"
      "  model pro|noctua|basic|phanteks, config-version <0-2>\n"
      "  welcome <text>|default     what it says on RTS\n"
      "  stall on|off               stop answering\n"
      "  truncate on|off            answer half\n"
      "  latency <ms>               answer late (WireBar waits 1000 ms)\n"
      "  log on|off                 log every transaction\n";
  }
}
