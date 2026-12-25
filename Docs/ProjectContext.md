# 《24小时 — The Last Survivor》项目上下文

## 阅读顺序

| 需要做什么 | 对应入口 |
| --- | --- |
| 回查每次开发的改动、验证和对应版本 | [开发日志](DevelopmentLog.md) · 开发结束后随代码自动提交到本地 Git |
| 查看人物标签、拖放线索、理智风险与电压误读 | [最新线索板设计](GameplayLoop.md#线索板与理智) · [开发约定](DevelopmentFramework.md#线索板与理智的开发约定) · 已接入试玩 |
| 查看最新密室设计、资源与事件循环 | [06 · 密室版玩法与资源循环](GameplayLoop.md) · 两种时长共用同一种子生成逻辑 |
| 评审密室版 MVC 重构顺序、演绎与验收 | [07 · 底层架构与开发计划](ArchitecturePlan.md) · [关系图](Architecture.svg) · 分阶段目标，实施情况以开发框架为准 |
| 理解前两轮为什么不同 | [01 · 玩法与故事](GameDesign.md) |
| 布置办公室、选镜头和找实机图 | [02 · 美术与交互参考](ArtDirection.md) |
| 设计 C++、蓝图与配置的边界 | [03 · 开发框架与验收](DevelopmentFramework.md) |
| 编辑事件与内容、试跑草稿、查看默认值 | [09 · 工作台配置说明书](AuthoringManual.md) · [打开工作台](../OpenAuthoring.cmd) · [默认配置快照](Defaults/SurvivorDefaults.json) |
| 规划后续配置工具 | [08 · 工作台架构与计划](AuthoringPlan.md) · [六个工作区](AuthoringWorkflows.md) · [执行与交换约定](AuthoringContract.md) |
| 优化底层架构或为交互插入切景、动画、特效 | [可配置演绎](DevelopmentFramework.md#可配置演绎) · 支持内置镜头、声音、闪屏和蓝图片段，已有打印机样例 |
| 直接试玩、调表、换镜头或换界面 | [04 · 密室试玩指南](Prototype.md) |
| 对照《心灵杀手 2》制作灯光、材质和心理特效 | [05 · 美术制作方案](ArtProduction.md) · [24 张实机参考与灯位](ArtBoard.html) |

日常开发按任务只打开对应的一份。详细数值回查[策划案 v0.9](https://chatgpt.com/space/page_4607984854588191a774dfad2c42fccd)，操作节奏可对照[文字试玩 05](https://chatgpt.com/space/page_ab672684d7648191a1395e0f2327c09f)。

## 工程基线

2026-12-18 在 Windows 本机核验。仓库为 `D:\HomeWork\Project\Unreal24H`，检查时位于 `main`。**当前支持六小时快玩和 24 小时生存。** 在资源管理器中双击 [PlayPrototype.cmd](../PlayPrototype.cmd) 启动独立游戏窗口。C++ 反射类型修改后，旧编辑器仍持有旧模块。退出该工程的编辑器后运行 [Test-Prototype.ps1](../Tools/Test-Prototype.ps1) 重新构建并验证，再打开工程。

| 位置 | 核验结果 |
| --- | --- |
| [EmptyProject.uproject](../EmptyProject.uproject) | 关联 5.9。运行中的编辑器、引擎 `Build.version` 和 MCP 均为 **5.9.0，CL 61469031**。本机引擎目录为 `D:\UE\UE_5.9\Engine`。 |
| 工程类型 | 蓝图和 C++ 混合工程。单一运行时模块 [EmptyProject](../Source/EmptyProject) 分为 Model、View、Controller 与 Tests。保留模板和原插件设置，未增加项目插件。 |
| [SurvivorEditor](../Source/SurvivorEditor) | 2026-12-22 · 工具菜单 →「24 小时 · 玩法工作台」。支持[案件种子](AuthoringManual.md#案件种子)、[种子调度](AuthoringManual.md#种子调度)、事件、[内容库七组基础配置](AuthoringManual.md#内容库)、[食水与监测道具](AuthoringManual.md#食水与监测道具)、[案件关系](AuthoringManual.md#案件关系)、[空间交互与镜头](AuthoringManual.md#空间交互)、[演绎](AuthoringManual.md#演绎)、隔离试跑、检查与应用。在案件种子配置姓名、人物、地点行为与真假概率。案件关系按预览种子生成，只读。选项行动跟随事件流程。房间和演绎可独立排练，使用已保存玩法。JSON v3 只读，含作者真相。见 [Test-Authoring.ps1](../Tools/Test-Authoring.ps1)。 |
| [DefaultEngine.ini](../Config/DefaultEngine.ini) | 编辑器启动地图、游戏默认地图和检查时的当前关卡均为 `/Game/TopDown/Lvl_TopDown`。全局模式为 `BP_TopDownGameMode`。 |
| [Content/Survivor](../Content/Survivor) | 试玩地图 [L_RoomBlockout](../Content/Survivor/Maps/L_RoomBlockout.umap) 使用 `BP_OfficeMode`、主桌面与门口两台固定相机和 `RoomHotspot`。原 `L_OfficePrototype` 保留。`DA_GameSettings` 引用物资、行动、事件、选项四张 DataTable，`DA_RoomProfile` 控制 10 个物件热点、10 个面板、两个方向的转场及灯光和演绎。模板资产未改。 |

## C++ 编译环境

2026-12-15 安装 [Visual Studio 2022 Build Tools](https://learn.microsoft.com/en-us/visualstudio/install/workload-component-id-vs-build-tools?view=vs-2022) 17.14.47。使用 MSVC v143 x64/x86、ATL、Windows 11 SDK 10.0.26100.0、.NET Framework 4.8 SDK 及 Targeting Pack。未安装完整 IDE。UBT 使用引擎随附的 .NET 10。缺少 .NET Framework SDK 时，平台检查仍可能通过，但编辑器构建在 `SwarmInterface` 处失败。

| 实测项目 | 结果 |
| --- | --- |
| 本仓库 `EmptyProject.uproject` | UBT 报告 `Win64 VALID 10.0.26100.0` 和 `buildable: True`，Turnkey 报告 `Status=Valid`、`Sdk_HasBestVersion`。安装前打开的编辑器日志可能保留旧结果。 |
| 独立测试工程 `SurvivalProbe` | 继承相同的项目插件声明。UBT 选用 MSVC **14.44.35230**，Win64 Development Editor 和 Game 均生成反射代码、编译并链接成功，已清理主要构建产物。 |
| 本工程编译 | `EmptyProjectEditor` 和 `EmptyProject` 均已通过 Win64 Development 编译链接。引擎 Fab 插件未声明 ToolsetRegistry 依赖的警告未阻塞构建。未烘焙或打包发行版。 |
| 运行验证 | 在独立编辑器进程编译两份蓝图并启动、退出 PIE。目前通过[自动化脚本](../Tools/Test-Prototype.ps1)验证 18 组模型、存档、演绎和地图交互测试。 |

在仓库根目录用 PowerShell 复查 SDK。以输出里的 `Win64 VALID` 为准。

```powershell
$engine = 'D:\UE\UE_5.9\Engine'
$project = (Resolve-Path .\EmptyProject.uproject).Path
& "$engine\Build\BatchFiles\Build.bat" -Mode=ValidatePlatforms -Platforms=Win64 -OutputSDKs "-Project=$project"
```

## 连接检查

UE 自带实验性插件 Unreal MCP（`ModelContextProtocol` 1.0）。已从运行中的编辑器确认它与 ToolsetRegistry、EditorToolset、AIAssistant、PythonScriptPlugin 均已启用。无需为这套接入另外安装项目插件。

Codex 通过[项目配置](../.codex/config.toml)使用 `unreal`，本机地址为 `http://127.0.0.1:8000/mcp`。检查时新的 Codex 项目会话返回 `connected`，已读到当前关卡，PIE 未运行，当前地图无待保存更改。这些状态会随编辑器变化。

在项目根目录用 PowerShell 7 运行[只读自检](../Tools/Test-UnrealMcp.ps1)。它从 Codex 的有效配置取地址，握手核对完整工程路径，再查询关卡与 PIE，最后关闭自己的 MCP 会话。

```powershell
.\Tools\Test-UnrealMcp.ps1
```

- **使用工具**　按需用 `list_toolsets`、`describe_toolsets`、`describe_tools` 查名称与参数，再用 `call_tool` 调用。写入前用同一会话的 `FileSystemToolset.FileSystemToolset.ResolvePath` 解析 `/Game/`，确认指向本仓库的 `Content/`。关卡可用 `EditorToolset.LevelToolset.GetCurrentLevel` 查询。
- **没有工具**　在工程根目录运行 `codex mcp get unreal`，核对项目受信任且配置已生效。配置变更前打开的对话可能需要新建本项目会话。配置可见只证明已注册。
- **连接失败或工程不匹配**　先停下写入。核对编辑器进程和 `Saved/Logs/EmptyProject.log` 中的 `Starting MCP server`、`Created new HttpListener`。多开时以目标实例为准，端口变化后同步项目配置并重测。保持本机回环地址。
- **命令启动即报 Windows 1385**　先用 `Get-Location` 确认工作区能启动 PowerShell，再查 MCP。本次未复现上一工作区的错误，未更改系统权限。

## 当前范围

[整点转场](Prototype.md#整点转场)在耗时操作后全屏淡黑，显示目标小时，仅有新事件时响一次，再恢复画面和原有演绎。时长在[镜头与灯光 → 机位与转场](AuthoringManual.md#机位与转场)调整，音源沿用 `BP_OfficeMode.HourCue`。

[精简界面](Prototype.md#精简界面)把时钟和食水放在两角，供电异常、交互提示和回执按需显示。物件只在悬停时显示亮点。待办只提示位置，物件面板之间无跳转按钮。电脑核验、案件板挂证、电话举报。案件板用红线表现已挂材料。终端隐藏旧搜查行动。暂停页可查种子，交班记录默认折叠。运行规则和存档结构不变。

**2026-12-23 更新。** [密室试玩](Prototype.md)从主桌面开始，点左侧箭头转向门口，点右侧箭头回桌前。可在[镜头与灯光 → 边缘箭头](AuthoringManual.md#边缘箭头)改离开时的转向及点击区，在[转头手感](AuthoringManual.md#转头手感)按目标视角调速度与曲线。默认 0.45 秒平滑转头，无黑场。主桌面放置补给盘与休息垫，门与配电箱在同一画面。保留抢答、线索匹配、三路供电与演绎。事件在开局预排四段 24 小时计划，正式新局默认随机，作者可固定种子。示例 `240011` 用全天模式走「门口的猫」分支。[多场景案件](DevelopmentFramework.md#种子案件与公开)共享本轮种子，开局生成北区电厂、中央车站的人物与行为情报。固定西门案件、人物表与材料表已移除。人物按条件公开，全天模式 06:00 解锁车站。疑似情报由终端核验，下一整点给出属实或更正，之后才可挂板。电网仍独立。食水满值各 5，每小时各扣 0.5，事件可额外消耗。理智与政府信任默认隐藏，持有精神监测仪或政府联络接收器时分别显示。`Survivor_Office_03` 和 `Survivor_Office_03_B` 继续交替保存。默认规则升至 v7，旧规则下的班次不可续玩，保留跨轮完成次数，旧证据不跨局。01、02 旧档保留且不自动迁移。正式美术、完整演播室、应急道具与后半天叙事待制作。详见[当前接口与测试](DevelopmentFramework.md)。

[自动化验证](DevelopmentFramework.md#自动化验证)覆盖抢答、03:00 卡纸警报、04:00 成功分支提前发放情报、06:00 回访和 24 小时生存。局间成长和七种结局仍在后续范围。
