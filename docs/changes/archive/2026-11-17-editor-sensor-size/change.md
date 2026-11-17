## 需求卡
目标：停止时在模拟器编辑器修改相机定义与客户端参数默认值并立即保存；客户端保存的 UserSet1 在启动时覆盖默认值。
验收标准：
1. 停止时修改定义或客户端默认参数后，相机配置文件立即更新；旧配置缺少默认值时使用原内置默认。
2. 相机运行时模拟器编辑器全部禁用；客户端写入只改变运行值，不改相机配置。
3. 启动先应用相机配置默认值，再应用存在的 UserSet1；没有 UserSet1 的参数沿用默认值。
4. 客户端显式执行 UserSetSave 后只更新其 UserSet1 配方文件；两类参数分别持久化在相机配置与 UserSet1 文件。
5. 缩小传感器尺寸时，Width/Height 与 OffsetX/OffsetY 默认值保持在新范围内并随相机配置保存。
6. 本地图源启动时按图像尺寸调整的几何只影响运行值，不改相机默认值。
非目标：运行时由模拟器编辑器修改参数；新增第三种参数文件。

## 协作卡（类图形）
边界：Qt 编辑器 → MainWindow → core 配置/寄存器映射；Engine 启动时叠加 UserSet1。
图例：[增]=新增　[改]=修改　[有]=既有复用　──▶=调用方向

[改] 属性编辑器（PropertyEditor）──configEdited──▶ [改] MainWindow ──原子保存──▶ [改] CameraLibrary / CameraConfig JSON
[改] RegisterMap ──默认值初始化/当前值写入──▶ [改] CameraConfig（客户端默认值）
[有] GVCP 客户端写入 ──▶ [改] RegisterMap 当前值 ──UserSetSave──▶ [有] CameraInstance UserSet1 文件
[改] CameraInstance 启动 ──▶ [改] RegisterMap 默认初始化 ──▶ [有] UserSet1 恢复覆盖

共享接口：`CameraConfig.clientParameterDefaults`（特征名到 32 位值）；配置 JSON 编解码为唯一持久化入口。`width/height/pixelFormat/frameRate/gvspPort/packetSize/packetDelay/heartbeatTimeoutMs` 对应特征继续以现有 CameraConfig 字段作为唯一默认值来源；其余 UserSet 可持久化特征（含 TestPattern）存入该映射，避免与模拟器生成图案配置混淆。
改动边界：新增客户端默认值映射；修改配置编解码、RegisterMap 初始化与 GUI 保存/运行禁用；复用既有相机配置原子保存与 UserSet1 文件机制。
不变量：模拟器配置与 UserSet1 是仅有的参数状态文件；运行态客户端写入不回写相机配置。
禁止形状：为运行态值新增第三个持久化文件；客户端回显触发默认值保存。
偏离定义：若需改变 UserSet1 文件格式或增加参数状态文件，先更新本卡并重新确认。

## 流程契约
触发：模拟器编辑器停止态修改，或相机启动/客户端 GVCP 写入。
主链：停止态编辑 → 写入 RegisterMap → 更新定义字段或客户端默认值 → 校验 → 原子保存相机 JSON；启动 → 从相机 JSON 建立默认寄存器 → 恢复 UserSet1 覆盖 → 本地图源几何覆盖运行值 → 启动；客户端运行时写入 → 仅更新运行寄存器 → UserSetSave 时原子保存 UserSet1。
返回：成功 = 编辑器与相机配置一致；失败 = 恢复原配置并提示。启动时无 UserSet1 用默认值；UserSet1 中超出当前几何范围的 ROI 与偏移自动钳制到允许范围，不改 UserSet1 文件。
异常线：
- 停止态配置校验/原子保存失败 → 拒绝并恢复编辑器，ERROR 日志；旧配置文件不变。
- UserSet1 不存在 → 使用默认值，不产文件；UserSet1 几何值越界 → 自动钳制运行值并以 INFO 记录生效几何，不改配方文件。
- 客户端普通运行时写入 → 不写相机配置；UserSetSave 成功才原子写 UserSet1，失败记 ERROR。

## UI 草图
```text
属性编辑器
├─ 模拟器定义（停止时可编辑；运行中全禁用）
│  ├─ 设备信息 / 网络与端口 / 图像源
│  └─ 传感器：类型、颜色只读；面阵宽/长数值框；本地图源禁用尺寸编辑
└─ 客户端参数（停止时编辑即保存默认值；运行中禁用并只回显客户端运行值）
   ├─ 图像格式 / 采集控制 / 触发 / 传输
   └─ 参数集：UserSetSave、UserSetLoad 等命令（运行时模拟器编辑器内也禁用）
缩小面阵尺寸：宽高与偏移默认值联动钳制；不增加提示行或控件。
```

## 影响
- 能力：修改 `camera-gui`、`camera-profile-catalog`。
- Data：相机 JSON 增加可选客户端默认值；旧档案兼容；UserSet1 继续独立存储。
- Risks：UserSet1 保存值可能与后续传感器尺寸不匹配，启动时只钳制运行值，配方文件仍保留原值。
