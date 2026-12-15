#pragma once
//The headers of the shared code, included by each project's pch.h
#include <windows.h>
#include <unknwn.h>

#include <algorithm>
#include <array>
#include <atomic>
#include <chrono>
#include <cmath>
#include <cstdint>
#include <format>
#include <functional>
#include <limits>
#include <memory>
#include <mutex>
#include <optional>
#include <span>
#include <string>
#include <string_view>
#include <thread>
#include <vector>

#include <winrt/base.h>
#include <winrt/Windows.Foundation.h>

#include "Include/Axodox.Infrastructure.h"
#include "Include/Axodox.Json.h"
#include "Include/Axodox.Storage.h"
#include "Include/Axodox.Threading.h"
