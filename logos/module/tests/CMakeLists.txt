cmake_minimum_required(VERSION 3.14)
project(VeilvestModuleTests LANGUAGES CXX)

include(LogosTest)

logos_test(
    NAME veilvest_module_unit_tests
    MODULE_SOURCES
        ../src/mentions.cpp
        ../src/deployment.cpp
        ../src/rpc.cpp
        ../src/ffi_errors.cpp
        ../src/wallet_session.cpp
        ../src/veilvest_module_impl.cpp
    TEST_SOURCES
        main.cpp
        mentions_test.cpp
        deployment_test.cpp
        rpc_parse_test.cpp
        session_errors_test.cpp
        module_test.cpp
        mocks/mock_state.cpp
        mocks/core_ffi_mock.cpp
        mocks/veilvest_ffi_mock.cpp
        mocks/rpc_fake.cpp
    EXTRA_INCLUDES
        stubs
        mocks
        ../src
)

set_target_properties(veilvest_module_unit_tests PROPERTIES CXX_STANDARD 20)
