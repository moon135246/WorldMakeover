# 外观管理器 · 第三方署名与参考

Copyright (c) 2026 明月别枝(moon)

World Makeover 的原创代码和文档采用 GPL-3.0-only（仅限 GNU GPL 第 3 版）。下列组件和资料保留各自许可。表中的 MIT 许可仅说明所用版本的授权。

## 随源码或程序提供的组件

| 组件 | 用途 | 许可原文 |
| --- | --- | --- |
| [Astera Loader](https://github.com/wowo-dot/AsteraLoader) | 可选帧更新适配器使用的 API 1.8 头文件 | [MIT](third_party/al/LICENSE)，随适配器附 LICENSE.AsteraLoader.txt |
| [SafetyHook 0.7.0](https://github.com/cursey/safetyhook/tree/19223663fb8a573253ffb2e82da87cc354bf5c16) | x64 函数挂接 | [Boost Software License 1.0](licenses/LICENSE.SafetyHook) |
| [Zydis 4.1.0](https://github.com/zyantific/zydis/tree/569320ad3c4856da13b9dbf1f0d9e20bda63870e) | SafetyHook 使用的指令解码库 | [MIT](licenses/LICENSE.Zydis) |
| [Zycore](https://github.com/zyantific/zycore-c/tree/74620eefd233bec20daeb66e78e744ff06e273b7) | 随 Zydis 合并源码提供 | [MIT](licenses/LICENSE.Zycore) |
| [ArmorVariantManager-World](https://github.com/moon135246/ArmorVariantManager-World) | 中文套装目录来源，角色识别和已保存预设的兼容参考 | [MIT](licenses/WorldDiff-LICENSE.txt) |
| World ShapeKeySystem | 角色、形态键查询及猎人眼型只读快照的可选 ABI 头文件 | [MIT](licenses/WorldShapeKeys-LICENSE.txt) |
| [World Plugin Hub](https://github.com/moon135246/WorldPluginHub) | 原生插件接口头文件，ABI v1 | [MIT](licenses/WorldPluginHub-LICENSE.txt) |

SafetyHook 和 Zydis 使用各自发行版的合并源码。版本、来源及校验值保存在源码仓库的 `third_party/safetyhook/dependency-lock.json`。本插件不包含 WorldDiff 或 World Plugin Hub 的 DLL。

## 设计与资料

- [Ensicht / Wilds Makeover Project](https://github.com/Ensicht/WildsMakeoverProject) 提供玩家、同场猎人与 NPC 换装的设计参考。
- 《世界》「幻化仓库」的 Layered.lua 用于早期核对本地猎人和幻化数据。发布包不包含该脚本。
- 目录中的名称、编号和模型标识仅用于与游戏资源匹配。游戏、商标及各 MOD 的模型、材质和其他素材权利归相应权利人。安装包不含游戏资源、第三方服装或个人预设。
