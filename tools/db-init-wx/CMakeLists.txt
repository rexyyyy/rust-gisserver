cmake_minimum_required(VERSION 3.20)
project(rgs-db-init-wx CXX RC)

set(CMAKE_CXX_STANDARD 20)
set(CMAKE_CXX_STANDARD_REQUIRED ON)
set(CMAKE_CXX_EXTENSIONS OFF)

if(NOT CMAKE_BUILD_TYPE AND NOT CMAKE_CONFIGURATION_TYPES)
    set(CMAKE_BUILD_TYPE Release CACHE STRING "" FORCE)
endif()

# Static wxWidgets 3.3.3 (SHARED=0, RUNTIME_LIBS=dynamic). The prebuilt
# static libraries ship with the Dev package under lib/vc_x64_lib.
set(WX_ROOT "E:/soft/wxMSW-3.3.3_vc14x_x64_Dev/wxWidgets-3.3.3" CACHE PATH "wxWidgets dev root")
set(WX_LIB_DIR "${WX_ROOT}/lib/vc_x64_lib")
set(WX_SETUP_DIR "${WX_LIB_DIR}/mswu")

foreach(lib wxmsw33u_core wxbase33u wxpng wxjpeg wxtiff wxwebp wxzlib wxregexu wxexpat)
    if(NOT EXISTS "${WX_LIB_DIR}/${lib}.lib")
        message(FATAL_ERROR "Missing static wx library: ${WX_LIB_DIR}/${lib}.lib")
    endif()
endforeach()

# libpqxx 8.x source tree, built as a static library together with this tool.
set(LIBPQXX_ROOT "E:/soft/wxMSW-3.3.3_vc14x_x64_Dev/libpqxx-master" CACHE PATH "libpqxx source root")
set(POSTGRESQL_ROOT "C:/Program Files/PostgreSQL/16" CACHE PATH "PostgreSQL installation root")
if(NOT EXISTS "${POSTGRESQL_ROOT}/include/libpq-fe.h")
    message(FATAL_ERROR "libpq-fe.h not found under ${POSTGRESQL_ROOT}/include")
endif()

set(PostgreSQL_ROOT "${POSTGRESQL_ROOT}")
set(BUILD_SHARED_LIBS OFF CACHE BOOL "" FORCE)
set(SKIP_BUILD_TEST ON CACHE BOOL "" FORCE)
set(SKIP_BUILD_EXAMPLES ON CACHE BOOL "" FORCE)
add_subdirectory("${LIBPQXX_ROOT}" "${CMAKE_CURRENT_BINARY_DIR}/libpqxx" EXCLUDE_FROM_ALL)

add_executable(rgs-db-init WIN32
    src/main.cpp
    src/dbinitframe.cpp
    src/sqlrunner.cpp
    src/pgenv.cpp
    src/app.rc
)

target_include_directories(rgs-db-init PRIVATE
    "${WX_ROOT}/include"
    "${WX_SETUP_DIR}"
    "${POSTGRESQL_ROOT}/include"
)

target_compile_definitions(rgs-db-init PRIVATE
    UNICODE
    _UNICODE
    NOMINMAX
)

target_compile_options(rgs-db-init PRIVATE /utf-8 /W3 /MP)

# Keep the CRT consistent with the prebuilt wx and libpqxx libraries (/MD).
set_property(TARGET rgs-db-init PROPERTY MSVC_RUNTIME_LIBRARY "MultiThreadedDLL")

# libpq.dll is imported by libpqxx. Defer the load so main() can preload the
# DLL from the local PostgreSQL installation and show a friendly message when
# PostgreSQL is missing.
target_link_options(rgs-db-init PRIVATE "/DELAYLOAD:libpq.dll")

target_link_libraries(rgs-db-init PRIVATE
    pqxx
    "${WX_LIB_DIR}/wxmsw33u_core.lib"
    "${WX_LIB_DIR}/wxbase33u.lib"
    "${WX_LIB_DIR}/wxpng.lib"
    "${WX_LIB_DIR}/wxjpeg.lib"
    "${WX_LIB_DIR}/wxtiff.lib"
    "${WX_LIB_DIR}/wxwebp.lib"
    "${WX_LIB_DIR}/wxzlib.lib"
    "${WX_LIB_DIR}/wxregexu.lib"
    "${WX_LIB_DIR}/wxexpat.lib"
    delayimp
    comctl32 comdlg32 gdi32 gdiplus msimg32 imm32
    ole32 oleaut32 oleacc rpcrt4
    shell32 shlwapi user32 userenv uuid version
    winmm winspool ws2_32 wininet uxtheme advapi32 dwmapi shcore
)
