---
name: k230-firmware-development
description: 维护 Labplus 1956 K230 eMMC Linux 固件、迁移 SDK 开发环境、修改驱动和设备树、验证 U-Boot、USB 复合设备与 BF3238，或排查构建及烧录问题时使用。
---

从 SDK 根目录开始。先读取 tools/1956/README.md、git status -su 和 git diff。保护已有修改、未跟踪的 Logo、补丁、genimage.cfg、初始化脚本和用户备份。不要以旧 worktree 替代当前工作目录。

运行 tools/1956/fw doctor 检查依赖、脚本和设备树补丁一致性。新环境先 configure 再 build。已有配置不要无故重置。禁止并发构建同一输出目录。DTS 修改同步根文件和 0006 补丁，使用 fw dts。U-Boot 修改使用 fw uboot。改内核补丁后重新解包该内核或换干净目录复现。保留构建日志。

交付前执行 fw verify，记录镜像和 DTB 摘要。不能仅凭 Logo 判断 Linux 启动。按 README 对照 UDC、PID、CDC、独立 U 盘、MTP、video1 和 LCD。调试只使用目标板，禁止同时挂载 p3。

仅当用户授权当前目标的覆盖操作、确认备份且安全弹出数据盘后才允许进入烧录流程。用应用工具 inspect、flash-devices、flash，失败先检查重枚举和写入阶段。重启后复测 info、应用和摄像头。迁移用 snapshot.sh 和 cache.sh，禁止携带用户备份、凭据和设备数据。
