#include "nutstore-menu-plugin.h"

#include <dfm-extension/menu/dfmextmenu.h>
#include <dfm-extension/menu/dfmextmenuproxy.h>
#include <dfm-extension/menu/dfmextaction.h>

#include <iostream>
#include <sys/stat.h>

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

    action->registerTriggered([text, command, path](DFMEXT::DFMExtAction*, bool) {
        auto& core = NutstoreCore::instance();
        std::cerr << "nutstore: menu triggered: " << text
                  << " command=" << command
                  << " path=" << path << std::endl;
        if (core.isDaemonConnected()) {
            auto cmd = CommandClient::createCommand(
                nullptr, false, nullptr,
                command,
                ARG_KEY_PATH, path.c_str(),
                nullptr);
            core.commandClient().sendCommand(std::move(cmd));
        } else {
            std::cerr << "nutstore: menu command skipped because daemon is disconnected" << std::endl;
        }
    });

    return action;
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
    struct stat st;
    bool isDir = (stat(filePath.c_str(), &st) == 0 && S_ISDIR(st.st_mode));

    // Create root menu item "Nutstore"
    auto rootAction = m_proxy->createAction();
    rootAction->setText("Nutstore");
    rootAction->setIcon("nutstore-small");

    auto submenu = m_proxy->createMenu();
    rootAction->setMenu(submenu);

    const std::string parentSyncRoot = core.findParentSyncRoot(filePath);

    // Fix: create submenu entries during menu construction so DFM binds them to a valid scene.
    if (parentSyncRoot.empty()) {
        if (isDir) {
            submenu->addAction(createMenuAction("Sync Only for Me",
                                                "nutstore-package",
                                                CMD_CREATE_SANDBOX,
                                                filePath));
            submenu->addAction(createMenuAction("Sync with Friends",
                                                "nutstore-group",
                                                CMD_INVITE_FRIENDS,
                                                filePath));
        }

        submenu->addAction(createMenuAction("Upload to Nutstore",
                                            "nutstore-upload",
                                            CMD_UPLOAD_FILES,
                                            filePath));
    } else if (filePath == parentSyncRoot) {
        submenu->addAction(createMenuAction("Properties",
                                            "nutstore-small",
                                            CMD_SHOW_PROPERTIES,
                                            filePath));
        submenu->addAction(createMenuAction("Sync with Friends",
                                            "nutstore-group",
                                            CMD_INVITE_FRIENDS,
                                            filePath));
    } else {
        submenu->addAction(createMenuAction("Send by Email",
                                            "nutstore-email",
                                            CMD_SHARE_BY_EMAIL,
                                            filePath));
        submenu->addAction(createMenuAction("Get Share Link",
                                            "nutstore-link",
                                            CMD_PUBLISH_OBJ,
                                            filePath));

        if (!isDir) {
            submenu->addAction(createMenuAction("Browse File History",
                                                "nutstore-history",
                                                CMD_BROWSE_FILE_HISTORY,
                                                filePath));
        } else {
            submenu->addAction(createMenuAction("Sync with Friends",
                                                "nutstore-group",
                                                CMD_INVITE_FRIENDS,
                                                filePath));
        }
    }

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
