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

    // Quick check: is file in a sync directory?
    if (!core.isInSyncDir(filePath))
        return emblem;

    // Look up cached status
    auto status = core.getStatus(filePath);

    // If not cached, show syncing and trigger background query
    if (status == NutstoreCore::SyncStatus::Invalid) {
        status = NutstoreCore::SyncStatus::Syncing;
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
