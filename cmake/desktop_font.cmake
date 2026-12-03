# Same pinned OFL Noto Sans face used by the game. Desktop only; neither
# headless generation nor the server needs these assets.
find_package(Git REQUIRED)
set(_font_dir "${CMAKE_CURRENT_BINARY_DIR}/ui-fonts")
set(_font_commit ffebf8c1ee449e544955a7e813c54f9b73848eac)
file(MAKE_DIRECTORY "${_font_dir}")

function(locus_converter_font relative filename blob)
    set(dest "${_font_dir}/${filename}")
    if(EXISTS "${dest}")
        execute_process(COMMAND "${GIT_EXECUTABLE}" hash-object --no-filters "${dest}"
            OUTPUT_VARIABLE actual OUTPUT_STRIP_TRAILING_WHITESPACE RESULT_VARIABLE rc)
        if(rc EQUAL 0 AND actual STREQUAL blob)
            return()
        endif()
    endif()
    file(DOWNLOAD "https://raw.githubusercontent.com/notofonts/noto-fonts/${_font_commit}/${relative}"
        "${dest}.tmp" TLS_VERIFY ON TIMEOUT 120 STATUS status)
    list(GET status 0 result)
    if(NOT result EQUAL 0)
        file(REMOVE "${dest}.tmp")
        message(FATAL_ERROR "Cannot download pinned desktop font: ${status}")
    endif()
    execute_process(COMMAND "${GIT_EXECUTABLE}" hash-object --no-filters "${dest}.tmp"
        OUTPUT_VARIABLE actual OUTPUT_STRIP_TRAILING_WHITESPACE RESULT_VARIABLE rc)
    if(NOT rc EQUAL 0 OR NOT actual STREQUAL blob)
        file(REMOVE "${dest}.tmp")
        message(FATAL_ERROR "Desktop font hash mismatch: ${relative}")
    endif()
    file(RENAME "${dest}.tmp" "${dest}")
endfunction()

locus_converter_font("hinted/ttf/NotoSans/NotoSans-Regular.ttf" "NotoSans-Regular.ttf" d55220958aa51eeeb85048d746eabe43d2cd9f14)
locus_converter_font("LICENSE" "OFL-Noto-Sans.txt" c82d72e422e2d08c5ab439b6bac7c2177ea0c565)
set(LOCUS_CONVERTER_FONT_FILES "${_font_dir}/NotoSans-Regular.ttf" "${_font_dir}/OFL-Noto-Sans.txt")
