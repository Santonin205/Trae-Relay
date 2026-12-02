#include "common/HttpServer.h"

#include <winsock2.h>
#include <ws2tcpip.h>

#include <atomic>
#include <chrono>
#include <iostream>
#include <string>
#include <thread>

#pragma comment(lib, "ws2_32.lib")

namespace {

int failures = 0;

void check(bool condition, const char* name) {
    if (condition) return;
    std::cerr << "FAIL: " << name << '\n';
    ++failures;
}

bool sendAll(SOCKET socket, const std::string& data) {
    size_t offset = 0;
    while (offset < data.size()) {
        const int sent = ::send(socket, data.data() + offset,
                                static_cast<int>(data.size() - offset), 0);
        if (sent == SOCKET_ERROR) return false;
        offset += static_cast<size_t>(sent);
    }
    return true;
}

std::string exchange(int port, const std::string& request) {
    SOCKET socket = ::socket(AF_INET, SOCK_STREAM, IPPROTO_TCP);
    if (socket == INVALID_SOCKET) return {};
    sockaddr_in address{};
    address.sin_family = AF_INET;
    address.sin_port = htons(static_cast<u_short>(port));
    inet_pton(AF_INET, "127.0.0.1", &address.sin_addr);
    if (::connect(socket, reinterpret_cast<sockaddr*>(&address), sizeof(address)) != 0 ||
        !sendAll(socket, request)) {
        closesocket(socket);
        return {};
    }

    std::string response;
    char buffer[4096];
    for (;;) {
        fd_set readSet;
        FD_ZERO(&readSet);
        FD_SET(socket, &readSet);
        timeval timeout{ 2, 0 };
        if (::select(0, &readSet, nullptr, nullptr, &timeout) <= 0) break;
        const int received = ::recv(socket, buffer, sizeof(buffer), 0);
        if (received <= 0) break;
        response.append(buffer, static_cast<size_t>(received));
    }
    closesocket(socket);
    return response;
}

bool contentLengthMatches(const std::string& response) {
    const size_t headerEnd = response.find("\r\n\r\n");
    const size_t lengthStart = response.find("\r\nContent-Length: ");
    if (headerEnd == std::string::npos || lengthStart == std::string::npos) return false;
    const size_t valueStart = lengthStart + std::string("\r\nContent-Length: ").size();
    const size_t valueEnd = response.find("\r\n", valueStart);
    if (valueEnd == std::string::npos) return false;
    try {
        const size_t declared = static_cast<size_t>(std::stoull(response.substr(valueStart, valueEnd - valueStart)));
        return declared == response.size() - headerEnd - 4;
    } catch (...) {
        return false;
    }
}

} // namespace

int main() {
    WSADATA data{};
    check(WSAStartup(MAKEWORD(2, 2), &data) == 0, "WSAStartup");

    HttpServer server;
    std::atomic<bool> handlerCalled{ false };
    std::atomic<bool> blockingEntered{ false };
    std::atomic<bool> releaseBlocking{ false };
    server.authorizer = [](const HttpRequest& request) {
        return request.path == "/health" || request.header("x-test-auth") != nullptr;
    };
    server.handler = [&](const HttpRequest& request, HttpResponseWriter& response) {
        handlerCalled = true;
        if (request.path == "/block") {
            blockingEntered = true;
            while (!releaseBlocking.load()) std::this_thread::yield();
        }
        response.respond(200, "text/plain", request.body, { { "Connection", "close" } });
    };
    std::string error;
    check(server.start("127.0.0.1", 0, error), "start loopback server");

    const int port = server.port();
    const std::string unauthorized = exchange(port,
        "POST /v1/chat/completions HTTP/1.1\r\n"
        "Host: 127.0.0.1\r\n"
        "Content-Length: 1000000\r\n\r\n");
    check(unauthorized.rfind("HTTP/1.1 401", 0) == 0, "reject before reading body");
    check(contentLengthMatches(unauthorized), "unauthorized response length matches body");
    check(!handlerCalled.load(), "unauthorized request does not enter handler");

    const std::string oversizedHealth = exchange(port,
        "GET /health HTTP/1.1\r\n"
        "Host: 127.0.0.1\r\n"
        "Content-Length: 9000\r\n\r\n");
    check(oversizedHealth.rfind("HTTP/1.1 413", 0) == 0, "limit GET request body");
    check(contentLengthMatches(oversizedHealth), "oversized response length matches body");

    const std::string accepted = exchange(port,
        "POST /v1/chat/completions HTTP/1.1\r\n"
        "Host: 127.0.0.1\r\n"
        "X-Test-Auth: 1\r\n"
        "Content-Length: 4\r\n"
        "Connection: close\r\n\r\n"
        "test");
    check(accepted.rfind("HTTP/1.1 200", 0) == 0, "accept authorized request");
    check(accepted.ends_with("test"), "read authorized request body");
    check(contentLengthMatches(accepted), "successful response length matches body");

    HttpServer noResponseServer;
    noResponseServer.handler = [](const HttpRequest&, HttpResponseWriter&) {};
    check(noResponseServer.start("127.0.0.1", 0, error), "start no-response server");
    const std::string noResponse = exchange(noResponseServer.port(),
        "GET /health HTTP/1.1\r\n"
        "Host: 127.0.0.1\r\n"
        "Connection: close\r\n\r\n");
    check(noResponse.rfind("HTTP/1.1 500", 0) == 0, "report handler without response");
    check(contentLengthMatches(noResponse), "no-response error length matches body");
    noResponseServer.stop();

    std::atomic<bool> stopFinished{ false };
    std::thread blockedClient([&] {
        exchange(port,
            "POST /block HTTP/1.1\r\n"
            "Host: 127.0.0.1\r\n"
            "X-Test-Auth: 1\r\n"
            "Content-Length: 0\r\n"
            "Connection: close\r\n\r\n");
    });
    for (int i = 0; i < 200 && !blockingEntered.load(); ++i)
        std::this_thread::sleep_for(std::chrono::milliseconds(5));
    check(blockingEntered.load(), "blocking handler entered");
    std::thread stopper([&] {
        server.stop();
        stopFinished = true;
    });
    std::this_thread::sleep_for(std::chrono::milliseconds(100));
    check(!stopFinished.load(), "stop waits for in-flight worker");
    releaseBlocking = true;
    stopper.join();
    blockedClient.join();
    check(stopFinished.load(), "in-flight worker joins after release");

    WSACleanup();
    if (failures == 0) std::cout << "HttpServerTests: all checks passed\n";
    return failures == 0 ? 0 : 1;
}
