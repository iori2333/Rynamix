#include <cstdint>
#include <filesystem>
#include <mutex>
#include <span>
#include <string>
#include <system_error>
#include <utility>
#include <vector>

#include <napi/native_api.h>

#include <dnx/pathutil.h>
#include "platform_internal.h"

namespace dnx::platform {
namespace {
std::mutex pickerMutex;
napi_threadsafe_function pickerFunction = nullptr;
napi_ref pickerHandler = nullptr;

std::string napiString(napi_env env, napi_value value) {
  std::size_t length = 0;
  if (napi_get_value_string_utf8(env, value, nullptr, 0, &length) != napi_ok) {
    return {};
  }
  std::string result(length + 1, '\0');
  if (napi_get_value_string_utf8(env, value, result.data(), result.size(),
                                 &length) != napi_ok) {
    return {};
  }
  result.resize(length);
  return result;
}

void callPicker(napi_env env, napi_value, void *, void *data) {
  const auto requestId =
      static_cast<std::uint64_t>(reinterpret_cast<std::uintptr_t>(data));
  napi_value handler = nullptr;
  {
    std::lock_guard lock(pickerMutex);
    if (!env || !pickerHandler ||
        napi_get_reference_value(env, pickerHandler, &handler) != napi_ok ||
        !handler) {
      deliverHarmonyZipPickerResult(requestId, {},
                                    "File picker is unavailable");
      return;
    }
  }
  napi_value argument = nullptr;
  napi_value undefined = nullptr;
  napi_value ignored = nullptr;
  napi_create_int64(env, static_cast<std::int64_t>(requestId), &argument);
  napi_get_undefined(env, &undefined);
  if (napi_call_function(env, undefined, handler, 1, &argument, &ignored) !=
      napi_ok) {
    deliverHarmonyZipPickerResult(requestId, {},
                                  "Failed to open the file picker");
  }
}

napi_value registerFilePicker(napi_env env, napi_callback_info info) {
  std::size_t argc = 1;
  napi_value argv[1]{};
  if (napi_get_cb_info(env, info, &argc, argv, nullptr, nullptr) != napi_ok ||
      argc < 1) {
    return nullptr;
  }
  napi_valuetype type = napi_undefined;
  if (napi_typeof(env, argv[0], &type) != napi_ok || type != napi_function) {
    return nullptr;
  }

  std::lock_guard lock(pickerMutex);
  if (pickerFunction) {
    napi_release_threadsafe_function(pickerFunction, napi_tsfn_release);
    pickerFunction = nullptr;
  }
  if (pickerHandler) {
    napi_delete_reference(env, pickerHandler);
    pickerHandler = nullptr;
  }
  if (napi_create_reference(env, argv[0], 1, &pickerHandler) != napi_ok) {
    return nullptr;
  }
  napi_value name = nullptr;
  napi_create_string_utf8(env, "rynamix_zip_picker", NAPI_AUTO_LENGTH, &name);
  if (napi_create_threadsafe_function(env, nullptr, nullptr, name, 0, 1,
                                      nullptr, nullptr, nullptr, callPicker,
                                      &pickerFunction) != napi_ok) {
    napi_delete_reference(env, pickerHandler);
    pickerHandler = nullptr;
    return nullptr;
  }
  return nullptr;
}

napi_value notifyFilePickerResult(napi_env env, napi_callback_info info) {
  std::size_t argc = 3;
  napi_value argv[3]{};
  if (napi_get_cb_info(env, info, &argc, argv, nullptr, nullptr) != napi_ok ||
      argc < 3) {
    return nullptr;
  }
  std::int64_t requestId = 0;
  if (napi_get_value_int64(env, argv[0], &requestId) != napi_ok) {
    return nullptr;
  }

  std::vector<std::string> files;
  bool isArray = false;
  if (napi_is_array(env, argv[1], &isArray) != napi_ok || !isArray) {
    return nullptr;
  }
  std::uint32_t count = 0;
  napi_get_array_length(env, argv[1], &count);
  files.reserve(count);
  for (std::uint32_t i = 0; i < count; ++i) {
    napi_value item = nullptr;
    if (napi_get_element(env, argv[1], i, &item) == napi_ok) {
      files.push_back(napiString(env, item));
    }
  }
  const std::string error = napiString(env, argv[2]);
  deliverHarmonyZipPickerResult(static_cast<std::uint64_t>(requestId),
                                std::move(files), error);
  return nullptr;
}
} // namespace

void initHarmonyFilePickerNapi(napi_env env, napi_value exports) {
  const napi_property_descriptor properties[]{
      {"registerFilePicker", nullptr, registerFilePicker, nullptr, nullptr,
       nullptr, napi_default, nullptr},
      {"notifyFilePickerResult", nullptr, notifyFilePickerResult, nullptr,
       nullptr, nullptr, napi_default, nullptr},
  };
  napi_define_properties(
      env, exports, sizeof(properties) / sizeof(properties[0]), properties);
}

bool startHarmonyZipPicker(std::uint64_t requestId, std::string &error) {
  std::lock_guard lock(pickerMutex);
  if (!pickerFunction || !pickerHandler) {
    error = "File picker is not available";
    return false;
  }
  if (napi_call_threadsafe_function(
          pickerFunction,
          reinterpret_cast<void *>(static_cast<std::uintptr_t>(requestId)),
          napi_tsfn_nonblocking) != napi_ok) {
    error = "Cannot open the file picker";
    return false;
  }
  return true;
}

void cleanupHarmonyZipPickerFiles(std::span<const std::string> files) {
  for (const auto &entry : files) {
    const auto path = pathFromUtf8(entry);
    bool inStaging = false;
    for (const auto &part : path) {
      if (pathToUtf8(part) == "rynamix-import") {
        inStaging = true;
        break;
      }
    }
    if (!inStaging) {
      continue;
    }
    std::error_code error;
    std::filesystem::remove(path, error);
    auto directory = path.parent_path();
    while (!directory.empty() &&
           pathToUtf8(directory.filename()) != "rynamix-import") {
      if (!std::filesystem::remove(directory, error)) {
        break;
      }
      directory = directory.parent_path();
    }
  }
}
} // namespace dnx::platform
