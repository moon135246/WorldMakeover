# 模块说明

一次换装从选择目标开始。界面把选择交给规则层，运行时按当前角色和部位解析来源，装配后再检查实际模型与差分状态。界面上的选择可以先于装配完成。

| 文件 | 职责 |
| --- | --- |
| [Plugin.cpp](../src/Plugin.cpp)、[Game.cpp](../src/Game.cpp) | 初始化、识别游戏版本、接入猎人装配及资源更新 |
| [Settings.cpp](../src/Settings.cpp)、[Wardrobe.h](../src/Wardrobe.h) | 套装目录、持久规则、目标编辑与临时个人规则 |
| [HunterRoster.h](../src/HunterRoster.h)、[HunterSchedule.h](../src/HunterSchedule.h)、[HunterEngine.h](../src/HunterEngine.h) | 角色出场、装配批次、逐件跟随与撤销 |
| [HunterIds.h](../src/HunterIds.h)、[HunterRead.h](../src/HunterRead.h) | 部件编号、模型路径与装配状态 |
| [NpcLabels.cpp](../src/NpcLabels.cpp)、[NpcRuntime.cpp](../src/NpcRuntime.cpp)、[NpcPose.cpp](../src/NpcPose.cpp) | NPC 身份、部件挂载、原脸处理、骨骼与物理 |
| [HandlerCostumes.h](../src/HandlerCostumes.h) | 根据接待员的原生身体路径识别衣装，菜单顺序只用于显示 |
| [HunterVariants.cpp](../src/HunterVariants.cpp)、[NpcVariants.cpp](../src/NpcVariants.cpp) | 对照 WorldDiff 的预设与模型，按部件补齐显隐 |
| [PanelHub.h](../src/PanelHub.h)、[PanelService.h](../src/PanelService.h)、[Panel.cpp](../src/Panel.cpp) | Hub 注册和注销、独立入口、页面生命周期 |
| [HubWardrobe.h](../src/HubWardrobe.h)、[WardrobeView.h](../src/WardrobeView.h)、[PanelArt.h](../src/PanelArt.h) | 界面布局、绘制与部位点击 |

## NPC 的装配与切换

- 接待员 `npc002` 用原生身体区分 17 套衣装。切到分衣装模式后，未单独指定的衣装仍用统一规则。管家试衣预览保留原样。
- 两地集会的工作人员按角色编号匹配。服装、场景或骨架变化时重新核对挂载关系，沿用各自的搭配。
- 实时过场使用镜头里的角色实例。只有能确认编号时才应用规则，避免因共用模型误换其他人物。

## 保存边界

- 本地猎人、全体同场猎人和 NPC 的规则写入 `nativePC/plugins/WorldMakeover/rules.txt`。个人规则只随本次出场存在。
- 部件撤销优先保留较新的原生装备信息。角色身份不确定或原生装配尚未完成时，界面可显示等待状态。
- 两种入口共享 `theme.txt`。差分预设由 WorldDiff 保存。NPC 的独立模型缓存位于外观管理器自己的 `cache` 目录。
- 平台标识固定为 `world.makeover`。接入 Hub 后暂停独立面板的 PgUp 入口，避免一次按键打开两个面板。
