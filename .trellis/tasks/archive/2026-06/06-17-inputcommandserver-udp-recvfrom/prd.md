# PRD: 修复 InputCommandServer UDP recvfrom 阻塞导致进程无法退出

## 背景

在未安装坚果云的环境中安装此插件后，进程退出时偶尔阻塞在 `pthread_join`，堆栈显示死锁在 `NutstoreCore::~NutstoreCore() → shutdown() → InputCommandServer::stop() → thread::join()`。

## 根因分析

`InputCommandServer::serverThread()` 中 `recvfrom()` 没有设置 `SO_RCVTIMEO`，导致无限阻塞。

`stop()` 的唤醒机制（发送 dummy UDP 包）存在竞态：线程在内层循环中，每次 `recvfrom()` 返回错误后 `close(sock)` 再重新创建 socket。如果 dummy 包发送时没有 socket 绑定在 19081 端口上，包丢失，线程重新阻塞。

## 修复方案

在 `inputcmd-server.cpp` 的 `serverThread()` 中，给 UDP socket 加上 `SO_RCVTIMEO`（已有 `SO_SNDTIMEO`，补充 `SO_RCVTIMEO`）。

**改动范围：** `src/inputcmd-server.cpp` 第 185-186 行附近，加一行 `setsockopt(SO_RCVTIMEO)`。

## 验证

- 在无坚果云环境下安装插件，启动 dde-file-manager 后退出，不应阻塞
- `shutdown()` 日志应正常输出 "nutstore: core shutdown"
- 有坚果云环境下功能不受影响（UDP 消息仍能正常接收）
