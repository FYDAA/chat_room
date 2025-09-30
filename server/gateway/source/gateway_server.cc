/**
 * @file gateway_server.cc
 * @brief Gateway网关服务器主程序入口
 *
 * 这是聊天系统Gateway服务器的启动程序，负责：
 * 1. 解析命令行配置参数
 * 2. 初始化日志系统
 * 3. 构建Gateway服务器实例（使用Builder模式）
 * 4. 启动双协议服务器（HTTP + WebSocket）
 *
 * **系统架构：**
 * - 统一API网关：对外提供HTTP REST接口
 * - 实时通信网关：对外提供WebSocket长连接服务
 * - 微服务代理：将请求转发到对应的后端微服务
 *
 * **功能范围（已调整）：**
 * - ✅ 核心聊天功能完整支持

 *
 * @author 系统架构组
 * @date 2024
 */

#include "gateway_server.hpp"

// ========================================
// 程序运行模式和日志配置
// ========================================

/** @brief 程序运行模式标志 - false:调试模式(控制台输出), true:发布模式(文件输出) */
DEFINE_bool(run_mode, false, "程序的运行模式，false-调试； true-发布；");

/** @brief 发布模式下的日志文件路径 - 为空时使用默认路径 */
DEFINE_string(log_file, "", "发布模式下，用于指定日志的输出文件");

/** @brief 发布模式下的日志输出等级 - 0:全部, 1:DEBUG以上, 2:INFO以上, 3:WARN以上, 4:ERROR */
DEFINE_int32(log_level, 0, "发布模式下，用于指定日志输出等级");

// ========================================
// 网络服务器端口配置
// ========================================

/** @brief HTTP服务器监听端口 - 处理RESTful API请求 */
DEFINE_int32(http_listen_port, 9000, "HTTP服务器监听端口");

/** @brief WebSocket服务器监听端口 - 处理实时通信长连接 */
DEFINE_int32(websocket_listen_port, 9001, "Websocket服务器监听端口");

// ========================================
// 服务发现和微服务配置
// ========================================

/** @brief 服务注册中心地址 - etcd集群的访问地址 */
DEFINE_string(registry_host, "http://127.0.0.1:2379", "服务注册中心地址");

/** @brief 服务发现的根路径 - 所有微服务注册的基础目录 */
DEFINE_string(base_service, "/service", "服务监控根目录");

/** @brief 文件存储微服务名称 - 负责文件上传、下载、存储管理 */
DEFINE_string(file_service, "/service/file_service", "文件存储子服务名称");

/** @brief 好友管理微服务名称 - 负责好友关系、申请、会话管理 */
DEFINE_string(friend_service, "/service/friend_service", "好友管理子服务名称");

/** @brief 消息存储微服务名称 - 负责消息持久化、历史查询、搜索 */
DEFINE_string(message_service, "/service/message_service", "消息存储子服务名称");

/** @brief 用户管理微服务名称 - 负责用户注册、登录、信息管理 */
DEFINE_string(user_service, "/service/user_service", "用户管理子服务名称");

/** 
 * @brief 语音处理微服务名称 - 负责语音文件处理
 * 
 * ⚠️ **功能说明**：
 * - 语音识别功能已禁用，但配置保留
 * - 仅支持语音文件的存储和传输
 * - 不提供语音转文字功能
 */
DEFINE_string(speech_service, "/service/speech_service", "语音处理子服务名称（识别功能已禁用）");

/** @brief 消息传输微服务名称 - 负责实时消息推送和转发 */
DEFINE_string(transmite_service, "/service/transmite_service", "转发管理子服务名称");

// ========================================
// Redis会话存储配置
// ========================================

/** @brief Redis服务器访问地址 - 用于会话管理和用户状态存储 */
DEFINE_string(redis_host, "127.0.0.1", "Redis服务器访问地址");

/** @brief Redis服务器访问端口 - 通常为6379 */
DEFINE_int32(redis_port, 6379, "Redis服务器访问端口");

/** @brief Redis默认数据库编号 - 0-15可选，不同服务可使用不同库 */
DEFINE_int32(redis_db, 0, "Redis默认库号");

/** @brief Redis长连接保活选项 - 启用可提高性能和稳定性 */
DEFINE_bool(redis_keep_alive, true, "Redis长连接保活选项");

/**
 * @brief Gateway网关服务器主程序入口
 * 
 * **程序执行流程：**
 * 1. 解析命令行参数和配置标志
 * 2. 初始化日志系统（支持调试和发布两种模式）
 * 3. 使用Builder模式构建Gateway服务器：
 *    a) 配置Redis客户端（会话和状态管理）
 *    b) 配置服务发现机制（微服务注册与发现）
 *    c) 配置服务器监听端口（HTTP + WebSocket）
 * 4. 构建完成后启动服务器（阻塞式运行）
 * 
 * **启动参数示例：**
 * ```bash
 * # 调试模式启动
 * ./gateway_server --run_mode=false --log_level=0
 * 
 * # 发布模式启动
 * ./gateway_server --run_mode=true --log_file=/var/log/gateway.log --log_level=1
 * 
 * # 自定义端口启动
 * ./gateway_server --http_listen_port=8080 --websocket_listen_port=8081
 * ```
 * 
 * **服务器特性：**
 * - 支持双协议：HTTP RESTful + WebSocket实时通信
 * - 微服务架构：自动发现和负载均衡
 * - 会话管理：基于Redis的分布式会话存储
 * - 高可用性：服务发现、健康检查、故障转移
 * 
 * @param argc 命令行参数个数
 * @param argv 命令行参数数组
 * @return int 程序退出码，0表示正常退出
 */
int main(int argc, char *argv[])
{
    // 1. 解析命令行配置参数
    google::ParseCommandLineFlags(&argc, &argv, true);
    
    // 2. 初始化日志系统（根据运行模式选择输出方式）
    bite_im::init_logger(FLAGS_run_mode, FLAGS_log_file, FLAGS_log_level);

    // 3. 使用Builder模式构建Gateway服务器实例
    bite_im::GatewayServerBuilder gsb;
    
    // 3a. 配置Redis客户端（用于会话管理和用户状态存储）
    gsb.make_redis_object(FLAGS_redis_host, FLAGS_redis_port, FLAGS_redis_db, FLAGS_redis_keep_alive);
    
    // 3b. 配置服务发现机制（注册所有需要调用的微服务）
    gsb.make_discovery_object(FLAGS_registry_host, FLAGS_base_service, FLAGS_file_service,
        FLAGS_speech_service, FLAGS_message_service, FLAGS_friend_service, 
        FLAGS_user_service, FLAGS_transmite_service);
    
    // 3c. 配置服务器监听端口（HTTP API + WebSocket长连接）
    gsb.make_server_object(FLAGS_websocket_listen_port, FLAGS_http_listen_port);
    
    // 4. 构建Gateway服务器实例
    auto server = gsb.build();
    
    // 5. 启动服务器（阻塞式运行，直到程序退出）
    server->start();
    
    return 0;
}