#include <atomic>
#include <chrono>
#include <format>
#include <string>
#include <thread>

#ifdef _WIN32
#ifndef WIN32_LEAN_AND_MEAN
#define WIN32_LEAN_AND_MEAN
#endif
#include <winsock2.h>
#include <ws2tcpip.h>
#undef near
#else
#include <arpa/inet.h>
#include <netinet/in.h>
#include <sys/socket.h>
#include <unistd.h>
#endif

#include <dnx/editor/document.h>
#include <dnx/editor/protocol.h>
#include <dnx/tests/test.h>
#include "ipc.h"

namespace {

std::string sendLoopbackHttp(std::uint16_t port, const std::string &request) {
#ifdef _WIN32
  SOCKET s = socket(AF_INET, SOCK_STREAM, IPPROTO_TCP);
  if (s == INVALID_SOCKET) {
    return {};
  }
#else
  int s = socket(AF_INET, SOCK_STREAM, IPPROTO_TCP);
  if (s < 0) {
    return {};
  }
#endif
  sockaddr_in addr{};
  addr.sin_family = AF_INET;
  addr.sin_addr.s_addr = htonl(INADDR_LOOPBACK);
  addr.sin_port = htons(port);
  if (connect(s, reinterpret_cast<const sockaddr *>(&addr), sizeof(addr)) !=
      0) {
#ifdef _WIN32
    closesocket(s);
#else
    close(s);
#endif
    return {};
  }
  send(s, request.data(), static_cast<int>(request.size()), 0);
  std::string response;
  char buf[1024];
  for (;;) {
    const auto n = recv(s, buf, sizeof(buf), 0);
    if (n <= 0) {
      break;
    }
    response.append(buf, static_cast<std::size_t>(n));
  }
#ifdef _WIN32
  closesocket(s);
#else
  close(s);
#endif
  return response;
}

} // namespace

int testMain() {
  using namespace dnx::editor;

  IpcServer server;
  std::string error;
  expect(server.start(0, error) && server.running() && server.port() > 0,
         "IPC server binds to an ephemeral 127.0.0.1 port");

  ChartDocument doc;
  std::atomic<bool> stopPoller{false};
  std::thread poller([&] {
    while (!stopPoller.load()) {
      server.poll([&](std::string_view method, const nlohmann::json &params) {
        if (method == "editor.apply_ops") {
          return toJson(doc.apply(parseEditOps(params), "IPC test"));
        }
        if (method == "editor.undo") {
          return nlohmann::json{{"ok", doc.undo()},
                                {"combo", doc.comboCount()}};
        }
        throw std::invalid_argument("unknown method");
      });
      std::this_thread::sleep_for(std::chrono::milliseconds(5));
    }
  });

  // Health endpoint.
  const auto health = sendLoopbackHttp(
      server.port(), "GET /health HTTP/1.1\r\nHost: localhost\r\n\r\n");
  expect(health.contains("200 OK") && health.contains("\"rdnx-editor\""),
         "GET /health reports live rdnx-editor status");

  // JSON-RPC apply_ops + undo round-trip.
  const std::string body =
      R"({"jsonrpc":"2.0","id":7,"method":"editor.apply_ops","params":{"ops":[{"op":"add_hold","lane":"center","time":1.0,"endTime":1.5,"position":1.0,"width":1.0}]}})";
  const auto rpcReq =
      std::format("POST /rpc HTTP/1.1\r\nHost: localhost\r\nContent-Type: "
                  "application/json\r\nContent-Length: {}\r\n\r\n{}",
                  body.size(), body);
  const auto rpcResp = sendLoopbackHttp(server.port(), rpcReq);
  const auto sep = rpcResp.find("\r\n\r\n");
  expect(sep != std::string::npos, "RPC returns valid HTTP response");
  const auto json = nlohmann::json::parse(rpcResp.substr(sep + 4));
  expect(json.at("id") == 7 && json.at("result").at("ok").get<bool>() &&
             json.at("result").at("created").size() == 2,
         "RPC apply_ops adds Hold+Sub pair on live document");

  const std::string undoBody =
      R"({"jsonrpc":"2.0","id":8,"method":"editor.undo","params":{}})";
  const auto undoReq =
      std::format("POST /rpc HTTP/1.1\r\nHost: localhost\r\nContent-Type: "
                  "application/json\r\nContent-Length: {}\r\n\r\n{}",
                  undoBody.size(), undoBody);
  const auto undoResp = sendLoopbackHttp(server.port(), undoReq);
  const auto undoJson =
      nlohmann::json::parse(undoResp.substr(undoResp.find("\r\n\r\n") + 4));
  expect(undoJson.at("result").at("ok").get<bool>() &&
             undoJson.at("result").at("combo") == 0,
         "RPC undo reverts Agent edit cleanly");

  stopPoller.store(true);
  poller.join();
  server.stop();

  expect(encodeBase64({reinterpret_cast<const std::uint8_t *>("hi!"), 3}) ==
             "aGkh",
         "base64 encoder matches RFC 4648");
  return 0;
}
