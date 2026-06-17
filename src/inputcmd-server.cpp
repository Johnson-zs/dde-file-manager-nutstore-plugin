#include "inputcmd-server.h"

#include <cstring>
#include <unistd.h>
#include <sys/socket.h>
#include <sys/types.h>
#include <netinet/in.h>
#include <arpa/inet.h>

#include <iostream>

namespace nutstore {

// ============================================================================
// Utility: desanitize (same as command-client)
// ============================================================================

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
// Parse argument line: key\tval1\tval2\n
// ============================================================================

static bool parseArgLine(const std::string& line,
                         std::unordered_map<std::string, std::vector<std::string>>& table)
{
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
// InputCommandServer
// ============================================================================

InputCommandServer::InputCommandServer() = default;

InputCommandServer::~InputCommandServer()
{
    stop();
}

void InputCommandServer::setup()
{
    m_running = false;
}

void InputCommandServer::start()
{
    if (m_running)
        return;
    m_running = true;
    m_thread = std::thread(&InputCommandServer::serverThread, this);
}

void InputCommandServer::stop()
{
    if (!m_running)
        return;
    m_running = false;
    // Close socket by sending a dummy packet to wake up recvfrom
    int sock = ::socket(AF_INET, SOCK_DGRAM, 0);
    if (sock >= 0) {
        struct sockaddr_in addr;
        std::memset(&addr, 0, sizeof(addr));
        addr.sin_family = AF_INET;
        addr.sin_port = htons(INPUT_COMMAND_SERVER_PORT);
        inet_aton("127.0.0.1", &addr.sin_addr);
        ::sendto(sock, "", 1, 0,
                 reinterpret_cast<struct sockaddr*>(&addr), sizeof(addr));
        ::close(sock);
    }
    if (m_thread.joinable())
        m_thread.join();
}

void InputCommandServer::addHandler(const std::string& commandName,
                                     InputCommandHandler handler,
                                     std::shared_ptr<void> userData)
{
    HandlerInfo info;
    info.handler = std::move(handler);
    info.userData = std::move(userData);
    m_dispatchTable[commandName] = std::move(info);
}

InputCommandPtr InputCommandServer::parseMessage(const std::string& msg)
{
    // Split by newline
    std::vector<std::string> lines;
    size_t prev = 0;
    size_t pos = 0;
    while ((pos = msg.find('\n', prev)) != std::string::npos) {
        lines.push_back(msg.substr(prev, pos - prev));
        prev = pos + 1;
    }
    // Handle trailing text without newline (shouldn't happen with proper protocol)

    // Need at least 3 lines: command_name + done + trailing empty
    if (lines.size() < 2)
        return nullptr;

    // Must end with "done"
    if (lines[lines.size() - 1] != "done")
        return nullptr;

    // Must have non-empty command name
    if (lines[0].empty())
        return nullptr;

    auto cmd = std::make_unique<InputCommand>();
    cmd->commandName = lines[0];

    // Parse argument lines (skip first=command, last="done")
    for (size_t i = 1; i + 1 < lines.size(); ++i) {
        parseArgLine(lines[i], cmd->commandArgs);
    }

    return cmd;
}

void InputCommandServer::serverThread()
{
    constexpr int MAX_UDP_MSG_SIZE = 2048;

    while (m_running) {
        int sock = ::socket(AF_INET, SOCK_DGRAM, IPPROTO_UDP);
        if (sock < 0) {
            std::cerr << "nutstore: UDP socket() failed" << std::endl;
            std::this_thread::sleep_for(std::chrono::seconds(2));
            continue;
        }

        int opt = 1;
        ::setsockopt(sock, SOL_SOCKET, SO_REUSEADDR, &opt, sizeof(opt));

        struct sockaddr_in addr;
        std::memset(&addr, 0, sizeof(addr));
        addr.sin_family = AF_INET;
        addr.sin_port = htons(INPUT_COMMAND_SERVER_PORT);
        inet_aton("127.0.0.1", &addr.sin_addr);

        if (::bind(sock, reinterpret_cast<struct sockaddr*>(&addr), sizeof(addr)) < 0) {
            std::cerr << "nutstore: UDP bind() failed" << std::endl;
            ::close(sock);
            std::this_thread::sleep_for(std::chrono::seconds(2));
            continue;
        }

        struct timeval tv = {3, 0};
        ::setsockopt(sock, SOL_SOCKET, SO_RCVTIMEO, &tv, sizeof(tv));
        ::setsockopt(sock, SOL_SOCKET, SO_SNDTIMEO, &tv, sizeof(tv));

        std::cerr << "nutstore: UDP input command server started" << std::endl;

        auto buf = std::make_unique<char[]>(MAX_UDP_MSG_SIZE);

        while (m_running) {
            int n = ::recvfrom(sock, buf.get(), MAX_UDP_MSG_SIZE - 1, 0, nullptr, nullptr);
            if (n <= 0) {
                ::close(sock);
                break;
            }

            buf[n] = '\0';
            std::string msg(buf.get(), static_cast<size_t>(n));

            auto cmd = parseMessage(msg);
            if (!cmd)
                continue;

            auto it = m_dispatchTable.find(cmd->commandName);
            if (it != m_dispatchTable.end()) {
                cmd->handler = it->second.handler;
                cmd->userData = it->second.userData;

                // Call handler directly (no g_idle_add equivalent needed
                // since DFM extension's emblem cache update is thread-safe)
                if (cmd->handler) {
                    cmd->handler(cmd.get());
                }
            }
        }
    }
}

} // namespace nutstore
