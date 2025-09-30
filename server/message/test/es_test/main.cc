/**
 * @file main.cc
 * @brief 💬 消息Elasticsearch搜索测试客户端
 * @details 测试ESMessage类的各种ES操作功能，包括索引创建、消息插入、搜索等
 *          验证聊天消息在Elasticsearch中的全文检索和中文分词功能
 *          主要用于验证消息搜索的准确性和性能
 */
#include "../../../common/data_es.hpp"  // ES操作封装类
#include <gflags/gflags.h>              // 命令行参数解析
#include <iostream>                     // 标准输入输出流

// 🔧 命令行参数定义 - 日志配置
DEFINE_bool(run_mode, false, "程序的运行模式，false-调试； true-发布；");
DEFINE_string(log_file, "", "发布模式下，用于指定日志的输出文件");
DEFINE_int32(log_level, 0, "发布模式下，用于指定日志输出等级");

// 🔧 命令行参数定义 - ES服务器配置
DEFINE_string(es_host, "http://127.0.0.1:9200/", "Elasticsearch服务器URL地址");

/**
 * @brief 🚀 主函数 - ES消息搜索测试入口
 * @details 初始化ES连接和日志系统，执行消息索引创建和搜索功能测试
 *          当前配置只运行搜索测试，数据插入部分已被注释（需要手动启用来准备测试数据）
 * @param argc 命令行参数个数
 * @param argv 命令行参数数组
 * @return int 程序退出码（0表示成功）
 * 
 * 测试流程：
 * 1️⃣ 解析命令行参数
 * 2️⃣ 初始化日志系统
 * 3️⃣ 创建ES客户端连接
 * 4️⃣ 创建ESMessage实例并初始化索引
 * 5️⃣ 执行消息搜索测试
 * 
 * 测试数据说明：
 * 📅 会话ID1: 2条消息 ("吃饭了吗？", "吃的盖浇饭！")
 * 📅 会话ID2: 2条消息 ("吃饭了吗？", "吃的盖浇饭！")
 * 🔍 搜索关键词: "盖浇" (测试中文分词功能)
 * 🎯 搜索范围: 仅限"会话ID1"
 */
int main(int argc, char *argv[])
{
    // 🔧 解析命令行参数
    google::ParseCommandLineFlags(&argc, &argv, true);
    
    // 📝 初始化日志系统
    bite_im::init_logger(FLAGS_run_mode, FLAGS_log_file, FLAGS_log_level);

    // 🔗 创建Elasticsearch客户端连接
    auto es_client = bite_im::ESClientFactory::create({FLAGS_es_host});

    // 📊 创建ESMessage实例并初始化message索引
    auto es_msg = std::make_shared<bite_im::ESMessage>(es_client);
    es_msg->createIndex();
    
    // 📝 测试数据插入（已注释，需要手动启用来准备测试数据）
    // 💬 会话ID1的测试消息
    // es_msg->appendData("用户ID1", "消息ID1", 1723025035, "会话ID1", "吃饭了吗？");
    // es_msg->appendData("用户ID2", "消息ID2", 1723025035 - 100, "会话ID1", "吃的盖浇饭！");
    // 💬 会话ID2的测试消息
    // es_msg->appendData("用户ID3", "消息ID3", 1723025035, "会话ID2", "吃饭了吗？");
    // es_msg->appendData("用户ID4", "消息ID4", 1723025035 - 100, "会话ID2", "吃的盖浇饭！");
    
    // 🔍 执行消息搜索测试
    // 搜索关键词："盖浇"，搜索范围："会话ID1"
    // 预期结果：应该找到"吃的盖浇饭！"这条消息
    auto res = es_msg->search("盖浇", "会话ID1");
    
    // 📄 输出搜索结果
    for (auto &u : res) {
        std::cout << "💬 ========== 搜索结果 ==========" << std::endl;
        std::cout << "👤 发送用户: " << u.user_id() << std::endl;
        std::cout << "📄 消息ID: " << u.message_id() << std::endl;
        std::cout << "🏷️ 会话ID: " << u.session_id() << std::endl;
        std::cout << "🕐 创建时间: " << boost::posix_time::to_simple_string(u.create_time()) << std::endl;
        std::cout << "💭 消息内容: " << u.content() << std::endl;
    }
    
    return 0;
}