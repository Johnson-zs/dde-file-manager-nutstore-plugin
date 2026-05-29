#ifndef NUTSTORE_CORE_H
#define NUTSTORE_CORE_H

#include "command-client.h"
#include "inputcmd-server.h"

#include <string>
#include <vector>
#include <unordered_map>
#include <shared_mutex>
#include <unordered_set>
#include <functional>

namespace nutstore {

/**
 * Shared core state for all nutstore plugins (emblem, menu)
 *
 * Singleton pattern: created on first use, destroyed on shutdown.
 * Manages command client, input server, sync root directories,
 * and file sync status cache.
 */
class NutstoreCore {
public:
    static NutstoreCore& instance();

    // Non-copyable
    NutstoreCore(const NutstoreCore&) = delete;
    NutstoreCore& operator=(const NutstoreCore&) = delete;

    /**
     * Initialize core (setup client/server, start threads)
     * Called from dfm_extension_initialize()
     */
    void initialize();

    /**
     * Shutdown core (stop threads, clean up)
     * Called from dfm_extension_shutdown()
     */
    void shutdown();

    // --- Sync root directory management ---

    /**
     * Get current sync root directories (thread-safe copy)
     */
    std::vector<std::string> syncRoots() const;

    /**
     * Find the sync root that contains the given path
     */
    std::string findParentSyncRoot(const std::string& path) const;

    /**
     * Check if path is inside any sync directory
     */
    bool isInSyncDir(const std::string& path) const;

    /**
     * Queue a status query when a sync item has not been resolved yet.
     */
    void ensureStatusQueried(const std::string& filePath);

    // --- Sync status cache ---

    enum class SyncStatus : int {
        UpToDate = 0,
        Syncing = 1,
        Locked = 2,
        ReadOnly = 3,
        WontSync = 4,
        Invalid = -1
    };

    /**
     * Get cached sync status for a file
     */
    SyncStatus getStatus(const std::string& filePath) const;

    /**
     * Set cached sync status for a file
     */
    void setStatus(const std::string& filePath, SyncStatus status);

    /**
     * Clear all cached statuses
     */
    void clearStatusCache();

    // --- Command sending ---

    /**
     * Get reference to command client for sending commands
     */
    CommandClient& commandClient();

    bool isDaemonConnected() const;

    // --- Path utilities ---

    static std::string canonicalizePath(const std::string& path);

    // --- Callback registration ---

    using RootsChangedCallback = std::function<void()>;
    void addRootsChangedCallback(RootsChangedCallback callback);

private:
    NutstoreCore();
    ~NutstoreCore();

    void onDaemonConnected();
    void onDaemonDisconnected();
    void handleGetNsRootsResponse(NutstoreCommand* cmd);
    void handleQueryStatResponse(NutstoreCommand* cmd);
    void handleRefreshStat(InputCommand* cmd);
    void handleRefreshNsRoot(InputCommand* cmd);

    void queryFileStatus(const std::string& filePath);
    void clearAll();

    // Sync root directories
    mutable std::shared_mutex m_rootsMutex;
    std::vector<std::string> m_syncRoots;
    std::vector<RootsChangedCallback> m_rootsChangedCallbacks;

    // File sync status cache
    mutable std::shared_mutex m_cacheMutex;
    std::unordered_map<std::string, SyncStatus> m_statusCache;

    // Pending query tracking
    std::mutex m_pendingMutex;
    std::unordered_set<std::string> m_pendingQueries;

    // Communication
    CommandClient m_commandClient;
    InputCommandServer m_inputServer;

    std::atomic<bool> m_initialized{false};
    std::atomic<bool> m_running{false};
};

/**
 * Get emblem icon name for a sync status
 */
inline const char* emblemName(NutstoreCore::SyncStatus status)
{
    switch (status) {
    case NutstoreCore::SyncStatus::UpToDate: return "emblem-nutstore-uptodate";
    case NutstoreCore::SyncStatus::Syncing:  return "emblem-nutstore-syncing";
    case NutstoreCore::SyncStatus::Locked:   return "emblem-nutstore-locked";
    case NutstoreCore::SyncStatus::ReadOnly: return "emblem-nutstore-readonly";
    default: return nullptr;
    }
}

} // namespace nutstore

#endif // NUTSTORE_CORE_H
