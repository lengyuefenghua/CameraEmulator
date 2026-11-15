# tunnel-http-xml Specification

## Purpose
通过 Wintun 对等网络提供 XML 的 HTTP 隧道回退通道。

## Requirements

### Requirement: 隧道内兼容 XML 获取
应用 MUST 通过发现应答与 XML URL 寄存器公布 `Local:///` 形式的内存地址，并支持客户端按客户端请求的块大小（单次 ≤1024 字节）分块读取该 XML 内存；应用 MAY 保留最小 TCP HTTP 响应作为回退。内容仅由已支持 RegisterMap 功能生成。

#### Scenario: MVS 读取相机 XML
- 当 MVS 根据发现应答中的 XML URL 读取 XML 时，它通过分块内存读取获得完整且与当前相机端地址一致的兼容 XML。
