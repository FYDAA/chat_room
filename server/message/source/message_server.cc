/**
 * @file message_server.cc
 * @brief 💬 消息存储管理服务主入口
 * @details 消息服务的启动入口，负责服务器的初始化、配置和启动
 *          整合MySQL存储、Elasticsearch搜索、RabbitMQ队列、服务注册发现等组件
 *          提供完整的聊天消息存储、查询、搜索服务
 */
#include "message_server.hpp"

// 🔧 基础运行配置
DEFINE_bool(run_mode, false, "程序的运行模式，false-调试； true-发布；");
DEFINE_string(log_file, "", "发布模式下，用于指定日志的输出文件");
DEFINE_int32(log_level, 0, "发布模式下，用于指定日志输出等级");

// 📋 服务注册与发现配置
DEFINE_string(registry_host, "http://127.0.0.1:2379", "服务注册中心地址(etcd)");
DEFINE_string(instance_name, "/message_service/instance", "当前实例名称");
DEFINE_string(access_host, "127.0.0.1:10005", "当前实例的外部访问地址");

// 🌐 RPC服务器配置
DEFINE_int32(listen_port, 10005, "RPC服务器监听端口");
DEFINE_int32(rpc_timeout, -1, "RPC调用超时时间(-1表示无限等待)");
DEFINE_int32(rpc_threads, 1, "RPC的IO线程数量");

// 🔍 依赖服务发现配置
DEFINE_string(base_service, "/service", "服务监控根目录");
DEFINE_string(file_service, "/service/file_service", "文件管理子服务名称");
DEFINE_string(user_service, "/service/user_service", "用户管理子服务名称");

// 🔍 Elasticsearch搜索引擎配置
DEFINE_string(es_host, "http://127.0.0.1:9200/", "Elasticsearch服务器URL地址");

// 💾 MySQL数据库配置
DEFINE_string(mysql_host, "127.0.0.1", "MySQL服务器访问地址");
DEFINE_string(mysql_user, "root", "MySQL服务器访问用户名");
DEFINE_string(mysql_pswd, "123456", "MySQL服务器访问密码");
DEFINE_string(mysql_db, "bite_im", "MySQL默认库名称");
DEFINE_string(mysql_cset, "utf8", "MySQL客户端字符集");
DEFINE_int32(mysql_port, 0, "MySQL服务器访问端口(0表示使用默认端口3306)");
DEFINE_int32(mysql_pool_count, 4, "MySQL连接池最大连接数量");

// 🐰 RabbitMQ消息队列配置
DEFINE_string(mq_user, "root", "RabbitMQ服务器访问用户名");
DEFINE_string(mq_pswd, "123456", "RabbitMQ服务器访问密码");
DEFINE_string(mq_host, "127.0.0.1:5672", "RabbitMQ服务器访问地址");
DEFINE_string(mq_msg_exchange, "msg_exchange", "持久化消息的发布交换机名称");
DEFINE_string(mq_msg_queue, "msg_queue", "持久化消息的发布队列名称");
DEFINE_string(mq_msg_binding_key, "msg_queue", "持久化消息的发布队列绑定键");

/**
 * @brief 🚀 消息服务主入口函数
 * @details 消息存储管理服务的启动入口，负责：
 *          - 解析命令行参数
 *          - 初始化日志系统
 *          - 使用建造者模式构建服务器
 *          - 启动消息服务
 * 
 * 启动流程：
 * 1️⃣ 参数解析与日志初始化
 * 2️⃣ 构建外部依赖组件 (MQ、ES、MySQL)
 * 3️⃣ 配置服务发现与注册
 * 4️⃣ 创建RPC服务器
 * 5️⃣ 启动服务并进入事件循环
 * 
 * @param argc 命令行参数个数
 * @param argv 命令行参数数组
 * @return int 程序退出码 (0表示正常退出)
 */
int main(int argc, char *argv[])
{
    // 1️⃣ 解析命令行参数
    google::ParseCommandLineFlags(&argc, &argv, true);
    
    // 📝 初始化日志系统
    bite_im::init_logger(FLAGS_run_mode, FLAGS_log_file, FLAGS_log_level);

    // 🏗️ 使用建造者模式构建消息服务器
    bite_im::MessageServerBuilder msb;
    
    // 🐰 构建RabbitMQ消息队列客户端
    msb.make_mq_object(FLAGS_mq_user, FLAGS_mq_pswd, FLAGS_mq_host,
        FLAGS_mq_msg_exchange, FLAGS_mq_msg_queue, FLAGS_mq_msg_binding_key);
    
    // 🔍 构建Elasticsearch搜索引擎客户端
    msb.make_es_object({FLAGS_es_host});
    
    // 💾 构建MySQL数据库客户端
    msb.make_mysql_object(FLAGS_mysql_user, FLAGS_mysql_pswd, FLAGS_mysql_host, 
        FLAGS_mysql_db, FLAGS_mysql_cset, FLAGS_mysql_port, FLAGS_mysql_pool_count);
    
    // 🔍 构建服务发现客户端 (发现文件服务和用户服务)
    msb.make_discovery_object(FLAGS_registry_host, FLAGS_base_service, FLAGS_file_service, FLAGS_user_service);
    
    // 🌐 构建RPC服务器 (包含消息队列回调绑定)
    msb.make_rpc_server(FLAGS_listen_port, FLAGS_rpc_timeout, FLAGS_rpc_threads);
    
    // 📋 构建服务注册客户端 (将自己注册到etcd)
    msb.make_registry_object(FLAGS_registry_host, FLAGS_base_service + FLAGS_instance_name, FLAGS_access_host);
    
    // 🎯 构建最终的消息服务器对象
    auto server = msb.build();
    
    // 🚀 启动服务器并进入事件循环
    server->start();
    
    return 0;
}