#pragma once
//The headers of the shared code, included by each project's pch.h
#include <windows.h>
#include <unknwn.h>

#include <atomic>
#include <chrono>
#include <cstdint>
#include <format>
#include <functional>
#include <memory>
#include <mutex>
#include <span>
#include <string>
#include <string_view>
#include <thread>
#include <vector>

#include <winrt/base.h>
#include <winrt/Windows.Foundation.h>

#include "Include/Axodox.Infrastructure.h"
#include "Include/Axodox.Storage.h"
#include "Include/Axodox.Threading.h"
