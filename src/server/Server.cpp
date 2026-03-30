#include "server/Server.hpp"

#include <arpa/inet.h>
#include <netinet/in.h>
#include <sys/socket.h>
#include <unistd.h>

#include <cerrno>
#include <cstring>
#include <ctime>
#include <iostream>
#include <mutex>
#include <sstream>
#include <stdexcept>
#include <thread>

namespace
{

/// Mutex protecting all log writes to stdout.
std::mutex g_logMutex;

/**
 * RAII wrapper for a POSIX file descriptor.
 * Closes the fd automatically when it goes out of scope.
 */
struct FdGuard
{
    explicit FdGuard(int fd) noexcept : m_fd(fd) {}
    ~FdGuard()
    {
        if (m_fd >= 0)
        {
            ::close(m_fd);
        }
    }
    FdGuard(const FdGuard&)            = delete;
    FdGuard& operator=(const FdGuard&) = delete;
    FdGuard(FdGuard&&)                 = delete;
    FdGuard& operator=(FdGuard&&)      = delete;

    int m_fd;
};

/**
 * Escapes a string for safe embedding inside a JSON value.
 * Handles backslash, double-quote, and common control characters.
 */
std::string jsonEscape(const std::string& s)
{
    std::string out;
    out.reserve(s.size());
    for (const char c : s)
    {
        switch (c)
        {
        case '"':  out += "\\\""; break;
        case '\\': out += "\\\\"; break;
        case '\n': out += "\\n";  break;
        case '\r': out += "\\r";  break;
        case '\t': out += "\\t";  break;
        default:   out += c;      break;
        }
    }
    return out;
}

} // anonymous namespace

namespace eop
{

// ---------------------------------------------------------------------------
// Construction / destruction
// ---------------------------------------------------------------------------

Server::Server(uint16_t port, int maxClients, int idleTimeoutSec)
    : m_serverFd(-1)
    , m_port(port)
    , m_maxClients(maxClients)
    , m_idleTimeoutSec(idleTimeoutSec)
{
    m_serverFd = ::socket(AF_INET, SOCK_STREAM, 0);
    if (m_serverFd < 0)
    {
        throw std::runtime_error(std::string("socket() failed: ") + std::strerror(errno));
    }

    const int optval = 1;
    if (::setsockopt(m_serverFd, SOL_SOCKET, SO_REUSEADDR, &optval, sizeof(optval)) < 0)
    {
        ::close(m_serverFd);
        throw std::runtime_error(std::string("setsockopt(SO_REUSEADDR) failed: ") + std::strerror(errno));
    }

    sockaddr_in addr{};
    addr.sin_family      = AF_INET;
    addr.sin_addr.s_addr = INADDR_ANY;
    addr.sin_port        = htons(m_port);

    if (::bind(m_serverFd, reinterpret_cast<sockaddr*>(&addr), sizeof(addr)) < 0)
    {
        const int bindErrno = errno;
        ::close(m_serverFd);
        if (bindErrno == EADDRINUSE)
        {
            throw std::runtime_error(
                "Port " + std::to_string(m_port) + " is already in use. "
                "Set EOP_PORT to a different port or free the port before starting.");
        }
        throw std::runtime_error(
            "bind() on port " + std::to_string(m_port) + " failed: " + std::strerror(bindErrno));
    }

    static constexpr int LISTEN_BACKLOG = 128;
    if (::listen(m_serverFd, LISTEN_BACKLOG) < 0)
    {
        ::close(m_serverFd);
        throw std::runtime_error(std::string("listen() failed: ") + std::strerror(errno));
    }

    log("INFO", "Server listening",
        ",\"port\":" + std::to_string(m_port) +
        ",\"max_clients\":" + std::to_string(m_maxClients) +
        ",\"idle_timeout_sec\":" + std::to_string(m_idleTimeoutSec));
}

Server::~Server()
{
    stop();
    if (m_serverFd >= 0)
    {
        ::close(m_serverFd);
        m_serverFd = -1;
    }
}

// ---------------------------------------------------------------------------
// Public interface
// ---------------------------------------------------------------------------

void Server::run()
{
    m_running = true;
    log("INFO", "Accept loop started");
    acceptLoop();
    log("INFO", "Accept loop stopped");
}

void Server::stop()
{
    m_running = false;
    // Unblock accept() by shutting down the listening socket.
    if (m_serverFd >= 0)
    {
        ::shutdown(m_serverFd, SHUT_RDWR);
    }
}

int Server::activeConnections() const noexcept
{
    return m_activeConnections.load(std::memory_order_relaxed);
}

// ---------------------------------------------------------------------------
// Private implementation
// ---------------------------------------------------------------------------

void Server::acceptLoop()
{
    while (m_running)
    {
        sockaddr_in clientAddr{};
        socklen_t   addrLen = sizeof(clientAddr);

        const int clientFd = ::accept(m_serverFd,
                                      reinterpret_cast<sockaddr*>(&clientAddr),
                                      &addrLen);
        if (clientFd < 0)
        {
            if (!m_running)
            {
                break; // shutdown() unblocked us intentionally
            }
            log("WARN", "accept() failed", ",\"error\":\"" + jsonEscape(std::strerror(errno)) + "\"");
            continue;
        }

        if (m_activeConnections >= m_maxClients)
        {
            log("WARN", "Max clients reached, rejecting connection",
                ",\"max_clients\":" + std::to_string(m_maxClients));
            ::close(clientFd);
            continue;
        }

        char ipBuf[INET_ADDRSTRLEN] = {};
        ::inet_ntop(AF_INET, &clientAddr.sin_addr, ipBuf, sizeof(ipBuf));
        const std::string clientIp(ipBuf);
        const uint32_t sessionId = m_nextSessionId.fetch_add(1, std::memory_order_relaxed);

        m_activeConnections.fetch_add(1, std::memory_order_relaxed);

        log("INFO", "Client connected",
            ",\"client_ip\":\"" + clientIp + "\""
            ",\"session_id\":" + std::to_string(sessionId) +
            ",\"active_connections\":" + std::to_string(m_activeConnections.load()));

        std::thread([this, clientFd, clientIp, sessionId]()
        {
            handleClient(clientFd, clientIp, sessionId);
        }).detach();
    }
}

void Server::handleClient(int clientFd, std::string clientIp, uint32_t sessionId)
{
    FdGuard guard(clientFd);

    // Apply idle timeout via socket receive timeout.
    timeval tv{};
    tv.tv_sec  = m_idleTimeoutSec;
    tv.tv_usec = 0;
    ::setsockopt(clientFd, SOL_SOCKET, SO_RCVTIMEO, &tv, sizeof(tv));

    // Send welcome message.
    const std::string welcome = buildWelcomeMessage(sessionId);
    if (::send(clientFd, welcome.c_str(), welcome.size(), MSG_NOSIGNAL) < 0)
    {
        log("WARN", "send() welcome failed",
            ",\"session_id\":" + std::to_string(sessionId) +
            ",\"error\":\"" + jsonEscape(std::strerror(errno)) + "\"");
        m_activeConnections.fetch_sub(1, std::memory_order_relaxed);
        return;
    }

    // Read loop — drain incoming data until the client disconnects or times out.
    static constexpr std::size_t RECV_BUF_SIZE = 4096;
    char buf[RECV_BUF_SIZE];

    while (true)
    {
        const ssize_t n = ::recv(clientFd, buf, sizeof(buf), 0);
        if (n == 0)
        {
            log("INFO", "Client disconnected",
                ",\"session_id\":" + std::to_string(sessionId) +
                ",\"client_ip\":\"" + clientIp + "\"");
            break;
        }
        if (n < 0)
        {
            if (errno == EAGAIN || errno == EWOULDBLOCK)
            {
                log("INFO", "Idle timeout reached",
                    ",\"session_id\":" + std::to_string(sessionId) +
                    ",\"client_ip\":\"" + clientIp + "\"");
            }
            else
            {
                log("WARN", "recv() error",
                    ",\"session_id\":" + std::to_string(sessionId) +
                    ",\"error\":\"" + jsonEscape(std::strerror(errno)) + "\"");
            }
            break;
        }
    }

    m_activeConnections.fetch_sub(1, std::memory_order_relaxed);
}

std::string Server::buildWelcomeMessage(uint32_t sessionId) const
{
    std::ostringstream oss;
    oss << "{\"type\":\"WELCOME\""
        << ",\"version\":\"" << SERVER_VERSION << "\""
        << ",\"timestamp\":\"" << currentTimestamp() << "\""
        << ",\"session_id\":" << sessionId
        << "}\n";
    return oss.str();
}

void Server::log(const std::string& level,
                 const std::string& message,
                 const std::string& extra)
{
    std::ostringstream oss;
    oss << "{\"timestamp\":\"" << currentTimestamp() << "\""
        << ",\"level\":\"" << level << "\""
        << ",\"service\":\"eop-server\""
        << ",\"message\":\"" << jsonEscape(message) << "\""
        << extra
        << "}\n";

    const std::lock_guard<std::mutex> lock(g_logMutex);
    std::cout << oss.str() << std::flush;
}

std::string Server::currentTimestamp()
{
    std::timespec ts{};
    ::clock_gettime(CLOCK_REALTIME, &ts);

    std::tm tmBuf{};
    ::gmtime_r(&ts.tv_sec, &tmBuf);

    char buf[32];
    std::strftime(buf, sizeof(buf), "%Y-%m-%dT%H:%M:%S", &tmBuf);

    const int ms = static_cast<int>(ts.tv_nsec / 1'000'000);
    std::ostringstream oss;
    oss << buf << '.' << (ms < 100 ? (ms < 10 ? "00" : "0") : "") << ms << 'Z';
    return oss.str();
}

} // namespace eop
