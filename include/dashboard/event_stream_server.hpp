#pragma once

#include <array>
#include <cstddef>
#include <cstdint>
#include <string_view>

namespace cvc::dashboard {

// What an HTTP request asks the event stream server for.
enum class ERequest : std::uint8_t {
    kIncomplete,  // The request headers have not all arrived yet.
    kPage,        // GET / : the web page.
    kEvents,      // GET /events : the Server-Sent Events stream.
    kNotFound,    // Another path, or a method other than GET.
    kBadRequest,  // Not an HTTP request line.
};

// Reads the request line of what a client has sent so far.
// [SW_DSP_005]
[[nodiscard]]
ERequest parseRequest(std::string_view received) noexcept;

// A minimal HTTP server for the web dashboard: it serves one page at "/" and a Server-Sent Events stream
// at "/events" (ADR 0015). It never blocks and never allocates after start(): a fixed number of clients
// with fixed buffers, served by the one thread that calls poll() and publish().
class CEventStreamServer final {
public:
    static constexpr std::size_t kMaxClients = 4U;  // [SW_DSP_006]
    static constexpr std::size_t kRequestCapacity = 1024U;

    // page: the HTML page, valid for the lifetime of the server.
    explicit CEventStreamServer(std::string_view page) noexcept;

    CEventStreamServer(const CEventStreamServer&) = delete;
    CEventStreamServer& operator=(const CEventStreamServer&) = delete;
    CEventStreamServer(CEventStreamServer&&) = delete;
    CEventStreamServer& operator=(CEventStreamServer&&) = delete;
    ~CEventStreamServer();

    // Listens on every interface, so a phone on the same network can connect (SYS_DISP_005); port 0
    // picks a free port. Returns false if the port cannot be opened.
    [[nodiscard]]
    bool start(std::uint16_t port) noexcept;

    void stop() noexcept;

    // The port listened on, or 0 when not started.
    [[nodiscard]]
    std::uint16_t port() const noexcept;

    // Accepts new clients, reads their requests and sends what is waiting to be sent.
    // [SW_DSP_005] [SW_DSP_006]
    void poll() noexcept;

    // Sends data as one event to every client of the stream. A client that cannot take the whole event
    // at once is disconnected rather than waited for; its browser reconnects by itself.
    // [SW_DSP_004] [SW_DSP_006]
    void publish(std::string_view data) noexcept;

    // The number of clients receiving the stream.
    [[nodiscard]]
    std::size_t streamClients() const noexcept;

private:
    struct SClient {
        int fd = -1;
        std::array<char, kRequestCapacity> request{};
        std::size_t requestLength = 0U;
        std::string_view header{};  // What is left to send of the response header.
        std::string_view body{};    // What is left to send of the response body.
        bool streaming = false;     // Answered GET /events: receives every published event.
        bool closeWhenSent = false;
    };

    void accept() noexcept;
    void read(SClient& client) noexcept;
    void respond(SClient& client, ERequest request) noexcept;
    static void flush(SClient& client) noexcept;
    [[nodiscard]]
    static bool sendAll(int fd, std::string_view& data) noexcept;
    static void disconnect(SClient& client) noexcept;

    std::string_view page_;
    std::array<char, 160> pageHeader_{};
    std::size_t pageHeaderLength_ = 0U;
    int listenFd_ = -1;
    std::uint16_t port_ = 0U;
    std::array<SClient, kMaxClients> clients_{};
};

}  // namespace cvc::dashboard
