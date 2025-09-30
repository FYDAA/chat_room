/**
 * @file main.cc
 * @brief Elasticsearch用户搜索功能测试程序
 * @details 测试ES封装类的用户索引创建、数据添加和搜索功能
 *          已禁用手机号相关功能，专注于用户名和昵称搜索
 */
#include "../../../common/data_es.hpp"  // ES操作封装类
#include <gflags/gflags.h>              // 命令行参数解析
#include <iostream>                     // 标准输出

/**
 * 程序运行参数配置
 * 通过命令行参数灵活配置程序行为和ES连接信息
 */

// 日志相关参数
DEFINE_bool(run_mode, false, "程序的运行模式，false-调试； true-发布；");
DEFINE_string(log_file, "", "发布模式下，用于指定日志的输出文件");
DEFINE_int32(log_level, 0, "发布模式下，用于指定日志输出等级");

// ES连接参数
DEFINE_string(es_host, "http://127.0.0.1:9200/", "Elasticsearch服务器URL地址");

/**
 * @brief 主函数 - ES用户搜索测试入口
 * @param argc 命令行参数个数
 * @param argv 命令行参数数组
 * @return 程序退出码
 * @details 演示ES用户搜索的完整流程：连接→创建索引→添加数据→搜索→显示结果
 */
int main(int argc, char *argv[])
{
    std::cout << "🚀 Elasticsearch用户搜索测试程序启动..." << std::endl;
    
    // 📋 第1步: 解析命令行参数
    google::ParseCommandLineFlags(&argc, &argv, true);
    std::cout << "⚙️  ES服务器地址: " << FLAGS_es_host << std::endl;
    
    // 📋 第2步: 初始化日志系统
    bite_im::init_logger(FLAGS_run_mode, FLAGS_log_file, FLAGS_log_level);
    
    // 📋 第3步: 创建ES客户端连接
    std::cout << "🔌 创建ES客户端连接..." << std::endl;
    auto es_client = bite_im::ESClientFactory::create({FLAGS_es_host});
    std::cout << "✅ ES客户端创建成功!" << std::endl;

    // 📋 第4步: 创建用户搜索管理对象
    std::cout << "👤 创建用户搜索管理对象..." << std::endl;
    auto es_user = std::make_shared<bite_im::ESUser>(es_client);
    std::cout << "✅ 用户管理对象创建完成!" << std::endl;
    
    // 📋 第5步: 创建用户索引
    std::cout << "📋 创建用户索引..." << std::endl;
    es_user->createIndex();
    std::cout << "✅ 用户索引创建完成!" << std::endl;
    
    // 📋 第6步: 添加测试用户数据
    std::cout << "📝 添加测试用户数据..." << std::endl;
    
    // 🚫 原版本包含手机号参数，现已禁用
    // es_user->appendData("用户ID1", "手机号1", "小猪佩奇", "这是一只小猪", "小猪头像1");
    // es_user->appendData("用户ID2", "手机号2", "小猪乔治", "这是一只小小猪", "小猪头像2");
    
    // ✅ 新版本：移除手机号参数
    es_user->appendData("用户ID1", "小猪佩奇", "这是一只可爱的小猪", "小猪头像1");
    es_user->appendData("用户ID2", "小猪乔治", "这是一只活泼的小小猪", "小猪头像2");
    es_user->appendData("用户ID3", "猪爸爸", "小猪佩奇的爸爸", "爸爸头像");
    std::cout << "✅ 测试用户数据添加完成!" << std::endl;
    
    // 📋 第7步: 执行用户搜索
    std::cout << "🔍 执行用户搜索..." << std::endl;
    std::string search_key = "小猪";
    std::vector<std::string> exclude_list = {"用户ID1"}; // 排除用户ID1
    
    std::cout << "   搜索关键词: '" << search_key << "'" << std::endl;
    std::cout << "   排除用户: ";
    for (const auto& id : exclude_list) {
        std::cout << id << " ";
    }
    std::cout << std::endl;
    
    auto res = es_user->search(search_key, exclude_list);
    
    // 📋 第8步: 显示搜索结果
    std::cout << "📊 搜索结果 (" << res.size() << " 个用户):" << std::endl;
    
    for (auto &u : res) {
        std::cout << "─────────────────────────────" << std::endl;
        std::cout << "👤 用户ID: " << u.user_id() << std::endl;
        //std::cout << "📱 手机号: " << *u.phone() << std::endl;  // 🚫 手机号字段已禁用
        std::cout << "🏷️  昵称: " << u.nickname() << std::endl;
        std::cout << "📝 描述: " << u.description() << std::endl;
        std::cout << "🖼️  头像: " << u.avatar_id() << std::endl;
    }
    
    if (res.empty()) {
        std::cout << "😔 未找到匹配的用户" << std::endl;
    } else {
        std::cout << "─────────────────────────────" << std::endl;
    }
    
    std::cout << "🎉 ES用户搜索测试完成!" << std::endl;
    return 0;
}