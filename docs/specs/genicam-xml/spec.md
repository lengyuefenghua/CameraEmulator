# genicam-xml Specification

## Purpose
生成与 GenICam 兼容的相机描述 XML，供客户端读取特性与寄存器映射。

## Requirements

### Requirement: XML and register semantics agree
The simulator SHALL serve GenApi 1.1 XML whose supported feature values, ranges, access modes, and enum values agree with the register behavior. The generated document SHALL validate against the pinned GenApi 1.1 schema and required reference-node contract.
#### Scenario: Client reads and changes a supported feature
Given a client fetched the XML, when it reads or writes a supported feature through GVCP, then the observed register value and subsequent XML projection agree.

### Requirement: Unsupported probes degrade explicitly
The simulator SHALL return a protocol-defined result or documented zero value for unsupported register probes and SHALL emit a rate-limited diagnostic without terminating the control session.
#### Scenario: Client probes an unknown register
Given an active control session, when the client reads an unknown register, then it receives zero and the session remains usable.

### Requirement: PayloadSize 与几何一致
The generated XML SHALL expose a read-only PayloadSize feature that equals width × height × bytes-per-pixel and follows later Width/Height writes, so GenTL producers can size stream buffers before acquisition.
#### Scenario: 客户端打开设备并开流
Given a client fetched the XML and opened the device, when it starts acquisition, then PayloadSize matches the configured geometry and the client allocates buffers without extra register mapping.
