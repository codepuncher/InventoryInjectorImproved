file(
    GLOB_RECURSE _files
    LIST_DIRECTORIES false
    RELATIVE "${SOURCE_DIR}"
    "${SOURCE_DIR}/src/*")
list(APPEND _files CMakeLists.txt)
list(SORT _files)

set(_manifest "")
foreach(_file IN LISTS _files)
    file(SHA256 "${SOURCE_DIR}/${_file}" _file_hash)
    string(APPEND _manifest "${_file} ${_file_hash}\n")
endforeach()
string(SHA256 _source_hash "${_manifest}")
string(SUBSTRING "${_source_hash}" 0 16 _source_hash)

set(_commit "unknown")
set(_head_result 1)
find_package(Git QUIET)
if(GIT_FOUND)
    execute_process(
        COMMAND "${GIT_EXECUTABLE}" rev-parse --short=12 HEAD
        WORKING_DIRECTORY "${SOURCE_DIR}"
        OUTPUT_VARIABLE _head
        OUTPUT_STRIP_TRAILING_WHITESPACE
        RESULT_VARIABLE _head_result
        ERROR_QUIET)
endif()
if(_head_result EQUAL 0)
    set(_commit "${_head}")
    execute_process(
        COMMAND "${GIT_EXECUTABLE}" status --porcelain -- src CMakeLists.txt
        WORKING_DIRECTORY "${SOURCE_DIR}"
        OUTPUT_VARIABLE _status
        RESULT_VARIABLE _status_result
        ERROR_QUIET)
endif()
if(_head_result EQUAL 0 AND (NOT _status_result EQUAL 0 OR NOT _status STREQUAL ""))
    string(APPEND _commit "-dirty")
endif()

file(
    WRITE "${OUTPUT}.tmp"
    "#pragma once

namespace InventoryInjectorImproved::SourceStamp
{
\tinline constexpr const char* kCommit = \"${_commit}\";
\tinline constexpr const char* kSourceHash = \"${_source_hash}\";
}
")
file(COPY_FILE "${OUTPUT}.tmp" "${OUTPUT}" ONLY_IF_DIFFERENT)
file(REMOVE "${OUTPUT}.tmp")
