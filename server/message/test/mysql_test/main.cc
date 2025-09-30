/**
 * @file main.cc
 * @brief 💬 消息表MySQL测试客户端
 * @details 用于测试MessageTable类的各种数据库操作功能
 *          包括消息插入、删除、最近消息查询、时间范围查询等功能
 *          验证消息数据的持久化和查询逻辑是否正确
 */
#include "mysql_message.hpp"       // 消息表DAO类
#include <gflags/gflags.h>         // 命令行参数解析
#include <iostream>                // 标准输入输出流（用于std::cout）

// 🔧 命令行参数定义
DEFINE_bool(run_mode, false, "程序的运行模式，false-调试； true-发布；");
DEFINE_string(log_file, "", "发布模式下，用于指定日志的输出文件");
DEFINE_int32(log_level, 0, "发布模式下，用于指定日志输出等级");

/**
 * @brief 📝 消息插入测试
 * @details 测试MessageTable::insert()方法的功能
 *          创建多个测试消息并插入到数据库中
 *          涵盖两个不同会话的消息数据，用于后续的查询和删除测试
 * @param tb MessageTable对象引用
 * 
 * 测试数据布局：
 * 🏷️ 会话ID1: 3条消息 (2002-01-20, 2002-01-21, 2002-01-22)
 * 🏷️ 会话ID2: 2条消息 (2002-01-20, 2002-01-21)
 */
void insert_test(bite_im::MessageTable &tb) {
    // 💬 创建会话ID1的测试消息（3条，按时间递增）
    bite_im::Message m1("消息ID1", "会话ID1", "用户ID1", 0, boost::posix_time::time_from_string("2002-01-20 23:59:59.000"));
    tb.insert(m1);
    bite_im::Message m2("消息ID2", "会话ID1", "用户ID2", 0, boost::posix_time::time_from_string("2002-01-21 23:59:59.000"));
    tb.insert(m2);
    bite_im::Message m3("消息ID3", "会话ID1", "用户ID3", 0, boost::posix_time::time_from_string("2002-01-22 23:59:59.000"));
    tb.insert(m3);

    // 💬 创建会话ID2的测试消息（2条，按时间递增）
    bite_im::Message m4("消息ID4", "会话ID2", "用户ID4", 0, boost::posix_time::time_from_string("2002-01-20 23:59:59.000"));
    tb.insert(m4);
    bite_im::Message m5("消息ID5", "会话ID2", "用户ID5", 0, boost::posix_time::time_from_string("2002-01-21 23:59:59.000"));
    tb.insert(m5);
}

/**
 * @brief 🗑️ 消息删除测试
 * @details 测试MessageTable::remove()方法的功能
 *          删除指定会话下的所有消息
 *          此测试会删除"会话ID2"下的所有消息（m4, m5）
 * @param tb MessageTable对象引用
 * 
 * 预期效果：
 * ❌ 会话ID2的所有消息将被删除
 * ✅ 会话ID1的消息保持不变
 */
void remove_test(bite_im::MessageTable &tb) {
    // 🗑️ 删除会话ID2下的所有消息
    tb.remove("会话ID2");
}

/**
 * @brief 🔍 最近消息查询测试
 * @details 测试MessageTable::recent()方法的功能
 *          查询指定会话的最新N条消息
 *          使用反向迭代器逆序输出，验证消息的时间排序
 * @param tb MessageTable对象引用
 * 
 * 测试逻辑：
 * 1️⃣ 查询"会话ID1"的最近2条消息
 * 2️⃣ recent()返回的是时间正序排列的消息
 * 3️⃣ 使用rbegin()/rend()反向遍历，输出时间倒序的消息
 * 
 * 预期输出顺序（最新的在前）：
 * 📄 消息ID3 (2002-01-22) 
 * 📄 消息ID2 (2002-01-21)
 */
void recent_test(bite_im::MessageTable &tb) {
    // 🔍 获取"会话ID1"的最近2条消息
    auto res = tb.recent("会话ID1", 2);
    
    // 🔄 使用反向迭代器，按时间倒序输出（最新的消息在前）
    auto begin = res.rbegin();
    auto end = res.rend();
    for (; begin != end; ++begin) {
        std::cout << "📄 消息ID: " << begin->message_id() << std::endl;
        std::cout << "💬 会话ID: " << begin->session_id() << std::endl;
        std::cout << "👤 用户ID: " << begin->user_id() << std::endl;
        std::cout << "🕐 创建时间: " << boost::posix_time::to_simple_string(begin->create_time()) << std::endl;
        std::cout << "---" << std::endl;
    }
}

/**
 * @brief 🕒 时间范围消息查询测试
 * @details 测试MessageTable::range()方法的功能
 *          查询指定会话在指定时间范围内的所有消息
 *          常用于历史消息搜索、按日期查看聊天记录等场景
 * @param tb MessageTable对象引用
 * 
 * 测试逻辑：
 * 📅 时间范围: 2002-01-20 至 2002-01-21（包含边界）
 * 💬 目标会话: "会话ID1"
 * 
 * 预期查询结果：
 * ✅ 消息ID1 (2002-01-20) - 在范围内
 * ✅ 消息ID2 (2002-01-21) - 在范围内  
 * ❌ 消息ID3 (2002-01-22) - 超出范围
 */
void range_test(bite_im::MessageTable &tb) {
    // 🕐 定义查询时间范围
    boost::posix_time::ptime stime(boost::posix_time::time_from_string("2002-01-20 23:59:59.000"));
    boost::posix_time::ptime etime(boost::posix_time::time_from_string("2002-01-21 23:59:59.000"));
    
    // 🔍 执行时间范围查询
    auto res = tb.range("会话ID1", stime, etime);
    
    // 📝 输出查询结果
    for (const auto &m : res) {
        std::cout << "📄 消息ID: " << m.message_id() << std::endl;
        std::cout << "💬 会话ID: " << m.session_id() << std::endl;
        std::cout << "👤 用户ID: " << m.user_id() << std::endl;
        std::cout << "🕐 创建时间: " << boost::posix_time::to_simple_string(m.create_time()) << std::endl;
        std::cout << "---" << std::endl;
    }
}

/**
 * @brief 🚀 主函数 - MessageTable测试入口
 * @details 初始化数据库连接和日志系统，执行MessageTable的各项功能测试
 *          当前配置只运行recent_test，其他测试函数已被注释
 * @param argc 命令行参数个数
 * @param argv 命令行参数数组
 * @return int 程序退出码（0表示成功）
 * 
 * 执行流程：
 * 1️⃣ 解析命令行参数
 * 2️⃣ 初始化日志系统
 * 3️⃣ 创建MySQL数据库连接
 * 4️⃣ 创建MessageTable实例
 * 5️⃣ 执行指定的测试函数
 * 
 * 数据库连接参数：
 * 🗄️ 用户名: root
 * 🔐 密码: 123456  
 * 🌐 主机: 127.0.0.1
 * 📚 数据库: bite_im
 * 🔤 字符集: utf8
 * 🔧 端口: 0 (使用默认端口3306)
 * 🔗 连接数: 1
 */
int main(int argc, char *argv[])
{
    // 🔧 解析命令行参数
    google::ParseCommandLineFlags(&argc, &argv, true);
    
    // 📝 初始化日志系统
    bite_im::init_logger(FLAGS_run_mode, FLAGS_log_file, FLAGS_log_level);

    // 🗄️ 创建MySQL数据库连接
    auto db = bite_im::ODBFactory::create("root", "123456", "127.0.0.1", "bite_im", "utf8", 0, 1);
    
    // 📊 创建MessageTable实例
    bite_im::MessageTable tb(db);
    
    // 🧪 执行测试函数
    // insert_test(tb);    // 📝 消息插入测试（已注释）
    // remove_test(tb);    // 🗑️ 消息删除测试（已注释）
    recent_test(tb);       // 🔍 最近消息查询测试（当前运行）
    // range_test(tb);     // 🕒 时间范围查询测试（已注释）
    
    return 0;
}