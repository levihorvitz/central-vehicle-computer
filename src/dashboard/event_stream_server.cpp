#include "dashboard/event_stream_server.hpp"

#include <arpa/inet.h>
#include <netinet/in.h>
#include <sys/socket.h>
#include <unistd.h>
#include <cerrno>
#include <cstdio>

namespace cvc::dashboard {

namespace {

constexpr std::string_view kEventsHeader =
    "HTTP/1.1 200 OK\r\n"
    "Content-Type: text/event-stream\r\n"
    "Cache-Control: no-store\r\n"
    "Connection: keep-alive\r\n"
    "\r\n"
    "retry: 1000\n\n";  // The browser reconnects 1 s after the stream is lost.

constexpr std::string_view kNotFound = "HTTP/1.1 404 Not Found\r\nContent-Length: 0\r\nConnection: close\r\n\r\n";

constexpr std::string_view kBadRequest = "HTTP/1.1 400 Bad Request\r\nContent-Length: 0\r\nConnection: close\r\n\r\n";

constexpr int kListenBacklog = 8;

}  // namespace

ERequest parseRequest(std::string_view received) noexcept {
    const std::size_t lineEnd = received.find("\r\n");
    if (lineEnd == std::string_view::npos) {
        return ERequest::kIncomplete;
    }
    // Request line: METHOD SP target SP version.
    const std::string_view line = received.substr(0U, lineEnd);
    const std::size_t methodEnd = line.find(' ');
    const std::size_t targetEnd = methodEnd == std::string_view::npos ? methodEnd : line.find(' ', methodEnd + 1U);
    if (targetEnd == std::string_view::npos || line.substr(targetEnd + 1U).substr(0U, 5U) != "HTTP/") {
        return ERequest::kBadRequest;
    }
    if (received.find("\r\n\r\n") == std::string_view::npos) {
        return ERequest::kIncomplete;
    }
    if (line.substr(0U, methodEnd) != "GET") {
        return ERequest::kNotFound;
    }
    std::string_view target = line.substr(methodEnd + 1U, targetEnd - methodEnd - 1U);
    target = target.substr(0U, target.find('?'));
    if (target == "/") {
        return ERequest::kPage;
    }
    if (target == "/events") {
        return ERequest::kEvents;
    }
    return ERequest::kNotFound;
}

CEventStreamServer::CEventStreamServer(std::string_view page) noexcept : page_(page) {
    const int written = std::snprintf(pageHeader_.data(), pageHeader_.size(),
                                      "HTTP/1.1 200 OK\r\nContent-Type: text/html; charset=utf-8\r\n"
                                      "Content-Length: %zu\r\nCache-Control: no-store\r\nConnection: close\r\n\r\n",
                                      page_.size());
    pageHeaderLength_ = written > 0 ? static_cast<std::size_t>(written) : 0U;
}

CEventStreamServer::~CEventStreamServer() {
    stop();
}

bool CEventStreamServer::start(std::uint16_t port) noexcept {
    stop();
    const int fd = ::socket(AF_INET, SOCK_STREAM | SOCK_NONBLOCK | SOCK_CLOEXEC, 0);
    if (fd < 0) {
        return false;
    }
    const int reuse = 1;
    static_cast<void>(::setsockopt(fd, SOL_SOCKET, SO_REUSEADDR, &reuse, sizeof(reuse)));

    sockaddr_in address{};
    address.sin_family = AF_INET;
    address.sin_addr.s_addr = htonl(INADDR_ANY);
    address.sin_port = htons(port);
    // NOLINTNEXTLINE(cppcoreguidelines-pro-type-reinterpret-cast): bind() takes the generic sockaddr type.
    if (::bind(fd, reinterpret_cast<const sockaddr*>(&address), sizeof(address)) != 0 ||
        ::listen(fd, kListenBacklog) != 0) {
        ::close(fd);
        return false;
    }
    socklen_t length = sizeof(address);
    // NOLINTNEXTLINE(cppcoreguidelines-pro-type-reinterpret-cast): getsockname() takes the generic sockaddr type.
    if (::getsockname(fd, reinterpret_cast<sockaddr*>(&address), &length) != 0) {
        ::close(fd);
        return false;
    }
    listenFd_ = fd;
    port_ = ntohs(address.sin_port);
    return true;
}

void CEventStreamServer::stop() noexcept {
    for (SClient& client : clients_) {
        disconnect(client);
    }
    if (listenFd_ >= 0) {
        ::close(listenFd_);
        listenFd_ = -1;
    }
    port_ = 0U;
}

std::uint16_t CEventStreamServer::port() const noexcept {
    return port_;
}

void CEventStreamServer::poll() noexcept {
    if (listenFd_ < 0) {
        return;
    }
    accept();
    for (SClient& client : clients_) {
        if (client.fd >= 0 && !client.streaming && client.header.empty() && client.body.empty()) {
            read(client);
        }
        if (client.fd >= 0) {
            flush(client);
        }
    }
}

void CEventStreamServer::publish(std::string_view data) noexcept {
    for (SClient& client : clients_) {
        if (client.fd < 0 || !client.streaming || !client.header.empty()) {
            continue;
        }
        // Part of an event would break the stream, so a client that takes only part is disconnected.
        std::array<std::string_view, 3U> parts{std::string_view("data: "), data, std::string_view("\n\n")};
        for (std::string_view& part : parts) {
            if (!sendAll(client.fd, part) || !part.empty()) {
                disconnect(client);
                break;
            }
        }
    }
}

std::size_t CEventStreamServer::streamClients() const noexcept {
    std::size_t count = 0U;
    for (const SClient& client : clients_) {
        if (client.fd >= 0 && client.streaming) {
            ++count;
        }
    }
    return count;
}

// Takes every waiting connection; one beyond kMaxClients is closed at once.
void CEventStreamServer::accept() noexcept {
    for (;;) {
        const int fd = ::accept4(listenFd_, nullptr, nullptr, SOCK_NONBLOCK | SOCK_CLOEXEC);
        if (fd < 0) {
            return;
        }
        SClient* freeClient = nullptr;
        for (SClient& client : clients_) {
            if (client.fd < 0) {
                freeClient = &client;
                break;
            }
        }
        if (freeClient == nullptr) {
            ::close(fd);
            continue;
        }
        *freeClient = SClient{};
        freeClient->fd = fd;
    }
}

void CEventStreamServer::read(SClient& client) noexcept {
    const std::size_t space = client.request.size() - client.requestLength;
    const ssize_t received = ::recv(client.fd, &client.request[client.requestLength], space, 0);
    if (received == 0 || (received < 0 && errno != EAGAIN && errno != EWOULDBLOCK)) {
        disconnect(client);
        return;
    }
    if (received > 0) {
        client.requestLength += static_cast<std::size_t>(received);
    }
    const ERequest request = parseRequest(std::string_view(client.request.data(), client.requestLength));
    if (request == ERequest::kIncomplete) {
        if (client.requestLength == client.request.size()) {
            respond(client, ERequest::kBadRequest);  // Headers longer than the buffer.
        }
        return;
    }
    respond(client, request);
}

void CEventStreamServer::respond(SClient& client, ERequest request) noexcept {
    switch (request) {
        case ERequest::kPage:
            client.header = std::string_view(pageHeader_.data(), pageHeaderLength_);
            client.body = page_;
            client.closeWhenSent = true;
            break;
        case ERequest::kEvents:
            client.header = kEventsHeader;
            client.streaming = true;
            break;
        case ERequest::kNotFound:
            client.header = kNotFound;
            client.closeWhenSent = true;
            break;
        case ERequest::kIncomplete:
        case ERequest::kBadRequest:
            client.header = kBadRequest;
            client.closeWhenSent = true;
            break;
    }
}

void CEventStreamServer::flush(SClient& client) noexcept {
    if (!sendAll(client.fd, client.header) || (client.header.empty() && !sendAll(client.fd, client.body))) {
        disconnect(client);
        return;
    }
    if (client.closeWhenSent && client.header.empty() && client.body.empty()) {
        disconnect(client);
    }
}

// Sends as much of data as the socket takes now and removes it from data; false if the connection failed.
bool CEventStreamServer::sendAll(int fd, std::string_view& data) noexcept {
    while (!data.empty()) {
        const ssize_t sent = ::send(fd, data.data(), data.size(), MSG_NOSIGNAL | MSG_DONTWAIT);
        if (sent < 0) {
            return errno == EAGAIN || errno == EWOULDBLOCK;
        }
        data.remove_prefix(static_cast<std::size_t>(sent));
    }
    return true;
}

void CEventStreamServer::disconnect(SClient& client) noexcept {
    if (client.fd >= 0) {
        ::close(client.fd);
    }
    client = SClient{};
}

}  // namespace cvc::dashboard
