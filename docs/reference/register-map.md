# 寄存器地址表（GigE Vision）

## 规则

1. `0x0000–0x0FFF` 是 GigE Vision **Bootstrap** 区，只放标准寄存器。
2. `0x0200–0x03FF`（XML URL 0）与 `0x0400–0x05FF`（XML URL 1）是 XML 地址窗口，**任何特性寄存器不得落入**。
3. 厂商自定义特性寄存器统一从 `0x00010000` 起（见 `src/core/register_addresses.hpp`）。
4. 一个地址只允许一个寄存器节点；多个特性共享同一寄存器时，GenICam XML 复用同一个 `pValue`。
5. 由 `tests/unit/test_register_map_contract.cpp` 强制：地址唯一、`pValue` 必须存在、不得落入 XML URL 窗口。

## Bootstrap（标准，地址固定）

| 地址 | 名称 | 说明 |
|---|---|---|
| 0x0000 | GevVersion | 规格版本 |
| 0x0004 | GevDeviceMode | 设备模式 |
| 0x0024 / 0x0034 / 0x0044 | CurrentIP / Subnet / Gateway | 网络参数 |
| 0x0048 / 0x0068 / 0x0088 / 0x00A8 / 0x00D8 / 0x00E8 | Vendor / Model / Version / ManufacturerInfo / Serial / UserName | 设备标识 |
| 0x0200 / 0x0400 | XML URL 0 / 1 | 512 字节窗口 |
| 0x0904 | GevStreamChannelCount | 流通道数（1） |
| 0x0938 | GevHeartbeatTimeout | 心跳超时（毫秒） |
| 0x093C / 0x0940 | TimestampTickFrequency High/Low | 时间戳频率 |
| 0x0944 | GevTimestampControl | 时间戳锁存命令 |
| 0x0948 / 0x094C | TimestampValue High/Low | 时间戳值 |
| 0x0A00 | GevCCP | 控制通道权限 |
| 0x0D00 | GevSCPHostPort | 流目标端口 |
| 0x0D04 | GevSCPSPacketSize | 包大小（协商：越界返回 InvalidParameter，按低 30 位解释） |
| 0x0D08 | GevSCPD | 包间隔 |
| 0x0D18 | GevSCDA | 流目标地址 |

## 厂商特性（0x00010000 起）

| 地址 | 名称 | 访问 |
|---|---|---|
| 0x10000 / 0x10004 | Width / Height | RW |
| 0x10008 | PixelFormat | RW |
| 0x1000C | AcquisitionCommand（Start/Stop 共用） | WO |
| 0x10010 | AcquisitionMode（Continuous=0 / SingleFrame=1 / MultiFrame=2） | RW |
| 0x10014 | AcquisitionFrameRate（fps 整数 1-240，写入直接生效） | RW |
| 0x10018 | TriggerMode（Off=0 / On=1） | RW |
| 0x1001C | TriggerSelector（FrameStart=0） | RW |
| 0x10020 / 0x10024 | TriggerSource / TriggerActivation | RW |
| 0x10028 | TriggerSoftware | WO（软触发命令） |
| 0x1002C / 0x10030 | SensorHeight / SensorWidth | RO |
| 0x10034 / 0x10038 | OffsetX / OffsetY（XML 上限为传感器减当前 RoI） | RW |
| 0x1003C / 0x10040 | BinningHorizontal / BinningVertical | RW |
| 0x10044 | PayloadSize（宽×高×每像素字节） | RO |
| 0x10084 | TestPattern（Off=0 / Gradient=1 / Checkerboard=2 / ColorBars=3） | RW |
| 0x10088 | TestPatternColorMode（false=灰度 / true=彩色） | RW |
| 0x10048 | UserSetSelector（Default=0 / UserSet1=1） | RW |
| 0x1004C | UserSetDefault（Default=0 / UserSet1=1） | RW |
| 0x10050 | UserSetSave（命令，落盘） | WO |
| 0x10054 | UserSetLoad（命令，恢复） | WO |

## 特性写入通道

GenTL 客户端写特性可能使用 **GVCP WriteReg (0x82)** 或 **WriteMem (0x86)**（INOMV 走后者）。
两条通道都映射到同一 RegisterMap，保持相同范围校验与采集语义；`WriteMem` 按 4 字节字写入。

## 用户参数集（UserSet）

- 持久化文件：EXE 同级 `virtual-cameras/<相机id>.userset.json`，原子写入（临时文件 + rename），不覆盖相机配置 JSON。
- 持久化字段：所有可写特性（RW、4 字节长度），自动排除命令寄存器与会话级参数（CCP、流目的端口/地址、UserSetSave/Load）。含 Width、Height、PixelFormat、AcquisitionMode、TriggerMode、AcquisitionFrameRate、TestPattern、Offset 等。
- 启动时若存在参数集文件则自动恢复（相当于相机上电加载）；恢复分两趟（先几何与其它特性、最后写 Offset），**仅在用户执行 `UserSetSave` 时落盘**，停止相机不会自动保存。
- 本地图像源启动后会用图像尺寸覆盖 Width/Height（参数集里遗留的旧值不会把画面裁回），几何回写失败记 WARN。
