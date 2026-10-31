# C3 Linux R1 备份、刷写及核验工具（0FEE 实测快照）

本目录归档 2026-10-31 实际用于 UT3G `AAAABBBC0FEE` 的工具。执行端是 C3 Linux，Mac 只负责 SSH、传文件及独立核对备份。没有使用 Windows ASMedia 工具，没有重新编译 R1。

**这是本板限定的可审查工具快照，不是通用刷写器。** 原厂序列号、Flash UID、源镜像/目标哈希及允许修改扇区均固定，其他底座或已改变的镜像会被拒绝。当前本板已经运行 R1，直接重跑原厂→R1 刷写也会拒绝；不要删除检查来强行复用。

## 内容与依赖

| 文件 | 用途 |
| --- | --- |
| `backup.py` | 暂停并恢复 comma.service，完整读取 Flash 三次，零持久写入 |
| `native_transport.py` | 原厂 2065:2463 BOT/usbfs E4/E5 寄存器通路，无独立刷写入口 |
| `spi_core.py` | SPI NOR 读取、差异扇区擦写及保护/寄存器恢复 |
| `flash_r1.py`、`plan.json` | 绑定本板备份的原厂→R1 差异写入 |
| `pkg/`、`verify_after_cold.py` | RAW 模式冷启动后 R1 描述符、UID及完整三读核验 |
| `bench60.py`、`model_check60.py` | 本次所用的一分钟离线真实相机/模型验证 |
| `check_package.py` | 不访问硬件的文件、依赖和固件哈希检查 |
| `verification/hardware-result.json` | 已完成实机操作的精简结果，未包含私有备份 |

备份、刷写和核验使用 Python 标准库及 Linux `systemctl`、`fuser`、usbfs，需要 sudo。离线模型测试另外依赖设备已安装的 openpilot、numpy、相机/GPU运行环境及 `/usr/local/venv/bin/python`。该测试固定要求源码提交 `843dafca1098e80cdc44544c7578944ec886dd07`；工具中记录了原验证路径，不代表支持任意 fork。

现成 R1 BIN 复用本目录上两级的 `firmware/UT3G_SP8516_UNBOUND_R1.bin`，无需 SDCC：

- 大小：98,016 B，属于固件槽，不是整片 Flash。
- SHA-256：`df52de4e874a2fc4063b83f4228182013f01f86aacd820243f777d8304755a3a`。

## 原实机流程

以下命令说明已执行的方法。必须先核对当前板、停车/offroad、未接管、无点火/控制输出，以及相机/GPU和USB无其他使用者；不要伪造参数绕过门槛。禁止使用 `python -O`，这些快照脚本使用 assert 检查身份和状态。

1. 保持仓库目录结构，复制整个仓库到 C3，例如 `/data/ut3g-r4-unbound-firmware`。先在 Mac 或 C3 做文件检查：

   ```sh
   cd versions/sp8516-r1/tools/c3-linux-0fee
   python3 check_package.py --report /tmp/ut3g-r1-package-check.json
   ```

2. 备份阶段要求 comma.service 原本 active；`backup.py` 会暂时停止服务，完成读取并恢复服务：

   ```sh
   sudo python3 backup.py
   ```

   输出 `backup-verified/full-0.bin`、`full-1.bin`、`full-2.bin`，均为 262,144 B，须三份相同，并复制到另一台电脑独立核对。它们包含本板配置，是私有恢复资料，**不要提交到 GitHub**。

3. 只在本板/源镜像与计划全部匹配后停止服务，并通过独立 systemd 任务写入。把下面路径替换为仓库的实际绝对路径；每次操作使用新的任务/证据目录，不覆盖旧结果：

   ```sh
   sudo systemctl stop comma.service
   sudo systemd-run --unit=ut3g-0fee-r1-once --property=Type=oneshot \
     /usr/local/venv/bin/python \
     /data/ut3g-r4-unbound-firmware/versions/sp8516-r1/tools/c3-linux-0fee/flash_r1.py --write
   sudo journalctl -u ut3g-0fee-r1-once --no-pager
   ```

   `flash_r1.py` 会再三读当前完整镜像，检查 UID/JEDEC/源哈希及计划。目标为：

   ```python
   target = source[:0x100] + R1_wrapper + source[0x17FE0:]
   ```

   只写扇区 `23,15,14,13,11,10,7,0`，启动入口所在的扇区 0 最后写；逐扇区核验，最后再三次整片核验。无擦写自动重试，保留本板 config/序列号和尾区。未传 `--write` 时只执行预检并生成独立 `r1-preflight/` 记录。

4. 必须确认 `r1-write/result.json` 是 `WRITTEN_TRIPLE_VERIFIED_PENDING_ACTIVATION` 且 `restored=true` 后，才同时断开底座外部电源和 USB，等待约 10 秒后重接。保持 comma.service inactive，执行：

   ```sh
   sudo python3 verify_after_cold.py
   ```

   检查 5000 Mbps、RAW alt0 OUT bMaxBurst=3（R1特征）、同板 UID及三次完整 Flash 哈希。单看 `custom 8516b768-CLEAN` 不能区分 R1/R2。验证失败时不要启动 GPU 测试或自动重刷，先保留日志。工具没有“强制继续”参数。

5. 核验通过后恢复服务：

   ```sh
   sudo systemctl start comma.service
   ```

   如需复现已执行的一分钟静态推理，将 `bench60.py` 和 `model_check60.py` 复制到全新 `/data/r1-0fee-60s-20261031/`，确认 `run/` 不存在。已有结果必须保留；后续改用新的 BASE/OUT 路径，不能覆盖本轮证据。停车/offroad、Panda noOutput、无点火/无控制且设备独占后：

   ```sh
   cd /data/openpilot
   source ./launch_env.sh
   sudo --preserve-env=PATH,PYTHONPATH,SUNNYPILOT_HARDWARE_PROFILE,HOME \
     /usr/local/venv/bin/python /data/r1-0fee-60s-20261031/bench60.py
   ```

   外层调用现有 onroad 电源策略及 CPU 在线守护，内层以 comma 用户启动正式 camerad 和 stock modeld --demo，不启动 CAN/车辆控制进程，结束恢复电源策略及临时参数。该工具不能制造真正的整车 onroad 验收。

## 本板已验证结果

- 原厂 serial：`AAAABBBC0FEE`；Flash UID：`4250304833343816113545184c028278`。
- JEDEC `854012`，容量 256 KiB，保护状态 `1c0020`。
- 原厂整片 SHA-256：`016df119f42ccb841745ba7d3eece73bbf538fff7e7f3113e72ec794d04316bb`。
- 本板 R1 整片 SHA-256：`eb656815787ee0a3dfa844879c55134d58ccea339a8f49bd57dc7c164e5fb525`。
- 写前、写后、物理断电重接后均三读一致；写后三读另由 Mac 独立核对。
- 静态推理 60.013 s、1200 帧 big、受检数值全部有限、19.9956 Hz、无回退；模型/相机退出码均 0。
- 执行 P50/P95/max 35.513/35.856/38.368 ms；frameId 有 3 次跳号；demo 缺完整校准链，valid=0。

这是一个板和一次短时测试的证据，不覆盖整车控制、参考精度、耐久、Windows、所有显卡或热插拔。曾出现初始化/传输异常，单次通过不能证明问题全部解决。

## 恢复资料及发布边界

完整原厂备份、写入镜像、日志原件、CarParams/校准数据不在公开仓库中。脚本没有完整恢复命令；“保留原厂镜像可用于恢复”不等于本次已验证恢复操作。发生部分写入或核验失败时，保留本板备份和任务记录，禁止盲目重试，可能需要外部 SPI 编程器。

整理时移除了未使用的 R2 整片刷写入口和旧打包函数，RAW 核验与原厂刷写各自保留当时使用的 SPI 引擎，避免改变读写分块行为；保留原有身份、状态及写入检查。本次发布只做包完整性/本地依赖检查，没有为了发布再次刷写设备。公开结果由此前实际操作记录精简而来，不包含整片镜像。
