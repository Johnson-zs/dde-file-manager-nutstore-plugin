#include "nutstore-menu-plugin.h"

#include <dfm-extension/menu/dfmextmenu.h>
#include <dfm-extension/menu/dfmextmenuproxy.h>
#include <dfm-extension/menu/dfmextaction.h>

#include <iostream>
#include <filesystem>

namespace fs = std::filesystem;

namespace nutstore {

// ============================================================================
// Command names
// ============================================================================

static const char* CMD_SHOW_PROPERTIES = "show_sync_folder_properties";
static const char* CMD_PUBLISH_OBJ = "publish_obj";
static const char* CMD_SHARE_BY_EMAIL = "share_by_email";
static const char* CMD_CREATE_SANDBOX = "create_sync_folder";
static const char* CMD_INVITE_FRIENDS = "invite_friends";
static const char* CMD_BROWSE_FILE_HISTORY = "browse_file_history";
static const char* CMD_UPLOAD_FILES = "upload_files";
static const char* ARG_KEY_PATH = "path";

// ============================================================================
// Constructor / Destructor
// ============================================================================

NutstoreMenuPlugin::NutstoreMenuPlugin()
    : DFMEXT::DFMExtMenuPlugin()
{
    registerInitialize([this](DFMEXT::DFMExtMenuProxy* proxy) {
        initialize(proxy);
    });
    registerBuildNormalMenu([this](DFMEXT::DFMExtMenu* main,
                                   const std::string& currentPath,
                                   const std::string& focusPath,
                                   const std::list<std::string>& pathList,
                                   bool onDesktop) {
        return buildNormalMenu(main, currentPath, focusPath, pathList, onDesktop);
    });
    registerBuildEmptyAreaMenu([this](DFMEXT::DFMExtMenu* main,
                                      const std::string& currentPath,
                                      bool onDesktop) {
        return buildEmptyAreaMenu(main, currentPath, onDesktop);
    });
}

NutstoreMenuPlugin::~NutstoreMenuPlugin() = default;

void NutstoreMenuPlugin::initialize(DFMEXT::DFMExtMenuProxy* proxy)
{
    m_proxy = proxy;
}

// ============================================================================
// Menu action factory
// ============================================================================

DFMEXT::DFMExtAction* NutstoreMenuPlugin::createMenuAction(
    const std::string& text,
    const std::string& icon,
    const std::string& command,
    const std::string& path) const
{
    auto action = m_proxy->createAction();
    action->setText(text);
    action->setIcon(icon);

    action->registerTriggered([command, path](DFMEXT::DFMExtAction*, bool) {
        auto& core = NutstoreCore::instance();
        if (core.isDaemonConnected()) {
            auto cmd = CommandClient::createCommand(
                nullptr, false, nullptr,
                command,
                ARG_KEY_PATH, path.c_str(),
                nullptr);
            core.commandClient().sendCommand(std::move(cmd));
        }
    });

    return action;
}

// ============================================================================
// Check if path has child sync roots
// ============================================================================

bool NutstoreMenuPlugin::hasChildSyncRoot(const std::string& path) const
{
    auto& core = NutstoreCore::instance();
    auto roots = core.syncRoots();
    std::string normalized = NutstoreCore::canonicalizePath(path);

    for (const auto& root : roots) {
        if (root.size() > normalized.size()
            && root.compare(0, normalized.size(), normalized) == 0
            && root[normalized.size()] == '/') {
            return true;
        }
    }
    return false;
}

// ============================================================================
// buildNormalMenu - file right-click menu
// ============================================================================

bool NutstoreMenuPlugin::buildNormalMenu(DFMEXT::DFMExtMenu* main,
                                         const std::string& currentPath,
                                         const std::string& focusPath,
                                         const std::list<std::string>& pathList,
                                         bool onDesktop)
{
    (void)onDesktop;
    (void)currentPath;

    // Only show for single selection
    if (pathList.size() != 1)
        return false;

    auto& core = NutstoreCore::instance();

    // Must be connected to daemon
    if (!core.isDaemonConnected())
        return false;

    std::string filePath = NutstoreCore::canonicalizePath(focusPath);
    bool isDir = fs::is_directory(filePath);

    // Create root menu item "Nutstore"
    auto rootAction = m_proxy->createAction();
    rootAction->setText("Nutstore");
    rootAction->setIcon("nutstore-small");

    auto submenu = m_proxy->createMenu();
    rootAction->setMenu(submenu);

    // Determine context
    std::string parentSyncRoot = core.findParentSyncRoot(filePath);

    // Lazy submenu creation (on hover)
    rootAction->registerHovered([this, filePath, isDir, parentSyncRoot](DFMEXT::DFMExtAction* action) {
        if (!action->menu()->actions().empty())
            return;

        if (parentSyncRoot.empty()) {
            // Outside any sync folder
            if (isDir) {
                // Sync Only for Me
                action->menu()->addAction(
                    createMenuAction("Sync Only for Me",
                                     "nutstore-package",
                                     CMD_CREATE_SANDBOX, filePath));

                // Sync with Friends
                action->menu()->addAction(
                    createMenuAction("Sync with Friends",
                                     "nutstore-group",
                                     CMD_INVITE_FRIENDS, filePath));
            }

            // Upload to Nutstore (for any file)
            action->menu()->addAction(
                createMenuAction("Upload to Nutstore",
                                 "nutstore-upload",
                                 CMD_UPLOAD_FILES, filePath));

        } else if (filePath == parentSyncRoot) {
            // Root directory of a sync folder
            // Properties
            action->menu()->addAction(
                createMenuAction("Properties",
                                 "nutstore-small",
                                 CMD_SHOW_PROPERTIES, filePath));

            // Sync with Friends
            action->menu()->addAction(
                createMenuAction("Sync with Friends",
                                 "nutstore-group",
                                 CMD_INVITE_FRIENDS, filePath));

        } else {
            // Inside a sync folder (not root)
            // Send by Email
            action->menu()->addAction(
                createMenuAction("Send by Email",
                                 "nutstore-email",
                                 CMD_SHARE_BY_EMAIL, filePath));

            // Get Share Link
            action->menu()->addAction(
                createMenuAction("Get Share Link",
                                 "nutstore-link",
                                 CMD_PUBLISH_OBJ, filePath));

            if (!isDir) {
                // Browse File History (files only)
                action->menu()->addAction(
                    createMenuAction("Browse File History",
                                     "nutstore-history",
                                     CMD_BROWSE_FILE_HISTORY, filePath));
            } else {
                // Sync with Friends (directories only)
                action->menu()->addAction(
                    createMenuAction("Sync with Friends",
                                     "nutstore-group",
                                     CMD_INVITE_FRIENDS, filePath));
            }
        }
    });

    main->addAction(rootAction);
    return true;
}

// ============================================================================
// buildEmptyAreaMenu - empty area right-click menu
// ============================================================================

bool NutstoreMenuPlugin::buildEmptyAreaMenu(DFMEXT::DFMExtMenu* main,
                                            const std::string& currentPath,
                                            bool onDesktop)
{
    (void)main;
    (void)currentPath;
    (void)onDesktop;

    // No empty area menu needed for nutstore
    return false;
}

} // namespace nutstore
