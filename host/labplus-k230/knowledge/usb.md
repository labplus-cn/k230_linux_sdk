# 传输与恢复

ADB 为默认控制通道。CDC 使用 --port COM91 或 --port /dev/ttyACM0，115200，独占空闲的 root getty。Windows 端口号会变化。登录失败先确认当前固件账户，禁止尝试密码。Windows 原生开发时不需要 USBIPD。

MTP 是文件传输协议，资源管理器中的 k230_linux/Share 对应 /root/share。K230_1956 是独立 FAT32 U 盘。把 pack 生成的完整文件复制到 Share 或 U 盘根目录，保持原名。U 盘复制完成必须先在电脑端安全弹出。通过 ADB 或 CDC 执行 import mtp 或 import disk 并提供完整 SHA256。导入成功再 run。设备从不自动运行盘上的文件。

若 Windows 报未知设备、描述符读取失败，先检查数据线、供电、同一烧录口和枚举状态。断电重连后重新检查 devices。BootROM 只会出现在 flash-devices。不要为正常模式的复合设备整体替换驱动。烧录步骤见 README。
