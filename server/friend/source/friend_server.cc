/**
 * @file friend_server.cc
 * @brief 好友管理子服务的服务器主入口
 * 
 * 这个文件是Friend服务的启动入口，主要功能包括：
 * - 解析命令行参数和配置文件
 * - 初始化日志系统
 * - 配置和启动所有必需的组件（ES、MySQL、RPC、服务发现等）
 * - 使用Builder模式构建完整的好友管理服务
 * 
 * 服务功能：
 * - 好友关系管理（添加、删除、查询好友）
 * - 好友申请处理（发送、接受、拒绝申请）
 * - 用户搜索（基于昵称搜索潜在好友）
 * - 聊天会话管理（创建、查询会话和成员）
 */

#include "friend_server.hpp"

// ================================
// 🔧 基础运行配置参数
// ================================
DEFINE_bool(run_mode, false, "程序的运行模式，false-调试模式(控制台输出)； true-发布模式(文件输出)");
DEFINE_string(log_file, "", "发布模式下，用于指定日志的输出文件路径");
DEFINE_int32(log_level, 0, "发布模式下，用于指定日志输出等级(0-DEBUG, 1-INFO, 2-WARN, 3-ERROR)");

// ================================
// 🌐 服务注册与发现配置参数
// ================================
DEFINE_string(registry_host, "http://127.0.0.1:2379", "ETCD服务注册中心地址");
DEFINE_string(instance_name, "/friend_service/instance", "当前Friend服务实例在ETCD中的名称");
DEFINE_string(access_host, "127.0.0.1:10006", "当前Friend服务实例的外部访问地址，用于其他服务调用");

// ================================
// 🔌 RPC服务器配置参数
// ================================
DEFINE_int32(listen_port, 10006, "Friend服务的RPC服务器监听端口");
DEFINE_int32(rpc_timeout, -1, "RPC调用超时时间(毫秒)，-1表示无限等待");
DEFINE_int32(rpc_threads, 1, "RPC服务器的IO线程数量，影响并发处理能力");

// ================================
// 🤝 依赖服务配置参数
// ================================
DEFINE_string(base_service, "/service", "服务发现的根目录，所有微服务都在此目录下注册");
DEFINE_string(user_service, "/service/user_service", "用户管理子服务名称，用于获取用户详细信息");
DEFINE_string(message_service, "/service/message_service", "消息存储子服务名称，用于获取会话最新消息");

// ================================
// 🔍 Elasticsearch配置参数
// ================================
DEFINE_string(es_host, "http://127.0.0.1:9200/", "Elasticsearch搜索引擎服务器URL，用于用户搜索功能");

// ================================
// 🗄️ MySQL数据库配置参数
// ================================
DEFINE_string(mysql_host, "127.0.0.1", "MySQL数据库服务器访问地址");
DEFINE_string(mysql_user, "root", "MySQL数据库访问用户名");
DEFINE_string(mysql_pswd, "123456", "MySQL数据库访问密码");
DEFINE_string(mysql_db, "bite_im", "MySQL默认数据库名称");
DEFINE_string(mysql_cset, "utf8", "MySQL客户端字符集编码");
DEFINE_int32(mysql_port, 0, "MySQL数据库服务器访问端口，0表示使用默认端口3306");
DEFINE_int32(mysql_pool_count, 4, "MySQL连接池最大连接数量，影响数据库并发访问性能");




/**
 * @brief 好友管理服务主函数 - 服务启动入口
 * @param argc 命令行参数数量
 * @param argv 命令行参数数组
 * @return 程序退出码，0表示正常退出
 * 
 * 功能流程：
 * 1. 解析命令行参数和配置
 * 2. 初始化日志系统
 * 3. 使用Builder模式逐步构建服务组件
 * 4. 启动Friend服务并进入运行循环
 * 
 * Builder构建顺序说明：
 * - ES搜索引擎：用户搜索功能的基础
 * - MySQL数据库：好友关系和会话数据存储
 * - 服务发现：发现依赖的user_service和message_service
 * - RPC服务器：提供好友管理的RPC接口
 * - 服务注册：将自己注册到ETCD供其他服务发现
 */
int main(int argc, char *argv[])
{
    // ================================
    // 📋 第1步：解析命令行参数
    // ================================
    google::ParseCommandLineFlags(&argc, &argv, true);
    
    // ================================
    // 📝 第2步：初始化日志系统
    // ================================
    bite_im::init_logger(FLAGS_run_mode, FLAGS_log_file, FLAGS_log_level);

    // ================================
    // 🏗️ 第3步：使用Builder模式构建Friend服务
    // ================================
    bite_im::FriendServerBuilder fsb;
    
    // 3.1 构建Elasticsearch搜索引擎客户端
    // 用途：用户昵称搜索，查找潜在好友
    fsb.make_es_object({FLAGS_es_host});
    
    // 3.2 构建MySQL数据库连接池
    // 用途：存储好友关系、申请记录、聊天会话等核心数据
    fsb.make_mysql_object(FLAGS_mysql_user, FLAGS_mysql_pswd, FLAGS_mysql_host, 
        FLAGS_mysql_db, FLAGS_mysql_cset, FLAGS_mysql_port, FLAGS_mysql_pool_count);
    
    // 3.3 构建服务发现客户端
    // 用途：自动发现user_service和message_service，实现服务间协作
    fsb.make_discovery_object(FLAGS_registry_host, FLAGS_base_service, FLAGS_user_service, FLAGS_message_service);
    
    // 3.4 构建RPC服务器
    // 用途：提供好友管理的核心业务接口供外部调用
    fsb.make_rpc_server(FLAGS_listen_port, FLAGS_rpc_timeout, FLAGS_rpc_threads);
    
    // 3.5 构建服务注册客户端
    // 用途：将当前Friend服务实例注册到ETCD，供其他服务发现和调用
    fsb.make_registry_object(FLAGS_registry_host, FLAGS_base_service + FLAGS_instance_name, FLAGS_access_host);
    
    // ================================
    // 🎯 第4步：构建并启动服务
    // ================================
    auto server = fsb.build();  // 构建完整的Friend服务实例
    server->start();            // 启动服务，进入事件循环等待请求
    
    return 0;  // 正常退出（通常不会执行到这里，服务会持续运行）
}