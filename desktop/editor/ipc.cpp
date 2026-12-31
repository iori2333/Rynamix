#include <algorithm>
#include <atomic>
#include <cctype>
#include <cstring>
#include <format>
#include <stdexcept>
#include <string>
#include <vector>

#ifdef _WIN32
#ifndef WIN32_LEAN_AND_MEAN
#define WIN32_LEAN_AND_MEAN
#endif
#ifndef NOMINMAX
#define NOMINMAX
#endif
#include <winsock2.h>
#include <ws2tcpip.h>
#else
#include <cerrno>

#include <arpa/inet.h>
#include <fcntl.h>
#include <netinet/in.h>
#include <sys/socket.h>
#include <unistd.h>
#endif

#include "ipc.h"

namespace dnx::editor {
namespace {

#ifdef _WIN32
using SocketHandle = SOCKET;
constexpr SocketHandle invalidSocket = INVALID_SOCKET;
void closeSocket(SocketHandle s) {
  if (s != invalidSocket) {
    closesocket(s);
  }
}
bool setNonBlocking(SocketHandle s) {
  u_long mode = 1;
  return ioctlsocket(s, FIONBIO, &mode) == 0;
}
bool wouldBlock() {
  const int e = WSAGetLastError();
  return e == WSAEWOULDBLOCK;
}
std::string lastSocketError() {
  return std::format("WSA error {}", WSAGetLastError());
}
#else
using SocketHandle = int;
constexpr SocketHandle invalidSocket = -1;
void closeSocket(SocketHandle s) {
  if (s != invalidSocket) {
    close(s);
  }
}
bool setNonBlocking(SocketHandle s) {
  const int flags = fcntl(s, F_GETFL, 0);
  return flags >= 0 && fcntl(s, F_SETFL, flags | O_NONBLOCK) == 0;
}
bool wouldBlock() { return errno == EAGAIN || errno == EWOULDBLOCK; }
std::string lastSocketError() { return std::strerror(errno); }
#endif

struct HttpRequest {
  std::string method;
  std::string path;
  std::string body;
};

bool tryParseHttp(const std::string &raw, HttpRequest &out) {
  const auto headerEnd = raw.find("\r\n\r\n");
  if (headerEnd == std::string::npos) {
    return false;
  }
  const auto firstLineEnd = raw.find("\r\n");
  const auto line = raw.substr(0, firstLineEnd);
  const auto sp1 = line.find(' ');
  const auto sp2 = sp1 == std::string::npos ? sp1 : line.find(' ', sp1 + 1);
  if (sp1 == std::string::npos || sp2 == std::string::npos) {
    return false;
  }
  out.method = line.substr(0, sp1);
  out.path = line.substr(sp1 + 1, sp2 - sp1 - 1);

  std::size_t contentLength = 0;
  std::size_t pos = firstLineEnd + 2;
  while (pos < headerEnd) {
    const auto next = raw.find("\r\n", pos);
    const auto hline = raw.substr(pos, next - pos);
    const auto colon = hline.find(':');
    if (colon != std::string::npos) {
      std::string key = hline.substr(0, colon);
      std::ranges::transform(key, key.begin(), [](unsigned char c) {
        return static_cast<char>(std::tolower(c));
      });
      if (key == "content-length") {
        std::string val = hline.substr(colon + 1);
        const auto firstDigit = val.find_first_not_of(" \t");
        if (firstDigit != std::string::npos) {
          contentLength = std::stoull(val.substr(firstDigit));
        }
      }
    }
    pos = next + 2;
  }

  const std::size_t bodyStart = headerEnd + 4;
  if (raw.size() < bodyStart + contentLength) {
    return false;
  }
  out.body = raw.substr(bodyStart, contentLength);
  return true;
}

void sendHttpResponse(SocketHandle client, int status,
                      std::string_view statusText, std::string_view jsonBody) {
  const auto response =
      std::format("HTTP/1.1 {} {}\r\n"
                  "Content-Type: application/json; charset=utf-8\r\n"
                  "Content-Length: {}\r\n"
                  "Connection: close\r\n"
                  "\r\n{}",
                  status, statusText, jsonBody.size(), jsonBody);

  // Switch client back to blocking briefly for reliable full send on loopback.
#ifdef _WIN32
  u_long blocking = 0;
  ioctlsocket(client, FIONBIO, &blocking);
#else
  const int flags = fcntl(client, F_GETFL, 0);
  if (flags >= 0) {
    fcntl(client, F_SETFL, flags & ~O_NONBLOCK);
  }
#endif

  std::size_t sent = 0;
  while (sent < response.size()) {
    const auto n = send(client, response.data() + sent,
                        static_cast<int>(response.size() - sent), 0);
    if (n <= 0) {
      break;
    }
    sent += static_cast<std::size_t>(n);
  }
}

} // namespace

std::string encodeBase64(std::span<const std::uint8_t> bytes) {
  static constexpr char alphabet[] =
      "ABCDEFGHIJKLMNOPQRSTUVWXYZabcdefghijklmnopqrstuvwxyz0123456789+/";
  std::string out;
  out.reserve(((bytes.size() + 2u) / 3u) * 4u);
  std::size_t i = 0;
  while (i + 3u <= bytes.size()) {
    const std::uint32_t n = (static_cast<std::uint32_t>(bytes[i]) << 16) |
                            (static_cast<std::uint32_t>(bytes[i + 1]) << 8) |
                            static_cast<std::uint32_t>(bytes[i + 2]);
    out.push_back(alphabet[(n >> 18) & 0x3Fu]);
    out.push_back(alphabet[(n >> 12) & 0x3Fu]);
    out.push_back(alphabet[(n >> 6) & 0x3Fu]);
    out.push_back(alphabet[n & 0x3Fu]);
    i += 3u;
  }
  const std::size_t rem = bytes.size() - i;
  if (rem == 1u) {
    const std::uint32_t n = static_cast<std::uint32_t>(bytes[i]) << 16;
    out.push_back(alphabet[(n >> 18) & 0x3Fu]);
    out.push_back(alphabet[(n >> 12) & 0x3Fu]);
    out.push_back('=');
    out.push_back('=');
  } else if (rem == 2u) {
    const std::uint32_t n = (static_cast<std::uint32_t>(bytes[i]) << 16) |
                            (static_cast<std::uint32_t>(bytes[i + 1]) << 8);
    out.push_back(alphabet[(n >> 18) & 0x3Fu]);
    out.push_back(alphabet[(n >> 12) & 0x3Fu]);
    out.push_back(alphabet[(n >> 6) & 0x3Fu]);
    out.push_back('=');
  }
  return out;
}

struct IpcServer::Impl {
  SocketHandle listenSock = invalidSocket;
  struct PendingClient {
    SocketHandle sock = invalidSocket;
    std::string buffer;
  };
  std::vector<PendingClient> clients;
#ifdef _WIN32
  bool wsaStarted = false;
#endif
};

IpcServer::IpcServer() : impl_(std::make_unique<Impl>()) {}

IpcServer::~IpcServer() { stop(); }

bool IpcServer::start(std::uint16_t port, std::string &error) {
  stop();
#ifdef _WIN32
  WSADATA wsa{};
  if (WSAStartup(MAKEWORD(2, 2), &wsa) != 0) {
    error = "WSAStartup failed";
    return false;
  }
  impl_->wsaStarted = true;
#endif

  SocketHandle s = socket(AF_INET, SOCK_STREAM, IPPROTO_TCP);
  if (s == invalidSocket) {
    error = "socket() failed: " + lastSocketError();
    stop();
    return false;
  }

  int reuse = 1;
  setsockopt(s, SOL_SOCKET, SO_REUSEADDR,
             reinterpret_cast<const char *>(&reuse), sizeof(reuse));

  sockaddr_in addr{};
  addr.sin_family = AF_INET;
  addr.sin_addr.s_addr = htonl(INADDR_LOOPBACK);
  addr.sin_port = htons(port);
  if (bind(s, reinterpret_cast<const sockaddr *>(&addr), sizeof(addr)) != 0) {
    error =
        std::format("bind 127.0.0.1:{} failed: {}", port, lastSocketError());
    closeSocket(s);
    stop();
    return false;
  }

  if (listen(s, 16) != 0 || !setNonBlocking(s)) {
    error = "listen/non-blocking failed: " + lastSocketError();
    closeSocket(s);
    stop();
    return false;
  }

  sockaddr_in actual{};
  socklen_t len = sizeof(actual);
  if (getsockname(s, reinterpret_cast<sockaddr *>(&actual), &len) == 0) {
    port_ = ntohs(actual.sin_port);
  } else {
    port_ = port;
  }

  impl_->listenSock = s;
  running_ = true;
  return true;
}

void IpcServer::stop() {
  if (!impl_) {
    return;
  }
  for (auto &c : impl_->clients) {
    closeSocket(c.sock);
  }
  impl_->clients.clear();
  closeSocket(impl_->listenSock);
  impl_->listenSock = invalidSocket;
#ifdef _WIN32
  if (impl_->wsaStarted) {
    WSACleanup();
    impl_->wsaStarted = false;
  }
#endif
  running_ = false;
  port_ = 0;
}

int IpcServer::poll(const RpcHandler &handler) {
  return pollAsync([&](std::string_view method, const nlohmann::json &params,
                       RpcResponder respond) {
    try {
      respond(handler(method, params), {});
    } catch (const std::exception &error) {
      respond(std::nullopt, error.what());
    }
  });
}

int IpcServer::pollAsync(const AsyncRpcHandler &handler) {
  if (!running_ || impl_->listenSock == invalidSocket) {
    return 0;
  }

  // Accept all queued loopback clients without blocking.
  for (;;) {
    sockaddr_in peer{};
    socklen_t peerLen = sizeof(peer);
    SocketHandle client = accept(impl_->listenSock,
                                 reinterpret_cast<sockaddr *>(&peer), &peerLen);
    if (client == invalidSocket) {
      break;
    }
    if (!setNonBlocking(client)) {
      closeSocket(client);
      continue;
    }
    impl_->clients.push_back({client, {}});
  }

  int handled = 0;
  constexpr std::size_t maxRequestBytes = 4 * 1024 * 1024;

  for (std::size_t i = 0; i < impl_->clients.size();) {
    auto &c = impl_->clients[i];
    bool closeNow = false;
    bool detached = false;
    char chunk[4096];
    for (;;) {
      const auto n = recv(c.sock, chunk, sizeof(chunk), 0);
      if (n > 0) {
        c.buffer.append(chunk, static_cast<std::size_t>(n));
        if (c.buffer.size() > maxRequestBytes) {
          sendHttpResponse(c.sock, 413, "Payload Too Large",
                           R"({"error":"payload too large"})");
          closeNow = true;
          break;
        }
      } else if (n == 0) {
        closeNow = true;
        break;
      } else {
        if (!wouldBlock()) {
          closeNow = true;
        }
        break;
      }
    }

    HttpRequest req;
    if (!closeNow && tryParseHttp(c.buffer, req)) {
      ++handled;
      if (req.method == "GET" && req.path == "/health") {
        const nlohmann::json body{
            {"ok", true}, {"service", "rdnx-editor"}, {"port", port_}};
        sendHttpResponse(c.sock, 200, "OK", body.dump());
        closeNow = true;
      } else if (req.method == "POST" && req.path == "/rpc") {
        nlohmann::json id = nullptr;
        try {
          const auto rpc = nlohmann::json::parse(req.body);
          if (rpc.contains("id")) {
            id = rpc.at("id");
          }
          const auto method = rpc.at("method").get<std::string>();
          const auto params = rpc.contains("params") ? rpc.at("params")
                                                     : nlohmann::json::object();

          // Transfer socket ownership to a one-shot thread-safe responder so
          // the handler can finish on a worker thread without blocking poll.
          struct DeferredSocket {
            SocketHandle sock = invalidSocket;
            std::atomic<bool> done{false};
            ~DeferredSocket() {
              if (!done.exchange(true) && sock != invalidSocket) {
                closeSocket(sock);
                sock = invalidSocket;
              }
            }
          };
          auto holder = std::make_shared<DeferredSocket>();
          holder->sock = c.sock;
          c.sock = invalidSocket;
          detached = true;

          RpcResponder respond = [holder,
                                  id](std::optional<nlohmann::json> result,
                                      std::string error) {
            if (holder->done.exchange(true)) {
              return;
            }
            nlohmann::json resp;
            if (result) {
              resp = {{"jsonrpc", "2.0"}, {"id", id}, {"result", *result}};
            } else {
              resp = {{"jsonrpc", "2.0"},
                      {"id", id},
                      {"error", {{"code", -32000}, {"message", error}}}};
            }
            sendHttpResponse(holder->sock, 200, "OK", resp.dump());
            closeSocket(holder->sock);
            holder->sock = invalidSocket;
          };

          try {
            handler(method, params, respond);
          } catch (const std::exception &error) {
            respond(std::nullopt, error.what());
          }
        } catch (const std::exception &error) {
          const nlohmann::json resp{
              {"jsonrpc", "2.0"},
              {"id", id},
              {"error", {{"code", -32000}, {"message", error.what()}}}};
          sendHttpResponse(c.sock, 200, "OK", resp.dump());
          closeNow = true;
        }
      } else {
        sendHttpResponse(c.sock, 404, "Not Found", R"({"error":"not found"})");
        closeNow = true;
      }
    }

    if (closeNow || detached) {
      if (closeNow) {
        closeSocket(c.sock);
      }
      impl_->clients.erase(impl_->clients.begin() +
                           static_cast<std::ptrdiff_t>(i));
    } else {
      ++i;
    }
  }

  return handled;
}

} // namespace dnx::editor
