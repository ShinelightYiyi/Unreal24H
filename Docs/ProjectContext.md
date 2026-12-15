# 《24小时 — The Last Survivor》项目上下文

## 工程基线

2026-12-15 在 Windows 本机核验。仓库为 `D:\HomeWork\Project\Unreal24H`，检查时位于 `main`，起点为 `d3857ee`。当前只有 UE 模板和开发接入文件，游戏系统仍在策划和 HTML 原型阶段。

| 位置 | 核验结果 |
| --- | --- |
| [EmptyProject.uproject](../EmptyProject.uproject) | 关联 5.9。运行中的编辑器、引擎 `Build.version` 和 MCP 均为 **5.9.0，CL 61469031**。本机引擎目录为 `D:\UE\UE_5.9\Engine`。 |
| 工程类型 | Top Down 蓝图模板。未声明 C++ 模块，根目录无 `Source/`、`Plugins/`。项目显式启用 ModelingToolsEditorMode（仅编辑器）、GameplayStateTree、ControlRig 和 FullBodyIK。 |
| [DefaultEngine.ini](../Config/DefaultEngine.ini) | 编辑器启动地图、游戏默认地图和检查时的当前关卡均为 `/Game/TopDown/Lvl_TopDown`。全局模式为 `BP_TopDownGameMode`。 |
| [Content/TopDown](../Content/TopDown) | 角色、控制器、游戏模式蓝图及点击和触摸移动输入。整个 Content 当时有 1 张地图、243 个 uasset，另含模板角色、光标、原型关卡素材及外部 Actor 和对象。 |

**C++ 开工前的环境缺口**　启动时 `Saved/Logs/AutoSDKInfo.txt` 报告 Win64 找不到有效 SDK，`buildable: False`。本机日志给出的最低版本为 `10.0.22621.0`。未检测到常规 Visual Studio C++ 工具链。先复核 MSVC、Windows SDK 和 UE 的 Win64 检测结果，再创建首个 C++ 模块并验证 Editor 构建。此次未编译。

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

## 玩法与资料

- [完整策划案 v0.9 · 试玩 05 修订稿](https://chatgpt.com/space/page_4607984854588191a774dfad2c42fccd)　按章节查阅。§3 场景，§4 时间与资源，§5–8 案件、共鸣和事件，§9–11 局间与七种结局，§15 制作顺序和验收，附录 A/B 配置与待定项。
- [HTML 文字试玩 05](https://chatgpt.com/space/page_ab672684d7648191a1395e0f2327c09f)　页面中的 `Survivor24H.html` 可对照共鸣操作。独立片段从 01:00 开始，可比较听到脚步就收手和再听三秒两条路径。片段与正篇存档隔离。

**体验目标**　1980 年代冷战谍报、半写实电影质感，结合模拟信号恐怖和超现实心理悬疑。玩家坐在办公室，通过物件观察和点击。每次拨动时间都带来值得查看的变化。有限物资迫使玩家取舍，多轮记忆让生存管理逐步让位于案件调查。

**已定循环**　演播室限时抢答取得物资 → 办公室生存 24 小时 → 逐步发现嫌疑人与地点，通过白板推理、核验、搜查和举报追查案件 → 结算后进入心灵空间，选择记忆、拼接真相，再次开始。整点事件及延迟反馈贯穿一轮。共鸣允许透支资源换调查机会。正式目标包含七种结局。

### v0.9 试行规则与回归重点

以下用于原型验收，具体数值、剧情示例与冲突优先级仍可调整。

| 机制 | 需要保持的行为 |
| --- | --- |
| 时钟 | 阅读和连线免费。确认时校验期限并只扣一次成本。多小时行动逐个整点结算，先消耗饱食和水分并判死亡，再兑现到期结果，最后更新事件和情报。23:00 提交的一小时行动可在 24:00 收到回执，午夜不再派新任务。 |
| 生存 | 饱食归零死亡，缺水延长费力动作，政府信任影响搜查和支援，理智影响信息质量。自动补给只能用现有库存。零答对也要留有生存路线。 |
| 调查 | 班次和调查进度共同解锁新地点。核验与假设共用咨询机会，下一整点回信。区分事件发生时间和材料取得时间，同源副本只算一次。关键证据受干扰时保留替代入口。 |
| 共鸣 | 不推进时钟。贴近后可停手等调阅，深入可凭柜号立即取一份原件。主观笔记不能作证。回听不重复扣费，读档不重复取件，普通调查也能成立。 |
| 存档 | 本轮时钟、资源、案件、白板和待回执与跨轮记忆、已知地点、能力、真相拼图和结局分开。续局恢复原选择和待办，新一轮不能用旧证据直接举报。 |

## 下一步候选

按策划案 §15.1，先验证一个桌面上的 **6 个可重复测试小时**。用时钟、终端、笔记、电话和一次打印机卡纸，让玩家能预判回信、看懂时间成本、说出错过了什么。后续先扩展到完整 24 小时，再验证下一轮携带记忆如何改变同一次卡纸的选择。此顺序供开发者排期，尚未开始实现。
