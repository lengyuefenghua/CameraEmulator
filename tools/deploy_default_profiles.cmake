# 默认相机档案只在目标缺失时部署：构建不得覆盖用户在 GUI 里改过的档案。
# 参数：SOURCE_DIR=仓库 virtual-cameras 目录，TARGET_DIR=可执行文件同级的 virtual-cameras 目录。
foreach(profile IN ITEMS
        example-camera
        default-area-camera
        default-line-camera
        default-checkerboard-camera
        default-colorbars-camera)
    set(source "${SOURCE_DIR}/${profile}.json")
    set(target "${TARGET_DIR}/${profile}.json")
    if(NOT EXISTS "${target}")
        execute_process(COMMAND "${CMAKE_COMMAND}" -E copy_if_different "${source}" "${target}" RESULT_VARIABLE result)
        if(NOT result EQUAL 0)
            message(FATAL_ERROR "默认相机档案部署失败：${target}")
        endif()
    endif()
endforeach()
