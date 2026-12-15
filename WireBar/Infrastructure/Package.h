#pragma once
#include "pch.h"

namespace WireBar::Infrastructure
{
  //Throws if the process has no package identity
  std::wstring GetPackageFamilyName();

  //The application user model ID of an application of this package, by its ID in the manifest
  std::wstring GetApplicationId(std::wstring_view applicationName);
}
