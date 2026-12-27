# 编译、测试和打包

## 环境

Windows x64，Visual Studio 2022 或 Build Tools 的「使用 C++ 的桌面开发」工作负载及 Windows SDK。发布验证使用 MSVC 19.43.34810。构建脚本通过 vswhere 查找工具链，使用静态运行库。离线测试脚本面向 PowerShell 7。打包需要 Python 3.10 或更新版本，只使用标准库。

已包含构建所需的 SafetyHook、Zydis、Astera Loader、Hub 与形态键系统的 ABI 头文件和游戏资源索引。编译不需要游戏目录、差分管理器源码或网络。

## 在仓库根目录编译

```powershell
.\build.cmd
```

构建生成 `build/WorldMakeover.dll` 与 `build/world_makeover_frame.dll`。主插件及其说明放入 `发布/nativePC/plugins/`，帧回调模块和许可放入 `发布/AsteraLoader/plugins/world_makeover_frame/`。使用 `.\build.cmd --test-only` 时只生成构建产物。脚本不会查找或写入真实游戏目录。

`src/Version.h` 中的三个数字决定平台显示、启动日志、文件属性和包名。更新版本时同步修改 `CHANGELOG.md` 的首条版本和日期。编译使用路径映射和可复现链接选项，尽量减少构建位置对产物的影响。不同编译器和 SDK 可能产生不同文件。

## 离线验证

```powershell
.\tools\test-offline.ps1
```

脚本在 `build/tests/WorldMakeover-Offline-<随机编号>` 内独立构建。可用 `-OutputRoot` 指定其他绝对路径。每次使用新目录并保留日志及示例 PNG，不读取游戏或个人预设。窗口测试使用隐藏窗口，不向桌面发送输入。

| 测试 | 验证内容 |
| --- | --- |
| test_upload_heap | DX12 设备预算、手动选档与回退 |
| test_npc_pose | 原生骨链与换装骨链的动作匹配 |
| test_npc_runtime | NPC 角色分派、单件重挂、网格边界、异常复核与冷却、Astera 帧订阅和退出 |
| test_npc_sync | 合成模型与差分预设，检查启动默认、同装实时显隐、写入重试和重启恢复 |
| test_peer_sync | 队友混搭、预设匹配和差分接口的逐件核验 |
| test_handler | 接待员 17 套衣装、两种模式切换、集会人员规则和界面布局 |
| test_outfits | 整套、混搭与配置回读 |
| test_wardrobe | 目标、部位与独立界面绘制 |
| test_peer_refresh | 模拟名册、跟随、恢复、快速切换、满员调度和共享模型的五部位恢复 |
| test_hub | ABI 注册、异常返回、页面布局与点击范围 |
| test_lifetime | 隐藏窗口、主题切换和销毁后重建 |

## 制作发布文件

在完成一次常规构建后执行以下命令。

```powershell
python -B .\tools\package.py
python -B .\tools\package.py --check
```

第一步更新 `发布/SHA256.txt` 并在 `build/release/` 创建安装 ZIP 和对应的 `SHA256SUMS-v<版本>.txt`。第二步只读检查版本、文件清单、许可原文、ZIP 内容和外部校验文件。可用 `--stage` 和 `--out` 指定输入和输出的绝对目录。

1.2.0 安装 ZIP 包含 `nativePC` 和 `AsteraLoader`。普通 Stracker 环境只需要前者。通过 Astera Loader 0.2.3 和 stracker_compat 启动时，两者都必须合并到游戏目录。配套模块使用加载器提供的 `al.frame` 回调，缺失时暂停 NPC 装配，避免影响 MHW DLSS 的帧更新校验。ZIP 不带加载器或超分插件。打包脚本发现额外配置、模型、日志或其他文件时会停止。源码仓库中的 `发布/SHA256.txt` 对应正式版的安装文件，从源码用不同工具链重建后可能变化。校验下载包请使用该版本 Release 附带的校验文件。

## 资源索引

预生成的 `Catalog.inc`、`ArmorIds.inc`、`NpcNames.inc` 随源码提供。`tools/make_catalog.py` 仅供维护前两张表时使用，需要自行准备相符版本的防具表和套装名称表。常规编译无需重新生成。
