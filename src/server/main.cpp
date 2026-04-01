#include "server/Server.hpp"

#include <csignal>
#include <cstdlib>
#include <ctime>
#include <iostream>
#include <stdexcept>
#include <string>
#include <thread>
#include <chrono>

namespace
{

/// Global pointer used by the SIGTERM/SIGINT handler to reach the server.
/// Set before entering the run loop; never written after that.
eop::Server* g_server = nullptr; // NOLINT(cppcoreguidelines-avoid-non-const-global-variables)

void signalHandler(int /*sig*/) noexcept
{
    if (g_server != nullptr)
    {
        g_server->stop();
    }
}

uint16_t readPort()
{
    const char* val = std::getenv("EOP_PORT");
    if (val == nullptr)
    {
        return eop::Server::DEFAULT_PORT;
    }
    return static_cast<uint16_t>(std::stoul(val));
}

int readMaxClients()
{
    const char* val = std::getenv("EOP_MAX_CLIENTS");
    if (val == nullptr)
    {
        return eop::Server::DEFAULT_MAX_CLIENTS;
    }
    return std::stoi(val);
}

int readIdleTimeout()
{
    const char* val = std::getenv("EOP_IDLE_TIMEOUT");
    if (val == nullptr)
    {
        return eop::Server::DEFAULT_IDLE_TIMEOUT_SEC;
    }
    return std::stoi(val);
}

} // anonymous namespace

int main()
{
    try
    {
        eop::Server server(readPort(), readMaxClients(), readIdleTimeout());

        // Install signal handlers before entering the run loop.
        g_server = &server;
        struct sigaction sa{};
        sa.sa_handler = signalHandler;
        ::sigemptyset(&sa.sa_mask);
        sa.sa_flags = 0;
        ::sigaction(SIGTERM, &sa, nullptr);
        ::sigaction(SIGINT,  &sa, nullptr);

        server.run(); // blocks until stop() is called

        // Graceful drain: wait for active connections to finish (max 15 s).
        static constexpr int DRAIN_TIMEOUT_SEC = 15;
        const auto deadline =
            std::chrono::steady_clock::now() + std::chrono::seconds(DRAIN_TIMEOUT_SEC);

        while (server.activeConnections() > 0 &&
               std::chrono::steady_clock::now() < deadline)
        {
            std::this_thread::sleep_for(std::chrono::milliseconds(100));
        }

        g_server = nullptr;
        return EXIT_SUCCESS;
    }
    catch (const std::exception& ex)
    {
        char tsBuf[32] = {};
        const std::time_t now = std::time(nullptr);
        std::tm tmBuf{};
        ::gmtime_r(&now, &tmBuf);
        std::strftime(tsBuf, sizeof(tsBuf), "%Y-%m-%dT%H:%M:%SZ", &tmBuf);

        std::cerr << "{\"timestamp\":\"" << tsBuf << "\","
                     "\"level\":\"FATAL\","
                     "\"service\":\"eop-server\","
                     "\"message\":\"" << ex.what() << "\"}\n";
        return EXIT_FAILURE;
    }
}
