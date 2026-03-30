#ifndef EOP_SERVER_HPP
#define EOP_SERVER_HPP

#include <atomic>
#include <cstdint>
#include <string>

namespace eop
{

/**
 * @brief TCP server for the Exodus Ops Platform.
 *
 * Implements a thread-per-connection TCP server using BSD/POSIX sockets
 * directly (ADR-001). Each accepted connection runs in its own detached
 * std::thread (ADR-002). File descriptors are managed via RAII.
 *
 * Configuration is read from environment variables at construction:
 *   - EOP_PORT          (default: 9026)
 *   - EOP_MAX_CLIENTS   (default: 1024)
 *   - EOP_IDLE_TIMEOUT  (default: 30, seconds)
 *
 * All log output is newline-delimited JSON written to stdout (ADR-005).
 */
class Server
{
public:
    /// Default TCP port the server listens on.
    static constexpr uint16_t DEFAULT_PORT = 9026;

    /// Default maximum number of simultaneously connected clients.
    static constexpr int DEFAULT_MAX_CLIENTS = 1024;

    /// Default idle timeout in seconds before a connection is closed.
    static constexpr int DEFAULT_IDLE_TIMEOUT_SEC = 30;

    /// Server version string embedded in the welcome message.
    static constexpr const char* SERVER_VERSION = "0.1.0";

    /**
     * @brief Constructs the server and opens the listening socket.
     *
     * Creates the TCP socket, sets SO_REUSEADDR, binds to @p port and
     * calls listen(). Throws std::runtime_error on any failure.
     *
     * @param port           TCP port to bind.
     * @param maxClients     Maximum concurrent connections allowed.
     * @param idleTimeoutSec Seconds of inactivity before closing a connection.
     */
    explicit Server(uint16_t port          = DEFAULT_PORT,
                    int      maxClients     = DEFAULT_MAX_CLIENTS,
                    int      idleTimeoutSec = DEFAULT_IDLE_TIMEOUT_SEC);

    /**
     * @brief Stops the server and closes the listening socket.
     */
    ~Server();

    Server(const Server&)            = delete;
    Server& operator=(const Server&) = delete;
    Server(Server&&)                 = delete;
    Server& operator=(Server&&)      = delete;

    /**
     * @brief Blocks and runs the accept loop until stop() is called.
     */
    void run();

    /**
     * @brief Signals the accept loop to terminate.
     *
     * Safe to call from any thread or signal handler.
     */
    void stop();

    /**
     * @brief Returns the number of currently active client connections.
     * @return Active connection count.
     */
    [[nodiscard]] int activeConnections() const noexcept;

private:
    /**
     * @brief Runs the accept() loop, spawning a thread per connection.
     */
    void acceptLoop();

    /**
     * @brief Handles a single client connection until it closes or times out.
     *
     * Sends the welcome message, then reads data until EOF, idle timeout,
     * or an error. Decrements the active-connection counter on exit.
     *
     * @param clientFd  Accepted socket file descriptor (owned by this call).
     * @param clientIp  Dotted-decimal IP string of the remote peer.
     * @param sessionId Unique monotonic session identifier.
     */
    void handleClient(int clientFd, std::string clientIp, uint32_t sessionId);

    /**
     * @brief Builds the NDJSON welcome message for a new session.
     * @param sessionId Unique session identifier.
     * @return Newline-terminated JSON string.
     */
    [[nodiscard]] std::string buildWelcomeMessage(uint32_t sessionId) const;

    /**
     * @brief Writes a structured JSON log entry to stdout.
     *
     * Thread-safe; output is newline-delimited JSON (ADR-005).
     *
     * @param level   Log level string, e.g. "INFO", "WARN", "ERROR".
     * @param message Human-readable description.
     * @param extra   Optional additional JSON fields (raw, comma-prefixed).
     */
    static void log(const std::string& level,
                    const std::string& message,
                    const std::string& extra = "");

    /**
     * @brief Returns the current UTC time as an ISO-8601 string.
     * @return Timestamp string suitable for embedding in JSON.
     */
    [[nodiscard]] static std::string currentTimestamp();

    int      m_serverFd;
    uint16_t m_port;
    int      m_maxClients;
    int      m_idleTimeoutSec;

    std::atomic<bool>     m_running{false};
    std::atomic<int>      m_activeConnections{0};
    std::atomic<uint32_t> m_nextSessionId{1};
};

} // namespace eop

#endif // EOP_SERVER_HPP
