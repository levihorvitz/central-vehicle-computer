#include <array>
#include <chrono>
#include <cstddef>
#include <cstdint>
#include <string>
#include <string_view>
#include <thread>

#include <arpa/inet.h>
#include <netinet/in.h>
#include <sys/socket.h>
#include <unistd.h>

#include <gtest/gtest.h>

#include "dashboard/event_stream_server.hpp"

using namespace std::chrono_literals;
using cvc::dashboard::CEventStreamServer;
using cvc::dashboard::ERequest;
using cvc::dashboard::parseRequest;

namespace {

constexpr std::string_view kPage = "<!DOCTYPE html><p>test page</p>";

// A test client on the loopback interface.
class CClient final {
public:
    explicit CClient(std::uint16_t port) {
        fd_ = ::socket(AF_INET, SOCK_STREAM, 0);
        sockaddr_in address{};
        address.sin_family = AF_INET;
        address.sin_addr.s_addr = htonl(INADDR_LOOPBACK);
        address.sin_port = htons(port);
        // NOLINTNEXTLINE(cppcoreguidelines-pro-type-reinterpret-cast): connect() takes the generic sockaddr type.
        connected_ = ::connect(fd_, reinterpret_cast<const sockaddr*>(&address), sizeof(address)) == 0;
        const timeval timeout{0, 5000};  // 5 ms per receive, so a test never hangs.
        static_cast<void>(::setsockopt(fd_, SOL_SOCKET, SO_RCVTIMEO, &timeout, sizeof(timeout)));
    }

    CClient(const CClient&) = delete;
    CClient& operator=(const CClient&) = delete;
    CClient(CClient&&) = delete;
    CClient& operator=(CClient&&) = delete;
    ~CClient() { ::close(fd_); }

    [[nodiscard]]
    bool connected() const {
        return connected_;
    }

    void send(std::string_view text) const { static_cast<void>(::send(fd_, text.data(), text.size(), MSG_NOSIGNAL)); }

    // Receives until nothing more arrives, polling the server in between; closed() tells whether the server
    // closed the connection.
    std::string receive(CEventStreamServer& server, int rounds = 10) {
        std::string text;
        for (int i = 0; i < rounds; ++i) {
            server.poll();
            std::array<char, 4096> buffer{};
            const ssize_t received = ::recv(fd_, buffer.data(), buffer.size(), 0);
            if (received == 0) {
                closed_ = true;
                break;
            }
            if (received > 0) {
                text.append(buffer.data(), static_cast<std::size_t>(received));
            } else if (!text.empty()) {
                break;  // Everything sent so far has arrived.
            }
        }
        return text;
    }

    [[nodiscard]]
    bool closed() const {
        return closed_;
    }

private:
    int fd_ = -1;
    bool connected_ = false;
    bool closed_ = false;
};

class CEventStreamServerTest : public ::testing::Test {
protected:
    void SetUp() override { ASSERT_TRUE(server_.start(0U)); }

    // Connects a client and opens the event stream.
    void openStream(CClient& client) {
        ASSERT_TRUE(client.connected());
        client.send("GET /events HTTP/1.1\r\nHost: x\r\nAccept: text/event-stream\r\n\r\n");
        const std::string header = client.receive(server_);
        ASSERT_NE(header.find("Content-Type: text/event-stream"), std::string::npos) << header;
    }

    CEventStreamServer server_{kPage};
};

}  // namespace

// SW_DSP_005
TEST(ParseRequestTest, ReadsThePageAndTheEventStream) {
    EXPECT_EQ(parseRequest("GET / HTTP/1.1\r\nHost: x\r\n\r\n"), ERequest::kPage);
    EXPECT_EQ(parseRequest("GET /?x=1 HTTP/1.1\r\n\r\n"), ERequest::kPage);
    EXPECT_EQ(parseRequest("GET /events HTTP/1.1\r\n\r\n"), ERequest::kEvents);
}

// SW_DSP_005
TEST(ParseRequestTest, IncompleteUntilTheHeadersEnd) {
    EXPECT_EQ(parseRequest(""), ERequest::kIncomplete);
    EXPECT_EQ(parseRequest("GET / HT"), ERequest::kIncomplete);
    EXPECT_EQ(parseRequest("GET / HTTP/1.1\r\nHost: x\r\n"), ERequest::kIncomplete);
}

// SW_DSP_005
TEST(ParseRequestTest, OtherPathsAndMethodsAreNotFound) {
    EXPECT_EQ(parseRequest("GET /favicon.ico HTTP/1.1\r\n\r\n"), ERequest::kNotFound);
    EXPECT_EQ(parseRequest("POST / HTTP/1.1\r\n\r\n"), ERequest::kNotFound);
}

// SW_DSP_005
TEST(ParseRequestTest, NotAnHttpRequestIsBad) {
    EXPECT_EQ(parseRequest("hello\r\n\r\n"), ERequest::kBadRequest);
    EXPECT_EQ(parseRequest("GET /\r\n\r\n"), ERequest::kBadRequest);
}

// SW_DSP_005
TEST_F(CEventStreamServerTest, ServesThePage) {
    CClient client(server_.port());
    ASSERT_TRUE(client.connected());

    client.send("GET / HTTP/1.1\r\nHost: x\r\n\r\n");
    const std::string response = client.receive(server_);

    EXPECT_EQ(response.rfind("HTTP/1.1 200 OK\r\n", 0U), 0U) << response;
    EXPECT_NE(response.find("Content-Type: text/html"), std::string::npos) << response;
    EXPECT_NE(response.find("Content-Length: " + std::to_string(kPage.size()) + "\r\n"), std::string::npos);
    EXPECT_EQ(response.substr(response.size() - kPage.size()), kPage);
    EXPECT_TRUE(client.closed());
}

// SW_DSP_005
TEST_F(CEventStreamServerTest, AnswersAnotherPathWith404) {
    CClient client(server_.port());
    ASSERT_TRUE(client.connected());

    client.send("GET /other HTTP/1.1\r\n\r\n");

    EXPECT_EQ(client.receive(server_).rfind("HTTP/1.1 404", 0U), 0U);
    EXPECT_TRUE(client.closed());
}

// SW_DSP_005
TEST_F(CEventStreamServerTest, SendsEachPublishedEventToTheStream) {
    CClient client(server_.port());
    openStream(client);
    ASSERT_EQ(server_.streamClients(), 1U);

    server_.publish(R"({"a":1})");
    server_.publish(R"({"a":2})");

    EXPECT_EQ(client.receive(server_), "data: {\"a\":1}\n\ndata: {\"a\":2}\n\n");
}

// SW_DSP_006
TEST_F(CEventStreamServerTest, ServesAtMostFourClients) {
    CClient first(server_.port());
    CClient second(server_.port());
    CClient third(server_.port());
    CClient fourth(server_.port());
    openStream(first);
    openStream(second);
    openStream(third);
    openStream(fourth);

    CClient fifth(server_.port());
    ASSERT_TRUE(fifth.connected());  // The kernel accepts it; the server then closes it.
    static_cast<void>(fifth.receive(server_));

    EXPECT_TRUE(fifth.closed());
    EXPECT_EQ(server_.streamClients(), CEventStreamServer::kMaxClients);
}

// SW_DSP_006
TEST_F(CEventStreamServerTest, DropsAClientThatStopsReading) {
    CClient client(server_.port());
    openStream(client);
    const std::string event(CEventStreamServer::kRequestCapacity * 8U, 'x');

    // The client never reads, so the socket buffers fill; publish must not wait.
    const auto start = std::chrono::steady_clock::now();
    for (int i = 0; i < 2000 && server_.streamClients() > 0U; ++i) {
        server_.publish(event);
    }
    const auto elapsed = std::chrono::steady_clock::now() - start;

    EXPECT_EQ(server_.streamClients(), 0U);
    EXPECT_LT(elapsed, 2s);
}

// SW_DSP_006
TEST_F(CEventStreamServerTest, ADisconnectedClientIsDropped) {
    {
        CClient client(server_.port());
        openStream(client);
    }
    for (int i = 0; i < 10 && server_.streamClients() > 0U; ++i) {
        server_.publish("{}");
        std::this_thread::sleep_for(1ms);
    }

    EXPECT_EQ(server_.streamClients(), 0U);
}
