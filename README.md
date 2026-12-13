# 怪物猎人：世界／冰原 - 外观管理器

**World Makeover** 可以给本地猎人、同场猎人和 NPC 更换整套外观，也可以分别搭配头、身、腕、腰、脚。比如让月辰酒场接待员穿【冰狼】，只把腰换成【浴场】，旁边的斗技场接待员仍穿原装。

**[下载 1.0.0 安装包](https://github.com/moon135246/WorldMakeover/releases/download/v1.0.0/WorldMakeover-v1.0.0.zip)** · [最新版与校验文件](https://github.com/moon135246/WorldMakeover/releases/latest) · [完整使用说明](发布/使用说明.md) · [更新日志](CHANGELOG.md)

仅改变你在本机看到的外观。装备属性、幻化库存和其他玩家的画面保持原样，队友无需安装。支持 Windows x64，开发与验证环境为 Steam《怪物猎人：世界／冰原》15.23.00（421810）、Stracker's Loader、DX12。

![浅色界面，酒场的接待员 npc710 穿着冰狼，腰部单独使用浴场](docs/images/npc-mix.png)

*浅色界面的混搭示例。右侧弯箭头标出单独替换的腰部。*

## 使用方法（MOD 用户）

### 1. 安装和打开

1. 安装适用于当前游戏版本的 Stracker's Loader。
2. 退出游戏，在 [Releases](https://github.com/moon135246/WorldMakeover/releases/latest) 下载 `WorldMakeover-v1.0.0.zip`。GitHub 自动提供的 `Source code` 只用于编译。
3. 解压，把里面的 `nativePC` 合并到 `MonsterHunterWorld.exe` 所在目录。确认插件位于 `nativePC/plugins/WorldMakeover.dll`，然后从 Steam 启动游戏。

| 使用环境 | 默认打开方式 |
| --- | --- |
| [World Plugin Hub](https://github.com/moon135246/WorldPluginHub) 1.0.0 或 0.4.0 | **Home** 或 **F9** 打开插件目录，选择「外观管理器」。精简侧栏显示「外观」 |
| World Plugin Hub 0.3.1 | **F10** 打开平台，选择「外观管理器」 |
| 没有 Hub 或平台未接入 | 游戏在前台时按 **PgUp** 打开独立面板 |

平台接入成功后由 Hub 管理开关键，改过键时以平台设置为准。两种入口都可以切换浅色和经典深色。世界版无需 BS、UBS 或 Lua 环境。

### 2. 给一个角色换装

- 在左上角选目标。按 **Ctrl+F** 搜索套装名或模型编号，例如 `pl105_0000`。
- **点系列名换整套，点部位图标只换一件。** 左边显示选择，右边显示目标的装配结果。
- 用键盘时，↑↓ 选择系列，←→ 切换整套和部位，按 **F**、**Enter** 或 **空格** 应用。
- 恢复本地猎人的某个部位，点右侧对应行。恢复全部，点「恢复跟随游戏」。

### 3. 只改酒场接待员

在「目标」中选择「NPC 酒场的接待员 npc710」，选女装，点【冰狼】系列名，再点【浴场】一行的腰部图标。头、身、腕、脚仍使用【冰狼】。点右侧腰部可撤销这一件，「还原整套」保留基础套装，「跟随游戏」恢复 NPC 原装。

酒场斗技场接待员 `npc709` 和月辰中央接待员 `npc002` 有各自的编号。只想改一位时，选择带编号的目标。标有「模型规则」的选择可能影响共用身体模型的多个角色。

### 4. 同场猎人和跟随本机

「全体同场猎人」对同场出现的其他猎人生效，不包含自己。想只给一位猎人换装，按区域、槽位和原装信息选中这个人。集会区域中的同场猎人也可能在其他队伍中。

| 个人规则 | 效果 |
| --- | --- |
| 继承全体 | 撤销该部位的个人设置，随全体规则变化 |
| 保持原装 | 即使全体设置了换装，该部位也保留对方原装 |
| 跟随本机 | 同步本机实际穿着的外观，按目标的男女模型匹配 |
| 选择整套或单件 | 固定使用指定外观，优先于全体规则 |

可以先让一个人整套跟随本机，再把腰单独固定为【浴场】。个人规则在这次出场期间有效。离场后会清除，其他人进入同一个槽位时不会继承上一个人的设置。

<details>
<summary>查看经典深色界面的单人规则示例</summary>

![经典深色，指定猎人头部保持原装，腰部跟随本机](docs/images/peer-rules.png)

</details>

### 5. 常见问题

**需要差分管理器吗？** 普通换装可独立使用。已有 [世界版差分管理器](https://github.com/moon135246/ArmorVariantManager-World) 的预设时，保存后即可按实际部件读取。无需在差分管理器里另建 NPC 编辑目标。

**为什么出现「待还原」或「加载中」？** 切换场景或角色刚出现时，原生装备信息可能还在加载。插件会在数据就绪后继续处理。远处的网格也可能暂时没有显隐结果。详见[状态提示](发布/使用说明.md#差分物理与状态)。

**已换装但没有看到截图里的服装怎么办？** 安装包只提供管理器。自定义服装须另行安装，并与选择的系列、性别和部位对应。游戏隐藏头盔时，插件会尊重原设置。

**如何升级或卸载？** 退出游戏后升级，保留 `nativePC/plugins/WorldMakeover` 中的 `rules.txt` 和 `theme.txt`。卸载只需移除 `nativePC/plugins/WorldMakeover.dll`。游戏关闭时可清理该目录下的 `cache`。

## 使用方法（MOD 作者）

- **按实际部件安排差分。** 【冰狼】混搭【浴场】腰时，腰部读取 `pl106_0000.wdp`，其余四件读取 `pl105_0000.wdp`。预设放在 `nativePC/plugins/WorldDiff/Presets`。动态变身和条件切换由 WorldDiff 处理。
- **注意跨部位模型。** 有些 MOD 把脸放在腕部，把头发放在身体，或把某些部位做成占位模型。建议注明必须配套使用的部位。混搭出现缺件时，先让身体和腕部来自同一套再排查。
- **检查物理和骨链。** NPC 换装使用服装自身的骨架和物理资源。摆动效果取决于模型权重、CTC、CCL 和实际装配情况。自定义骨链应结合待机、转身和对话动作验证。

## 更新日志

**1.0.0** 为首个公开发行版，包含整套与单件换装、按 NPC 编号指定、同场猎人独立规则、跟随本机、差分预设兼容及双主题界面。详见 [CHANGELOG](CHANGELOG.md)。

## 致谢

- [Ensicht / Wilds Makeover Project](https://github.com/Ensicht/WildsMakeoverProject) 提供荒野版换装交互参考。
- 「幻化仓库」为早期世界版幻化数据核对提供参考。
- [世界版差分管理器](https://github.com/moon135246/ArmorVariantManager-World)、[World Plugin Hub](https://github.com/moon135246/WorldPluginHub)、SafetyHook、Zydis 和 Zycore。来源及许可见[第三方署名](THIRD_PARTY_NOTICES.md)。

## 开发与反馈

[编译、测试和打包](docs/BUILD.md) · [模块说明](docs/ARCHITECTURE.md) · [验证范围与已知边界](docs/VALIDATION.md) · [反馈问题](https://github.com/moon135246/WorldMakeover/issues/new/choose)

反馈时请说明游戏和插件版本、打开方式、目标编号、套装及部位、复现步骤。请隐去玩家姓名、账号和聊天内容。

作者为明月别枝(moon)。原创代码和原创文档采用 [MIT License](LICENSE)。适用范围见[许可说明](LICENSE_STATUS.md)。
