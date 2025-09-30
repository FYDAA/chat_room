cmake_minimum_required(VERSION 3.1.3)
project(all-test)

# 核心微服务
add_subdirectory(${CMAKE_CURRENT_SOURCE_DIR}/user)      # 用户管理服务
add_subdirectory(${CMAKE_CURRENT_SOURCE_DIR}/friend)    # 好友管理服务
add_subdirectory(${CMAKE_CURRENT_SOURCE_DIR}/message)   # 消息存储服务
add_subdirectory(${CMAKE_CURRENT_SOURCE_DIR}/transmite) # 消息传输服务
add_subdirectory(${CMAKE_CURRENT_SOURCE_DIR}/file)      # 文件管理服务
add_subdirectory(${CMAKE_CURRENT_SOURCE_DIR}/gateway)   # 网关服务


set(CMAKE_INSTALL_PREFIX ${CMAKE_CURRENT_BINARY_DIR})