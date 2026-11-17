# 参考语料

本项目只将公开实现作为协议/节点契约参考，不复制其生产实现代码。仅保留 XML 校验所需的 GenApi XSD；其他参考源码不随仓库分发。

## Aravis

- 项目：[Aravis](https://github.com/AravisProject/aravis)，固定 commit `482547a3d56e3aa8d22d7ffed33c9f1588bfe17a`。
- 项目：[Aravis](https://github.com/AravisProject/aravis)，schema 来源固定 commit `482547a3d56e3aa8d22d7ffed33c9f1588bfe17a`。
- 仅保留 `tests/fixtures/genicam/GenApiSchema_Version_1_1.xsd` 用于离线 XML 结构校验，不在构建或测试时联网下载。
- XSD 自带 EMVA GenICam license notice；该文件按其原始 notice 使用。Aravis 其余 LGPL 源码不复制或分发。

## 交叉核对

- [Aravis Wireshark dissectors](https://github.com/AravisProject/aravis-misc/tree/main/wireshark-dissectors)：协议报文独立解码参考；不复制源码。
- [viva-genicam / viva-fake-gige](https://github.com/VitalyVorobyev/viva-genicam/tree/main/crates/viva-fake-gige)：独立 Rust 模拟器实现，用于核对行为边界；非兼容性认证来源。
- 真实 MVS XML：当前未提供、开发机未安装 MVS。若后续提供，放入 `.reference/vendor/` 并在变更记录中写明来源与许可证。

## Wintun

- 项目：[Wintun](https://www.wintun.net/)，随包分发的 `wintun\bin\amd64\wintun.dll` 为官方发布的预编译二进制，仅作为 L3 隧道组件调用，不修改其源码。
- 许可证：WireGuard 项目 GPL-2.0（预编译 DLL 按其发布条款使用；本项目不静态链接、不修改）。

## INOVANCE / INOVISION SDK（仅本机诊断）

- 本机安装路径：`C:\Program Files\INOVISION\INOMV\Development`（头文件、库与示例）。
- 仅用于 `tools/inomv_sdk_probe.cpp` 的本地互操作诊断，不随本项目分发任何 SDK 文件或示例代码。
- 许可证：以厂商安装包条款为准；项目仓库只保留自写的探针源码。
