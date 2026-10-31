# UT3G A3.1 R4 无 UID 绑定固件

当前 Mac「UT3G 无UID固件生成器」使用的 R4 固件、对应自定义源码及独立重建流程。
源码重建必须与归档固件逐字节一致，否则构建命令报错，不交付另一份同名镜像。

## 固件身份

- 文件：`firmware/UT3G_R4_UNBOUND.bin`
- 大小：98,016 字节，固件槽 wrapper；不是 256 KiB 整片 Flash 镜像。
- SHA-256：`99db5e2ec62c2b24124385ca7cbab2f9dd63872f773b7c92cb0c483bbc129af4`
- 自定义 RAW 版本：`ffraw-a31-r4`，运行产品字符串：`custom ed4e39b7-CLEAN`。
- 无 UID 绑定；没有加入官方 `8516b768` 更新或新旧官方分支自动兼容功能。
- 不包含任何板级 config、整片 Flash 备份、客户 UID 或生产密钥。

## 从源码重建

需要 SDCC **4.6.0 #16555**（包括 sdas8051、sdobjcopy）、make 和 Python 3.10+。
本次验证环境为 macOS、Python 3.14；具体编译器信息记录在验证结果中。

```sh
python3 scripts/build_factory_front_a31.py --output build
cmp firmware/UT3G_R4_UNBOUND.bin build/UT3G_R4_UNBOUND.bin
shasum -a 256 firmware/UT3G_R4_UNBOUND.bin build/UT3G_R4_UNBOUND.bin
```

输出 `build/manifest.json`、`build/build.log`、RAW A24F、loader 和 wrapper。
构建目录必须不存在；再次验证可指定新的 `--output` 目录。
只使用上面的受验证入口；保留的上游 Makefile 还含历史研究目标，它们不属于本次交付。
所有构建操作均离线，不连接 USB，也不调用安装器。

## Mac 生成器

需要 Xcode 命令行工具。在仓库根目录运行：

```sh
zsh macos/build_app.sh
```

输出 `build/macos/UT3G 无UID固件生成器.app` 及 ZIP，支持 arm64/x86_64、macOS 12+。
构建脚本运行实际应用的导出入口并比较输出。应用只导出固定 R4 固件，不要求输入 UID，不刷写设备。

## 源码范围与二进制依赖

- `handmade/src/`：自定义 RAW 运行代码及所需头文件。
- `factory_front/`：自定义启动、模式切换和内嵌 RAW loader。
- `scripts/`：原有压缩、封装和布局检查；构建入口已移除机器绝对路径与单板完整镜像依赖。
- `vendor/factory251209_wrapper.bin`：原厂 251209 固件槽基线，构建时保留其原厂代码。
- `macos/`：无 UID 固件导出 App 源码。
- `verification/`：预先记录的验收条件、构建日志和实际重建结果。

厂商基线的 SHA-256 为 `25cc38014b7921309771ed2986c392ba2779c36aa7150a1add4ffd4c9982078b`。
**厂商原始源码不在仓库中**；这里提供的是自定义部分源码加二进制基线的可复现构建，不宣称整个固件均有源码。
来源详见 `PROVENANCE.md`。仓库仅供所有者私有归档，不授予第三方代码或厂商二进制的额外许可。

## 验证边界

2026-10-15 已独立重建并验证归档 wrapper 完全一致；干净 Git 导出副本和 Mac App 验证记录见 `verification/`。
要重复检查已暂存/提交的 Git 文件，运行 `zsh verification/verify_clean_export.sh`；它在新的临时目录重建，并保留路径和输出供核对。
这是构建和归档验收，没有新增硬件刷写、模型运行、Windows、热拔插或道路测试。
当前产物不承诺兼容要求 `8516b768` 的官方 nightly。固件槽不能直接当作整片镜像从地址0刷入。

## SP8516-R1 离线候选

与原版 R4 分开归档的固件侧适配源码和 BIN 位于 [`versions/sp8516-r1/`](versions/sp8516-r1/README.md)。该候选无需修改 SP/tinygrad。2026-10-31 已在一块 0FEE 底座完成 R1 刷写、冷启动核验及一分钟静态推理，见 [C3 Linux 本板工具与验证记录](versions/sp8516-r1/tools/c3-linux-0fee/README.md)。这不是通用或整车路用验收；不要把它与已归档 R4 混淆。
