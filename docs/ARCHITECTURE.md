# 模块说明

一次换装从选择目标开始。界面把选择交给规则层，运行时按当前角色和部位解析来源，装配后再检查实际模型与差分状态。界面上的选择可以先于装配完成。

| 文件 | 职责 |
| --- | --- |
| [Plugin.cpp](../src/Plugin.cpp)、[Game.cpp](../src/Game.cpp) | 初始化、识别游戏版本、接入猎人装配及资源更新 |
| [Settings.cpp](../src/Settings.cpp)、[Wardrobe.h](../src/Wardrobe.h) | 套装目录、持久规则、目标编辑与临时个人规则 |
| [HunterRoster.h](../src/HunterRoster.h)、[HunterSchedule.h](../src/HunterSchedule.h)、[HunterEngine.h](../src/HunterEngine.h) | 角色出场、装配批次、逐件跟随与撤销 |
| [HunterIds.h](../src/HunterIds.h)、[HunterRead.h](../src/HunterRead.h) | 部件编号、模型路径与装配状态 |
| [HunterFace.inl](../src/HunterFace.inl)、[FaceMounts.inl](../src/FaceMounts.inl)、[FacePeers.h](../src/FacePeers.h) | 原生脸适配、独立发型挂载、同场猎人资格检查 |
| [NpcLabels.cpp](../src/NpcLabels.cpp)、[NpcRuntime.cpp](../src/NpcRuntime.cpp)、[NpcPose.cpp](../src/NpcPose.cpp) | NPC 身份、部件挂载、原脸处理、骨骼与物理 |
| [HandlerCostumes.h](../src/HandlerCostumes.h) | 根据接待员的原生身体路径识别衣装，菜单顺序只用于显示 |
| [HunterVariants.cpp](../src/HunterVariants.cpp)、[NpcVariants.cpp](../src/NpcVariants.cpp) | 对照 WorldDiff 的预设与模型，按部件解析显隐，生成 NPC 独立模型 |
| [NpcLive.h](../src/NpcLive.h) | 只读访问 WorldDiff 104 共享表，记录可确认归属的本机同装部件 |
| [WorldDiffParts.h](../src/WorldDiffParts.h) | 登记角色、挂件和原始资源，查询各件显隐 |
| [ShapeCatalog.h](../src/ShapeCatalog.h)、[LinkInspect.h](../src/LinkInspect.h)、[LinkView.inl](../src/LinkView.inl) | 形态键筛选、控制来源及联动页 |
| [MeshLayout.h](../src/MeshLayout.h)、[MeshWatch.h](../src/MeshWatch.h)、[MeshRecovery.h](../src/MeshRecovery.h) | 核验模型布局，异步读取 DX12 缓冲，协调同一件模型的卸载与重装 |
| [PanelHub.h](../src/PanelHub.h)、[PanelService.h](../src/PanelService.h)、[Panel.cpp](../src/Panel.cpp) | Hub 注册和注销、独立入口、页面生命周期 |
| [HubWardrobe.h](../src/HubWardrobe.h)、[WardrobeView.h](../src/WardrobeView.h)、[PanelArt.h](../src/PanelArt.h) | 界面布局、绘制与部位点击 |

## 选档时的本机外观

正式猎人存在时优先按正常名册换装。只有换装调度器可以在正式猎人缺席时识别存档预览。它在有上限的 GUI 名册中按类型寻找可见的选档窗口，核对首行预览猎人的可见标记、控制器、工作对象和装配归属，然后应用本机规则。选档页的名册首行对应当前预览模型，与存档序号无关。队友规则和 NPC 借脸不会使用这个模型。

空栏和标题画面可能保留完整模型。预览隐藏后停止装配，清理当前目标与待处理请求。仅在同一预览身份、五件模型和原生字段仍一致时，才恢复已确认的原装编号供撤销。正式进场后丢弃预览记录。此路径没有写入存档数据的操作。

## HelmFace 的头部识别

MHWI-HelmFace 可把头盔模型挂到猎人的脸部槽，头盔槽只保留 `pl\HelmFace\empty_helm`。此时 [HunterRead.h](../src/HunterRead.h) 从头盔槽读取装备编号，从同一控制器的脸部槽读取实际模型。两个挂件、所属角色、模型路径、骨架和网格都通过核对后，头部才能就绪。仅有占位件或脸部仍是上套模型时继续等待。

普通头盔仍走原路径。已由 HelmFace 接管的脸不再套用本机猎人借脸规则。换装、撤销继续使用头盔编号，检查显隐和热加载时使用实际模型。相关离线用例见 [test_face_helm.inl](../tests/test_face_helm.inl)。

## 运行中的装备更新与眼型查询

- [HotFiles.h](../src/HotFiles.h) 负责发现装备文件变动。列表按性别、件位刷新已安装标记、预设和形态键信息，独立于角色是否正在穿戴该件。
- [HotReload.h](../src/HotReload.h) 负责换装和切换区域时的资源更新。重装前核对共享部件的使用者，保留未变动的混搭件，过渡选择不写入用户规则。
- [EyeCapture.inl](../src/EyeCapture.inl) 和 [EffectiveFace.h](../src/EffectiveFace.h) 记录猎人实际使用的脸型输入与同次发布的眼睑数据。形态键系统经 [WorldMakeoverQueryEffectiveFaceV1](../third_party/EffectiveFaceV1.h) 只读查询。更新中或身份不确定时不拼接不同帧的数据，眼型校正仍由形态键系统处理。

## NPC 的装配与切换

- 接待员 `npc002` 用原生身体区分 17 套衣装。切到分衣装模式后，未单独指定的衣装仍用统一规则。管家试衣预览保留原样。
- 两地集会的工作人员按角色编号匹配。服装、场景或骨架变化时重新核对挂载关系，沿用各自的搭配。
- 实时过场使用镜头里的角色实例。只有能确认编号时才应用规则，避免因共用模型误换其他人物。

## 原生脸和发型

在已有装配上检查可见网格和头部 EVHL。完整的 v37 表可分别指示隐藏原脸与原发。检查依据是文件内容，装备编号与文件时间不决定显隐。身份不明、独立过场演员、基础脸资源不匹配或原生捏脸接口不可用时跳过跟随。

在脸型求值时仅对本次输入副本替换五官选择参数。绘制时只在模型和材质表匹配时借用本机材质，保留目标的原生动作。需要更换发型时另挂可撤销的部件，挂载成功后才遮住目标原发。每次使用前核对角色、控制器和资源，退出跟随后清理挂件。

## 差分与形态键联动

- 支持 Parts V1 的差分管理器可接收每个挂件的身份、部位和原件路径。外观管理器保留完整网格，差分管理器按模型执行显隐和溶解。接口不可用时，沿用本地规则和独立模型。
- 联动页只读查询形态键。先核对角色、出场和目标版本，再核对部位上的模型、挂件和路径。普通 NPC 与过场演员分别匹配。形态键系统明确报告无表情输入时，只统计可独立驱动的有效装备键。
- 本机、选档预览和指定队友分别查询。支持 `WSK_INDEPENDENT_FACE` 的形态键系统可以报告独立脸的键数与控制状态。游戏控制器的脸部槽 7 对应接口部位 5，仅供查看。HelmFace 转挂的头盔仍归头部，换装规则保留五件。
- [特殊套装表](../src/HunterCostume.h) 的八套外观按各自模型的性别和专属脸路径筛选。「仅脸带键」表示只安装了带键脸模。普通脸不计入套装安装量。文件变化后先更新列表，重选或换装时再借用头部装配流程释放和重载专属脸。正在复制的文件可能延后到下一次切装。
- 联动页按 NPC 身份、普通或过场类别及本次出场保持选中。调换顺序或替换部件后仍核对原角色。原角色不在时清空详情，点击「切换角色」可改看另一位。

## 本地差分规则与旧版兼容

- 插件启动时记录各套装预设的修改时间和大小。初始版本按组读取有效的启动默认项，未设置默认或找不到默认项时读取工作规则。首次见到 NPC 前已经写入的新版本按当前工作规则处理。
- 本机同装且角色归属明确时，后台线程核对资源、网格、材质和最近的显隐结果。连续两次观察到相同的新状态后通知游戏刷新，只重装实际发生变化的部件。动作分组不复制猎人的实时状态。
- 重新选择上次使用的搭配可能不会触发文件写入。已核实的选择会在本次游戏内保留，重启后重新读取默认项。没有可靠的实时数据时，按部件回到文件规则或本次已确认的选择。
- 预设写入不完整时保留已有外观并重试。删除文件时会先等待短暂的替换间隔，再恢复原始模型。插件不会改写 WorldDiff 预设。

## DX12 下的网格检查

- 对可核对的本地 MOD3，逐行解析位置范围与有效索引。小型模型可以共用缓冲，先校验显存地址、偏移和长度，只复制对应区间。读回单独排队，文件分析和数据检查在后台完成。
- 按实际模型归并使用者。挂件、所属角色、出场代次或缓冲视图改变时，丢弃旧结果。对照相同原件，连续两次读到完全相同的异常，或在同一网格行连续三次读到同类异常时，才进入重装判断。无法确定时延后检查，重装后另行读回复核。
- 猎人沿用原装配队列短暂切到安全的原装部件，跟随规则忽略临时件。NPC 只重挂异常部件。按路径冷却，防止连续重装。整个过程不直接回写共享显存。

## 保存边界

- 本地猎人、全体同场猎人和 NPC 的规则写入 `nativePC/plugins/WorldMakeover/rules.txt`。个人规则只随本次出场存在。
- 部件撤销优先保留较新的原生装备信息。角色身份不确定或原生装配尚未完成时，界面可显示等待状态。
- 两种入口共享 `theme.txt`。差分预设由 WorldDiff 保存。NPC 的独立模型缓存位于外观管理器自己的 `cache` 目录。
- 平台标识固定为 `world.makeover`。接入 Hub 后暂停独立面板的 PgUp 入口，避免一次按键打开两个面板。
