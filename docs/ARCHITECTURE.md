# 模块说明

一次换装从选择目标开始。界面把选择交给规则层，运行时按当前角色和部位解析来源，装配后再检查实际模型与差分状态。界面上的选择可以先于装配完成。

| 文件 | 职责 |
| --- | --- |
| [Plugin.cpp](../src/Plugin.cpp)、[Game.cpp](../src/Game.cpp) | 初始化、识别游戏版本、接入猎人装配及资源更新 |
| [Settings.cpp](../src/Settings.cpp)、[Wardrobe.h](../src/Wardrobe.h) | 套装目录、持久规则、目标编辑与临时个人规则 |
| [HunterRoster.h](../src/HunterRoster.h)、[HunterSchedule.h](../src/HunterSchedule.h)、[HunterEngine.h](../src/HunterEngine.h) | 角色出场、装配批次、逐件跟随与撤销 |
| [HunterIds.h](../src/HunterIds.h)、[HunterRead.h](../src/HunterRead.h) | 部件编号、模型路径与装配状态 |
| [NpcLabels.cpp](../src/NpcLabels.cpp)、[NpcRuntime.cpp](../src/NpcRuntime.cpp)、[NpcPose.cpp](../src/NpcPose.cpp) | NPC 身份、部件挂载、原脸处理、骨骼与物理 |
| [HunterVariants.cpp](../src/HunterVariants.cpp)、[NpcVariants.cpp](../src/NpcVariants.cpp) | 对照 WorldDiff 的预设与模型，按部件补齐显隐 |
| [PanelHub.h](../src/PanelHub.h)、[PanelService.h](../src/PanelService.h)、[Panel.cpp](../src/Panel.cpp) | Hub 注册和注销、独立入口、页面生命周期 |
| [HubWardrobe.h](../src/HubWardrobe.h)、[WardrobeView.h](../src/WardrobeView.h)、[PanelArt.h](../src/PanelArt.h) | 界面布局、绘制与部位点击 |

## 保存边界

- 本地猎人、全体同场猎人和 NPC 的规则写入 `nativePC/plugins/WorldMakeover/rules.txt`。个人规则只随本次出场存在。
- 部件撤销优先保留较新的原生装备信息。角色身份不确定或原生装配尚未完成时，界面可显示等待状态。
- 两种入口共享 `theme.txt`。差分预设由 WorldDiff 保存。NPC 的独立模型缓存位于外观管理器自己的 `cache` 目录。
- 平台标识固定为 `world.makeover`。接入 Hub 后暂停独立面板的 PgUp 入口，避免一次按键打开两个面板。
