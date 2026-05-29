#ifndef INPUTCMD_SERVER_H
#define INPUTCMD_SERVER_H

#include <string>
#include <functional>
#include <unordered_map>
#include <vector>
#include <thread>
#include <atomic>
#include <memory>

/**
 * The input command message format MUST be:
 *   {command_name}\n
 *   {key0}\t{value0}\t{value1}\n
 *   ...
 *   done\n
 */
#define INPUT_COMMAND_SERVER_PORT (19081)

namespace nutstore {

struct InputCommand {
    std::string commandName;
    std::unordered_map<std::string, std::vector<std::string>> commandArgs;
    std::function<void(InputCommand*)> handler;
    std::shared_ptr<void> userData;
};

using InputCommandPtr = std::unique_ptr<InputCommand>;

using InputCommandHandler = std::function<void(InputCommand*)>;

/**
 * UDP Input Command Server - receives refresh notifications from nutstore daemon
 *
 * Listens on UDP port 19081 for commands like:
 *   refresh_stat <path>  - notify file status changed
 *   refresh_ns_root      - notify root directories changed
 */
class InputCommandServer {
public:
    InputCommandServer();
    ~InputCommandServer();

    InputCommandServer(const InputCommandServer&) = delete;
    InputCommandServer& operator=(const InputCommandServer&) = delete;

    /**
     * Setup the server (must call before start)
     */
    void setup();

    /**
     * Start the server thread
     */
    void start();

    /**
     * Stop the server thread
     */
    void stop();

    /**
     * Add a command handler
     */
    void addHandler(const std::string& commandName,
                    InputCommandHandler handler,
                    std::shared_ptr<void> userData);

private:
    void serverThread();
    InputCommandPtr parseMessage(const std::string& msg);

    struct HandlerInfo {
        InputCommandHandler handler;
        std::shared_ptr<void> userData;
    };

    std::unordered_map<std::string, HandlerInfo> m_dispatchTable;
    std::thread m_thread;
    std::atomic<bool> m_running{false};
};

} // namespace nutstore

#endif // INPUTCMD_SERVER_H
