cmake_minimum_required(VERSION 3.10)
project(dfm-extension-nutstore VERSION 0.1.0 LANGUAGES CXX)

set(CMAKE_CXX_STANDARD 17)
set(CMAKE_CXX_STANDARD_REQUIRED ON)

# 查找依赖
find_package(dfm-extension REQUIRED)
find_package(Threads REQUIRED)

# 源文件
set(SRCS
    src/nutstore-plugin.cpp
    src/nutstore-core.cpp
    src/nutstore-emblem-plugin.cpp
    src/nutstore-menu-plugin.cpp
    src/command-client.cpp
    src/inputcmd-server.cpp
)

# dfm-extension cmake config uses include_directories, so variables are set after find_package
# dfm-extension_INCLUDE_DIR and dfm-extension_LIBRARIES

# 构建共享库
add_library(${PROJECT_NAME} SHARED ${SRCS})

# 包含目录
target_include_directories(${PROJECT_NAME}
    PRIVATE
        ${dfm-extension_INCLUDE_DIR}
        ${CMAKE_SOURCE_DIR}/src
)

# 链接库
target_link_libraries(${PROJECT_NAME}
    PUBLIC
        ${dfm-extension_LIBRARIES}
        Threads::Threads
)

# 安装配置
include(GNUInstallDirs)
if(NOT DEFINED LIB_INSTALL_DIR)
    set(LIB_INSTALL_DIR ${CMAKE_INSTALL_FULL_LIBDIR})
endif()

if(NOT DEFINED DFM_EXT_PLUGIN_DIR)
    set(DFM_EXT_PLUGIN_DIR ${LIB_INSTALL_DIR}/dde-file-manager/plugins/extensions)
endif()

# 安装插件
install(TARGETS ${PROJECT_NAME}
    LIBRARY DESTINATION ${DFM_EXT_PLUGIN_DIR}
)

# 安装图标到系统图标目录
install(DIRECTORY icons/
    DESTINATION ${CMAKE_INSTALL_FULL_DATADIR}/icons
)
