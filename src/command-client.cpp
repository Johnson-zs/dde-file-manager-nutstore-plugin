#include "command-client.h"

#include <cstring>
#include <cerrno>
#include <cstdarg>
#include <unistd.h>
#include <sys/socket.h>
#include <sys/types.h>
#include <netinet/in.h>
#include <arpa/inet.h>
#include <fcntl.h>
#include <sys/select.h>

#include <iostream>

namespace nutstore {

// ============================================================================
// Utility: sanitize/desanitize strings for protocol
// ============================================================================

static std::string sanitize(const std::string& input)
{
    std::string result;
    result.reserve(input.size() * 2);
    for (char c : input) {
        switch (c) {
        case '\\': result += "\\\\"; break;
        case '\n': result += "\\n"; break;
        case '\t': result += "\\t"; break;
        default: result += c; break;
        }
    }
    return result;
}

static std::string desanitize(const std::string& input)
{
    std::string result;
    result.reserve(input.size());
    for (size_t i = 0; i < input.size(); ++i) {
        if (input[i] == '\\' && i + 1 < input.size()) {
            switch (input[i + 1]) {
            case '\\': result += '\\'; ++i; break;
            case 'n':  result += '\n'; ++i; break;
            case 't':  result += '\t'; ++i; break;
            default:   result += input[i]; break;
            }
        } else {
            result += input[i];
        }
    }
    return result;
}

// ============================================================================
// Utility: parse a protocol line into key → values
// ============================================================================

static bool parseArgLine(const std::string& line, CommandArgs& table)
{
    // Split by tab
    size_t pos = 0;
    size_t prev = 0;
    std::vector<std::string> parts;

    while ((pos = line.find('\t', prev)) != std::string::npos) {
        parts.push_back(line.substr(prev, pos - prev));
        prev = pos + 1;
    }
    parts.push_back(line.substr(prev));

    if (parts.size() < 2)
        return false;

    std::string key = desanitize(parts[0]);
    std::vector<std::string> values;
    for (size_t i = 1; i < parts.size(); ++i) {
        values.push_back(desanitize(parts[i]));
    }

    table[key] = std::move(values);
    return true;
}

// ============================================================================
// Read a line from socket (blocking, with newline terminator)
// ============================================================================

static bool readLine(int sock, std::string& line)
{
    line.clear();
    char buf[1];
    while (true) {
        ssize_t n = ::read(sock, buf, 1);
        if (n <= 0)
            return false;
        if (buf[0] == '\n')
            return true;
        line += buf[0];
    }
}

// ============================================================================
// Write data to socket
// ============================================================================

static bool writeAll(int sock, const std::string& data)
{
    size_t total = 0;
    while (total < data.size()) {
        ssize_t n = ::write(sock, data.data() + total, data.size() - total);
        if (n <= 0)
            return false;
        total += static_cast<size_t>(n);
    }
    return true;
}

// ============================================================================
// CommandClient implementation
// ============================================================================

CommandClient::CommandClient() = default;

CommandClient::~CommandClient()
{
    stop();
}

void CommandClient::setup()
{
    m_connected = false;
    m_running = false;
}

void CommandClient::start()
{
    if (m_running)
        return;
    m_running = true;
    m_thread = std::thread(&CommandClient::clientThread, this);
}

void CommandClient::stop()
{
    if (!m_running)
        return;
    m_running = false;
    m_cv.notify_all();
    if (m_thread.joinable())
        m_thread.join();
}

bool CommandClient::isConnected() const
{
    return m_connected.load();
}

void CommandClient::forceReconnect()
{
    // Send a special "reset" command to break the connection loop
    // We use an empty command name as the reset signal
    auto cmd = std::make_unique<NutstoreCommand>();
    cmd->commandName = "__RESET__";
    std::lock_guard<std::mutex> lock(m_mutex);
    m_cmdQueue.push(std::move(cmd));
    m_cv.notify_one();
}

void CommandClient::sendCommand(NutstoreCommandPtr cmd)
{
    std::lock_guard<std::mutex> lock(m_mutex);
    m_cmdQueue.push(std::move(cmd));
    m_cv.notify_one();
}

void CommandClient::sendSimpleCommand(const std::string& command)
{
    sendCommand(createSimpleCommand(command));
}

NutstoreCommandPtr CommandClient::createCommand(
    std::function<void(NutstoreCommand*)> handler,
    bool addIdle,
    std::shared_ptr<void> userData,
    const std::string& commandName,
    ...)
{
    auto cmd = std::make_unique<NutstoreCommand>();
    cmd->commandName = commandName;
    cmd->handler = std::move(handler);
    cmd->addIdle = addIdle;
    cmd->userData = std::move(userData);

    va_list ap;
    va_start(ap, commandName);
    while (true) {
        const char* key = va_arg(ap, const char*);
        if (key == nullptr)
            break;
        const char* val = va_arg(ap, const char*);
        if (val == nullptr)
            break;
        cmd->commandArgs[key].push_back(val);
    }
    va_end(ap);

    return cmd;
}

NutstoreCommandPtr CommandClient::createSimpleCommand(const std::string& commandName)
{
    auto cmd = std::make_unique<NutstoreCommand>();
    cmd->commandName = commandName;
    return cmd;
}

void CommandClient::addOnConnectHook(ConnectCallback callback)
{
    m_onConnectHooks.push_back(std::move(callback));
}

void CommandClient::addOnDisconnectHook(ConnectCallback callback)
{
    m_onDisconnectHooks.push_back(std::move(callback));
}

void CommandClient::addConnectionAttemptHook(ConnectionAttemptCallback callback)
{
    m_connAttemptHooks.push_back(std::move(callback));
}

void CommandClient::dispatchConnect()
{
    for (auto& hook : m_onConnectHooks) {
        hook();
    }
}

void CommandClient::dispatchDisconnect()
{
    for (auto& hook : m_onDisconnectHooks) {
        hook();
    }
}

bool CommandClient::tryConnect(int& sock)
{
    struct sockaddr_in addr;
    std::memset(&addr, 0, sizeof(addr));
    addr.sin_family = AF_INET;
    addr.sin_port = htons(COMMAND_SERVER_PORT);
    inet_aton("127.0.0.1", &addr.sin_addr);

    sock = ::socket(AF_INET, SOCK_STREAM, IPPROTO_TCP);
    if (sock < 0)
        return false;

    struct timeval tv = {3, 0};
    ::setsockopt(sock, SOL_SOCKET, SO_RCVTIMEO, &tv, sizeof(tv));
    ::setsockopt(sock, SOL_SOCKET, SO_SNDTIMEO, &tv, sizeof(tv));

    // Non-blocking connect with timeout
    int flags = ::fcntl(sock, F_GETFL, 0);
    ::fcntl(sock, F_SETFL, flags | O_NONBLOCK);

    int ret = ::connect(sock, reinterpret_cast<struct sockaddr*>(&addr), sizeof(addr));
    if (ret < 0 && errno == EINPROGRESS) {
        fd_set writers;
        struct timeval tv2 = {1, 0};
        FD_ZERO(&writers);
        FD_SET(sock, &writers);

        if (::select(sock + 1, nullptr, &writers, nullptr, &tv2) == 0) {
            ::close(sock);
            return false;
        }

        int connectError = 0;
        socklen_t errorLen = sizeof(connectError);
        if (::getsockopt(sock, SOL_SOCKET, SO_ERROR, &connectError, &errorLen) < 0
            || connectError != 0) {
            ::close(sock);
            return false;
        }
    } else if (ret < 0) {
        ::close(sock);
        return false;
    }

    // Restore blocking mode
    ::fcntl(sock, F_SETFL, flags);
    return true;
}

bool CommandClient::sendToDaemon(int sock, const std::string& commandName,
                                  const CommandArgs* args, CommandArgs& response)
{
    // Send command name
    if (!writeAll(sock, sanitize(commandName) + "\n"))
        return false;

    // Send arguments
    if (args) {
        for (auto& [key, values] : *args) {
            std::string line = sanitize(key);
            for (auto& val : values) {
                line += "\t" + sanitize(val);
            }
            line += "\n";
            if (!writeAll(sock, line))
                return false;
        }
    }

    // Send done marker
    if (!writeAll(sock, "done\n"))
        return false;

    // Read response
    std::string firstLine;
    if (!readLine(sock, firstLine))
        return false;

    if (firstLine != "rsp") {
        // Error response: read until "done"
        while (true) {
            std::string line;
            if (!readLine(sock, line))
                return false;
            if (line == "done")
                break;
        }
        return false;
    }

    // Read response arguments until "done"
    return receiveArgs(sock, response);
}

bool CommandClient::receiveArgs(int sock, CommandArgs& response)
{
    while (true) {
        std::string line;
        if (!readLine(sock, line))
            return false;
        if (line == "done")
            return true;
        parseArgLine(line, response);
    }
}

void CommandClient::clientThread()
{
    unsigned int numAttempts = 1;

    while (m_running) {
        int sock;

        if (!tryConnect(sock)) {
            // Notify connection attempt hooks
            for (auto& hook : m_connAttemptHooks) {
                hook(numAttempts);
            }
            numAttempts++;

            // Wait before retrying (with interrupt check)
            {
                std::unique_lock<std::mutex> lock(m_mutex);
                m_cv.wait_for(lock, std::chrono::seconds(2), [this] {
                    return !m_running || !m_cmdQueue.empty();
                });
            }
            continue;
        }

        numAttempts = 0;
        m_connected = true;
        std::cerr << "nutstore: command client connected" << std::endl;

        // Dispatch connect hooks
        dispatchConnect();

        // Main command loop
        while (m_running) {
            NutstoreCommandPtr cmd;

            {
                std::unique_lock<std::mutex> lock(m_mutex);
                m_cv.wait_for(lock, std::chrono::seconds(5), [this] {
                    return !m_running || !m_cmdQueue.empty();
                });

                if (!m_cmdQueue.empty()) {
                    cmd = std::move(m_cmdQueue.front());
                    m_cmdQueue.pop();
                }
            }

            if (!cmd)
                continue;

            // Check for reset signal
            if (cmd->commandName == "__RESET__") {
                std::cerr << "nutstore: got reset request" << std::endl;
                break;
            }

            // Process command
            CommandArgs response;
            std::cerr << "nutstore: sending command: " << cmd->commandName << std::endl;
            bool ok = sendToDaemon(sock, cmd->commandName,
                                   cmd->commandArgs.empty() ? nullptr : &cmd->commandArgs,
                                   response);
            std::cerr << "nutstore: command finished: " << cmd->commandName
                      << " ok=" << ok << std::endl;

            if (ok) {
                cmd->response = std::move(response);
            } else {
                cmd->response.clear();
            }

            // Call handler
            if (cmd->handler && !cmd->cancelled) {
                cmd->handler(cmd.get());
            }
        }

        // Disconnected
        ::close(sock);
        m_connected = false;

        // Drain remaining commands and mark them as failed
        {
            std::lock_guard<std::mutex> lock(m_mutex);
            while (!m_cmdQueue.empty()) {
                auto& c = m_cmdQueue.front();
                if (c->handler && !c->cancelled) {
                    c->response.clear();
                    c->handler(c.get());
                }
                m_cmdQueue.pop();
            }
        }

        // Dispatch disconnect hooks
        dispatchDisconnect();
    }
}

void CommandClient::processCommand(int sock, NutstoreCommand* cmd)
{
    // Unused - logic inlined in clientThread
    (void)sock;
    (void)cmd;
}

} // namespace nutstore
