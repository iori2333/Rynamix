#pragma once

#include <cstdint>
#include <functional>
#include <memory>
#include <optional>
#include <span>
#include <string>
#include <string_view>

#include <nlohmann/json.hpp>

namespace dnx::editor {

inline constexpr std::uint16_t defaultIpcPort = 47820;

std::string encodeBase64(std::span<const std::uint8_t> bytes);

// Non-blocking HTTP + JSON-RPC 2.0 server strictly bound to 127.0.0.1.
// Call poll() or pollAsync() from the GUI main loop. With pollAsync(), handlers
// may reply immediately or asynchronously from a background worker thread
// without blocking UI rendering or SDL event pumping.
class IpcServer {
public:
  using RpcHandler = std::function<nlohmann::json(
      std::string_view method, const nlohmann::json &params)>;
  using RpcResponder = std::function<void(std::optional<nlohmann::json> result,
                                          std::string error)>;
  using AsyncRpcHandler =
      std::function<void(std::string_view method, const nlohmann::json &params,
                         RpcResponder respond)>;

  IpcServer();
  ~IpcServer();
  IpcServer(const IpcServer &) = delete;
  IpcServer &operator=(const IpcServer &) = delete;

  // Starts listening on 127.0.0.1:port (port == 0 chooses an ephemeral port).
  bool start(std::uint16_t port, std::string &error);
  void stop();

  bool running() const { return running_; }
  std::uint16_t port() const { return port_; }

  // Processes all currently pending requests synchronously without blocking on
  // socket I/O.
  int poll(const RpcHandler &handler);

  // Processes all currently pending requests, allowing handlers to respond
  // asynchronously from worker threads so the GUI loop never stalls.
  int pollAsync(const AsyncRpcHandler &handler);

private:
  struct Impl;
  std::unique_ptr<Impl> impl_;
  bool running_ = false;
  std::uint16_t port_ = 0;
};

} // namespace dnx::editor
