#include <dfm-extension/dfm-extension.h>
#include <iostream>

#include "nutstore-core.h"
#include "nutstore-emblem-plugin.h"
#include "nutstore-menu-plugin.h"

static nutstore::NutstoreEmblemPlugin* g_emblemPlugin = nullptr;
static nutstore::NutstoreMenuPlugin* g_menuPlugin = nullptr;

extern "C" void dfm_extension_initialize()
{
    std::cerr << "nutstore: plugin initializing..." << std::endl;

    // Initialize the shared core (starts command client & input server)
    nutstore::NutstoreCore::instance().initialize();

    // Create plugin instances
    g_emblemPlugin = new nutstore::NutstoreEmblemPlugin();
    g_menuPlugin = new nutstore::NutstoreMenuPlugin();

    std::cerr << "nutstore: plugin initialized" << std::endl;
}

extern "C" void dfm_extension_shutdown()
{
    std::cerr << "nutstore: plugin shutting down..." << std::endl;

    delete g_menuPlugin;
    g_menuPlugin = nullptr;

    delete g_emblemPlugin;
    g_emblemPlugin = nullptr;

    // Shutdown shared core (stops command client & input server)
    nutstore::NutstoreCore::instance().shutdown();

    std::cerr << "nutstore: plugin shut down" << std::endl;
}

extern "C" DFMEXT::DFMExtEmblemIconPlugin* dfm_extension_emblem()
{
    return g_emblemPlugin;
}

extern "C" DFMEXT::DFMExtMenuPlugin* dfm_extension_menu()
{
    return g_menuPlugin;
}

// Window and File plugins not needed
// extern "C" DFMEXT::DFMExtWindowPlugin* dfm_extension_window() { return nullptr; }
// extern "C" DFMEXT::DFMExtFilePlugin* dfm_extension_file() { return nullptr; }
