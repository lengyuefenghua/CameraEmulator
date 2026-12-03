# 仓库指令

## Commands
- Configure: `call "C:\Program Files\Microsoft Visual Studio\18\Community\VC\Auxiliary\Build\vcvarsall.bat" x64` then `cmake --preset windows-debug`
- Build: `cmake --build --preset windows-debug`
- Test: `ctest --preset windows-debug --output-on-failure`
- Qt: `G:\QT\6.8.3\msvc2022_64`; CMake/Ninja are under `G:\QT\Tools\`.

## Architecture
- `src/core` is standard-library-only L0; `src/protocol` encodes GVCP/GVSP/GenICam; `src/engine` orchestrates camera state; `src/infra/win32` owns sockets and platform services; `src/app/qt` is the Widgets GUI.
- `RegisterMap` is the source of truth for feature-backed register values; XML is generated from the feature/register catalog.
- External reference sources live in ignored `.reference/`; `docs/reference/sources.md` records pinned commits and licenses.

## Workflow
- Start new work with `using-lazy-flow`; follow active `docs/changes/*/tasks.md` one checkbox at a time.
- Behavior changes require explicit Chinese logs for network I/O, failures, state transitions, and user-visible outcomes; format: ISO time, level, module, source, message.
- Comments are Chinese and only explain non-obvious constraints or platform behavior.
- Tests default to none unless `tdd-cycle` leak/consequence gate passes; no assertions on log/UI copy.
- GUI changes require a text UI sketch; user performs visual acceptance. Never use screenshots or automated UI control.
- No commit or push without explicit user permission; commit requires manual acceptance first.

## 变更日志
- 仓库根 `CHANGELOG.md` 是唯一变更史入口；其他文档只写当前状态。
- 结构：`## 未发布`（进行中）+ 版本段 `## vX.Y.Z`（最新在上），分类用「新增 / 改进 / 修复 / 移除」，无内容不写该分类。
- 每条写用户可观察的行为变化；不写 commit hash、文件名、内部实现、纯重构与格式化。
- 任何行为变更（含 tiny）完成时追加；同一变化只出现一次；发布时把「未发布」改为版本号。

## 用户手册
- 手册源文件：仓库根 `CameraEmulator-Help.html`；随包文件：`CameraEmulator-使用手册.pdf`，由构建脚本用本机 Edge/Chrome 无头打印生成，不入库。
- 应用内帮助入口打开随包 PDF；不重复实现应用内富文本帮助。
- 打印用彩色，背景改白、前景与边框保留；示意图标注“界面示意图，非截图”。
- 写作按 `help-manual` 技能（任务导向、控件名回实现核对、每节 ≤150 字、验收清单）。
- 既有 `*-使用手册.html/pdf` 保持原样，不迁移。

## 内容规范
- 注释、文档、界面文案中禁止写：需求来源、用户原话、开发过程、AI 自述、提示词残留、需求/工单编号，以及“用户要求”“根据需求”“AI 生成”“本文档旨在”“本手册不讲……”“本页面用于……”等元话语。
- 注释：只写约束、原因、边界、风险；TODO 必须带 issue。
- 文档：只写适用对象、前置条件、步骤、预期结果、异常处理。
- 界面：只写状态、动作、结果、错误原因和下一步。
- 需求背景放 issue/ADR/PR，不得进入用户可见内容和普通注释。
