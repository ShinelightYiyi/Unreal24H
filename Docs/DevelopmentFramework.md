# 03 · UE 开发框架与验收

[项目上下文](ProjectContext.md) · [玩法与故事](GameDesign.md) · [美术与交互](ArtDirection.md) · [试玩与调表](Prototype.md)

**2026-12-21 · 密室白盒与可视化配置。** [试玩指南](Prototype.md)支持六小时快玩和全天生存。阶段划分见[密室版架构计划](ArchitecturePlan.md)。 [运行时模块](../Source/EmptyProject/EmptyProject.Build.cs) 只有一个，场景、蓝图与配置在 [Content/Survivor](../Content/Survivor)。地图局部指定游戏模式，保留原工程的启动地图。

## MVC 边界

| 改动目标 | 入口 | 约定 |
| --- | --- | --- |
| Model · 配置和校验 | [ShiftData.h](../Source/EmptyProject/Model/ShiftData.h) 与 [ShiftData.cpp](../Source/EmptyProject/Model/ShiftData.cpp) | 定义六种行结构和 `UShiftSettings`。先用现有字段调内容。增加新的行为类型才扩展枚举与执行逻辑 |
| Model · 玩法 | [ShiftModel.cpp](../Source/EmptyProject/Model/ShiftModel.cpp) | `FShiftModel` 只依赖配置和状态。预览、执行、时间、死亡和归档在这里。[事件与交付](../Source/EmptyProject/Model/ShiftEvents.cpp)、[存档校验](../Source/EmptyProject/Model/ShiftValidation.cpp)按职责拆开。可脱离地图与 UI 测试 |
| Model · 会话与持久化 | [ShiftSession.h](../Source/EmptyProject/Model/ShiftSession.h) 与 [实现](../Source/EmptyProject/Model/ShiftSession.cpp) | 每个 GameInstance 一份 `UShiftSession`。提供只读快照和预览，管理场景绑定、双槽存档、恢复、调试隔离和结算通知 |
| Controller · 玩家操作 | [OfficeController.cpp](../Source/EmptyProject/Controller/OfficeController.cpp) | `AOfficeController` 处理快捷键、鼠标射线、选人、面板、二次确认和指令分发。`AOfficeMode` 提供关卡配置入口 |
| View · 界面 | [OfficeView.cpp](../Source/EmptyProject/View/OfficeView.cpp) | 默认 `UOfficeView` 用 UMG 承载 Slate。依据快照和预览显示信息，只在展示刷新时重建界面，按钮提交带版本号的意图 |
| View · 场景与镜头 | [OfficeFixture.cpp](../Source/EmptyProject/View/OfficeFixture.cpp) 与 [OfficeCamera.cpp](../Source/EmptyProject/View/OfficeCamera.cpp) | `AOfficeFixture` 显示时钟、材料数量、工卡、纸袋和卡纸。`FOfficeCameraView` 处理固定机位、转头、整点时间轴和新事件音，`UOfficeView` 在所有面板与转头箭头上方绘制黑幕和时间 |
| View · 密室 | [RoomStage](../Source/EmptyProject/View/RoomStage.cpp) 和 [RoomHotspot](../Source/EmptyProject/View/OfficeFixture.h) | `ARoomHUD` 绘制可点击标记，`FRoomStage` 用快照刷新物资、包裹、线索、读数、警报和屏幕。相机、盒子和灯光均在关卡内可编辑 |

**依赖方向**　Model 不引用 Controller、View、地图、鼠标或控件。Controller 把点击转换为请求，把变化通知 View。View 经控制器提交意图，通过会话读取数据。任何动画、音效和控件刷新都不能推动时间或发奖。

## 可配置演绎

**当前可用。** [PresentationDirector](../Source/EmptyProject/Controller/PresentationDirector.cpp) 由控制器持有，负责匹配、串行、跳过、超时和机位恢复。[PresentationClip](../Source/EmptyProject/View/PresentationClip.h) 负责播放。演绎既能响应已结算的结果，也可以响应无玩法提交的切机位或开面板。不会消耗游戏小时或占用整点主事件。密室默认配置含 `PrinterInspection` 样例。优先使用[工作台 → 演绎](AuthoringManual.md#演绎)调试内置演绎或选择蓝图。以下为需要自定义蓝图片段或兼容旧表时的接入步骤。

1. 在内容浏览器创建以 `PresentationClip` 为父类的蓝图。实现 `Play(Controller, CueId, MatchId)`，播放镜头、Sequence、音效或特效。结束时调用一次 `Finish`。实现 `Stop(Reason)`，无论正常结束、取消、跳过或超时，都清理自己创建的特效、声音、遮罩和序列。每次播放都会创建独立实例。
2. 密室可将蓝图类直接绑定到工作台的演绎 ID。使用旧表时，创建行结构为 [PresentationCueRow](../Source/EmptyProject/Controller/PresentationDirector.h) 的 DataTable，建议命名 `DT_PresentationCues`。在 `BP_OfficeMode` 类默认值中指定 `PresentationCues`。行名是稳定的演绎 ID。换素材保持行名即可保留一次性播放记录。 旧表与房间配置重复时，旧表的行优先，包括停用行。
3. 设置 `Hook`、`MatchId`、`Clip` 和 `bEnabled`。目标为空时匹配该时机的所有对象。同一次触发中按 `Order` 由小到大，再按行名排序。`DelaySeconds` 是开始前等待，`TimeoutSeconds` 从正式播放开始计时。两者均使用世界计时器，与游戏小时无关。
4. `bOncePerRun` 表示本轮只触发一次，在取得播放权、开始等待前记录。`bSkippable` 允许空格、Esc 或蓝图调用 `SkipPresentation` 跳过当前片段。等待和播放期间暂时隐藏主界面，阻止提交与切位置。队列结束恢复镜头与输入。丢失或无效资源会被跳过。结束时机位优先回到片段开始时的 ViewTarget。蓝图仍需自行复原它直接改变的材质、灯光和其他对象属性。

| 时机 | 匹配 ID 示例 | 何时触发 |
| --- | --- | --- |
| `ZoneEntered` | `Door` | 玩家主动成功切换到不同固定机位 |
| `StationOpened` | `Board` | 主动打开线索板等操作面板。原面板重复点击和暂停返回不重播 |
| `ActionCommitted` | `OpenBag` | 行动成功受理并已完成整笔结算。拒绝、预览和取消不触发 |
| `HourAdvanced` | `03` | 进入指定整点，使用两位数字 |
| `DeliveryArrived` | `Verify`、`Union` | 来源为行动行名或回访、补发对应的事件行名 |
| `SuppliesDelivered`、`SuppliesCollected` | `Bread` | 正确举报获配给、门口实际领取。事件和选项直接入库也发出 `SuppliesCollected`，可按物品 ID 过滤 |
| `ClueReceived` | `Case.Plant.Trace.1` | 本轮第一次取得材料。后续拖到正确人物才回理智，收件本身无奖励 |
| `ClueMatched` | `Case.Plant.Trace.1` | 每份线索每局首次正确匹配。事实中 `Subject` 是人物，`SanityGained` 是实际恢复量，包含满值时的 0 |
| `PowerLost`、`PowerRestored` | 留空、`Line3` | 进入停电、最后一路调回安全区。恢复时可按最后调节的线路过滤 |
| `ChoiceFailed` | `TakeSheet` | 风险选项提交后判定失败，相关奖励和回访取消 |
| `EventTriggered`、`BeforeOptions` | `EVT_PRINT_03` | 事件触发后，若有待选项再进入第二个时机。新局 00 点事件也走此流程 |
| `ResourceBandEntered` | `SanityNormal`、`SanityLow`、`SanityCritical`、`TrustNormal`、`TrustLow` | 比较一次提交前和结算后的区间，跨档只发最终区间。开局、读档、预览、同档、死亡和交班不发出 |
| `ShiftEnded` | `Death`、`EndHour` | 结算完成，显示总结前 |

**密室机位。** [白盒地图](../Content/Survivor/Maps/L_RoomBlockout.umap)用 `OfficeSeat` 标识主桌面，`OfficeZone.Door` 标识门口并启用密室导航。控制器用 `IsRoomTurnVisible` 统一判断当前能否转身。游戏界面和工作台共用[边缘箭头](../Source/EmptyProject/View/RoomTurnArrow.cpp)，按当前视角的 `Arrow` 配置绘制和响应点击。游戏中仅向控制器发出 `TurnRoom` 请求，工作台只切换预览。`TurnRoom` 再次检查可用性，读取当前视角的 `ReturnView`，与 `FocusZone` 共用 `NavigateTo`。传给 `TurnRoom` 的方向为左转 `-1` 或右转 `+1`。右键、快捷键和排练自动沿出发视角的箭头方向转动。控制器只启用与 `ActiveZone` 相符的物件，过渡期间锁定点击。`OpenStation` 根据绑定选择视角，同一视角的面板直接打开。右键依次取消确认、关面板，门口再按一次回桌前。转身和开面板可分别触发 `ZoneEntered`、`StationOpened`，都不改变玩法版本。相机标签及摆放见[改表现](Prototype.md#改表现)。

**转头与演绎。** 控制器按 `TurnRemaining` 锁定输入并驱动视图。[OfficeCamera.cpp](../Source/EmptyProject/View/OfficeCamera.cpp) 从目标机位读取转头时长与曲线，临时相机按有符号角度转动，同步调整俯仰和视野，位置变化集中在中段。转头完成立即切回关卡相机，销毁临时相机。淡入和停顿也结束后，控制器才分派到达与开面板的演绎。`BlendSeconds=0` 时直接抵达。新局、续局和重置直接使用主桌面机位。工作台[曲线预览](../Source/SurvivorEditor/Private/AuthoringTurn.cpp)与运行时共用 `FRoomTurnCurve::Evaluate` 和 `FRoomTransition::SignedTurnDegrees`，不改模型、存档或整点结算。

**事件与续局。** 密室的 `DA_RoomProfile.EventStations` 和旧办公室的 `BP_OfficeMode.EventStations` 分别按事件 ID 配置待办所在面板，非法值回退到笔记本。样例将 `EVT_PRINT_03` 分配到打印机。耗时行动后关闭面板、留在当前区域。密室主视角通过 `EventStation()` 提示待办地点和事件名，点绑定物件才打开。终端停电时按同一查询回退至笔记本。物件面板不提供跨面板按钮。`SelectLead` 只处理终端翻页，案件板仅显示核验状态。换位置不会选择或取消事件。新局和续局均从主桌面开始，视角不进存档。没有 `OfficeZone.Door` 的旧办公室沿用原有桌面导航。

**整点转场。** `AOfficeController::Present` 只对本次提交的 `HourAdvanced` 启动一次 `FHourTransition`。屏幕显示该结果中的目标小时。输入锁定后保留旧画面，全黑时刷新场景与 HUD，淡回后将暂存的事实交给演绎导演。时间、消耗、存档在提交时已结算，转场不再次调用模型。即时行为、续局、调试跳时和转头均不启动黑幕。

同一小时出现 `EventTriggered` 或 `DeliveryArrived` 的 `FollowUp` 时发出一次信号，涵盖无选项的纯播报和预约回访。旧待办和普通交付不会触发。时长与音源见[机位与转场](AuthoringManual.md#机位与转场)。

**当前边界。** 已支持同图固定机位与独立演绎配置。需要新地图时新控制器可重新绑定当前会话，根据地图恢复初始机位和有效待办。尚无正式跨图素材、自动跨地图返回、非阻塞并行片段、每小时或跨轮播放次数配置。需长期维持的场景状态从快照恢复。`OnDisplay` 与物件 `OnDisplayChanged` 可反复调用，不能用于发奖、推时或播放一次性桥段。

## 从一次点击到下一整点

1. 在 03:00 点击回拨。通过 `Session.MakeRequest(CallDuty, CallDuty, None)` 构造请求，自动携带当前 `RunId` 与 `Revision`。自制控件在显示可用操作时生成请求，确认时提交同一份。不要在确认时重新补上最新版本号。
2. `PreviewAction` 返回 `FDeskOffer`，用 `Reason`、`Hours`、`FinishHour`、`Cost`、`After`、`FailPercent` 和 `Warning` 显示条件与成本。玩家界面按当前快照的 `bShowSanity` 和 `bShowTrust` 控制数字与概率显示。预览不抽签。`Submit` 决定是否确认，`Confirm` 提交，`Back` 撤销。
3. `UShiftSession::Execute` 调用 `FShiftModel::Execute` 复核请求。即时行动结算当前结果。耗时行动只推进一小时，先扣生存消耗，饱食归零先判死。存活后先兑现承诺，到终点只归档，普通整点从已排候选中选择事件，安排例行情报并执行事件。
4. 若回拨成功，04:00 提前收到一条电厂情报，常规投放仍按时结算。会话保存完整结果后广播 `OnCommitted`。一次成功提交只有一份 [FShiftResult](../Source/EmptyProject/Model/ShiftResult.h)，包含 `CommitNo`、按发生顺序排列的 `Facts`、反馈和存档状态。用 `RunId + CommitNo + 数组序号` 区分同小时多条事实。仅推进小时的行动会再通知旧接口 `OnHourResolved`。两处不要重复播放。
5. 控制器依序将事实交给演绎调度器，队列清空后刷新界面与物件。续局、重绘、重新绑定场景只恢复快照，已提交行动不重演。零点开局结果由新局入口单独交给控制器，提交号从 0 开始。

## 种子案件与公开

```mermaid
flowchart TD
    W[工作台草稿] -->|检查与应用| D[DA_GameSettings]
    C[控制器 · 演播室结束] --> S[本轮种子]
    S --> P[CasePlan · 全部案件真相]
    S --> E[EventPlan · 候选排程]
    D --> P
    D --> E
    P --> F[CaseFiles · 人物和证据索引]
    E --> R[ShiftModel · 行动与事件结算]
    F --> R
    R --> G[检查公开条件与密报时间]
    G --> B[玩家快照 · 已知信息]
    G -->|首次公开| V[演绎挂点]
    B --> U[线索板 · 终端 · 电话]
    U --> A[控制器 · 选案与确认]
    A -->|带版本的行动请求| R
    P -->|只供作者| T[案件种子预览]
    B --> L[逐时玩家回放]
```

- **Model**　[CasePlan](../Source/EmptyProject/Model/CasePlan.cpp) 在开局按场景 ID 分流，独立抽取全局姓名，校验并枚举合法的要素组合。固定特征与可行的随机特征共同决定间谍集合。先求每个场景同时满足人数、互斥、依赖和限量的分配，再由种子选择，全部地点在首个行动前确定。
- **规则与存档**　[ShiftCases](../Source/EmptyProject/Model/ShiftCases.cpp) 将 `FShiftRun::CasePlan` 转为只在本轮使用的人员与证据索引。动态 ID 为 `Case.<场景>.<序号>`，密报与调查材料按场景或人物派生。情报 ID 为 `Case.<场景>.Trace.<序号>`，个人材料后缀为 `.Verify`、`.Search`、`.Locker`。预览、结算、存档验证复用相同索引。规则 v7 保留跨轮完成次数，废弃旧手写证据，旧班次不可续玩。加载时校验种子、配置与已存真相，按公开记录重建索引和玩家卡片，不补发奖励。
- **生成行为**　每个地点的 `Activities` 把地点关键词和行为绑定到一个人物要素，独立随机流抽取案发分钟、人物、行为和情报可信度。每个间谍特征至少有一条可证实记录。非间谍可以与间谍拥有部分相同的要素。
- **核验**　疑似卡片发 `Verify / None / 情报 ID`，人物档案发 `Verify / 人物 ID / None`。二者共用供电、咨询名额与下一整点回执。核验记录写入 `CheckedLeads`，同一张卡公开正确代号，不重复收件。挂板按行为关联的人物要素匹配，不泄露真实行为者。只有确认的间谍记录会计入场景已证实特征。
- **公开**　在开局与行动结算后检查尚未通过的场景和人物条件，复用任务条件比较。落盘记录首次公开时刻、已知对象和材料。场景解锁后从该时刻按间隔发放密报，需拆袋，终局停止。首次公开发布 `CaseRevealed` 和 `PersonRevealed`，供[演绎](#可配置演绎)使用。头一小时的场景演绎在控制器接收开局结果时调度。
- **Controller 与 View**　控制器维护 `SelectedCase`、`SelectedPerson` 和 `SelectedLead`，按公开地点切换，提交带版本的请求。`FOfficeSnapshot` 提供已公开的 `CaseLabels`、`CaseBriefs`、`CaseById`、`CasePeople` 和 `CaseEvidence`。界面通过 `UShiftSession::Person / Clue` 读取，生成档案不含真实身份、正确归属或印证答案。工作台作者预览直接调用生成器，逐时玩家回放只复制已知内容。

## 事件计划与任务线

1. **Controller** 在演播室结束时按 `EventRules.bRandomSeed` 决定使用本轮种子或 `FixedSeed`。显式试跑使用作者给出的整数。电网在开局独立保留原配置 `Seed` 到 `GridSeed`，配电算法保持独立。
2. **Model** 在 `Start` 生成 [FEventPlan](../Source/EmptyProject/Model/EventPlan.cpp)。完整 24 项 `Hours` 保存固定候选、随机名额、候选顺序和各风险选项的随机值。任务线按 ID 共享一次入选判定。候选绑定版本化配置的事件 ID，关系由 `Plan`、选项和回访引用决定。跨轮档案不持有计划。快玩和全天使用同一算法。
3. **整点** 在处理完到期交付后，`Select` 使用此刻真实状态依次检查候选。一个主事件最多出现一次。该整点新到的常规情报在事件筛选后公开。触发时收取费用，存活才应用事件效果。成功选项在完成时修改变量与排除集合。失败保留选择和失败记录，不发成功奖励或预约回访。回访在预约时保存效果，到期执行。`LeadScene` 从已经公开的指定地点提前发放下一条未到期情报，`EarlyLeads` 保存来源。未拆袋、未公开或已发完时跳过。
4. **任务变量** 由 [FStoryVariables](../Source/EmptyProject/Model/StoryVariables.cpp) 统一解析、校验、比较和更新。数值用百万分之一精度计算。`StoryValues`、`EventChoices`、`FailedEvents`、`Excluded` 和 `Seen` 随本轮保存。续局检验计划与设置、种子及记录的引用一致性，恢复已保存的结果。修改语义时同步提升 `RulesVersion`。
5. **View** 只显示命中的事件与当前选择。暂停页可抄录种子，F1 调试页查看事件状态。工作台的候选和变量信息仅供作者使用。设置入口见[种子调度](AuthoringManual.md#种子调度)。

## 状态与数据

- **配置**　[DA_GameSettings](../Content/Survivor/Data/DA_GameSettings.uasset) 持有基础数值、版本、随机种子和四张玩法表（物资、行动、事件、选项）。[DA_RoomProfile](../Content/Survivor/Data/DA_RoomProfile.uasset) 维护密室交互、镜头、灯光和演绎。几何与相机姿态留在地图。模式可另引旧演绎表。编辑器里回菜单后重新加载规则，切机位或重绑关卡不会清空本轮。
- **生存**　食水用半格步进，`Initial` 兼作满值上限，`FShiftVitals::Add` 统一限幅。`Preview` 包含即时补给和已知小时费用，执行时重验。随机事件的 `TriggerCost` 在触发时才扣。回访的消耗、发放物品、文本和情报地点随预约保存，到期兑现一次。详见[工作台参数](AuthoringManual.md#食水与监测道具)。
- **读数权限**　模型保留真值，按全局设置和正数随身库存计算两项可见性，重开与续局均重算。被动设备不可消耗。正式 UI、预览和玩家回放按权限显示，日志用定性反馈。蓝图不要直接把 `Vitals`、`FailPercent` 或 `SanityGained` 绑定为公开文字。
- **交付**　`FShiftRun.Queue` 以本轮单调递增的 `DeliveryId` 区分任务，以 `Kind / OriginId / Subject / Due` 区分来源、对象和时刻。待办文字用于显示。停电期间无法使用终端或要求通电的选项。已受理的回信按时记入笔记。实物送达门口后需另行领取。
- **存档**　`UOfficeSave` 分开保存本轮、跨轮和已触发的每轮一次演绎。存档格式仍为 3，默认玩法规则升至 6，旧规则的本轮进度无法恢复。`Survivor_Office_03` 和 `Survivor_Office_03_B` 交替写入，最新一次写入失败可调用 `RetrySave`，不会重复扣费。规则变更阻止不兼容的本轮续局，仍保留校验通过的跨轮资料。旧版 01、02 保留原文件，不自动导入。
- **边界**　`BindScene` 只在没有活动局时初始化。`Start` 新建局 ID，`Resume` 恢复已完成的提交，`LeaveToMenu` 才主动离开。调试局隔离，场景重绑保留隔离状态。

## 自动化验证

[自动化脚本](../Tools/Test-Prototype.ps1) 在两张地图上逐项检查以下 28 个用例与进程退出码，均以 `Survivor.` 开头。

| 测试 | 覆盖范围 |
| --- | --- |
| `Model.CaseGeneration`、`Model.CaseInvestigation`、`Room.CaseView` | 约束求解与种子复现，多场景分步公开、读档、证据和举报，实机线索板与终端电话切换 |
| `Model.EventPlan`、`Model.EventBranches`、`Model.StoryVariables` | 四段名额、首尾保护、相同种子与不同分支、排除、存档损坏、五种变量类型和数据条件 |
| `Model.ResourceEconomy`、`Model.PassiveMonitors` | 满格、整点和即时收支、事件与回访额外扣费、库存生效、读档与异常配置 |
| `Model.ResourceBands`、`Play.ResourceVisibility` | 资源跨档通知、单项显隐、移除设备、半格预览和失败率提示 |
| `Model.PrinterBranches`、`Model.Investigation` | 三种记忆、低水分 04 点取纸、06 点回访、共鸣与来源去重 |
| `Model.TimeAndSave`、`Model.RandomSignals` | 0/1 小时约束、午夜死亡优先、整点抽取及种子复现 |
| `Model.DiskRoundTrip`、`Model.SessionLifecycle` | 隔离双槽、场景重绑、过期确认、重复续局、模拟写入失败与回退、规则变化和跨轮记录 |
| `Model.BoardAndRisk`、`Model.PowerGrid` | 误配、首次奖励、存档恢复、三路波动、断电与复电、黑暗损失、极低理智误读和选项失败 |
| `Model.SurvivalDay` | 抢答正误、跳过、模式校验、逐小时维护与食水补给。存活到 24 点和未进食提前死亡两条路线 |
| `Model.RoomInteractions` | 休息、饥饿和黑暗损耗、门口领取、重复请求、待办中读档和旧版已领取奖励 |
| `Model.CommitContract` | 即时与跨时事实顺序、双击拒绝、无效任务、零点事件与终点回访 |
| `Presentation.Routing` | 通配、排序、播放去重、跳过、超时收尾、取消、缺素材 |
| `Play.CueIntegration` | 测试地图中临时创建门口机位与演绎表，检查接管输入、跳过、即时收件和待选项恢复 |
| `Play.Walkthrough` | 离屏窗口中点击抢答、桌钟、补给架和电箱，拖放线索，验证错配、停电、复电、举报与交班 |
| `Room.Walkthrough` | 悬停、拖出取消、逐帧核对箭头和右键转头方向、输入锁及目标机位，点击 10 个物件，覆盖拆袋、停复电、伏案休息、桌上吃喝、待办文字提示与手动转头处理、举报、收件与交班 |
| `Room.Configured`、`Room.PrinterInspection` | 自定义箭头和曲线、时长、视野、硬切与淡入、入口改绑、中键与版本取消、快捷键、待办恢复、每轮一次、跳过与超时 |
| `Presentation.HourTransition` | 纯黑、目标时间、事件音顺序，无事件与 24:00、零淡入淡出、跨帧去重 |
| `Presentation.BuiltIn` | 内置片段、旧表优先、纯闪屏、禁用、异常资源和清理 |

## 密室物资与时间

- `Rest` 的一小时消耗和 `RestSanity` 在 `Preview` 中算出。正式提交会重验请求，`Step` 使用同一份余量，饱食归零时不恢复理智。存活后才结算到期回执。
- 正确举报在交班前送达时，按 `RewardItem` 把实物记入 `DoorStock`。`Collect` 即时把全部待领物品转入 `Stock` 并清空待领。无货、重复或旧版本请求均被拒绝。门口拆初始纸袋仍走 `OpenBag`。
- 存档沿用 03，旧档无 `DoorStock` 字段时按空处理。场景显隐、UI 刷新和演绎不补发已结算物品。

## 线索板与理智的开发约定

**已接入试玩。** 规则与试行参数见[试玩指南](Prototype.md)。[目标设计](GameplayLoop.md#线索板与理智)还包含未制作的扩展。

- **开局。** 控制器 `ChooseDuration` 选择班次，`BeginShift` 启动一道限时题，`AnswerQuiz` 提交从 0 开始的答案。超时或跳过传 `INDEX_NONE`。模型按 `FShiftOpening` 结算一次，奖品直接进库存。进入密室才开始计时与存档。快玩取 `EndHour`，全天为 24，续局恢复存档中的模式。
- **线索板。** [ClueBoard](../Source/EmptyProject/View/ClueBoard.cpp) 只显示已知人物、标签和线索。拖动开始记录版本，释放时提交 `Pin / 人物 ID / 线索 ID`，也可依次点选。模型只在提交时检查 `MatchPersonIds`。同一线索同时只能挂给一个人，重复提交同一对可撤下。可撤下的 `Pins` 和本轮已奖励的 `MatchedClues` 分开保存。`Supports` 用于印证，`bTarget` 用于举报。
- **事件。** `DT_Events.Chance` 控制出现率。`DT_EventOptions.bSanityRisk` 启用选项失败率。预览按当前理智计算概率，只有能读理智时才显示百分比，确认前可返回整理线索。开局按种子、小时和选项行名预生成随机值，正式提交才用当前理智对应的失败率比较。失败仍消耗时间和成本，常规情报照常送达。免费退出不能有风险或依赖供电。
- **调压。** 控制器 `SelectLine(0..2)` 和 `AdjustVoltage(bRaise)` 提交 `AdjustVoltage / Line1..Line3 / Raise 或 Lower`。[ShiftPower](../Source/EmptyProject/Model/ShiftPower.cpp) 持有真实偏移，跨时先按刚度过的一小时扣黑暗损耗，再判断旧失衡是否跳闸，最后生成新波动。首次跨时至少一路失衡。三路调好即复电。
- **读数。** [PowerPanel](../Source/EmptyProject/View/PowerPanel.cpp) 只读快照 `Power`。极低理智时固定一路偏一格，总警报始终可信。真值随局保存，读数在结算、调试与续局后重建。演绎和重绘无权修改它们。

## 后续顺序

以[架构计划](ArchitecturePlan.md)中的阶段 2 至 5 为准。继续补正式演绎样例、特殊电路故障与应急道具，再扩展抢答赛、全天调查和多周目。热更新素材不能改变玩法结算。

[玩法工作台](AuthoringManual.md) 位于仅编辑器模块 [SurvivorEditor](../Source/SurvivorEditor)。`FAuthoringDraft` 管理配置副本、历史、差异和安全保存。`FAuthoringController` 负责选中行、分支关联和命令。`SAuthoringWorkbench` 用 Slate 编辑和呈现。视图用表名、行 ID 和字段定位，每次修订重新取值，不跨版本保留行指针。校验复用 `UShiftSettings::CheckRules`，试跑使用隔离的 `FShiftModel`。正式资产写入前核查内存和磁盘，保存后独立读回复核。导出的 JSON 只用于对照。

[RoomProfile](../Source/EmptyProject/View/RoomProfile.h) 只描述已有交互和表现。控制器按 ID 选择处理入口、检查输入与调度挂点。房间与案件共享 48 步草稿历史及写盘回滚。编辑器通过 [RoomCatalog](../Source/SurvivorEditor/Private/RoomCatalog.cpp) 读取关卡目录，不更换当前地图。[独立排练](../Source/SurvivorEditor/Private/AuthoringRoomController.cpp) 使用 GUID 临时文件传递房间配置，在加载正式存档前启用隔离。启动参数只在 Editor 构建中生效。运行 `Tools/Test-Authoring.ps1 -ExportDefaults` 另测工作台与 `Survivor.Rehearsal.Profile`。

[案件图](AuthoringManual.md#案件关系)从预览种子和地点规则生成。编辑器 `AuthoringCase::Build` 复用模型生成器及证据索引，检查全部间谍特征能否指向正确人选。控制器按场景筛选，画布只读。修改地点行为和人物规则后重新预览。玩家视图只读取隔离模型生成的逐时已知 ID 和对应公开文字，禁止显示作者关系、身份和未来回执。草稿或试跑参数变更时清空轨迹。

后续开发顺序见[工作台架构与计划](AuthoringPlan.md)。当前只维护 UE 内的一份配置。Web 编辑端与 `data` 分支留待单独立项。具体规则和测试回查[策划案 §4、§8、§10、§13、§15 与附录 A](https://chatgpt.com/space/page_4607984854588191a774dfad2c42fccd)。
