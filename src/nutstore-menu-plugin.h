#ifndef NUTSTORE_MENU_PLUGIN_H
#define NUTSTORE_MENU_PLUGIN_H

#include <dfm-extension/menu/dfmextmenuplugin.h>
#include <dfm-extension/menu/dfmextaction.h>
#include "nutstore-core.h"

namespace nutstore {

/**
 * Menu Plugin - adds nutstore context menu items
 *
 * Menu layout depends on whether the selected file is:
 * - A sync root directory
 * - Inside a sync directory (file vs directory)
 * - Outside any sync directory (directory vs file)
 */
class NutstoreMenuPlugin : public DFMEXT::DFMExtMenuPlugin {
public:
    NutstoreMenuPlugin();
    ~NutstoreMenuPlugin();

    void initialize(DFMEXT::DFMExtMenuProxy* proxy) DFM_FAKE_OVERRIDE;
    bool buildNormalMenu(DFMEXT::DFMExtMenu* main,
                         const std::string& currentPath,
                         const std::string& focusPath,
                         const std::list<std::string>& pathList,
                         bool onDesktop) DFM_FAKE_OVERRIDE;
    bool buildEmptyAreaMenu(DFMEXT::DFMExtMenu* main,
                            const std::string& currentPath,
                            bool onDesktop) DFM_FAKE_OVERRIDE;

private:
    /**
     * Check if path has a child sync root
     */
    bool hasChildSyncRoot(const std::string& path) const;

    /**
     * Create a menu action for a command
     */
    DFMEXT::DFMExtAction* createMenuAction(
        const std::string& text,
        const std::string& icon,
        const std::string& command,
        const std::string& path) const;

    DFMEXT::DFMExtMenuProxy* m_proxy{nullptr};
};

} // namespace nutstore

#endif // NUTSTORE_MENU_PLUGIN_H
