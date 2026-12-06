#pragma once
#include "app.h"
#include <filesystem>

#define RDNX_APP_CASE(name, function, contract)                                \
  void function(dnx::App &, const std::filesystem::path &);
#include "app_cases.inc"
#undef RDNX_APP_CASE
