# Tasks

> 设计基线：`change.md` 的协作卡与流程契约；测试 seams 已确认：配置 JSON 编解码、RegisterMap 寄存器读写、UserSet 恢复。

## 1. Core default persistence

- [x] 1.1 在 `tests/unit/test_core.cpp` 添加 CameraConfig 客户端默认值 JSON 往返测试，后果：数据丢失（修改默认值后重启不保留）；seam：`config_to_json/config_from_json`；运行 `cmake --build --preset windows-debug --target camera_tests` 与 `.\.build\windows-debug\camera_tests.exe "Camera config round-trips client parameter defaults"`，RED 已确认。
- [x] 1.2 修改 `src/core/camera_model.hpp`、`src/core/config_json.cpp` 实现可选客户端默认值字段及 JSON 往返；同一命令 GREEN 通过。日志点：无日志点，纯数据模型/编解码，外层保存成功与失败负责记录。
- [x] 1.3 在 `tests/unit/test_register_map_contract.cpp` 添加默认参数初始化、旧配置 JSON 缺字段回退及 TestPattern 独立覆盖测试，后果：静默错误结果（客户端未设置时拿到错误默认值或混淆两种图案）；seam：`RegisterMap` 公共寄存器读写；记录命令 RED 已确认，修正后通过。
- [x] 1.4 修改 `src/core/register_map.cpp`：已由 CameraConfig 强类型字段承载的特征使用现有默认值，其余 UserSet 可持久化特征（含 TestPattern）从默认值映射初始化，保留模拟器图案与客户端 TestPattern 独立；同一命令 GREEN 通过。
- [x] 1.5 在 `tests/unit/test_core.cpp` 添加畸形客户端默认值 JSON 拒绝测试，后果：数据丢失（无效条目被静默跳过后重存丢失默认）；seam：`config_from_json`；记录命令 RED 已确认。
- [x] 1.6 修改 `src/core/config_json.cpp` 严格解析默认值对象，拒绝非法键/非整数/溢出/重复键；同一命令 GREEN 通过。日志点：无日志点，解析错误由相机库现有损坏配置路径承接。
- [x] 1.7 在 `tests/unit/test_core.cpp` 添加重复客户端默认值字段拒绝测试，后果：数据丢失（重复键造成歧义并静默忽略后续默认值）；seam：`config_from_json`；记录命令 RED 已确认。
- [x] 1.8 修改 `src/core/config_json.cpp` 拒绝重复的顶层客户端默认值字段；同一命令 GREEN 通过。

## 2. UserSet overlay and geometry

- [x] 2.1 在 `tests/unit/test_register_map_contract.cpp` 添加 UserSet 覆盖配置默认值、并将越界 ROI/偏移钳制到允许范围的测试，后果：破坏系统运行（相机启动时参数集几何冲突）；seam：`RegisterMap::restore_userset/read_u32`；记录命令 RED 已确认。
- [x] 2.2 修改 `src/core/register_map.cpp` 以原子恢复 UserSet 值、钳制几何越界值并保留其它有效覆盖；同一命令 GREEN 通过。日志点：UserSet1 应用后的有效几何由启动路径记 INFO。
- [x] 2.3 在 `tests/unit/test_core.cpp` 添加本地图源在相机配置含显式传感器尺寸时仍采用图像运行几何的测试，后果：静默错误结果（启动后图像被错误裁切）；seam：公开 `EngineFacade::create_camera/registers()`，不启动网络；记录命令 RED 已确认。
- [x] 2.4 修改 `src/engine/camera_instance.cpp`：本地图源始终以图像头尺寸覆盖运行几何，不修改相机 JSON 默认；保持配置默认 → UserSet1 → 本地图源运行几何顺序；同一命令 GREEN 通过。日志点：UserSet 保存/加载结果及应用后的有效几何均记录。

## 3. Editor and save flow

- [x] 3.1 修改 `src/app/qt/property_editor.cpp`：停止时编辑定义与客户端默认值；面阵尺寸可编辑并钳制 Width/Height/OffsetX/OffsetY 默认值；运行时全部控件（含命令）禁用且只回显客户端写入值；本地图源尺寸禁用。日志点：配置保存成功/失败由 MainWindow 记录。
- [x] 3.2 修改 `src/app/qt/main_window.cpp`：停止态编辑原子保存相机配置，成功记中文 INFO、失败复用 ERROR 日志；运行时客户端写入只更新当前运行值，不调用相机配置保存；运行态配置编辑拒绝并恢复，不允许仅改名称。

## 4. Final verification

- [x] 4.1 运行 `cmake --build --preset windows-debug`。
- [x] 4.2 运行 `ctest --preset windows-debug --output-on-failure`。

## 5. Review and self-audit

- [x] 5.1 实现后审查：Spec / 契约 / Standards 三轴复审通过；`reviewed = true`。
- [x] 5.2 对照需求卡、协作卡、流程契约、delta specs 与本任务清单自审，确认没有遗漏。
- [x] 5.3 [人工] 在 `change.md` UI 草图范围内目视验收停止/运行/本地图源控件状态及传感器缩小后的几何。

## 6. Commit

- [x] 6.1 [人工] 用户已验收并明确授权提交；提交本变更文件，不推送。
