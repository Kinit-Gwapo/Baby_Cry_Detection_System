# This file was automatically generated for projects
# without default 'CMakeLists.txt' file.

set(COMMON_DIR          "${CMAKE_CURRENT_LIST_DIR}/../..")
set(EDGE_IMPULSE_DIR    "${COMMON_DIR}/edge-impulse-sdk")
set(TFLITE_DIR          "${COMMON_DIR}/tflite-model")
set(PARAMS_DIR          "${COMMON_DIR}/model-parameters")

foreach(dir IN ITEMS ${EDGE_IMPULSE_DIR} ${TFLITE_DIR} ${PARAMS_DIR})
    if(NOT EXISTS "${dir}")
        message(FATAL_ERROR "Folder not found: ${dir}")
    endif()
endforeach()


FILE(GLOB_RECURSE app_sources ${CMAKE_SOURCE_DIR}/src/*.*)

FILE(GLOB_RECURSE ei_sources
    "${EDGE_IMPULSE_DIR}/*.c"
    "${EDGE_IMPULSE_DIR}/*.cc"
    "${EDGE_IMPULSE_DIR}/*.cpp"
    "${EDGE_IMPULSE_DIR}/*.s"
    "${EDGE_IMPULSE_DIR}/*.S"
)

foreach(skip IN ITEMS
    "/CMSIS/"
    "/tensorflow/lite/kernels/internal/tensor_utils.cc"
    "/tensorflow/lite/kernels/custom/tree_ensemble_classifier.cc"
    "/ESP-NN/test_app/"
    "/ESP-NN/tests/"
    "/ESP-NN/.*esp32(s[0-9]+|p[0-9]+|c[0-9]+|h[0-9]+)"
    "/porting/espressif/esp-dsp/.*")
    list(FILTER ei_sources EXCLUDE REGEX "${skip}")
endforeach()
list(REMOVE_DUPLICATES ei_sources)
list(LENGTH ei_sources ei_count)
message(STATUS "Edge-Impulse: ${ei_count} source files found")

FILE(GLOB_RECURSE tflite_sources "${TFLITE_DIR}/*.cpp")
list(LENGTH tflite_sources tflite_count)
message(STATUS "Trained model: ${tflite_count} source files found")

idf_component_register(
    SRCS
        ${app_sources}
        ${ei_sources}
        ${tflite_sources}

    INCLUDE_DIRS
        "."
        "${COMMON_DIR}"
        "${TFLITE_DIR}"
        "${PARAMS_DIR}"
        "${EDGE_IMPULSE_DIR}"
        "${EDGE_IMPULSE_DIR}/porting/espressif/ESP-NN/include"
        "${EDGE_IMPULSE_DIR}/porting/espressif/ESP-NN/src/common"
        "${EDGE_IMPULSE_DIR}/porting/espressif/ESP-NN/tests/include"

    REQUIRES
        espressif__esp-dsp
        espressif__rmaker_app_network
)

target_compile_definitions(${COMPONENT_LIB} PRIVATE EI_CLASSIFIER_TFLITE_ENABLE_ESP_NN=1)
target_compile_options(${COMPONENT_LIB} PRIVATE
    -O3
    -Wno-error=missing-field-initializers
    -Wno-missing-field-initializers
    -Wno-unused-variable
    -Wno-unused-function
    -Wno-maybe-uninitialized
    -Wno-error=format=
    -Wno-unused-but-set-parameter
    -Wno-error=nonnull-compare
    -Wno-error=stringop-truncation
    -Wno-stringop-truncation
    -Wno-error=uninitialized
    -Wno-deprecated-declarations
    -fno-if-conversion
)

set_source_files_properties(
    "${EDGE_IMPULSE_DIR}/tensorflow/lite/micro/kernels/gather.cc"
    PROPERTIES COMPILE_OPTIONS "-O0"
)