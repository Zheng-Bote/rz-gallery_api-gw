# SPDX-FileComment: API Gateway for rz-gallery backend ecosystem.
# SPDX-FileType: SOURCE
# SPDX-FileContributor: ZHENG Robert
# SPDX-FileCopyrightText: 2026 ZHENG Robert
# SPDX-License-Identifier: Apache-2.0
#
# @.cursor/rules/file-header.mdc backend/services/gateway/CMakeLists.txt
# @brief Build configuration for the rz-gallery Gateway.
# @version 1.2.0
# @date 2026-03-22
#
# @author ZHENG Robert (robert@hase-zheng.net)
# @copyright Copyright (c) 2026 ZHENG Robert
#
# @license Apache-2.0

cmake_minimum_required(VERSION 3.28)
project(gateway LANGUAGES CXX)

set(CMAKE_CXX_STANDARD 23)
set(CMAKE_CXX_STANDARD_REQUIRED ON)
set(CMAKE_CXX_EXTENSIONS OFF)

include(FetchContent)

# Drogon
FetchContent_Declare(
  drogon
  GIT_REPOSITORY https://github.com/drogonframework/drogon.git
  GIT_TAG v1.9.11
)
FetchContent_MakeAvailable(drogon)

# Asio for common/logging
FetchContent_Declare(
  asio
  GIT_REPOSITORY https://github.com/chriskohlhoff/asio.git
  GIT_TAG asio-1-30-2
)
FetchContent_GetProperties(asio)
if(NOT asio_POPULATED)
  FetchContent_Populate(asio)
endif()
set(ASIO_INCLUDE_DIR "${asio_SOURCE_DIR}/asio/include" CACHE PATH "Asio headers" FORCE)

# libpqxx for RBAC checks
find_package(PostgreSQL REQUIRED)
FetchContent_Declare(
  libpqxx
  GIT_REPOSITORY https://github.com/jtv/libpqxx.git
  GIT_TAG 7.9.2
)
FetchContent_MakeAvailable(libpqxx)

# jwt-cpp for JWT validation
FetchContent_Declare(
  jwt-cpp
  GIT_REPOSITORY https://github.com/Thalhammer/jwt-cpp.git
  GIT_TAG v0.7.0
)
FetchContent_MakeAvailable(jwt-cpp)

# Common Submodule
add_subdirectory(../../libs/common libs/common)

add_executable(gateway main.cpp)
target_link_libraries(gateway PRIVATE drogon common libpqxx jwt-cpp::jwt-cpp)
target_include_directories(gateway PRIVATE ${CMAKE_CURRENT_SOURCE_DIR})

install(TARGETS gateway RUNTIME DESTINATION bin)
