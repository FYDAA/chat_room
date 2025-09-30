/**
 * @file main.cc
 * @brief Redis数据操作测试程序
 * @details 测试Redis封装类的各种功能，包括会话管理、用户状态管理等
 *          禁用了验证码相关测试（原用于手机验证码功能）
 */
#include "../../../common/data_redis.hpp"  // Redis操作封装类
#include <gflags/gflags.h>                 // 命令行参数解析
#include <thread>                          // 线程和延时功能
#include <iostream>                        // 标准输出

/**
 * 程序运行参数配置
 * 通过命令行参数可以灵活配置程序行为和Redis连接信息
 */

// 日志相关参数 (当前未使用)
DEFINE_bool(run_mode, false, "程序的运行模式，false-调试； true-发布；");
DEFINE_string(log_file, "", "发布模式下，用于指定日志的输出文件");
DEFINE_int32(log_level, 0, "发布模式下，用于指定日志输出等级");

// Redis连接参数
DEFINE_string(ip, "127.0.0.1", "Redis服务器的IP地址");
DEFINE_int32(port, 6379, "Redis服务器的端口号");
DEFINE_int32(db, 0, "Redis数据库编号 (0-15)");
DEFINE_bool(keep_alive, true, "是否启用Redis长连接保活");

/**
 * @brief 会话管理功能测试
 * @param client Redis客户端连接对象
 * @details 测试Session类的增删查功能，验证会话ID与用户ID的映射关系管理
 *          模拟聊天系统中用户登录后的会话管理场景
 */
void session_test(const std::shared_ptr<sw::redis::Redis> &client) {
    std::cout << "\n=== 📋 会话管理测试开始 ===" << std::endl;
    
    // 创建Session管理对象
    bite_im::Session ss(client);
    
    // 🎯 第1步: 添加会话映射 (模拟4个用户登录)
    std::cout << "1️⃣ 添加会话映射..." << std::endl;
    ss.append("会话ID1", "用户ID1");  // Redis: SET 会话ID1 用户ID1
    ss.append("会话ID2", "用户ID2");  // Redis: SET 会话ID2 用户ID2
    ss.append("会话ID3", "用户ID3");  // Redis: SET 会话ID3 用户ID3
    ss.append("会话ID4", "用户ID4");  // Redis: SET 会话ID4 用户ID4
    std::cout << "   ✅ 4个会话已创建" << std::endl;

    // 🎯 第2步: 删除部分会话 (模拟用户登出)
    std::cout << "2️⃣ 删除部分会话..." << std::endl;
    ss.remove("会话ID2");           // Redis: DEL 会话ID2
    ss.remove("会话ID3");           // Redis: DEL 会话ID3
    std::cout << "   ✅ 会话ID2和ID3已删除" << std::endl;

    // 🎯 第3步: 查询会话对应的用户ID (模拟身份验证)
    std::cout << "3️⃣ 查询会话映射结果:" << std::endl;
    auto res1 = ss.uid("会话ID1");  // Redis: GET 会话ID1
    if (res1) std::cout << "   会话ID1 -> " << *res1 << " ✅" << std::endl;
    
    auto res2 = ss.uid("会话ID2");  // Redis: GET 会话ID2 (应该为空)
    if (res2) std::cout << "   会话ID2 -> " << *res2 << std::endl;
    else std::cout << "   会话ID2 -> 不存在 ❌" << std::endl;
    
    auto res3 = ss.uid("会话ID3");  // Redis: GET 会话ID3 (应该为空)
    if (res3) std::cout << "   会话ID3 -> " << *res3 << std::endl;
    else std::cout << "   会话ID3 -> 不存在 ❌" << std::endl;
    
    auto res4 = ss.uid("会话ID4");  // Redis: GET 会话ID4
    if (res4) std::cout << "   会话ID4 -> " << *res4 << " ✅" << std::endl;
    
    std::cout << "=== 📋 会话管理测试完成 ===\n" << std::endl;
}

/**
 * @brief 用户在线状态管理测试
 * @param client Redis客户端连接对象  
 * @details 测试Status类的在线状态管理功能，验证用户上线、下线和状态查询
 *          模拟聊天系统中用户在线状态的实时跟踪场景
 */
void status_test(const std::shared_ptr<sw::redis::Redis> &client) {
    std::cout << "\n=== 🌐 用户状态管理测试开始 ===" << std::endl;
    
    // 创建Status状态管理对象
    bite_im::Status status(client);
    
    // 🎯 第1步: 标记用户为在线状态 (模拟用户上线)
    std::cout << "1️⃣ 标记用户上线..." << std::endl;
    status.append("用户ID1");    // Redis: SET 用户ID1 ""
    status.append("用户ID2");    // Redis: SET 用户ID2 ""
    status.append("用户ID3");    // Redis: SET 用户ID3 ""
    std::cout << "   ✅ 3个用户已标记为在线" << std::endl;
    
    // 🎯 第2步: 标记用户为离线状态 (模拟用户下线)
    std::cout << "2️⃣ 标记用户下线..." << std::endl;
    status.remove("用户ID2");    // Redis: DEL 用户ID2
    std::cout << "   ✅ 用户ID2已下线" << std::endl;

    // 🎯 第3步: 检查用户在线状态 (模拟状态查询)
    std::cout << "3️⃣ 检查用户在线状态:" << std::endl;
    if (status.exists("用户ID1")) {   // Redis: GET 用户ID1
        std::cout << "   用户ID1: 在线 ✅" << std::endl;
    } else {
        std::cout << "   用户ID1: 离线 ❌" << std::endl;
    }
    
    if (status.exists("用户ID2")) {   // Redis: GET 用户ID2 (应该不存在)
        std::cout << "   用户ID2: 在线 ✅" << std::endl;
    } else {
        std::cout << "   用户ID2: 离线 ❌" << std::endl;
    }
    
    if (status.exists("用户ID3")) {   // Redis: GET 用户ID3
        std::cout << "   用户ID3: 在线 ✅" << std::endl;
    } else {
        std::cout << "   用户ID3: 离线 ❌" << std::endl;
    }
    
    std::cout << "=== 🌐 用户状态管理测试完成 ===\n" << std::endl;
}

/*
// 🚫 验证码测试功能已禁用 (原用于手机验证码测试)
void code_test(const std::shared_ptr<sw::redis::Redis> &client) {
    bite_im::Codes codes(client);
    // 测试添加验证码
    codes.append("验证码ID1", "验证码1");
    codes.append("验证码ID2", "验证码2");
    codes.append("验证码ID3", "验证码3");
    
    // 测试删除验证码
    codes.remove("验证码ID2");

    // 测试获取验证码
    auto y1 = codes.code("验证码ID1");
    auto y2 = codes.code("验证码ID2");
    auto y3 = codes.code("验证码ID3");
    if (y1) std::cout << *y1 << std::endl;
    if (y2) std::cout << *y2 << std::endl;
    if (y3) std::cout << *y3 << std::endl;

    // 等待4秒测试过期机制 (默认5分钟过期)
    std::this_thread::sleep_for(std::chrono::seconds(4));
    auto y4 = codes.code("验证码ID1");
    auto y5 = codes.code("验证码ID2");
    auto y6 = codes.code("验证码ID3");
    if (!y4) std::cout << "验证码ID1不存在" << std::endl;
    if (!y5) std::cout << "验证码ID2不存在" << std::endl;
    if (!y6) std::cout << "验证码ID3不存在" << std::endl;
}
*/

/**
 * @brief 主函数 - Redis功能测试入口
 * @param argc 命令行参数个数
 * @param argv 命令行参数数组
 * @return 程序退出码
 * @details 程序执行流程：
 *          1. 解析命令行参数
 *          2. 创建Redis连接
 *          3. 依次执行各项功能测试
 */
int main(int argc, char *argv[])
{
    std::cout << "🚀 Redis数据操作测试程序启动..." << std::endl;
    
    // 📋 第1步: 解析命令行参数
    google::ParseCommandLineFlags(&argc, &argv, true);
    std::cout << "⚙️  配置参数: " << FLAGS_ip << ":" << FLAGS_port 
              << " DB:" << FLAGS_db << " KeepAlive:" << FLAGS_keep_alive << std::endl;
    
    // 📋 第2步: 初始化日志系统 (当前禁用)
    //bite_im::init_logger(FLAGS_run_mode, FLAGS_log_file, FLAGS_log_level);

    // 📋 第3步: 创建Redis客户端连接
    std::cout << "🔌 创建Redis连接..." << std::endl;
    auto client = bite_im::RedisClientFactory::create(FLAGS_ip, FLAGS_port, FLAGS_db, FLAGS_keep_alive);
    std::cout << "✅ Redis连接创建成功!" << std::endl;

    // 📋 第4步: 执行各项功能测试
    std::cout << "\n🧪 开始执行Redis功能测试...\n" << std::endl;
    
    session_test(client);        // ✅ 会话管理测试
    status_test(client);         // ✅ 用户状态管理测试
    //code_test(client);         // 🚫 验证码测试已禁用 (原用于手机验证码)
    
    std::cout << "🎉 所有测试执行完成!" << std::endl;
    return 0;
}
