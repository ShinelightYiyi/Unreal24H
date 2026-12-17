# 04 · 六小时办公室样例使用指南

[项目上下文](ProjectContext.md) · [MVC 与测试说明](DevelopmentFramework.md) · [玩法与故事](GameDesign.md)

**编译当前 Editor 模块后，双击根目录的 [PlayPrototype.cmd](../PlayPrototype.cmd)**。脚本从 UE 5.9 打开独立游戏窗口，直接进入办公室。游戏目前提供一个固定案件、4 名调查对象、16 份材料和 00:00 至 06:00 的可玩班次。可以对照三种开局记忆重复试玩。

要在 UE 里编辑，先保存手头工作并重启添加 C++ 模块前打开的旧编辑器。打开 [EmptyProject.uproject](../EmptyProject.uproject)，在内容浏览器找到 `/Game/Survivor/Maps/L_OfficePrototype`，双击后点运行。项目默认地图仍是 Top Down 模板。

## 先玩一轮

左键点桌面物件，鼠标移到画面左右边缘转头。右键返回或取消确认。底部按钮和数字键 `1` 至 `7` 也可以切换物件。用 `P` 暂停、回班次选择或退出。独立窗口可用 `Esc`，编辑器里 `Esc` 通常会结束试玩。

| 时刻 | 操作 | 观察 |
| --- | --- | --- |
| 00:00 | 选「首次值班」，点 **6 补给架** 拆袋。在 **2 终端** 选人并核验纸联 | 右下方笔记本记录新材料。咨询不走时，本小时仍能行动 |
| 01:00 | 点 **1 翻页钟**，等待下一整点并确认。打开 **7 笔记本** | 核验回信、完整班表和西门记录到达。对照工号和时间 |
| 01:00 至 02:00 | 在 **3 白板** 选人，点材料挂证，再点同一材料可以撤下。在终端提交假设，再等一小时 | 不同来源的材料能相互印证。注意 02:00 值班员便笺 |
| 03:00 | 等到打印机卡纸。点 **5 打印机**，第一次可选「回拨值班员」 | 电话、取纸和查队列互斥。选「让旧纸退回机内」能保留这一小时 |
| 04:00 至 05:00 | 对照补件和回信，选定嫌疑人并挂证。在电话面板复核材料，确认拨号举报 | 举报占一小时。收到回执后，在电话或笔记本查看判定 |
| 06:00 | 继续推进到交班，查看档案。点「下一轮」换一段记忆 | 工人可以取旧纸，熟练工可以调打印队列。留意两条路线在交班前收到的不同来电 |

**共鸣支线**　取得完整班表后，在终端贴近录音。可以申请调阅原件，或再听三秒并凭柜号立即提取。共鸣消耗饱食、水分和理智。饱食归零会立刻死亡，需要时去补给架用面包和水。主观记录只能提供调查方向。

## 调表

在内容浏览器打开 [Survivor/Data](../Content/Survivor/Data)。先停止试玩，修改并保存资产，再开始新一轮。独立窗口需要重启才能加载编辑器刚保存的配置。每行的行名是引用 ID，显示名和说明可单独改。

| 资产 | 常用字段 | 调整效果 |
| --- | --- | --- |
| `DA_GameSettings` | `Initial`、`HourlyCost`、`DryBelow`、`LowTrust`、`EndHour`、`Seed`、`HourlyClues` | 初始资源、小时消耗、阈值、终点、随机种子和每小时材料。数组第 0 项对应 01:00 |
| `DT_Items` | `Initial`、`InBag`、`Restore` | 分开设定开局库存、袋中数量和使用效果 |
| `DT_Actions` | `Label`、`Verb`、`Hours`、`Cost`、`MinTrust`、`Memory` | 行动名称、机制、耗时、即时成本与门槛。等待、搜查、举报固定 1 小时。事件选项为 0 或 1，其他行动即时 |
| `DT_Characters` | `bOnFirstCard`、`bTarget`、`VerifyClue`、`SearchClue`、`LockerClue`、`Voice`、`Memory` | 工卡、身份、三类调查材料和两层共鸣文本 |
| `DT_Clues` | `Label`、`Body`、`SourceId`、`bCanPin`、`Supports` | 证据描述、能否挂证、来源及支持对象。同来源的两份复印件只算一份 |
| `DT_Events` | `Hour`、`Priority`、`Chance`、`RequireClue`、`Choices`、`bHoldBrief` | 整点、优先级、概率、前置材料、选项列表与例行情报延后 |
| `DT_EventOptions` | `Action`、`Warning`、`Result`、`GrantClue`、`FollowUp`、`FollowHour` | 选项对应行动、预告、结果、材料、回访事件 ID 和回访整点 |

### 用《第三联》试改

1. 在 `DT_Events` 找到 `EVT_PRINT_03`。改 `Message` 就能换卡纸描述。`Choices` 的顺序就是按钮顺序，`bHoldBrief` 会将例行材料顺延一小时。
2. 在 `DT_Actions` 找到 `TakeSheet`。试将 `Cost.Sanity` 改为 5，选择「工人回忆」重开。03:00 的取纸按钮和确认预览都应显示理智支出。
3. 在 `DT_EventOptions` 找到 `TakeSheet`。`GrantClue` 指向 `Third`，`FollowUp` 指向 `Union`。将 `FollowHour` 从 6 改成 5，旧同事来电会提前到 05:00。回访事件行使用 `Hour = -1`，回访不能早于最慢完成时刻或晚于交班。
4. 每个需要选择的事件保留一个即时、无条件、无消耗的出口，如 `Leave`。保留一项正常等一小时的行动，确保最后一小时可以结束。校验失败时开始界面会列出问题。

## 改表现

- 在 [BP_OfficeMode](../Content/Survivor/Blueprints/BP_OfficeMode.uasset) 的类默认值中找 `Office`。`CameraStyle` 控制转头范围、速度、靠近比例、构图偏角、插值速度和过渡黑场。`HourCue` 可以换成一次性的报时音。`Settings` 指向整套配置。
- 调整关卡中带 `OfficeSeat` 标签的摄像机可以改变坐姿、初始构图和视野。替换 [BP_Station](../Content/Survivor/Blueprints/BP_Station.uasset) 的模型时保留 `Station`，可点击的组件需要阻挡 `Visibility` 射线。文字标签 `Time`、`Counter` 及模型标签 `Bag`、`Jam`、`Roster` 用于自动刷新。持续状态用 `OnDisplayChanged` 刷新。一次性片段与固定机位参照[可配置演绎](DevelopmentFramework.md#可配置演绎)。
- 当前界面由 C++ 绘制。要自行排版，新建以 `UserWidget` 为父类的 Widget 蓝图，填入 `BP_OfficeMode.InterfaceClass`。用 `Get Owning Player` 转为 `OfficeController`，绑定 `OnDisplay`，构建时主动读一次 `Session.GetSnapshot`。用 `GetSettings` 取表，用 `Session.MakeRequest` 生成带局 ID 与版本号的请求，按钮调用 `Submit` 和 `Confirm`。具体字段见 [MVC 文档](DevelopmentFramework.md#从一次点击到下一整点)。

## 调试、存档与复查

- 进入班次后按 `F1`，可调小时、四项资源、库存、种子和记忆，也能直接触发事件或校验配置。修改后顶部显示 `TEST`，本次调试不覆盖正常存档。跳时会清空待办。要测完整中断与补发，应从 02:00 走到 03:00，直接触发事件只用于预览。
- 正常班次在 `Saved/SaveGames` 下交替写入 `Survivor_Office_02.sav` 与 `Survivor_Office_02_B.sav`。旧 `Survivor_Office_01.sav` 保留且不自动导入。从开始界面选择「继续上次值班」恢复。选择开局记忆会覆盖当前班次。变更规则或引用关系时递增 `RulesVersion`，旧班次会标为不兼容。
- 本机脚本默认使用 `D:\UE\UE_5.9\Engine`。换机器时可设置环境变量 `UE_ENGINE_DIR` 指向实际的 `Engine` 文件夹。启动脚本在缺少编辑器模块时自动构建，改动 C++ 后可在项目根目录用 PowerShell 7 运行以下命令重新构建和验证。

```powershell
.\Tools\Test-Prototype.ps1
```

该脚本编译 Editor 目标，在独立的离屏游戏进程中运行十组测试。结果见 `Saved/Logs/OfficePlay.log`，实机截图在 `Saved/Screenshots`。使用 `-SkipBuild` 可复测已编译版本。

**范围**　当前时钟可配置到 24:00，配套剧情集中在前六小时。三种记忆开放给试玩者对比。演播室抢答、多地点调查、正式局间解锁、完整结局和成品美术仍待制作。
