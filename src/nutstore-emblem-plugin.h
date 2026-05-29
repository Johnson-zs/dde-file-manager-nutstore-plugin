#ifndef NUTSTORE_EMBLEM_PLUGIN_H
#define NUTSTORE_EMBLEM_PLUGIN_H

#include <dfm-extension/emblemicon/dfmextemblemiconplugin.h>
#include "nutstore-core.h"

namespace nutstore {

/**
 * EmblemIcon Plugin - displays sync status emblems on files
 *
 * Delegates all state management to NutstoreCore.
 * locationEmblemIcons() only does a cache lookup.
 */
class NutstoreEmblemPlugin : public DFMEXT::DFMExtEmblemIconPlugin {
public:
    NutstoreEmblemPlugin();
    ~NutstoreEmblemPlugin();

    DFMEXT::DFMExtEmblem locationEmblemIcons(
        const std::string& filePath, int systemIconCount) const DFM_FAKE_OVERRIDE;
};

} // namespace nutstore

#endif // NUTSTORE_EMBLEM_PLUGIN_H
