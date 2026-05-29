#ifndef COMMAND_CLIENT_H
#define COMMAND_CLIENT_H

#include <string>
#include <functional>
#include <unordered_map>
#include <vector>
#include <memory>
#include <mutex>
#include <thread>
#include <queue>
#include <atomic>
#include <condition_variable>
#include <cstdint>

#define COMMAND_SERVER_PORT (19080)

namespace nutstore {

/**
 * Command response data: key → values
 */
using CommandArgs = std::unordered_map<std::string, std::vector<std::string>>;

/**
 * Command structure
 */
struct NutstoreCommand {
    std::string commandName;
    CommandArgs commandArgs;
    bool cancelled = false;

    // Response handler signature: (NutstoreCommand*)
    std::function<void(NutstoreCommand*)> handler;

    // Whether to call handler via idle callback (in main thread concept)
    // In DFM plugin context, we handle this with a simple callback mechanism
    bool addIdle = false;

    // The response from daemon
    CommandArgs response;

    // User data (type-erased)
    std::shared_ptr<void> userData;
};

using NutstoreCommandPtr = std::unique_ptr<NutstoreCommand>;

/**
 * Connection state change callback type
 */
using ConnectCallback = std::function<void()>;
using ConnectionAttemptCallback = std::function<void(unsigned int numAttempts)>;

/**
 * TCP Command Client - communicates with nutstore daemon on port 19080
 *
 * Protocol: text-based, newline-delimited
 *   Request:  <command>\n<key>\t<value>\n...\ndone\n
 *   Response: rsp\n<key>\t<value>\n...\ndone\n
 */
class CommandClient {
public:
    CommandClient();
    ~CommandClient();

    // Non-copyable
    CommandClient(const CommandClient&) = delete;
    CommandClient& operator=(const CommandClient&) = delete;

    /**
     * Initialize the client (must call before start)
     */
    void setup();

    /**
     * Start the client thread
     */
    void start();

    /**
     * Stop the client thread
     */
    void stop();

    /**
     * Check if connected to daemon
     */
    bool isConnected() const;

    /**
     * Force reconnection
     */
    void forceReconnect();

    /**
     * Send a command with handler
     */
    void sendCommand(NutstoreCommandPtr cmd);

    /**
     * Send a simple command (no handler, no response expected)
     */
    void sendSimpleCommand(const std::string& command);

    /**
     * Create a new command with variadic key-value args
     * Usage: createCommand(handler, true, userData, "cmd_name", "key1", "val1", "key2", "val2", nullptr)
     */
    static NutstoreCommandPtr createCommand(
        std::function<void(NutstoreCommand*)> handler,
        bool addIdle,
        std::shared_ptr<void> userData,
        const std::string& commandName,
        ...);

    /**
     * Create a simple command (no handler)
     */
    static NutstoreCommandPtr createSimpleCommand(const std::string& commandName);

    /**
     * Add connection hooks
     */
    void addOnConnectHook(ConnectCallback callback);
    void addOnDisconnectHook(ConnectCallback callback);
    void addConnectionAttemptHook(ConnectionAttemptCallback callback);

private:
    void clientThread();
    bool tryConnect(int& sock);
    void processCommand(int sock, NutstoreCommand* cmd);
    static bool sendToDaemon(int sock, const std::string& commandName,
                              const CommandArgs* args, CommandArgs& response);
    static bool receiveArgs(int sock, CommandArgs& response);

    // Hook management - called from client thread, must dispatch to main
    void dispatchConnect();
    void dispatchDisconnect();

    mutable std::mutex m_mutex;
    std::atomic<bool> m_connected{false};
    std::queue<NutstoreCommandPtr> m_cmdQueue;
    std::condition_variable m_cv;

    std::thread m_thread;
    std::atomic<bool> m_running{false};

    std::vector<ConnectCallback> m_onConnectHooks;
    std::vector<ConnectCallback> m_onDisconnectHooks;
    std::vector<ConnectionAttemptCallback> m_connAttemptHooks;
};

} // namespace nutstore

#endif // COMMAND_CLIENT_H
