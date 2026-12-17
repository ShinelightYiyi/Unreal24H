# 《24小时 — The Last Survivor》开发日志

按日期倒序记录。运行 `git log --oneline -- Docs/DevelopmentLog.md` 查找对应提交，再用 `git show <短哈希>` 查看完整改动。补记的历史版本以条目中的原提交为准。

## 2026-12-17 · 建立开发日志与本地自动提交规则

- 将开发结束后记录改动、验证结果并自动提交的流程写入 [项目规范](../AGENTS.md)，在[项目上下文](ProjectContext.md)增加回查入口。
- 本次只改文档。核对了历史提交、文档链接及 Git 差异，未重复构建 UE。

## 2026-12-17 · 优化框架

补记原提交 `b3d9377`，可运行 `git show b3d9377` 查看。

- 统一即时和一小时行动的结算，拆分场景绑定与开局，增加交付编号、固定机位、事件面板路由及[可配置演绎](DevelopmentFramework.md#可配置演绎)。
- 新版存档交替写入 `Survivor_Office_02` 与 `Survivor_Office_02_B`。旧版 `Survivor_Office_01` 保留，不自动导入。
- 原工程 Game 构建通过。隔离副本 Editor 构建通过，[自动化测试](../Tools/Test-Prototype.ps1) 10 项全部通过。该次验证未替换正在运行的编辑器模块。
- 试玩内容仍为六小时办公室样例。正式演绎素材、电箱和完整全天玩法待开发。
