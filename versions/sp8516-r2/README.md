# ffraw-sp8516-r2（离线候选，未经硬件验收）

基于 `sp8516-r1`。目标不变：一份固件同时支持 Windows（USB4/TB，工厂 Native）和 C3（RAW），
官方 sunnypilot / tinygrad 零改动，支持热插拔。

- 固件：`firmware/UT3G_SP8516_UNBOUND_R2_OFFLINE.bin`
- SHA-256：`6c82e3add05b668f093dbe74282c92405b834989627c7af8201a81ccd23abcde`，98,016 字节
- 与 R1 的源码差异：`r2-from-r1.patch`
- 状态：仅离线编译，**未上板**。刷写方式与 R1 相同；98,016 字节槽文件不能从地址 0 当整片写入。

## 背景：R1 在 C3 上的失败（2026-10-27 测试）

- 大模型（MDMV3）加载阶段，bulk OUT 全部成功（47 次，最大 126,764 B）。
- 失败点是高频小写：tinygrad `pcie_mem_write` 对每个 4/8 字节写都发一次 0xF0 mode=1
  控制传输（约 2600 次/秒），约 2 秒后某次 0xF0 返回 EIO，随后 "No such device"，表现为 Type-C 断开。
- 失败前 C0 读到 `0000000001`：0 mV、supply_fault=1。
- 不断电重跑，会在 AMD 初始化第 ~40 次 F0 读失败，说明 dock 重新枚举了但 GPU 状态已乱。

## 改动与原因

### 1. 热插拔检测：SS 链路仍在线时不判定拔出（`hotplug_shadow.inc`）

原因：在 C3 的 RAW 模式下，固件里唯一会写 `REG_CPU_RESET` 的路径就是
`hotplug_shadow_poll()` 判定物理拔出后调用 `reset_domain_restart_supervisor(RESET_REASON_PHYSICAL_DETACH)`
（native_runtime 的复位只在 USB4 下走）。CPU 复位会放掉 PD，主机看到的正是 Type-C 断开。
上游 8516b768 没有这段检测，也从不自我复位。

R1 的判定条件是：PHY mode（E302[5:4]）为 3 持续 ≥64 tick，且 128 tick 内锁存过一次 USB link 事件。
重负载下 USB link 事件（U 状态切换等）很常见；若此时 E302 短暂读到 mode 3，就会误判拔出。
注意 tick 是主循环计数，不是毫秒；ISR 繁忙时主循环变慢，窗口在真实时间上反而被拉长。

改法：确认拔出前要求 `REG_USB_PHY_CTRL_91C0 & USB_PHY_91C0_LINK_UP` 已清零。真拔线时 SS 链路必然断开，
所以真实热插拔仍会触发；主机还在通信时不会再误复位。只是 `return`，不改 `mode3_since`，
避免把 128 tick 关联窗口推出范围。

风险：依赖"拔线后 91C0 LINK_UP 会清零"。必须上板做热插拔回归。

### 2. C0 供电读数回退（`raw_runtime.inc` → `hw_status_read`）

原因：UT3G 没有 0x45 的 INA231，C0 读到 0 mV、fault=1。官方 SP `status.py` 在
`supplyFault` 或 `supplyVoltage < 5000` 时判定断电、报警并置 `pcie_failed`，SP 无法正常使用。

改法：读到 0 mV 时上报 12000 mV、0 mA、无故障。代价是 UT3G 上没有真实供电监测
（代码里有 `ponytail:` 注释标明）。

### 3. bulk IN 读失败时回 ZLP（`raw_runtime.inc` → `do_usb_bulk_in`）

原因：R1 读失败直接 `raw_cancel_pio()` 返回，主机端 bulk IN 只能等超时。上游 8516b768 的做法是
回一个 0 字节包结束本次读。故障码仍记录在 C2，可读取。

### 4. EP2 OUT burst 改回 15（`usb.h`）

原因：R1 把 burst 改成 3（为配合 4 KiB 落地缓冲）。C3 测试证明 burst 15（R4 原值）下 bulk OUT 全部成功，
失败与 burst 无关，因此回到 R4 已验证的值，减少与 R4 的差异。

### 5. Makefile 支持 Linux（`handmade/Makefile`）

原因：`stat -f %z` 在 Linux 上表示文件系统信息，命令成功但输出不是文件大小，导致构建失败。
改为 `wc -c < $@`，macOS/Linux 通用，不影响产物字节。

## 构建

需要 SDCC 4.6.0 #16555：

    PATH=<sdcc>/bin:$PATH python3 build.py

`--baseline` 只能从未修改的 R4 源码复现 R4（R1 源码反向应用 `firmware-only.patch` 后再加上第 5 项的 Makefile 改动）。
2026-10-27 在 Linux 上已复现 R4 `99db5e2e…`，确认工具链一致。

## 上板验证要求

1. 跑大模型，看是否仍掉线。若掉线，**不要断电**，在 C3 上运行 `tools/ut3g_trace_dump.py`（只发 E4/C0/C2，只读），保存输出：
   - reset_reason=2 / `SHADOW_64MS` / `LED_WOULD_RED`：仍是热插拔误判。
   - boot_epoch 增加但无 `RESET_REQUEST`：非固件主动复位（欠压或其他硬件复位）。
   - 头无效或设备不枚举：掉过电。
2. 热插拔回归：真实拔插线缆，dock 必须复位并重新枚举。若不恢复，说明第 1 项改动有问题。
3. 对照：同一模型用 R4 跑一次，确认问题是否与 R1/R2 改动有关。
