# PRD: DDE File Manager 坚果云插件

## 目标

为 DDE 文件管理器开发坚果云(Nutstore)插件，移植自坚果云 Nautilus 插件。核心功能：
1. **文件同步状态角标** — 在坚果云同步目录内的文件图标上显示同步状态
2. **右键菜单扩展** — 在坚果云同步文件/目录上提供坚果云操作菜单

## 背景

坚果云已有 GNOME Nautilus 文件管理器插件（C/GLib 实现），通过 TCP(19080) 与坚果云守护进程通信查询文件同步状态，通过 UDP(19081) 接收守护进程的状态刷新通知。本任务将其移植为 DDE 文件管理器的 C++ 插件。

## 技术架构

### DFM 插件接口

使用 `libdfm-extension` 提供的 C++17 插件接口，需实现：
- **EmblemIcon Plugin** — 文件角标（替换 Nautilus 的 InfoProvider）
- **Menu Plugin** — 右键菜单（替换 Nautilus 的 MenuProvider）

### 通信协议（与坚果云守护进程）

坚果云守护进程通过两个端口通信：
1. **TCP 19080**（Command Client）— 插件向守护进程发送命令查询
2. **UDP 19081**（Input Command Server）— 守护进程向插件推送刷新通知

协议格式（文本行协议，`\n` 分隔，`done\n` 结束）：
```
<command_name>\n
<key1>\t<value1>\t<value2>\n
...
done\n
```

### 关键命令

| 命令 | 方向 | 参数 | 用途 |
|------|------|------|------|
| `get_ns_roots` | 插件→守护进程 | 无 | 获取同步根目录列表 |
| `query_stat` | 插件→守护进程 | `path` | 查询文件同步状态 |
| `refresh_stat` | 守护进程→插件(UDP) | `path` | 通知文件状态已变更 |
| `refresh_ns_root` | 守护进程→插件(UDP) | 无 | 通知根目录已变更 |
| `show_sync_folder_properties` | 插件→守护进程 | `path` | 显示同步文件夹属性 |
| `publish_obj` | 插件→守护进程 | `path` | 获取分享链接 |
| `share_by_email` | 插件→守护进程 | `path` | 邮件分享 |
| `create_sync_folder` | 插件→守护进程 | `path` | 仅自己同步 |
| `invite_friends` | 插件→守护进程 | `path` | 与朋友同步 |
| `browse_file_history` | 插件→守护进程 | `path` | 浏览文件历史 |
| `upload_files` | 插件→守护进程 | `path` | 上传文件 |

### 同步状态码

| 状态码 | 含义 | 角标名称 |
|--------|------|----------|
| 0 | 已同步 | nutstore-uptodate |
| 1 | 同步中 | nutstore-syncing |
| 2 | 已锁定 | nutstore-locked |
| 3 | 只读 | nutstore-readonly |

## 功能需求

### 1. 文件角标（EmblemIcon Plugin）

- 在坚果云同步目录内的文件上显示同步状态角标
- 角标位置：左下角（`BottomLeft`），与系统角标区分
- 连接守护进程后立即获取根目录，然后递归遍历所有同步目录对子文件批量查询状态
- 优先级：同步目录内文件初始显示为 syncing 角标，后台逐个查询后更新
- 收到 UDP `refresh_stat` 通知时刷新缓存
- 收到 UDP `refresh_ns_root` 通知时重新获取根目录并清除缓存
- **性能关键**：`locationEmblemIcons` 被高频调用，必须使用缓存，禁止在此接口做网络IO

### 2. 右键菜单（Menu Plugin）

菜单逻辑根据文件位置分为三类：

**场景 A：选中坚果云同步根目录**
- 同步文件夹属性 (Properties)
- 与朋友同步 (Sync with Friends)

**场景 B：选中同步目录内的子文件/目录**
- 如果是文件：
  - 邮件分享 (Send by Email)
  - 获取分享链接 (Get Share Link)
  - 浏览文件历史 (Browse File History)
- 如果是目录：
  - 邮件分享 (Send by Email)
  - 获取分享链接 (Get Share Link)
  - 与朋友同步 (Sync with Friends)

**场景 C：选中非同步目录内的文件夹**
- 仅自己同步 (Sync Only for Me)
- 与朋友同步 (Sync with Friends)

**场景 D：选中非同步目录内的文件（非文件夹）**
- 上传到坚果云 (Upload to Nutstore)

### 3. 空白区域右键菜单

- 不需要特殊处理

## 项目结构

```
dfm-extension-nutstore/
├── CMakeLists.txt
├── src/
│   ├── nutstore-plugin.cpp          # 元接口实现 (extern "C" 导出函数)
│   ├── nutstore-emblem-plugin.h     # 角标插件头文件
│   ├── nutstore-emblem-plugin.cpp   # 角标插件实现
│   ├── nutstore-menu-plugin.h       # 菜单插件头文件
│   ├── nutstore-menu-plugin.cpp     # 菜单插件实现
│   ├── command-client.h             # TCP 命令客户端
│   ├── command-client.cpp           # TCP 命令客户端实现
│   ├── inputcmd-server.h            # UDP 输入命令服务器
│   └── inputcmd-server.cpp          # UDP 输入命令服务器实现
├── icons/
│   └── hicolor/
│       ├── 16x16/apps/              # 菜单图标
│       ├── 64x64/apps/              # 应用图标
│       └── 64x64/emblems/           # 角标图标
└── debian/
    ├── changelog
    ├── compat
    ├── control
    └── rules
```

## 技术选型

- **语言**：C++17
- **线程**：`std::thread` + `std::mutex`（替代 GLib 的线程机制）
- **网络**：POSIX socket API（与原始插件一致，避免引入新依赖）
- **字符串**：`std::string`（替代 GLib 的 `gchar*`）
- **数据结构**：`std::unordered_map`（替代 GLib 的 `GHashTable`）
- **异步队列**：`std::queue` + `std::mutex` + `std::condition_variable`（替代 `GAsyncQueue`）
- **路径规范化**：`std::filesystem::canonical`（替代自定义 `canonicalize_path`）

## 构建与安装

- CMake 构建系统
- 依赖：`libdfm-extension-dev`
- 安装路径：`/usr/lib/<arch>/dde-file-manager/plugins/extensions/`
- Debian 打包

## 约束

- 必须使用 `extern "C"` 导出函数
- 必须使用回调注册机制（非虚函数继承）
- 角标接口必须缓存，禁止同步IO
- 菜单子项使用延迟创建（hovered 回调中）
- 角标图标安装到 Freedesktop 图标主题目录
