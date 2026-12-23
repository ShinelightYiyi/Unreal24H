# 04 · 密室试玩指南

[项目上下文](ProjectContext.md) · [MVC 与测试说明](DevelopmentFramework.md) · [玩法与故事](GameDesign.md)

**编译当前 Editor 模块后，双击根目录的 [PlayPrototype.cmd](../PlayPrototype.cmd)**。脚本从 UE 5.9 打开独立游戏窗口，载入密室白盒。第一次推荐选 **6 小时快玩** 和「首次值班」。也可以选 **24 小时生存**，两种时长都能体验「北区电厂」，全天模式还可调查「中央车站」。

要在 UE 里编辑，先保存手头工作并重启添加 C++ 模块前打开的旧编辑器。打开 [EmptyProject.uproject](../EmptyProject.uproject)，在内容浏览器找到 `/Game/Survivor/Maps/L_RoomBlockout`，双击后点运行。原桌面地图 `L_OfficePrototype` 保留用于回归测试。项目默认地图仍是 Top Down 模板。

## 先玩一轮

**复现一轮**　在暂停或交班档案里记下本轮种子。去[种子调度](AuthoringManual.md#种子调度)输入号码，点「固定使用预览种子」并保存。选择同样的时长、记忆、抢答结果和操作。调试台修改种子只在重开后生效。完成测试后恢复「每局随机」。

**先破一案**　开局点左侧箭头转向门口，点房门拆纸袋。关闭面板，点右侧箭头返回主桌面，打开墙上的线索板，点第一张卡上的「去终端核验」。在终端点「核验此条情报」并确认。提交后仍是 00:00。点翻页钟等待一小时，到 01:00 回到线索板查看原卡上的核验结果。找出具备该行为所需要素的人，把卡片拖给其中一人。首次匹配成功可恢复理智。若当前无人符合，可等下一位嫌疑人公开。

![电厂第一条疑似情报等待核验](Defaults/RoomPendingLead.png)

**怎样锁定间谍**　电厂开局公开 2 人，01:00、02:00 各增加 1 人。前三份情报从 00:00 起每小时到一份。连续三小时各核验一份，03:00 就能比对三项已证实的间谍特征，找出同时具备三项的唯一人选。把原件挂到此人名下，再用电话举报。全天模式 06:00 开放「中央车站」，08:00 五人到齐，两名间谍需分别举报。详见[案件种子](AuthoringManual.md#案件种子)。

![01:00 查看电厂的核验结果和新情报](Defaults/RoomCases.png)

**体验新任务线**　固定种子 `240011`，选择 **24 小时生存**。06:00 出现「门口的猫」时，点门口处理。轻敲回应和拍门赶走会分别通向「两下爪声」和「访客登记」。前者达到好感度门槛后会在第四段获得面包。猫好感度仅供事件判断，日常界面不显示。

![密室实测。06:00 停电时仍可去门口回应，两种选择均不消耗时间](Defaults/RoomCat.png)

**开局观察**　饱食与水分都是 5 格，每小时各扣半格，面包恢复 3、水恢复 4，补给上限为 5。01:00 若碰翻水杯会再扣半格水。理智、政府信任继续结算，默认只给文字反馈。下文数值供开发核对，玩家要持有对应设备才看得到读数。

新局和续局从**主桌面**开始。点击[主桌面左侧箭头](Defaults/RoomDesk.png)转向门口，点击[门口右侧箭头](Defaults/RoomDoor.png)回到主桌面。[悬停](Defaults/RoomArrowHover.png)只高亮箭头，按住后拖出点击区再松开可取消转身。打开面板、转场或播放演绎时箭头隐藏。鼠标悬停在物件的菱形标记上查看用途，单击打开面板。右键依次取消确认、关闭面板，在门口再按一次回到主桌面。默认 0.45 秒转过 180°，转动时可看见[途经的墙面](Defaults/RoomTurnMid.png)。到达后恢复点击，转身、查看物件都不消耗游戏时间。

**主桌面**　墙上是线索板，桌上有打印机、电话、翻页钟、电脑、笔记本。左前方点补给盘可以吃面包、喝水，每类最多摆两份，准确数量看库存。右前方点休息垫可以伏案休息一小时，暂定恢复 6 点理智，照常扣食水和黑暗损耗。

![拆袋后的主桌面。左前方为补给盘，右前方为休息垫](Defaults/RoomDesk.png)

**门口**　右侧点门或包裹，拆开初始纸袋、领取后续配给。左侧点配电箱，直接在这个视角调节三路电压。墙上读数和面板一起变化，停电时仍有应急照明。门仍然反锁。

![门口。配电箱和门在同一画面，点任一物件即可操作](Defaults/RoomDoor.png)

有待办时，底栏会给出直达按钮。可以暂时离开事件面板，整理线索、调压、收取包裹或吃喝。

按 `P` 暂停、回班次选择或退出。独立窗口可用 `Esc`，编辑器里 `Esc` 通常会结束试玩。保留 `1` 至 `8` 的调试快捷入口，依次为翻页钟、终端、线索板、电话、打印机、补给盘、笔记本和配电箱。

| 时刻 | 操作 | 观察 |
| --- | --- | --- |
| 开局 | 选择时长和记忆，参加 15 秒演播室抢答 | 答对加一份面包。答错、超时或跳过都能领基础补给。右键可退回菜单 |
| 00:00 | 到**门口**拆袋，关闭面板并点右侧箭头回桌前，在线索板阅读电厂第 1 条情报 | 情报中的时间表示案发时刻。疑似情报待核验，暂时不能挂板 |
| 00:00 | 在**终端**点「核验此条情报」。点**翻页钟**等待并确认 | 核验与人物档案咨询共用每小时一次的名额。下个整点看「核验属实」或「核验更正」，可在笔记本回顾 |
| 01:00 | 在**配电箱**选线路，每次升降 5 V，调至 215–225 V。回主桌面核验第 2 条，尝试将第 1 条拖到人物卡，也可先点线索再点人 | 调压免费。失衡跨时会跳闸，修好立即复电。首次正确匹配理智 +15，错放不扣时，撤下重挂不重复领奖 |
| 02:00 | 核验第 3 条，再查电箱，等待一小时 | 四人已公开。若之前断电，先恢复供电再核验。确定的情报可以直接挂板 |
| 03:00 | 比对三张核实后的卡片，整理挂证。在**打印机**处理「卡纸警报」 | 回拨、取出加急传真、调阅打印队列成功后，04:00 会提前收到电厂第 6 条。工人取传真、终端熟练工查队列成功还可分别获得精神监测仪、政府联络接收器。放弃不耗时 |
| 04:00 至 05:00 | 在 **电话** 复核材料，选定嫌疑人并确认举报 | 举报占一小时。正确增加信任，交班前送达的配给要到门口领取。若恰好交班，只结算结果和信任。误报会扣信任 |
| 06:00 或 24:00 | 到达交班时间，查看档案 | 全天模式继续管理食水、调查与电力。记得在饱食归零前点桌上补给盘进食 |

**试一次停电和误读。** 拆袋后先核验第 1 条情报，暂不挂证，连续等待三次。忽略 01:00 的预警，02:00 灯灭、终端断电，03:00 已在黑暗里度过一小时，理智从 32 降至 24。此时一路仪表偏差 5 V。在线索板正确匹配已核实的第一张卡，理智升到 39，仪表恢复。返回电箱让总警报解除，再处理事件。整个调整过程仍是 03:00。

**共鸣支线**　拆袋后，在终端选择已公开人物，贴近录音。可以申请调阅原件，或再听三秒并凭柜号立即提取。第一层各耗 1 格食水，第二层各耗 1.5 格，每层消耗 10 理智。饱食归零会立刻死亡，需要时点桌上补给盘用面包和水。主观记录只能提供调查方向。

## 调表

在内容浏览器打开 [Survivor/Data](../Content/Survivor/Data)。先停止试玩，修改并保存资产，再开始新一轮。独立窗口需要重启才能加载编辑器刚保存的配置。每行的行名是引用 ID，显示名和说明可单独改。

| 资产 | 常用字段 | 调整效果 |
| --- | --- | --- |
| `DA_GameSettings` | `Initial`、`HourlyCost`、`DryBelow`、`LowTrust`、`EndHour`、`Seed` | `CaseRules` 维护[案件种子](AuthoringManual.md#案件种子)，`Seed` 控制配电，`EventRules` 与 `StoryVariables` 见[种子调度](AuthoringManual.md#种子调度)。食水的开局值兼作上限。读数可见性见[监测道具](AuthoringManual.md#食水与监测道具) |
| `DA_GameSettings.Quiz` | `Seconds`、`Prompt`、`Answers`、`CorrectIndex`、`Prize` | 单题倒计时、题面、选项、从 0 开始的正确序号、奖品行名。时间为 0 跳过。更改电压规则后同步改题面 |
| `DA_GameSettings.Power` | `NominalVolts`、`StepVolts`、`DarkSanityCost`、`CriticalSanity` | 安全区为基准电压上下各一步。停电每小时理智 −8，低于 25 会误读 |
| `DA_GameSettings` | `MatchSanity`、`LowSanity`、`LowFailPercent`、`CriticalFailPercent` | 每条首次匹配 +15，低于 45 时风险选项失败率 45%，低于 25 时为 75% |
| `DA_GameSettings` | `RestSanity`、`RewardItem` | 伏案休息的理智恢复量、正确举报送达门口的物品行名。`DT_Actions` 的 `Rest` 为 1 小时，`Collect` 为即时领取 |
| `DT_Items` | `Initial`、`InBag`、`Restore`、`bRevealSanity`、`bRevealTrust` | 开局库存、袋中数量、恢复量和持有显示。监测设备必须将恢复量清零 |
| `DT_Actions` | `Label`、`Verb`、`Hours`、`Cost`、`MinTrust`、`Memory` | 行动名称、机制、耗时、即时成本与门槛。等待、休息、搜查、举报固定 1 小时。事件选项为 0 或 1，其他行动即时 |
| `DA_GameSettings.CaseRules` | `Names`、`Traits`、`Scenes` | 名池、人物要素、场景与人物的公开条件、人数、间谍数量和共用特征 |
| `CaseRules.Scenes` | `Activities`、`LeadCount`、`LeadInterval`、`SuspectPercent`、`FalsePercent` | 在[案件种子](AuthoringManual.md#案件种子)的「地点行为」配置内部地点、关键词、行为和必要人物要素，设置每案情报数量、间隔、疑似率与疑似误报率 |
| `DT_Events` | `Hour`、`Priority`、`Chance`、`RequireClue`、`Choices`、`TriggerCost`、`GrantItem` | 触发扣费与入库、整点、优先级、概率、前置情报或材料 ID、选项列表。持有 `Case.Plant.Trace.1` 即满足该情报前置条件 |
| `DT_EventOptions` | `Action`、`bSanityRisk`、`FailureText`、`bNeedsPower`、`LeadScene`、`GrantItem`、`FollowUp` | 风险选项失败仍扣时间和成本，跳过材料、设备和回访。查队列需要供电 |

### 用「卡纸警报」试改

1. 在 `DT_Events` 找到 `EVT_PRINT_03`。改 `Message` 就能换卡纸描述。`Choices` 的顺序就是按钮顺序。第 4 条电厂情报在 03:00 正常到达。
2. 在 `DT_Actions` 找到 `TakeSheet`。试将 `Cost.Sanity` 改为 5，选择「工人回忆」重开。03:00 的取传真按钮只提示理智会下降。再把 `MindGauge.Initial` 设为 1 并重开，核对具体支出和预计余量。
3. 在 `DT_EventOptions` 找到 `TakeSheet`。`LeadScene=Plant` 让玩家成功时提前收到下一条尚未到期的电厂情报。未拆袋、地点未公开或已发完时跳过。把 `FollowHour` 从 6 改成 5，成功后 `Union` 旧同事来电会提前到 05:00。回访事件行使用 `Hour = -1`，回访不能早于最慢完成时刻或晚于交班。
4. 每个需要选择的事件保留一个即时、无条件、无消耗、无风险且无需供电的出口，如 `Leave`。保留一项正常等一小时的行动，确保最后一小时可以结束。校验失败时开始界面会列出问题。

## 改表现

- [密室白盒](../Content/Survivor/Maps/L_RoomBlockout.umap)内的墙体、家具、灯光、相机和点击范围可分别在关卡里改。移动相机时保留主桌面的 `OfficeSeat` 与 `OfficeZone.Desk` 标签，门口相机保留 `OfficeZone.Door`。转身的[边缘箭头](AuthoringManual.md#边缘箭头)可在工作台调整方向、点击范围和悬停效果，物件无需设置切换机位的目标。
- 移动家具后一起调整对应的 `RoomHotspot` 盒子。保留 Actor 名，装饰几何体不要阻挡 `Visibility` 射线。绑定、提示、数字键、行动、灯光倍率与待办位置在[工作台 → 空间交互](AuthoringManual.md#空间交互)配置，白盒使用 `DA_RoomProfile` 的设置。
- 需要停电熄灭的灯光 Actor 加 `OfficeMains`。替换物件保留 `RoomState` 与用途标签，如 `RoomClock`、`RoomParcel`、`RoomReward`、`RoomL1`。对照 [RoomStage](../Source/EmptyProject/View/RoomStage.cpp) 查看状态绑定。
- [BP_OfficeMode](../Content/Survivor/Blueprints/BP_OfficeMode.uasset) 可换 `HourCue` 报时音和 `Settings`。白盒的视野角、整点黑场在[机位与转场](AuthoringManual.md#机位与转场)配置。要调转头速度和加减速曲线，打开[转头手感](AuthoringManual.md#转头手感)，选择要进入的视角。出现「卡纸警报」待办后首次打开打印机会播放短镜头，空格可跳过，详见[演绎](AuthoringManual.md#演绎)。原办公室保留 `CameraStyle`。
- 当前界面由 C++ 绘制。要自行排版，新建以 `UserWidget` 为父类的 Widget 蓝图，填入 `BP_OfficeMode.InterfaceClass`。用 `Get Owning Player` 转为 `OfficeController`，绑定 `OnDisplay`，构建时主动读一次 `Session.GetSnapshot`。用 `GetSettings` 取表，用 `Session.MakeRequest` 生成带局 ID 与版本号的请求，按钮调用 `Submit` 和 `Confirm`。具体字段见 [MVC 文档](DevelopmentFramework.md#从一次点击到下一整点)。

## 调试、存档与复查

- 进入班次后按 `F1`，可调小时、四项资源、库存、种子和记忆，也能直接触发事件或校验配置。修改后顶部显示 `TEST`，本次调试不覆盖正常存档。跳时会清空待办。要测提前发放和到期去重，应拆袋并从 02:00 走到 05:00，直接触发事件只用于预览。
- 正常班次在 `Saved/SaveGames` 下交替写入 `Survivor_Office_03.sav` 与 `Survivor_Office_03_B.sav`。旧版 01、02 存档保留且不自动导入。从开始界面选择「继续上次值班」恢复。开新局进入密室后会替换当前班次。续局从主桌面开始，未领配给与待办会保留。当前默认规则为 v7，v6 及更早的班次不能续玩，兼容档案保留完成轮数，旧案材料不带入新局。变更规则或引用关系时递增 `RulesVersion`，旧班次会标为不兼容。
- 本机脚本默认使用 `D:\UE\UE_5.9\Engine`。换机器时可设置环境变量 `UE_ENGINE_DIR` 指向实际的 `Engine` 文件夹。启动脚本在缺少编辑器模块时自动构建，改动 C++ 后可在项目根目录用 PowerShell 7 运行以下命令重新构建和验证。

```powershell
.\Tools\Test-Prototype.ps1
```

脚本构建 Editor 并分两个离屏进程运行自动化测试。可用 `-Scene Room` 单跑密室，`-Scene Office` 跑模型、演绎与原办公室，`-SkipBuild` 复用已编译版本。结果见 `Saved/Logs/RoomPlay.log` 和 `OfficePlay.log`，实机截图在 `Saved/Screenshots`。

**范围**　快玩终点取 `EndHour`，生存模式固定到 24:00。三种记忆开放对比。目前用白盒场景和操作面板验证节奏。完整抢答赛、正式美术、特殊故障和应急道具、后半天剧情、正式局间解锁及结局仍待制作。
