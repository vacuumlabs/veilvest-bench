cmake_minimum_required(VERSION 3.14)
project(VeilvestModulePlugin LANGUAGES CXX)

set(CMAKE_CXX_STANDARD 20)
set(CMAKE_CXX_STANDARD_REQUIRED ON)

if(DEFINED ENV{LOGOS_MODULE_BUILDER_ROOT})
    include($ENV{LOGOS_MODULE_BUILDER_ROOT}/cmake/LogosModule.cmake)
else()
    message(FATAL_ERROR "LogosModule.cmake not found. Set LOGOS_MODULE_BUILDER_ROOT.")
endif()

logos_module(
    NAME veilvest_module
    SOURCES
        src/veilvest_module_impl.h
        src/veilvest_module_impl.cpp
        src/mentions.h
        src/mentions.cpp
        src/deployment.h
        src/deployment.cpp
        src/rpc.h
        src/rpc.cpp
        src/rpc_http.cpp
        src/wallet_session.h
        src/wallet_session.cpp
        src/ffi_errors.cpp
    EXTERNAL_LIBS
        core_ffi
        veilvest_ffi
)
