# 04 · 密室试玩指南

[项目上下文](ProjectContext.md) · [MVC 与测试说明](DevelopmentFramework.md) · [玩法与故事](GameDesign.md)

**编译当前 Editor 模块后，双击根目录的 [PlayPrototype.cmd](../PlayPrototype.cmd)**。脚本从 UE 5.9 打开独立游戏窗口，直接进入办公室。第一次推荐选 **6 小时快玩** 和「首次值班」。也可以选 **24 小时生存**，两种时长共用一个案件、4 名嫌疑人和 16 份材料。调查内容集中在前六小时。

要在 UE 里编辑，先保存手头工作并重启添加 C++ 模块前打开的旧编辑器。打开 [EmptyProject.uproject](../EmptyProject.uproject)，在内容浏览器找到 `/Game/Survivor/Maps/L_OfficePrototype`，双击后点运行。项目默认地图仍是 Top Down 模板。

## 先玩一轮

左键点桌面物件，鼠标移到画面左右边缘转头。右键返回或取消确认。底部按钮和数字键 `1` 至 `8` 也可以切换物件。用 `P` 暂停、回班次选择或退出。独立窗口可用 `Esc`，编辑器里 `Esc` 通常会结束试玩。

| 时刻 | 操作 | 观察 |
| --- | --- | --- |
| 开局 | 选择时长和记忆，参加 15 秒演播室抢答 | 答对加一份面包。答错、超时或跳过都能领基础补给。右键可退回菜单 |
| 00:00 | 点 **6 补给架** 拆袋，在 **3 线索板** 对照夜班、用车情况，将下方纸联拖给上方的人。也可以先点线索再点人 | 正确关联后理智 +15。错放不扣时、不发奖。撤下重挂不重复领奖。关联也可能是不在场证明 |
| 00:00 | 在 **2 终端** 选人、核验纸联。点 **1 翻页钟** 等待并确认 | 核验不走时，下一整点收到回信、完整班表和西门记录。**7 笔记本** 可回看 |
| 01:00 | 点 **8 配电箱**，先选一路，再升压或降压，每次 5 V。三路都保持在 215–225 V | 调压免费。第一次波动必有预警。失衡持续到下一整点会跳闸。修好最后一路立即复电 |
| 02:00 | 对照新材料，匹配、搜查或提出假设。再次检查电箱 | 同一来源只算一份。带着预警跨时，确认框会提示停电风险 |
| 03:00 | 在 **5 打印机** 处理卡纸与来电。可先整理线索、修电，再回到打印机 | 回拨、取纸、查队列三选一，后两种各需相应记忆。放弃不耗时。理智低时会显示失败率 |
| 04:00 至 05:00 | 在 **4 电话** 复核材料，选定嫌疑人并确认举报 | 举报占一小时。正确增加信任和配给。误报会扣信任 |
| 06:00 或 24:00 | 到达交班时间，查看档案 | 全天模式继续管理食水、调查与电力。记得在饱食归零前从补给架进食 |

**试一次停电和误读。** 拆袋后暂不匹配线索，连续等待三次。01:00 预警，02:00 灯灭、终端断电，03:00 在黑暗里度过一小时，理智从 32 降至 24。此时有一路仪表偏差 5 V。打开线索板正确匹配一条，理智升到 39，仪表恢复。再匹配一条可把卡纸选项失败率从 45% 降至 0。返回电箱让总警报解除，再处理事件。整个调整过程仍是 03:00。

**共鸣支线**　取得完整班表后，在终端贴近录音。可以申请调阅原件，或再听三秒并凭柜号立即提取。共鸣消耗饱食、水分和理智。饱食归零会立刻死亡，需要时去补给架用面包和水。主观记录只能提供调查方向。

## 调表

在内容浏览器打开 [Survivor/Data](../Content/Survivor/Data)。先停止试玩，修改并保存资产，再开始新一轮。独立窗口需要重启才能加载编辑器刚保存的配置。每行的行名是引用 ID，显示名和说明可单独改。

| 资产 | 常用字段 | 调整效果 |
| --- | --- | --- |
| `DA_GameSettings` | `Initial`、`HourlyCost`、`DryBelow`、`LowTrust`、`EndHour`、`Seed`、`HourlyClues` | 初始资源、小时消耗、阈值、终点、随机种子和每小时材料。数组第 0 项对应 01:00 |
| `DA_GameSettings.Quiz` | `Seconds`、`Prompt`、`Answers`、`CorrectIndex`、`Prize` | 单题倒计时、题面、选项、从 0 开始的正确序号、奖品行名。时间为 0 跳过。更改电压规则后同步改题面 |
| `DA_GameSettings.Power` | `NominalVolts`、`StepVolts`、`DarkSanityCost`、`CriticalSanity` | 安全区为基准电压上下各一步。停电每小时理智 −8，低于 25 会误读 |
| `DA_GameSettings` | `MatchSanity`、`LowSanity`、`LowFailPercent`、`CriticalFailPercent` | 每条首次匹配 +15，低于 45 时风险选项失败率 45%，低于 25 时为 75% |
| `DT_Items` | `Initial`、`InBag`、`Restore` | 分开设定开局库存、袋中数量和使用效果 |
| `DT_Actions` | `Label`、`Verb`、`Hours`、`Cost`、`MinTrust`、`Memory` | 行动名称、机制、耗时、即时成本与门槛。等待、搜查、举报固定 1 小时。事件选项为 0 或 1，其他行动即时 |
| `DT_Characters` | `Tags`、`bOnFirstCard`、`bTarget`、`VerifyClue`、`SearchClue`、`LockerClue`、`Voice`、`Memory` | 公开标签、工卡、身份、三类调查材料和两层共鸣文本 |
| `DT_Clues` | `Label`、`Body`、`SourceId`、`bCanPin`、`MatchPersonIds`、`Supports` | 可关联人物与支持指控的人物分别填写。同来源的两份复印件只算一份 |
| `DT_Events` | `Hour`、`Priority`、`Chance`、`RequireClue`、`Choices`、`bHoldBrief` | 整点、优先级、概率、前置材料、选项列表与例行情报延后 |
| `DT_EventOptions` | `Action`、`bSanityRisk`、`FailureText`、`bNeedsPower`、`GrantClue`、`FollowUp` | 风险选项失败仍扣时间和成本，跳过材料和回访。查队列需要供电 |

### 用《第三联》试改

1. 在 `DT_Events` 找到 `EVT_PRINT_03`。改 `Message` 就能换卡纸描述。`Choices` 的顺序就是按钮顺序，`bHoldBrief` 会将例行材料顺延一小时。
2. 在 `DT_Actions` 找到 `TakeSheet`。试将 `Cost.Sanity` 改为 5，选择「工人回忆」重开。03:00 的取纸按钮和确认预览都应显示理智支出。
3. 在 `DT_EventOptions` 找到 `TakeSheet`。`GrantClue` 指向 `Third`，`FollowUp` 指向 `Union`。将 `FollowHour` 从 6 改成 5，旧同事来电会提前到 05:00。回访事件行使用 `Hour = -1`，回访不能早于最慢完成时刻或晚于交班。
4. 每个需要选择的事件保留一个即时、无条件、无消耗、无风险且无需供电的出口，如 `Leave`。保留一项正常等一小时的行动，确保最后一小时可以结束。校验失败时开始界面会列出问题。

## 改表现

- 在 [BP_OfficeMode](../Content/Survivor/Blueprints/BP_OfficeMode.uasset) 的类默认值中找 `Office`。`CameraStyle` 控制转头范围、速度、靠近比例、构图偏角、插值速度和过渡黑场。`HourCue` 可以换成一次性的报时音。`Settings` 指向整套配置。
- 调整关卡中带 `OfficeSeat` 标签的摄像机可以改变坐姿、初始构图和视野。替换 [BP_Station](../Content/Survivor/Blueprints/BP_Station.uasset) 的模型时保留 `Station`，可点击的组件需要阻挡 `Visibility` 射线。文字标签 `Time`、`Counter` 及模型标签 `Bag`、`Jam`、`Roster` 用于自动刷新。随电路开关的灯光 Actor 或物件组件可打上 `OfficeMains` 标签。持续状态用 `OnDisplayChanged` 刷新。一次性片段与固定机位参照[可配置演绎](DevelopmentFramework.md#可配置演绎)。
- 当前界面由 C++ 绘制。要自行排版，新建以 `UserWidget` 为父类的 Widget 蓝图，填入 `BP_OfficeMode.InterfaceClass`。用 `Get Owning Player` 转为 `OfficeController`，绑定 `OnDisplay`，构建时主动读一次 `Session.GetSnapshot`。用 `GetSettings` 取表，用 `Session.MakeRequest` 生成带局 ID 与版本号的请求，按钮调用 `Submit` 和 `Confirm`。具体字段见 [MVC 文档](DevelopmentFramework.md#从一次点击到下一整点)。

## 调试、存档与复查

- 进入班次后按 `F1`，可调小时、四项资源、库存、种子和记忆，也能直接触发事件或校验配置。修改后顶部显示 `TEST`，本次调试不覆盖正常存档。跳时会清空待办。要测完整中断与补发，应从 02:00 走到 03:00，直接触发事件只用于预览。
- 正常班次在 `Saved/SaveGames` 下交替写入 `Survivor_Office_03.sav` 与 `Survivor_Office_03_B.sav`。旧版 01、02 存档保留且不自动导入。从开始界面选择「继续上次值班」恢复。选择开局记忆会覆盖当前班次。变更规则或引用关系时递增 `RulesVersion`，旧班次会标为不兼容。
- 本机脚本默认使用 `D:\UE\UE_5.9\Engine`。换机器时可设置环境变量 `UE_ENGINE_DIR` 指向实际的 `Engine` 文件夹。启动脚本在缺少编辑器模块时自动构建，改动 C++ 后可在项目根目录用 PowerShell 7 运行以下命令重新构建和验证。

```powershell
.\Tools\Test-Prototype.ps1
```

该脚本编译 Editor 目标，在独立的离屏游戏进程中运行13 组测试。结果见 `Saved/Logs/OfficePlay.log`，实机截图在 `Saved/Screenshots`。使用 `-SkipBuild` 可复测已编译版本。

**范围**　快玩终点取 `EndHour`，生存模式固定到 24:00。三种记忆开放对比。当前使用桌面机位和操作面板。完整抢答赛、门口与沙发的独立机位、特殊故障和应急道具、后半天剧情、正式局间解锁及结局仍待制作。
