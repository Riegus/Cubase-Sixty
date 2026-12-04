cmake_minimum_required(VERSION 3.20)
project(ptsl_client CXX)

set(CMAKE_CXX_STANDARD 20)
set(CMAKE_CXX_STANDARD_REQUIRED ON)

# ----- PTSL.proto -------------------------------------------------------------
# PTSL.proto comes with Avid's Pro Tools Scripting SDK and is marked confidential under the Avid SDK licence, so it
# is not in this repository. Pass the file from your own copy of the SDK:
#   -DPTSL_PROTO=<SDK folder>/Source/PTSL.proto
set(PTSL_PROTO "" CACHE FILEPATH "PTSL.proto from Avid's Pro Tools Scripting SDK")

# The model and its tests need no gRPC and no PTSL.proto, so they always build.
include(FetchContent)
find_package(nlohmann_json 3.10 QUIET)
if(NOT nlohmann_json_FOUND)
    FetchContent_Declare(json URL https://github.com/nlohmann/json/releases/download/v3.11.3/json.tar.xz)
    FetchContent_MakeAvailable(json)
endif()

add_library(ptsl_model STATIC src/SessionModel.cpp src/SessionModel.h)
target_include_directories(ptsl_model PUBLIC src)
target_link_libraries(ptsl_model PUBLIC nlohmann_json::nlohmann_json)

enable_testing()
add_executable(test_session_model tests/test_session_model.cpp)
target_link_libraries(test_session_model PRIVATE ptsl_model)
add_test(NAME session_model COMMAND test_session_model)

if(NOT PTSL_PROTO)
    message(STATUS "PTSL_PROTO not set: building only the session model and its tests")
    return()
endif()
if(NOT EXISTS "${PTSL_PROTO}")
    message(FATAL_ERROR "PTSL_PROTO=${PTSL_PROTO} does not exist")
endif()

# ----- gRPC / protobuf --------------------------------------------------------
# macOS: brew install grpc protobuf. Windows: vcpkg install grpc. Linux: libgrpc++-dev protobuf-compiler-grpc.
find_package(Protobuf CONFIG QUIET)
find_package(gRPC CONFIG QUIET)
if(gRPC_FOUND)
    set(PTSL_GRPC_LIBS gRPC::grpc++ protobuf::libprotobuf)
    get_target_property(GRPC_CPP_PLUGIN gRPC::grpc_cpp_plugin LOCATION)
    if(TARGET protobuf::protoc)
        get_target_property(PROTOC protobuf::protoc LOCATION)
    endif()
else()
    find_package(PkgConfig REQUIRED)
    pkg_check_modules(GRPCPP REQUIRED IMPORTED_TARGET grpc++ protobuf)
    set(PTSL_GRPC_LIBS PkgConfig::GRPCPP)
endif()
if(NOT PROTOC)
    find_program(PROTOC protoc REQUIRED)
endif()
if(NOT GRPC_CPP_PLUGIN)
    find_program(GRPC_CPP_PLUGIN grpc_cpp_plugin REQUIRED)
endif()

set(GEN "${CMAKE_CURRENT_BINARY_DIR}/gen")
file(MAKE_DIRECTORY "${GEN}")
get_filename_component(PROTO_DIR "${PTSL_PROTO}" DIRECTORY)
set(GEN_SRCS "${GEN}/PTSL.pb.cc" "${GEN}/PTSL.pb.h" "${GEN}/PTSL.grpc.pb.cc" "${GEN}/PTSL.grpc.pb.h")
add_custom_command(
    OUTPUT ${GEN_SRCS}
    COMMAND "${PROTOC}" --proto_path=${PROTO_DIR} --cpp_out=${GEN} --grpc_out=${GEN}
            --plugin=protoc-gen-grpc=${GRPC_CPP_PLUGIN} "${PTSL_PROTO}"
    DEPENDS "${PTSL_PROTO}"
    COMMENT "Generating PTSL gRPC code")

add_library(ptsl_grpc STATIC ${GEN_SRCS} src/PtslClient.cpp src/PtslClient.h)
target_include_directories(ptsl_grpc PUBLIC "${GEN}" src)
target_link_libraries(ptsl_grpc PUBLIC ${PTSL_GRPC_LIBS} nlohmann_json::nlohmann_json)

add_executable(ptsl_probe src/main.cpp)
target_link_libraries(ptsl_probe PRIVATE ptsl_grpc ptsl_model)

# A stand-in for Pro Tools' PTSL server with a scripted session, to test the client without Pro Tools.
add_executable(fake_ptsl_server tests/fake_ptsl_server.cpp)
target_link_libraries(fake_ptsl_server PRIVATE ptsl_grpc)
