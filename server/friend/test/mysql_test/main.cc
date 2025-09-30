/**
 * @file main.cc
 * @brief Friend服务数据访问层的MySQL测试程序
 * 
 * 这个测试程序用于验证Friend服务相关的所有数据访问层组件的功能，
 * 包括好友关系管理、好友申请管理和聊天会话管理。
 * 
 * 测试覆盖的组件：
 * - RelationTable: 好友关系表的CRUD操作
 * - FriendApplyTable: 好友申请表的CRUD操作  
 * - ChatSessionTable: 聊天会话表的CRUD操作
 * 
 * 注意：此文件不包含手机号验证码或语音转文字相关功能的测试
 */

#include "mysql_chat_session.hpp"  // 聊天会话表数据访问层
#include "mysql_apply.hpp"         // 好友申请表数据访问层
#include "mysql_relation.hpp"      // 好友关系表数据访问层
#include <gflags/gflags.h>         // 命令行参数解析
#include <iostream>                // 标准输入输出

// 命令行参数定义
DEFINE_bool(run_mode, false, "程序的运行模式，false-调试； true-发布；");
DEFINE_string(log_file, "", "发布模式下，用于指定日志的输出文件");
DEFINE_int32(log_level, 0, "发布模式下，用于指定日志输出等级");

/**
 * @brief 测试好友关系表的插入功能
 * @param tb RelationTable对象的引用
 * 
 * 测试向好友关系表中插入双向好友关系：
 * - 用户ID1 与 用户ID2 建立好友关系
 * - 用户ID1 与 用户ID3 建立好友关系
 * 
 * 每次插入会自动创建双向关系记录。
 */
void r_insert_test(bite_im::RelationTable &tb) {
    // 建立用户ID1与用户ID2的好友关系
    tb.insert("用户ID1", "用户ID2");
    
    // 建立用户ID1与用户ID3的好友关系  
    tb.insert("用户ID1", "用户ID3");
    
    // 为查询测试添加真实用户ID的好友关系
    tb.insert("c4dc-68239a9a-0001", "test-friend-001");
    tb.insert("c4dc-68239a9a-0001", "test-friend-002");
    
    std::cout << "好友关系插入完成!" << std::endl;
}

/**
 * @brief 测试好友关系表的查询功能
 * @param tb RelationTable对象的引用
 * 
 * 测试查询指定用户的所有好友列表，
 * 这里查询的是真实的用户ID（来自实际数据库）。
 * 
 * 输出该用户的所有好友ID列表。
 */
void r_select_test(bite_im::RelationTable &tb) {
    // 查询指定用户的好友列表（使用真实的用户ID）
    auto res = tb.friends("c4dc-68239a9a-0001");
    
    // 遍历并输出所有好友ID
    for (auto &uid : res) {
        std::cout << uid << std::endl;
    }
}

/**
 * @brief 测试好友关系表的删除功能
 * @param tb RelationTable对象的引用
 * 
 * 测试删除指定的好友关系，会同时删除双向关系记录：
 * - 删除 用户ID2 → 用户ID1 的关系
 * - 删除 用户ID1 → 用户ID2 的关系
 */
void r_remove_test(bite_im::RelationTable &tb) {
    // 删除用户ID2与用户ID1之间的好友关系
    tb.remove("用户ID2", "用户ID1");
}

/**
 * @brief 测试好友关系表的存在性检查功能
 * @param tb RelationTable对象的引用
 * 
 * 测试检查两个用户之间是否存在好友关系，
 * 输出布尔值表示关系是否存在（1表示存在，0表示不存在）。
 */
void r_exists_test(bite_im::RelationTable &tb) {
    // 检查用户ID2与用户ID1之间是否存在好友关系
    std::cout << tb.exists("用户ID2", "用户ID1") << std::endl;
    
    // 检查用户ID3与用户ID1之间是否存在好友关系
    std::cout << tb.exists("用户ID3", "用户ID1") << std::endl;
}

/**
 * @brief 测试好友申请表的插入功能
 * @param tb FriendApplyTable对象的引用
 * 
 * 测试向好友申请表中插入多个好友申请记录：
 * - 用户ID1 向 用户ID2 发送好友申请
 * - 用户ID1 向 用户ID3 发送好友申请
 * - 用户ID2 向 用户ID3 发送好友申请
 * 
 * 每个申请都有唯一的事件ID，用于防止重复申请。
 */
void a_insert_test(bite_im::FriendApplyTable &tb) {
    // 创建好友申请对象：用户ID1向用户ID2发送申请
    bite_im::FriendApply fa1("uuid1", "用户ID1", "用户ID2");
    tb.insert(fa1);
    
    // 创建好友申请对象：用户ID1向用户ID3发送申请
    bite_im::FriendApply fa2("uuid2", "用户ID1", "用户ID3");
    tb.insert(fa2);

    // 创建好友申请对象：用户ID2向用户ID3发送申请
    bite_im::FriendApply fa3("uuid3", "用户ID2", "用户ID3");
    tb.insert(fa3);
}

/**
 * @brief 测试好友申请表的删除功能
 * @param tb FriendApplyTable对象的引用
 * 
 * 测试删除指定的好友申请记录，
 * 这通常在申请被处理（同意或拒绝）后调用。
 */
void a_remove_test(bite_im::FriendApplyTable &tb) {
    // 删除用户ID2向用户ID3发送的好友申请
    tb.remove("用户ID2", "用户ID3");
}

/**
 * @brief 测试好友申请表的查询功能
 * @param tb FriendApplyTable对象的引用
 * 
 * 测试查询指定用户收到的所有好友申请，
 * 即查询"谁想加我为好友"的列表。
 * 
 * 输出所有向指定用户发送申请的用户ID。
 */
void a_select_test(bite_im::FriendApplyTable &tb) {
    // 注释的代码：可以临时插入测试数据
    // bite_im::FriendApply fa3("uuid3", "用户ID2", "用户ID3");
    // tb.insert(fa3);

    // 查询用户ID2收到的所有好友申请
    auto res = tb.applyUsers("用户ID2");
    
    // 遍历并输出所有申请发起人的用户ID
    for (auto &uid : res) {
        std::cout << uid << std::endl;
    }
}

/**
 * @brief 测试好友申请表的存在性检查功能
 * @param tb FriendApplyTable对象的引用
 * 
 * 测试检查指定的好友申请是否存在，
 * 使用真实的用户ID进行测试。
 * 
 * 输出布尔值表示申请是否存在（1表示存在，0表示不存在）。
 */
void a_exists_test(bite_im::FriendApplyTable &tb) {
    // 检查用户731f-50086884-0000向c4dc-68239a9a-0001发送的申请是否存在
    std::cout << tb.exists("731f-50086884-0000", "c4dc-68239a9a-0001") << std::endl;
    
    // 检查用户31ab-86a1209d-0000向c4dc-68239a9a-0001发送的申请是否存在
    std::cout << tb.exists("31ab-86a1209d-0000", "c4dc-68239a9a-0001") << std::endl;
    
    // 检查用户053f-04e5e4c5-0001向c4dc-68239a9a-0001发送的申请是否存在
    std::cout << tb.exists("053f-04e5e4c5-0001", "c4dc-68239a9a-0001") << std::endl;
}

/**
 * @brief 测试聊天会话表的插入功能
 * @param tb ChatSessionTable对象的引用
 * 
 * 测试向聊天会话表中插入不同类型的会话记录：
 * - 单聊会话：两个用户之间的私人对话
 * - 群聊会话：多个用户参与的群组对话
 * 
 * 这些会话记录为后续的会话管理测试提供数据基础。
 */
void c_insert_test(bite_im::ChatSessionTable &tb) {
    // 创建单聊会话对象
    bite_im::ChatSession cs1("会话ID1", "会话名称1", bite_im::ChatSessionType::SINGLE);
    tb.insert(cs1);
    
    // 创建群聊会话对象
    bite_im::ChatSession cs2("会话ID2", "会话名称2", bite_im::ChatSessionType::GROUP);
    tb.insert(cs2);
}

/**
 * @brief 测试聊天会话表的查询功能
 * @param tb ChatSessionTable对象的引用
 * 
 * 测试通过会话ID查询特定会话的详细信息，
 * 包括会话ID、会话名称和会话类型。
 * 
 * 输出查询到的会话的所有基本属性。
 */
void c_select_test(bite_im::ChatSessionTable &tb) {
    // 通过会话ID查询会话信息
    auto res = tb.select("会话ID1");
    
    // 输出会话的基本信息
    std::cout << res->chat_session_id() << std::endl;     // 会话ID
    std::cout << res->chat_session_name() << std::endl;   // 会话名称
    std::cout << (int)res->chat_session_type() << std::endl; // 会话类型（转换为整数输出）
}

/**
 * @brief 测试查询用户的所有单聊会话
 * @param tb ChatSessionTable对象的引用
 * 
 * 测试查询指定用户参与的所有单聊会话，
 * 使用真实的用户ID进行测试。
 * 
 * 输出每个单聊会话的ID和对方用户ID。
 */
void c_single_test(bite_im::ChatSessionTable &tb) {
    // 查询指定用户的所有单聊会话（使用真实的用户ID）
    auto res = tb.singleChatSession("731f-50086884-0000");
    
    // 遍历并输出单聊会话信息
    for (auto &info : res) {
        std::cout << info.chat_session_id << std::endl;  // 会话ID
        std::cout << info.friend_id << std::endl;        // 对方用户ID
    }
}

/**
 * @brief 测试查询用户的所有群聊会话
 * @param tb ChatSessionTable对象的引用
 * 
 * 测试查询指定用户参与的所有群聊会话，
 * 输出每个群聊会话的ID和群名称。
 */
void c_group_test(bite_im::ChatSessionTable &tb) {
    // 查询指定用户的所有群聊会话
    auto res = tb.groupChatSession("用户ID1");
    
    // 遍历并输出群聊会话信息
    for (auto &info : res) {
        std::cout << info.chat_session_id << std::endl;    // 群聊会话ID
        std::cout << info.chat_session_name << std::endl;  // 群聊名称
    }
}

/**
 * @brief 测试通过会话ID删除聊天会话
 * @param tb ChatSessionTable对象的引用
 * 
 * 测试删除指定ID的聊天会话，
 * 会同时进行级联删除，清理相关的会话成员记录。
 */
void c_remove_test(bite_im::ChatSessionTable &tb) {
    // 通过会话ID删除聊天会话（级联删除）
    tb.remove("会话ID3");
}

/**
 * @brief 测试通过用户ID对删除单聊会话
 * @param tb ChatSessionTable对象的引用
 * 
 * 测试删除指定两个用户之间的单聊会话，
 * 使用真实的用户ID进行测试。
 * 
 * 这种删除方式常用于删除好友关系时同时清理聊天会话。
 */
void c_remove_test2(bite_im::ChatSessionTable &tb) {
    // 通过用户ID对删除单聊会话（使用真实的用户ID）
    tb.remove("731f-50086884-0000", "c4dc-68239a9a-0001");
}
 

/**
 * @brief 程序主函数 - Friend服务数据访问层测试
 * @param argc 命令行参数数量
 * @param argv 命令行参数数组
 * @return 程序退出码，0表示成功
 * 
 * 主函数负责：
 * 1. 解析命令行参数
 * 2. 初始化日志系统  
 * 3. 创建数据库连接
 * 4. 初始化各个数据访问层对象
 * 5. 执行相应的测试函数
 * 
 * 测试执行说明：
 * - 大部分测试函数被注释，可根据需要启用
 * - 当前只执行好友关系查询测试
 * - 可通过取消注释来启用其他测试
 */
int main(int argc, char *argv[])
{
    // 解析命令行参数
    google::ParseCommandLineFlags(&argc, &argv, true);
    
    // 初始化日志系统
    bite_im::init_logger(FLAGS_run_mode, FLAGS_log_file, FLAGS_log_level);
    
    // 创建数据库连接
    // 参数：用户名，密码，主机地址，数据库名，字符集，端口，连接池大小
    auto db = bite_im::ODBFactory::create("root", "123456", "127.0.0.1", "bite_im", "utf8", 0, 1);
    
    // 初始化各个数据访问层对象
    bite_im::RelationTable rtb(db);        // 好友关系表访问对象
    bite_im::FriendApplyTable fatb(db);    // 好友申请表访问对象
    bite_im::ChatSessionTable cstb(db);    // 聊天会话表访问对象

    // ============ 好友关系表测试 ============
    std::cout << "===== 测试插入好友关系 =====" << std::endl;
    r_insert_test(rtb);       // 测试插入好友关系
    
    std::cout << "===== 测试查询好友列表 =====" << std::endl;
    r_select_test(rtb);       // 测试查询好友列表
    
    std::cout << "===== 测试关系存在检查 =====" << std::endl;
    r_exists_test(rtb);       // 测试检查好友关系是否存在
    
    // ============ 好友申请表测试 ============
    // a_insert_test(fatb);   // 测试插入好友申请
    // a_remove_test(fatb);   // 测试删除好友申请
    // a_select_test(fatb);   // 测试查询收到的申请列表
    // a_exists_test(fatb);   // 测试检查申请是否存在
    
    // ============ 聊天会话表测试 ============
    // c_insert_test(cstb);   // 测试插入聊天会话
    // c_select_test(cstb);   // 测试查询会话信息
    // c_single_test(cstb);   // 测试查询单聊会话列表
    // std::cout << "--------------\n";  // 分隔符
    // c_group_test(cstb);    // 测试查询群聊会话列表
    // c_remove_test(cstb);   // 测试通过会话ID删除会话
    // c_remove_test2(cstb);  // 测试通过用户ID对删除单聊会话
    
    return 0;
}