/**
 * @file transmite_server.cc
 * @brief 消息转发子服务的服务器主入口
 * @details 定义命令行参数，初始化各个组件并启动消息转发服务器
 *          负责配置数据库连接、消息队列、服务注册发现等核心组件
 */
#include "transmite_server.hpp"

// 🔧 通用配置参数
DEFINE_bool(run_mode, false, "程序的运行模式，false-调试； true-发布；");
DEFINE_string(log_file, "", "发布模式下，用于指定日志的输出文件");
DEFINE_int32(log_level, 0, "发布模式下，用于指定日志输出等级");


// 📝 服务注册与发现配置
DEFINE_string(registry_host, "http://127.0.0.1:2379", "服务注册中心地址");
DEFINE_string(instance_name, "/transmite_service/instance", "当前实例名称");
DEFINE_string(access_host, "127.0.0.1:10004", "当前实例的外部访问地址");

// 🌐 RPC服务器配置  
DEFINE_int32(listen_port, 10004, "Rpc服务器监听端口");
DEFINE_int32(rpc_timeout, -1, "Rpc调用超时时间");
DEFINE_int32(rpc_threads, 1, "Rpc的IO线程数量");

// 🔍 服务发现配置
DEFINE_string(base_service, "/service", "服务监控根目录");
DEFINE_string(user_service, "/service/user_service", "用户管理子服务名称");

// 🗄️ MySQL数据库配置
DEFINE_string(mysql_host, "127.0.0.1", "Mysql服务器访问地址");
DEFINE_string(mysql_user, "root", "Mysql服务器访问用户名");
DEFINE_string(mysql_pswd, "123456", "Mysql服务器访问密码");
DEFINE_string(mysql_db, "bite_im", "Mysql默认库名称");
DEFINE_string(mysql_cset, "utf8", "Mysql客户端字符集");
DEFINE_int32(mysql_port, 0, "Mysql服务器访问端口");
DEFINE_int32(mysql_pool_count, 4, "Mysql连接池最大连接数量");

// 📮 RabbitMQ消息队列配置
DEFINE_string(mq_user, "root", "消息队列服务器访问用户名");
DEFINE_string(mq_pswd, "123456", "消息队列服务器访问密码");
DEFINE_string(mq_host, "127.0.0.1:5672", "消息队列服务器访问地址");
DEFINE_string(mq_msg_exchange, "msg_exchange", "持久化消息的发布交换机名称");
DEFINE_string(mq_msg_queue, "msg_queue", "持久化消息的发布队列名称");
DEFINE_string(mq_msg_binding_key, "msg_queue", "持久化消息的发布绑定键名称");


/**
 * @brief 🚀 消息转发服务主入口函数
 * @details 使用建造者模式逐步构建消息转发服务器的各个组件并启动服务
 *          整个启动流程包括：解析参数→初始化日志→构建组件→启动服务器
 * @param argc 命令行参数个数
 * @param argv 命令行参数数组
 * @return int 程序退出码
 */
int main(int argc, char *argv[])
{
    // 🔧 1. 解析命令行参数
    google::ParseCommandLineFlags(&argc, &argv, true);
    
    // 📋 2. 初始化日志系统
    bite_im::init_logger(FLAGS_run_mode, FLAGS_log_file, FLAGS_log_level);

    // 🏗️ 3. 使用建造者模式构建消息转发服务器
    bite_im::TransmiteServerBuilder tsb;
    
    // 📮 3.1 构建RabbitMQ消息队列客户端
    tsb.make_mq_object(FLAGS_mq_user, FLAGS_mq_pswd, FLAGS_mq_host,
        FLAGS_mq_msg_exchange, FLAGS_mq_msg_queue, FLAGS_mq_msg_binding_key);
    
    // 🗄️ 3.2 构建MySQL数据库连接池
    tsb.make_mysql_object(FLAGS_mysql_user, FLAGS_mysql_pswd, FLAGS_mysql_host, 
        FLAGS_mysql_db, FLAGS_mysql_cset, FLAGS_mysql_port, FLAGS_mysql_pool_count);
    
    // 🔍 3.3 构建服务发现客户端（监听用户服务）
    tsb.make_discovery_object(FLAGS_registry_host, FLAGS_base_service, FLAGS_user_service);
    
    // 🌐 3.4 构建并启动RPC服务器
    tsb.make_rpc_server(FLAGS_listen_port, FLAGS_rpc_timeout, FLAGS_rpc_threads);
    
    // 📝 3.5 构建服务注册客户端（注册自己到etcd）
    tsb.make_registry_object(FLAGS_registry_host, FLAGS_base_service + FLAGS_instance_name, FLAGS_access_host);
    
    // 🎯 4. 构建最终的服务器实例
    auto server = tsb.build();
    
    // 🚀 5. 启动服务器并保持运行
    server->start();
    
    return 0;
}