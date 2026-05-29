#include "nutstore-core.h"

#include <filesystem>
#include <iostream>
#include <algorithm>
#include <cstring>

#include <unistd.h>
#include <dirent.h>

namespace fs = std::filesystem;

namespace nutstore {

// ============================================================================
// Constants
// ============================================================================

static const char* COMMAND_GET_NS_ROOTS = "get_ns_roots";
static const char* COMMAND_QUERY_STAT = "query_stat";
static const char* COMMAND_REFRESH_STAT = "refresh_stat";
static const char* COMMAND_REFRESH_NS_ROOT = "refresh_ns_root";
static const char* ARGUMENT_KEY_PATH = "path";

// ============================================================================
// Singleton
// ============================================================================

NutstoreCore& NutstoreCore::instance()
{
    static NutstoreCore core;
    return core;
}

NutstoreCore::NutstoreCore()
{
    m_commandClient.setup();
    m_inputServer.setup();
}

NutstoreCore::~NutstoreCore()
{
    shutdown();
}

// ============================================================================
// Initialization / Shutdown
// ============================================================================

void NutstoreCore::initialize()
{
    if (m_initialized)
        return;

    // Register command client hooks
    m_commandClient.addOnConnectHook([this]() { onDaemonConnected(); });
    m_commandClient.addOnDisconnectHook([this]() { onDaemonDisconnected(); });

    // Register input command server handlers
    m_inputServer.addHandler(COMMAND_REFRESH_STAT,
        [this](InputCommand* cmd) { handleRefreshStat(cmd); }, nullptr);
    m_inputServer.addHandler(COMMAND_REFRESH_NS_ROOT,
        [this](InputCommand* cmd) { handleRefreshNsRoot(cmd); }, nullptr);

    // Start communication threads
    m_running = true;
    m_commandClient.start();
    m_inputServer.start();

    m_initialized = true;
    std::cerr << "nutstore: core initialized" << std::endl;
}

void NutstoreCore::shutdown()
{
    if (!m_initialized)
        return;

    m_running = false;
    m_commandClient.stop();
    m_inputServer.stop();

    clearAll();
    m_initialized = false;
    std::cerr << "nutstore: core shutdown" << std::endl;
}

// ============================================================================
// Sync root management
// ============================================================================

std::vector<std::string> NutstoreCore::syncRoots() const
{
    std::shared_lock<std::shared_mutex> lock(m_rootsMutex);
    return m_syncRoots;
}

std::string NutstoreCore::findParentSyncRoot(const std::string& path) const
{
    std::shared_lock<std::shared_mutex> lock(m_rootsMutex);
    std::string normalized = canonicalizePath(path);

    for (const auto& root : m_syncRoots) {
        if (normalized == root)
            return root;
        if (normalized.size() > root.size()
            && normalized[root.size()] == '/'
            && normalized.compare(0, root.size(), root) == 0) {
            return root;
        }
    }
    return {};
}

bool NutstoreCore::isInSyncDir(const std::string& path) const
{
    return !findParentSyncRoot(path).empty();
}

void NutstoreCore::addRootsChangedCallback(RootsChangedCallback callback)
{
    m_rootsChangedCallbacks.push_back(std::move(callback));
}

// ============================================================================
// Sync status cache
// ============================================================================

NutstoreCore::SyncStatus NutstoreCore::getStatus(const std::string& filePath) const
{
    std::string normalized = canonicalizePath(filePath);
    std::shared_lock<std::shared_mutex> lock(m_cacheMutex);
    auto it = m_statusCache.find(normalized);
    if (it != m_statusCache.end())
        return it->second;
    return SyncStatus::Invalid;
}

void NutstoreCore::setStatus(const std::string& filePath, SyncStatus status)
{
    std::string normalized = canonicalizePath(filePath);
    std::unique_lock<std::shared_mutex> lock(m_cacheMutex);
    m_statusCache[normalized] = status;
}

void NutstoreCore::clearStatusCache()
{
    std::unique_lock<std::shared_mutex> lock(m_cacheMutex);
    m_statusCache.clear();
    std::lock_guard<std::mutex> pLock(m_pendingMutex);
    m_pendingQueries.clear();
}

// ============================================================================
// Command client access
// ============================================================================

CommandClient& NutstoreCore::commandClient()
{
    return m_commandClient;
}

bool NutstoreCore::isDaemonConnected() const
{
    return m_commandClient.isConnected();
}

// ============================================================================
// Path utilities
// ============================================================================

std::string NutstoreCore::canonicalizePath(const std::string& path)
{
    try {
        return fs::canonical(path).string();
    } catch (...) {
        // Fallback: manual normalization
        std::vector<std::string> parts;
        std::string current;
        for (size_t i = 0; i <= path.size(); ++i) {
            if (i == path.size() || path[i] == '/') {
                if (current == "..") {
                    if (!parts.empty())
                        parts.pop_back();
                } else if (current != "." && !current.empty()) {
                    parts.push_back(std::move(current));
                }
                current.clear();
            } else {
                current += path[i];
            }
        }
        std::string result = "/";
        for (size_t i = 0; i < parts.size(); ++i) {
            if (i > 0) result += "/";
            result += parts[i];
        }
        return result;
    }
}

// ============================================================================
// Command client callbacks
// ============================================================================

void NutstoreCore::onDaemonConnected()
{
    std::cerr << "nutstore: daemon connected, fetching sync roots..." << std::endl;
    clearAll();

    auto cmd = CommandClient::createCommand(
        [this](NutstoreCommand* c) { handleGetNsRootsResponse(c); },
        false, nullptr,
        COMMAND_GET_NS_ROOTS);
    m_commandClient.sendCommand(std::move(cmd));
}

void NutstoreCore::onDaemonDisconnected()
{
    std::cerr << "nutstore: daemon disconnected, clearing cache" << std::endl;
    clearAll();
}

void NutstoreCore::handleGetNsRootsResponse(NutstoreCommand* cmd)
{
    auto it = cmd->response.find(ARGUMENT_KEY_PATH);
    if (it == cmd->response.end() || it->second.empty()) {
        std::cerr << "nutstore: no sync roots found" << std::endl;
        return;
    }

    // Update root directories
    {
        std::unique_lock<std::shared_mutex> lock(m_rootsMutex);
        m_syncRoots.clear();
        for (auto& path : it->second) {
            if (!path.empty() && path[0] == '/') {
                std::string normalized = canonicalizePath(path);
                m_syncRoots.push_back(normalized);
                std::cerr << "nutstore: sync root: " << normalized << std::endl;
            }
        }
    }

    // Notify callbacks
    for (auto& cb : m_rootsChangedCallbacks) {
        cb();
    }

    // Start background scanning
    std::thread([this]() {
        auto roots = syncRoots();
        for (const auto& root : roots) {
            scanSyncDirectory(root);
        }
    }).detach();
}

void NutstoreCore::handleQueryStatResponse(NutstoreCommand* cmd)
{
    auto pathIt = cmd->commandArgs.find(ARGUMENT_KEY_PATH);
    if (pathIt == cmd->commandArgs.end() || pathIt->second.empty())
        return;

    std::string filePath = canonicalizePath(pathIt->second[0]);

    auto statIt = cmd->response.find("stat");
    if (statIt == cmd->response.end() || statIt->second.empty()) {
        // No status, remove from cache
        std::unique_lock<std::shared_mutex> lock(m_cacheMutex);
        m_statusCache.erase(filePath);
    } else {
        int statusCode = std::strtol(statIt->second[0].c_str(), nullptr, 10);
        std::unique_lock<std::shared_mutex> lock(m_cacheMutex);
        if (statusCode >= 0 && statusCode <= 3) {
            m_statusCache[filePath] = static_cast<SyncStatus>(statusCode);
        } else {
            m_statusCache.erase(filePath);
        }
    }

    // Remove from pending
    {
        std::lock_guard<std::mutex> lock(m_pendingMutex);
        m_pendingQueries.erase(filePath);
    }
}

// ============================================================================
// Input command server callbacks
// ============================================================================

void NutstoreCore::handleRefreshStat(InputCommand* cmd)
{
    auto pathIt = cmd->commandArgs.find(ARGUMENT_KEY_PATH);
    if (pathIt == cmd->commandArgs.end() || pathIt->second.empty())
        return;

    std::string filePath = canonicalizePath(pathIt->second[0]);
    if (!isInSyncDir(filePath))
        return;

    queryFileStatus(filePath);
}

void NutstoreCore::handleRefreshNsRoot(InputCommand* cmd)
{
    (void)cmd;
    std::cerr << "nutstore: received refresh_ns_root" << std::endl;
    clearAll();

    if (m_commandClient.isConnected()) {
        auto cmd2 = CommandClient::createCommand(
            [this](NutstoreCommand* c) { handleGetNsRootsResponse(c); },
            false, nullptr,
            COMMAND_GET_NS_ROOTS);
        m_commandClient.sendCommand(std::move(cmd2));
    }
}

// ============================================================================
// Background scanning
// ============================================================================

void NutstoreCore::scanSyncDirectory(const std::string& rootDir)
{
    if (!m_running)
        return;

    try {
        std::cerr << "nutstore: scanning: " << rootDir << std::endl;

        for (const auto& entry : fs::recursive_directory_iterator(rootDir)) {
            if (!m_running)
                break;

            try {
                std::string path = entry.path().string();
                if (entry.is_regular_file() || entry.is_directory()) {
                    queryFileStatus(canonicalizePath(path));
                }
            } catch (const fs::filesystem_error&) {
                // Skip inaccessible files
            }
        }
    } catch (const fs::filesystem_error& e) {
        std::cerr << "nutstore: scan error: " << e.what() << std::endl;
    }
}

void NutstoreCore::queryFileStatus(const std::string& filePath)
{
    {
        std::lock_guard<std::mutex> lock(m_pendingMutex);
        if (m_pendingQueries.count(filePath))
            return;
        m_pendingQueries.insert(filePath);
    }

    if (!m_commandClient.isConnected())
        return;

    auto cmd = CommandClient::createCommand(
        [this](NutstoreCommand* c) { handleQueryStatResponse(c); },
        false, nullptr,
        COMMAND_QUERY_STAT,
        ARGUMENT_KEY_PATH, filePath.c_str(),
        nullptr);

    m_commandClient.sendCommand(std::move(cmd));
}

// ============================================================================
// Cache management
// ============================================================================

void NutstoreCore::clearAll()
{
    {
        std::unique_lock<std::shared_mutex> lock(m_rootsMutex);
        m_syncRoots.clear();
    }
    clearStatusCache();
}

} // namespace nutstore
