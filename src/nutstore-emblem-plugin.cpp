#include "nutstore-emblem-plugin.h"

#include <dfm-extension/emblemicon/dfmextemblem.h>
#include <dfm-extension/emblemicon/dfmextemblemiconlayout.h>

namespace nutstore {

NutstoreEmblemPlugin::NutstoreEmblemPlugin()
    : DFMEXT::DFMExtEmblemIconPlugin()
{
    registerLocationEmblemIcons([this](const std::string& filePath, int systemIconCount) {
        return locationEmblemIcons(filePath, systemIconCount);
    });
}

NutstoreEmblemPlugin::~NutstoreEmblemPlugin() = default;

DFMEXT::DFMExtEmblem NutstoreEmblemPlugin::locationEmblemIcons(
    const std::string& filePath, int systemIconCount) const
{
    DFMEXT::DFMExtEmblem emblem;

    if (systemIconCount >= 4)
        return emblem;

    auto& core = NutstoreCore::instance();
    const std::string normalizedPath = NutstoreCore::canonicalizePath(filePath);

    // Quick check: is file in a sync directory?
    if (!core.isInSyncDir(normalizedPath))
        return emblem;

    // Look up cached status
    auto status = core.getStatus(normalizedPath);

    // Fix: unknown state should trigger an async query instead of showing a misleading syncing emblem.
    if (status == NutstoreCore::SyncStatus::Invalid) {
        core.ensureStatusQueried(normalizedPath);
        return emblem;
    }

    // Create emblem
    const char* icon = emblemName(status);
    if (icon) {
        std::vector<DFMEXT::DFMExtEmblemIconLayout> layouts;
        layouts.emplace_back(
            DFMEXT::DFMExtEmblemIconLayout::LocationType::BottomLeft,
            std::string(icon)
        );
        emblem.setEmblem(layouts);
    }

    return emblem;
}

} // namespace nutstore
