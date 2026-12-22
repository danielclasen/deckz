# Build the portable decoder only. Keep upstream code and archives in the
# disposable build tree, outside the user's ESPHome configuration.
if(CMAKE_SCRIPT_MODE_FILE)
    idf_component_register()
    return()
endif()

set(version 1.6.0)
set(checksum e4ab7009bf0629fd11982d4c2aa83964cf244cffba7347ecd39019a9e38c4564)
set(name libwebp-${version})
set(archive "${CMAKE_CURRENT_BINARY_DIR}/${name}.tar.gz")
set(root "${CMAKE_CURRENT_BINARY_DIR}/${name}")
set(stamp "${root}/.extracted-${checksum}")
if(NOT EXISTS "${stamp}" OR NOT EXISTS "${root}/src/webp/decode.h")
    file(DOWNLOAD
        "https://storage.googleapis.com/downloads.webmproject.org/releases/webp/${name}.tar.gz"
        "${archive}" TLS_VERIFY ON
        EXPECTED_HASH SHA256=${checksum})
    # A previous interrupted extraction may have left only some headers.
    file(REMOVE_RECURSE "${root}")
    file(ARCHIVE_EXTRACT INPUT "${archive}" DESTINATION "${CMAKE_CURRENT_BINARY_DIR}")
    file(TOUCH "${stamp}")
endif()

file(GLOB sources "${root}/src/dec/*.c")
foreach(unit alpha_processing cpu dec dec_clip_tables filters lossless rescaler upsampling yuv)
    list(APPEND sources "${root}/src/dsp/${unit}.c")
endforeach()
foreach(unit bit_reader_utils color_cache_utils filters_utils huffman_utils palette
             quant_levels_dec_utils rescaler_utils random_utils thread_utils utils)
    list(APPEND sources "${root}/src/utils/${unit}.c")
endforeach()
idf_component_register(SRCS ${sources} INCLUDE_DIRS "${root}/src" PRIV_INCLUDE_DIRS "${root}" PRIV_REQUIRES heap)
target_compile_definitions(${COMPONENT_LIB} PRIVATE WEBP_REDUCE_SIZE)
set_source_files_properties("${root}/src/utils/utils.c" PROPERTIES
    COMPILE_OPTIONS "-include;${CMAKE_CURRENT_LIST_DIR}/psram.h")
