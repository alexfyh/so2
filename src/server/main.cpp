#include "server/Server.hpp"

#include <cstdlib>
#include <ctime>
#include <iostream>
#include <stdexcept>
#include <string>

namespace
{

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
        server.run();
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
