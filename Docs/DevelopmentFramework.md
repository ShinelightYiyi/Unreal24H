# 03 · UE 开发框架与验收

[项目上下文](ProjectContext.md) · [玩法与故事](GameDesign.md) · [美术与交互](ArtDirection.md) · [试玩与调表](Prototype.md)

**v0.1 已在 UE 5.9 工程中实现。** [运行时模块](../Source/EmptyProject/EmptyProject.Build.cs) 只有一个，场景、蓝图与配置在 [Content/Survivor](../Content/Survivor)。地图局部指定游戏模式，保留原工程的启动地图。

## MVC 边界

| 改动目标 | 入口 | 约定 |
| --- | --- | --- |
| Model · 配置和校验 | [ShiftData.h](../Source/EmptyProject/Model/ShiftData.h) 与 [ShiftData.cpp](../Source/EmptyProject/Model/ShiftData.cpp) | 定义六种行结构和 `UShiftSettings`。先用现有字段调内容。增加新的行为类型才扩展枚举与执行逻辑 |
| Model · 玩法 | [ShiftModel.cpp](../Source/EmptyProject/Model/ShiftModel.cpp) | `FShiftModel` 只依赖配置和状态。预览、行动受理、逐小时结算、证据来源、事件、死亡和归档在这里。可脱离地图与 UI 测试 |
| Model · 会话与持久化 | [ShiftSession.h](../Source/EmptyProject/Model/ShiftSession.h) 与 [实现](../Source/EmptyProject/Model/ShiftSession.cpp) | 每个 GameInstance 一份 `UShiftSession`。提供只读快照和预览，管理存档、恢复、调试隔离和整点通知 |
| Controller · 玩家操作 | [OfficeController.cpp](../Source/EmptyProject/Controller/OfficeController.cpp) | `AOfficeController` 处理快捷键、鼠标射线、选人、面板、二次确认和指令分发。`AOfficeMode` 提供关卡配置入口 |
| View · 界面与声音 | [OfficeView.cpp](../Source/EmptyProject/View/OfficeView.cpp) | 默认 `UOfficeView` 用 UMG 承载 Slate。依据快照和预览显示信息，监听通知后刷新，按钮只发请求 |
| View · 场景与镜头 | [OfficeFixture.cpp](../Source/EmptyProject/View/OfficeFixture.cpp) 与 [OfficeCamera.cpp](../Source/EmptyProject/View/OfficeCamera.cpp) | `AOfficeFixture` 显示时钟、材料数量、工卡、纸袋和卡纸。`FOfficeCameraView` 处理镜头靠近、转头和黑场 |

**依赖方向**　Model 不引用 Controller、View、地图、鼠标或控件。Controller 把点击转换为请求，把变化通知 View。View 经控制器提交意图，通过会话读取数据。任何动画、音效和控件刷新都不能推动时间或发奖。

## 从一次点击到下一整点

1. 在 03:00 点击回拨。界面读 `Session.GetSnapshot()`，用当前 `Revision` 构造 `FDeskRequest`。此处 `Action` 和 `Subject` 分别是行动行名和选择行名，样例均为 `CallDuty`，`Evidence` 留空。
2. 调用 `PreviewAction`。返回的 `FDeskOffer.Reason` 为空才可执行。`Hours`、`FinishHour`、`Cost`、`After`、`Warning` 用于显示已知消耗和机会成本。预览不抽事件，预计余量只计确定消耗。
3. 控制器 `Submit` 决定是否进入确认界面，`Confirm` 提交原请求，`Back` 撤销确认。会话 `Execute` 调用模型 `Accept` 再用同一套预览复核。成功后版本递增，扣费并保存待处理结果。过期请求被拒绝。
4. `FShiftModel::Step` 每次只前进一小时。先扣每小时消耗，饱食归零立即判死。存活时结算到期咨询、回执和后果。达到交班时间就归档，之前的时刻才处理例行材料及当小时事件。
5. 04:00 回拨证词和缺页补件各到账一次。每一步保存后广播 `OnHourResolved(Hour)`，全部动作结束或遇到需要回应的事件时，控制器更新场景并广播 `OnDisplay`。两小时动作可在中途被事件打断，即时回应后自动完成余下时间。

## 状态与数据

- **内容**　[DA_GameSettings](../Content/Survivor/Data/DA_GameSettings.uasset) 持有基础数值、版本、随机种子和六张表。表的行名是稳定 ID。具体例子见[配置步骤](Prototype.md#调表)。编辑器运行时拷贝配置，让正在执行的行动沿用同一份规则。
- **本轮**　`FShiftRun` 记录 `FOfficeSnapshot`、种子、已触发事件、已核验和已取原件的对象，以及待兑现队列。按种子和小时抽取至多一个主事件。先比较优先级，同级概率事件在保底事件前，同类按行名排序。补件和回信独立于抽取。
- **证据**　白板支持挂证和撤回，按 `SourceId` 去重。假设用材料关联判断，举报先检查证据来源数，再按本案目标判定回执。主观记忆仅指路。低信任时需两份独立材料。
- **存档**　`UOfficeSave` 同时保存本轮与 `FShiftArchive`。读档校验规则版本、终点和数据引用，恢复未完成部分。跨轮仅保留完成次数和可挂证材料 ID 集合。旧材料不进入新一轮白板。调试修改隔离于正常存档。

## 阶段 A

本次验证了固定案件、四人班表、四项资源、两层共鸣、三种开局记忆与《第三联》的不同取舍。测试入口为 [Tools/Test-Prototype.ps1](../Tools/Test-Prototype.ps1)。

| 自动化用例 | 重点 |
| --- | --- |
| `Survivor.Model.PrinterBranches` | 三种记忆、03:00 中断、04:00 补发、缺水时 05:00 取纸、06:00 回访及跨轮隔离 |
| `Survivor.Model.Investigation` | 咨询占用、共鸣支出、原件去重、低信任举报和回执重载 |
| `Survivor.Model.TimeAndSave` | 两小时行动中断与恢复、误报、饥饿判死、23:00 到 24:00、无效配置 |
| `Survivor.Model.RandomSignals` | 32 个种子、相同输入复现、材料前置条件、概率和保底路线均可达 |
| `Survivor.Model.DiskRoundTrip` | 独立临时存档跨会话恢复，调试重开不覆盖原进度 |
| `Survivor.Play.Walkthrough` | [地图内操作](../Source/EmptyProject/Tests/OfficePlayTest.cpp) 用 Slate 模拟点击时钟和底部补给按钮，其余行动通过控制器从开局走到正确举报和交班 |

[模型测试](../Source/EmptyProject/Tests/ShiftModelTests.cpp) 直接读取实际样表。改动样例 ID、时间、数值或核心文案时，复核断言是否仍对应设计。自动化可以检验结果，玩家能否在切换前预判代价、切换后注意到变化，仍需真人试玩。

## 后续顺序

- **B · 完整一轮**　扩到抢答、24 小时、两地调查、低理智干扰、自动补给和普通结算。验证零分可生存，低信任有补救，23:00 举报可结算，未用共鸣也能查案。
- **C · 多周目**　用真实局间选择替换调试记忆。验证心灵空间、两段记忆、三份票据和跨轮存档。
- **D · 内容扩展**　逐步扩充地点、人物、随机事件、案件组合和七种结局。用固定种子回放，验证关键证据均有可行路线。

Web 配置器与 `data` 分支属于后续设想。当前只维护 UE 内的一份配置。具体规则和测试回查[策划案 §4、§8、§10、§13、§15 与附录 A](https://chatgpt.com/space/page_4607984854588191a774dfad2c42fccd)。
