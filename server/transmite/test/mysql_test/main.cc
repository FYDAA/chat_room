/**
 * @file main.cc  
 * @brief 聊天会话成员表MySQL操作测试程序
 * @details 测试ChatSessionMemberTable类的各种CRUD操作功能
 *          包括单个/批量添加、删除、查询等功能的验证
 */
#include "../../../common/mysql_chat_session_member.hpp"
#include "../../../common/logger.hpp"
#include <gflags/gflags.h>
#include <iostream>


// 🔧 命令行参数定义
DEFINE_bool(run_mode, false, "程序的运行模式，false-调试； true-发布；");
DEFINE_string(log_file, "", "发布模式下，用于指定日志的输出文件");
DEFINE_int32(log_level, 0, "发布模式下，用于指定日志输出等级");

/**
 * @brief 📝 单个成员添加测试
 * @details 测试逐个添加聊天会话成员的功能
 *          创建两个会话，分别添加不同的用户成员
 * @param tb ChatSessionMemberTable引用
 */
void append_test(bite_im::ChatSessionMemeberTable &tb) {
    // 👥 向会话ID1添加两个用户
    bite_im::ChatSessionMember csm1("会话ID1", "用户ID1");
    tb.append(csm1);
    bite_im::ChatSessionMember csm2("会话ID1", "用户ID2");
    tb.append(csm2);
    
    // 👤 向会话ID2添加一个用户  
    bite_im::ChatSessionMember csm3("会话ID2", "用户ID3");
    tb.append(csm3);
}

/**
 * @brief 📦 批量成员添加测试
 * @details 测试一次性批量添加多个聊天会话成员的功能
 *          创建一个会话并同时添加3个用户成员
 * @param tb ChatSessionMemberTable引用
 */
void multi_append_test(bite_im::ChatSessionMemeberTable &tb) {
    // 🎯 准备批量成员数据（会话ID3的三个用户）
    bite_im::ChatSessionMember csm1("会话ID3", "用户ID1");
    bite_im::ChatSessionMember csm2("会话ID3", "用户ID2");
    bite_im::ChatSessionMember csm3("会话ID3", "用户ID3");
    std::vector<bite_im::ChatSessionMember> list = {csm1, csm2, csm3};
    
    // 📦 批量添加成员
    tb.append(list);
}

/**
 * @brief 🗑️ 单个成员删除测试
 * @details 测试从指定会话中删除特定用户成员的功能
 * @param tb ChatSessionMemberTable引用
 */
void remove_test(bite_im::ChatSessionMemeberTable &tb) {
    // 🎯 删除会话ID2中的用户ID3
    bite_im::ChatSessionMember csm3("会话ID2", "用户ID3");
    tb.remove(csm3);
}

/**
 * @brief 🔍 会话成员查询测试  
 * @details 测试查询指定会话的所有成员用户ID列表功能
 * @param tb ChatSessionMemberTable引用
 */
void ss_members(bite_im::ChatSessionMemeberTable &tb) {
    // 📋 获取会话ID1的所有成员
    auto res = tb.members("会话ID1");
    
    // 📄 输出所有成员ID
    for (auto &id : res) {
        std::cout << "👤 成员ID: " << id << std::endl;
    }
}

/**
 * @brief 💥 会话解散测试
 * @details 测试删除指定会话的所有成员（解散群聊）的功能
 * @param tb ChatSessionMemberTable引用
 */
void remove_all(bite_im::ChatSessionMemeberTable &tb) {
    // 💥 删除会话ID3的所有成员（解散群聊）
    tb.remove("会话ID3");
}


/**
 * @brief 🚀 主函数 - 聊天会话成员表测试入口
 * @details 初始化数据库连接和日志系统，执行各种ChatSessionMemberTable操作测试
 * @param argc 命令行参数个数
 * @param argv 命令行参数数组
 * @return int 程序退出码
 */
int main(int argc, char *argv[])
{
    // 🔧 解析命令行参数
    google::ParseCommandLineFlags(&argc, &argv, true);
    
    // 📋 初始化日志系统
    bite_im::init_logger(FLAGS_run_mode, FLAGS_log_file, FLAGS_log_level);

    // 🔗 创建MySQL数据库连接 
    // 连接参数：用户名=root, 密码=123456, 主机=127.0.0.1, 数据库=bite_im
    auto db = bite_im::ODBFactory::create("root", "123456", "127.0.0.1", "bite_im", "utf8", 0, 1);
    
    // 🎯 创建聊天会话成员表操作对象
    bite_im::ChatSessionMemeberTable csmt(db);
    
    // 🧪 测试用例 - 让我们能看到数据库变化
    std::cout << "🚀 开始执行聊天会话成员表测试..." << std::endl;
    
    // 📝 添加一些测试数据
    std::cout << "\n1️⃣ 执行单个成员添加测试..." << std::endl;
    append_test(csmt);
    std::cout << "✅ 单个成员添加完成！" << std::endl;
    
    // 📦 批量添加测试  
    std::cout << "\n2️⃣ 执行批量成员添加测试..." << std::endl;
    multi_append_test(csmt);
    std::cout << "✅ 批量成员添加完成！" << std::endl;
    
    // 🔍 查看当前数据
    std::cout << "\n3️⃣ 查看会话ID1的成员列表：" << std::endl;
    ss_members(csmt);
    
    std::cout << "\n🎯 测试完成！现在去MySQL查看：SELECT * FROM chat_session_member;" << std::endl;
    
    return 0;
}