# UT3G SP8516-R1 无UID固件：可构建源码

本目录存放基于A3.1 R4的固件侧适配 `ffraw-sp8516-r1`。没有SP/tinygrad源码修改；USB产品名 `custom 8516b768-CLEAN` 是兼容标识，不是该候选实际源码SHA，也不表明该固件为官方原版。

- 现成BIN：`firmware/UT3G_SP8516_UNBOUND_R1.bin`，98,016字节。
- SHA-256：`df52de4e874a2fc4063b83f4228182013f01f86aacd820243f777d8304755a3a`。
- 对照R4：`reference/R4.bin`，SHA-256 `99db5e2ec62c2b24124385ca7cbab2f9dd63872f773b7c92cb0c483bbc129af4`。
- 固件无UID绑定；此处不包含任何本板config、整片备份或密钥。
- 适配目标：SP master `a06366ce9246962f313380e4ebe15955e720e7a5`，tinygrad `92b742f711c7d216fd3ed7a46a30a959e3c43bd4`。未来SP版本可能更改协议或固件版本要求。

## 完整构建

需要Python 3.10+、SDCC 4.6.0 #16555（含sdas8051、sdobjcopy）、make和POSIX shell；已验证环境为macOS，Windows原生构建未验证。固件是已编译的，使用现成BIN不需要SDCC。

```sh
python3 build.py
cmp candidate/UT3G_SP8516_UNBOUND_R1_OFFLINE.bin firmware/UT3G_SP8516_UNBOUND_R1.bin
shasum -a 256 candidate/UT3G_SP8516_UNBOUND_R1_OFFLINE.bin
```

必须比较并确认上述固定SHA；若不同，不能称为相同构建。`build.py`会重新生成loader的长度/CRC常量。源码和打包脚本在 `source/`，两份必需二进制参考在 `reference/`。本目录不需要外部Git仓库或本机绝对路径。

ASMedia原厂USB4/Native主体以 `reference/factory.bin` 二进制复用；厂商原始C源码不包含在本仓库。不要把这份组合产物描述为全部拥有原厂源码或额外再分发许可。

## 验证状态

`verification/` 是此前离线协议、8051和启动回放的结果摘要；本次在全新无Git目录重建并与BIN逐字节一致。此目录不包含那些测试的全部仿真环境，不能仅凭摘要声称在新设备实机测试过。

R1为**尚未实机验收的候选固件**。历史UT3G C0电源状态曾返回全零，真实INA231/GPIO布线、电压和模型运行、Windows、热拔插均需核对。不能将模型注入电压当实测。wrapper不是整片Flash，不能从地址0直接覆盖；必须使用支持本候选且绑定当前板备份的安装流程。

## 2026-10-31 本板刷写工具和验证记录

已归档 [C3 Linux 0FEE 工具](tools/c3-linux-0fee/README.md)：完整 Flash 三读备份、USB BOT/SPI 差异刷写、断电后运行身份/完整三读核验和一分钟离线相机模型测试。仅支持脚本固定绑定的板与源镜像；不包含任何整片备份、车辆参数或校准数据。

以上“尚未实机验收”的文字描述的是 2026-10-27 归档时状态。新记录只证明一块 0FEE 底座上完成所列短时静态测试，不代表通用硬件、Windows、耐久或整车控制已通过。
