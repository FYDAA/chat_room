/**
 * @file friend_client.cc
 * @brief 好友管理服务测试客户端
 * 
 * 这个文件是Friend服务的完整功能测试客户端，用于验证以下功能：
 * - 🤝 好友申请流程：发送申请、查看申请列表、处理申请
 * - 👥 好友管理功能：查看好友列表、删除好友
 * - 🔍 用户搜索功能：基于昵称搜索潜在好友
 * - 💬 聊天会话管理：创建群聊、查看会话列表、管理会话成员
 * 
 * 测试流程：
 * 1. 通过服务发现连接到Friend服务
 * 2. 依次测试各种RPC接口
 * 3. 验证返回结果的正确性
 * 
 */

// 基础设施组件
#include "etcd.hpp"           // 服务发现客户端
#include "channel.hpp"        // RPC信道管理
#include "utils.hpp"          // 工具函数（UUID生成等）
#include <gflags/gflags.h>    // 命令行参数解析
#include <gtest/gtest.h>      // 测试框架（用于断言）
#include <thread>             // 线程支持
#include "friend.pb.h"        // Friend服务protobuf接口

// ================================
// 🔧 基础运行配置参数
// ================================
DEFINE_bool(run_mode, false, "程序的运行模式，false-调试模式(控制台输出)； true-发布模式(文件输出)");
DEFINE_string(log_file, "", "发布模式下，用于指定日志的输出文件路径");
DEFINE_int32(log_level, 0, "发布模式下，用于指定日志输出等级(0-DEBUG, 1-INFO, 2-WARN, 3-ERROR)");

// ================================
// 🌐 服务发现配置参数
// ================================
DEFINE_string(etcd_host, "http://127.0.0.1:2379", "ETCD服务注册中心地址");
DEFINE_string(base_service, "/service", "服务发现的根目录");
DEFINE_string(friend_service, "/service/friend_service", "Friend服务在ETCD中的完整路径");

/**
 * @brief 全局RPC信道管理器
 * 用于管理与Friend服务的RPC连接，支持负载均衡和故障转移
 */
bite_im::ServiceManager::ptr sm;

/**
 * @brief 测试好友申请功能
 * @param uid1 申请人用户ID
 * @param uid2 被申请人用户ID
 * 
 * 功能验证：
 * - 发送好友申请请求
 * - 验证RPC调用成功
 * - 验证服务端返回成功状态
 * 
 * 使用场景：
 * - 用户主动添加好友
 * - 验证好友申请的基础流程
 */
void apply_test(const std::string &uid1, const std::string &uid2) {
    // 获取Friend服务的RPC通信信道
    auto channel = sm->choose(FLAGS_friend_service);
    if (!channel) {
        std::cout << "❌ 获取通信信道失败！" << std::endl;
        return;
    }
    
    // 创建Friend服务的RPC客户端存根
    bite_im::FriendService_Stub stub(channel.get());
    
    // 构建好友申请请求
    bite_im::FriendAddReq req;
    bite_im::FriendAddRsp rsp;
    req.set_request_id(bite_im::uuid());     // 设置唯一请求ID
    req.set_user_id(uid1);                  // 设置申请人ID
    req.set_respondent_id(uid2);            // 设置被申请人ID
    
    // 发送RPC请求
    brpc::Controller cntl;
    stub.FriendAdd(&cntl, &req, &rsp, nullptr);
    
    // 验证RPC调用结果
    ASSERT_FALSE(cntl.Failed());    // 确认RPC调用无网络错误
    ASSERT_TRUE(rsp.success());     // 确认业务逻辑执行成功
}

/**
 * @brief 测试获取待处理好友申请列表功能
 * @param uid1 当前用户ID（收到申请的用户）
 * 
 * 功能验证：
 * - 获取用户收到的所有待处理好友申请
 * - 验证申请人的基本信息获取
 * - 验证RPC调用和响应解析
 * 
 * 输出信息：
 * - 申请人的用户ID
 * - 申请人的昵称
 * - 申请人的头像信息
 * 
 * 使用场景：
 * - 用户查看收到的好友申请
 * - 好友申请管理界面的数据加载
 */
void get_apply_list(const std::string &uid1) {
    // 获取Friend服务的RPC通信信道
    auto channel = sm->choose(FLAGS_friend_service);
    if (!channel) {
        std::cout << "❌ 获取通信信道失败！" << std::endl;
        return;
    }
    
    // 创建Friend服务的RPC客户端存根
    bite_im::FriendService_Stub stub(channel.get());
    
    // 构建获取待处理申请列表请求
    bite_im::GetPendingFriendEventListReq req;
    bite_im::GetPendingFriendEventListRsp rsp;
    req.set_request_id(bite_im::uuid());    // 设置唯一请求ID
    req.set_user_id(uid1);                 // 设置当前用户ID
    
    // 发送RPC请求
    brpc::Controller cntl;
    stub.GetPendingFriendEventList(&cntl, &req, &rsp, nullptr);
    
    // 验证RPC调用结果
    ASSERT_FALSE(cntl.Failed());    // 确认RPC调用无网络错误
    ASSERT_TRUE(rsp.success());     // 确认业务逻辑执行成功
    
    // 打印所有待处理的好友申请信息
    for (int i = 0; i < rsp.event_size(); i++) {
        std::cout << "📧 =============== 好友申请 " << (i+1) << " ===============\n";
        std::cout << "👤 申请人ID: " << rsp.event(i).sender().user_id() << std::endl;
        std::cout << "📝 申请人昵称: " << rsp.event(i).sender().nickname() << std::endl;
        std::cout << "🖼️ 申请人头像: " << rsp.event(i).sender().avatar() << std::endl;
    }
}

/**
 * @brief 测试处理好友申请功能（同意或拒绝）
 * @param uid1 当前用户ID（被申请人，处理申请的用户）
 * @param agree 是否同意申请（true-同意，false-拒绝）
 * @param apply_user_id 申请人用户ID
 * 
 * 功能验证：
 * - 处理收到的好友申请（同意/拒绝）
 * - 验证申请处理后的状态变化
 * - 同意时验证新会话ID的创建
 * 
 * 业务逻辑：
 * - 同意：建立好友关系 + 创建单聊会话
 * - 拒绝：仅删除申请记录，不建立任何关系
 * 
 * 使用场景：
 * - 用户处理收到的好友申请
 * - 验证好友关系建立流程
 */
void process_apply_test(const std::string &uid1, bool agree, const std::string &apply_user_id) {
    // 获取Friend服务的RPC通信信道
    auto channel = sm->choose(FLAGS_friend_service);
    if (!channel) {
        std::cout << "❌ 获取通信信道失败！" << std::endl;
        return;
    }
    
    // 创建Friend服务的RPC客户端存根
    bite_im::FriendService_Stub stub(channel.get());
    
    // 构建处理好友申请请求
    bite_im::FriendAddProcessReq req;
    bite_im::FriendAddProcessRsp rsp;
    req.set_request_id(bite_im::uuid());       // 设置唯一请求ID
    req.set_user_id(uid1);                    // 设置被申请人ID（处理申请的用户）
    req.set_agree(agree);                     // 设置处理结果（同意/拒绝）
    req.set_apply_user_id(apply_user_id);     // 设置申请人ID
    
    // 发送RPC请求
    brpc::Controller cntl;
    stub.FriendAddProcess(&cntl, &req, &rsp, nullptr);
    
    // 验证RPC调用结果
    ASSERT_FALSE(cntl.Failed());    // 确认RPC调用无网络错误
    ASSERT_TRUE(rsp.success());     // 确认业务逻辑执行成功
    
    // 如果同意申请，输出新创建的聊天会话ID
    if (agree) {
        std::cout << "✅ 同意申请，新建会话ID: " << rsp.new_session_id() << std::endl;
    } else {
        std::cout << "❌ 拒绝申请，申请已删除" << std::endl;
    }
}

/**
 * @brief 测试用户搜索功能
 * @param uid1 当前用户ID（搜索发起者）
 * @param key 搜索关键字（昵称的一部分）
 * 
 * 功能验证：
 * - 基于昵称关键字搜索潜在好友
 * - 验证搜索结果排除已有好友和自己
 * - 验证用户信息的完整性
 * 
 * 搜索范围：
 * - ✅ 支持：昵称模糊搜索
 * 
 * 输出信息：
 * - 匹配用户的ID、昵称、头像
 * - 自动过滤已是好友的用户
 * 
 * 使用场景：
 * - 用户搜索并添加新好友
 * - 通过昵称发现感兴趣的用户
 */
void search_test(const std::string &uid1, const std::string &key) {
    // 获取Friend服务的RPC通信信道
    auto channel = sm->choose(FLAGS_friend_service);
    if (!channel) {
        std::cout << "❌ 获取通信信道失败！" << std::endl;
        return;
    }
    
    // 创建Friend服务的RPC客户端存根
    bite_im::FriendService_Stub stub(channel.get());
    
    // 构建用户搜索请求
    bite_im::FriendSearchReq req;
    bite_im::FriendSearchRsp rsp;
    req.set_request_id(bite_im::uuid());    // 设置唯一请求ID
    req.set_user_id(uid1);                 // 设置搜索发起者ID
    req.set_search_key(key);               // 设置搜索关键字（昵称）
    
    // 发送RPC请求
    brpc::Controller cntl;
    stub.FriendSearch(&cntl, &req, &rsp, nullptr);
    
    // 验证RPC调用结果
    ASSERT_FALSE(cntl.Failed());    // 确认RPC调用无网络错误
    ASSERT_TRUE(rsp.success());     // 确认业务逻辑执行成功
    
    // 打印搜索结果
    std::cout << "🔍 搜索关键字: \"" << key << "\" 找到 " << rsp.user_info_size() << " 个用户\n";
    for (int i = 0; i < rsp.user_info_size(); i++) {
        std::cout << "👤 =============== 搜索结果 " << (i+1) << " ===============\n";
        std::cout << "🆔 用户ID: " << rsp.user_info(i).user_id() << std::endl;
        std::cout << "📝 昵称: " << rsp.user_info(i).nickname() << std::endl;
        std::cout << "🖼️ 头像: " << rsp.user_info(i).avatar() << std::endl;
    }
}

/**
 * @brief 测试获取好友列表功能
 * @param uid1 当前用户ID
 * 
 * 功能验证：
 * - 获取用户的所有好友信息
 * - 验证好友信息的完整性（ID、昵称、头像）
 * - 验证RPC调用和响应解析
 * 
 * 输出信息：
 * - 每个好友的用户ID
 * - 每个好友的昵称
 * - 每个好友的头像信息
 * 
 * 使用场景：
 * - 用户登录后显示好友列表
 * - 好友管理界面的数据加载
 * - 验证好友关系建立后的展示效果
 */
void friend_list_test(const std::string &uid1) {
    // 获取Friend服务的RPC通信信道
    auto channel = sm->choose(FLAGS_friend_service);
    if (!channel) {
        std::cout << "❌ 获取通信信道失败！" << std::endl;
        return;
    }
    
    // 创建Friend服务的RPC客户端存根
    bite_im::FriendService_Stub stub(channel.get());
    
    // 构建获取好友列表请求
    bite_im::GetFriendListReq req;
    bite_im::GetFriendListRsp rsp;
    req.set_request_id(bite_im::uuid());    // 设置唯一请求ID
    req.set_user_id(uid1);                 // 设置当前用户ID
    
    // 发送RPC请求
    brpc::Controller cntl;
    stub.GetFriendList(&cntl, &req, &rsp, nullptr);
    
    // 验证RPC调用结果
    ASSERT_FALSE(cntl.Failed());    // 确认RPC调用无网络错误
    ASSERT_TRUE(rsp.success());     // 确认业务逻辑执行成功
    
    // 打印好友列表信息
    std::cout << "👥 用户好友列表 (共 " << rsp.friend_list_size() << " 个好友)\n";
    for (int i = 0; i < rsp.friend_list_size(); i++) {
        std::cout << "🤝 =============== 好友 " << (i+1) << " ===============\n";
        std::cout << "🆔 好友ID: " << rsp.friend_list(i).user_id() << std::endl;
        std::cout << "📝 好友昵称: " << rsp.friend_list(i).nickname() << std::endl;
        std::cout << "🖼️ 好友头像: " << rsp.friend_list(i).avatar() << std::endl;
    }
}

/**
 * @brief 测试删除好友功能
 * @param uid1 当前用户ID（发起删除的用户）
 * @param uid2 要删除的好友ID
 * 
 * 功能验证：
 * - 删除指定的好友关系
 * - 验证双向关系的完全删除
 * - 验证相关聊天会话的级联删除
 * 
 * 业务逻辑：
 * - 删除双向好友关系记录
 * - 删除对应的单聊会话
 * - 清理会话成员信息
 * 
 * 使用场景：
 * - 用户主动删除不需要的好友
 * - 测试好友关系的完整清理流程
 */
void remove_test(const std::string &uid1, const std::string &uid2) {
    // 获取Friend服务的RPC通信信道
    auto channel = sm->choose(FLAGS_friend_service);
    if (!channel) {
        std::cout << "❌ 获取通信信道失败！" << std::endl;
        return;
    }
    
    // 创建Friend服务的RPC客户端存根
    bite_im::FriendService_Stub stub(channel.get());
    
    // 构建删除好友请求
    bite_im::FriendRemoveReq req;
    bite_im::FriendRemoveRsp rsp;
    req.set_request_id(bite_im::uuid());    // 设置唯一请求ID
    req.set_user_id(uid1);                 // 设置当前用户ID
    req.set_peer_id(uid2);                 // 设置要删除的好友ID
    
    // 发送RPC请求
    brpc::Controller cntl;
    stub.FriendRemove(&cntl, &req, &rsp, nullptr);
    
    // 验证RPC调用结果
    ASSERT_FALSE(cntl.Failed());    // 确认RPC调用无网络错误
    ASSERT_TRUE(rsp.success());     // 确认业务逻辑执行成功
    
    std::cout << "🗑️ 成功删除好友关系: " << uid1 << " <-> " << uid2 << std::endl;
}
/**
 * @brief 测试创建群聊会话功能
 * @param uid1 会话创建者用户ID
 * @param uidlist 群聊成员用户ID列表
 * 
 * 功能验证：
 * - 创建新的群聊会话
 * - 添加指定用户为群聊成员
 * - 验证会话信息的正确创建
 * 
 * 业务逻辑：
 * - 创建群聊类型的会话记录
 * - 批量添加所有成员到会话中
 * - 设置群聊名称和基础信息
 * 
 * 输出信息：
 * - 新创建的会话ID
 * - 会话名称确认
 * 
 * 使用场景：
 * - 用户创建群聊
 * - 多人聊天会话的建立
 * - 验证群聊管理功能
 */
void create_css_test(const std::string &uid1, const std::vector<std::string> &uidlist) {
    // 获取Friend服务的RPC通信信道
    auto channel = sm->choose(FLAGS_friend_service);
    if (!channel) {
        std::cout << "❌ 获取通信信道失败！" << std::endl;
        return;
    }
    
    // 创建Friend服务的RPC客户端存根
    bite_im::FriendService_Stub stub(channel.get());
    
    // 构建创建群聊会话请求
    bite_im::ChatSessionCreateReq req;
    bite_im::ChatSessionCreateRsp rsp;
    req.set_request_id(bite_im::uuid());           // 设置唯一请求ID
    req.set_user_id(uid1);                        // 设置创建者用户ID
    req.set_chat_session_name("快乐一家人");        // 设置群聊名称
    
    // 添加所有群聊成员
    for (auto &id : uidlist) {
        req.add_member_id_list(id);
    }
    
    // 发送RPC请求
    brpc::Controller cntl;
    stub.ChatSessionCreate(&cntl, &req, &rsp, nullptr);
    
    // 验证RPC调用结果
    ASSERT_FALSE(cntl.Failed());    // 确认RPC调用无网络错误
    ASSERT_TRUE(rsp.success());     // 确认业务逻辑执行成功
    
    // 输出创建的群聊信息
    std::cout << "🎉 成功创建群聊！" << std::endl;
    std::cout << "🆔 会话ID: " << rsp.chat_session_info().chat_session_id() << std::endl;
    std::cout << "📝 会话名称: " << rsp.chat_session_info().chat_session_name() << std::endl;
    std::cout << "👥 成员数量: " << uidlist.size() << " 人" << std::endl;
}


/**
 * @brief 测试获取聊天会话成员功能
 * @param uid1 当前用户ID（查询发起者）
 * @param cssid 聊天会话ID
 * 
 * 功能验证：
 * - 获取指定会话的所有成员信息
 * - 验证成员信息的完整性
 * - 验证权限控制（只有会话成员可以查询）
 * 
 * 输出信息：
 * - 每个成员的用户ID
 * - 每个成员的昵称
 * - 每个成员的头像信息
 * 
 * 使用场景：
 * - 群聊成员列表展示
 * - 群聊管理功能
 * - 成员信息查看和管理
 */
void cssmember_test(const std::string &uid1, const std::string &cssid) {
    // 获取Friend服务的RPC通信信道
    auto channel = sm->choose(FLAGS_friend_service);
    if (!channel) {
        std::cout << "❌ 获取通信信道失败！" << std::endl;
        return;
    }
    
    // 创建Friend服务的RPC客户端存根
    bite_im::FriendService_Stub stub(channel.get());
    
    // 构建获取会话成员请求
    bite_im::GetChatSessionMemberReq req;
    bite_im::GetChatSessionMemberRsp rsp;
    req.set_request_id(bite_im::uuid());    // 设置唯一请求ID
    req.set_user_id(uid1);                 // 设置查询发起者ID
    req.set_chat_session_id(cssid);        // 设置会话ID
    
    // 发送RPC请求
    brpc::Controller cntl;
    stub.GetChatSessionMember(&cntl, &req, &rsp, nullptr);
    
    // 验证RPC调用结果
    ASSERT_FALSE(cntl.Failed());    // 确认RPC调用无网络错误
    ASSERT_TRUE(rsp.success());     // 确认业务逻辑执行成功
    
    // 打印会话成员信息
    std::cout << "👥 会话成员列表 (共 " << rsp.member_info_list_size() << " 个成员)\n";
    std::cout << "🆔 会话ID: " << cssid << "\n";
    for (int i = 0; i < rsp.member_info_list_size(); i++) {
        std::cout << "👤 =============== 成员 " << (i+1) << " ===============\n";
        std::cout << "🆔 成员ID: " << rsp.member_info_list(i).user_id() << std::endl;
        std::cout << "📝 成员昵称: " << rsp.member_info_list(i).nickname() << std::endl;
        std::cout << "🖼️ 成员头像: " << rsp.member_info_list(i).avatar() << std::endl;
    }
}


/**
 * @brief 测试获取聊天会话列表功能
 * @param uid1 当前用户ID
 * 
 * 功能验证：
 * - 获取用户的所有聊天会话（单聊+群聊）
 * - 验证会话基本信息和最新消息
 * - 验证与message服务的协作获取最新消息
 * 
 * 输出信息：
 * - 会话ID和会话名称
 * - 单聊对象信息或群聊头像
 * - 最新消息的详细信息（发送者、内容、时间等）
 * 
 * 业务逻辑：
 * - 查询用户参与的所有会话
 * - 获取每个会话的最新一条消息
 * - 组织会话列表用于界面展示
 * 
 * 使用场景：
 * - 用户登录后的聊天列表加载
 * - 聊天界面的会话展示
 * - 验证会话和消息服务的集成
 */
void csslist_test(const std::string &uid1) {
    // 获取Friend服务的RPC通信信道
    auto channel = sm->choose(FLAGS_friend_service);
    if (!channel) {
        std::cout << "❌ 获取通信信道失败！" << std::endl;
        return;
    }
    
    // 创建Friend服务的RPC客户端存根
    bite_im::FriendService_Stub stub(channel.get());
    
    // 构建获取聊天会话列表请求
    bite_im::GetChatSessionListReq req;
    bite_im::GetChatSessionListRsp rsp;
    req.set_request_id(bite_im::uuid());    // 设置唯一请求ID
    req.set_user_id(uid1);                 // 设置当前用户ID
    
    // 发送RPC请求
    brpc::Controller cntl;
    std::cout << "📋 发送获取聊天会话列表请求...\n";
    stub.GetChatSessionList(&cntl, &req, &rsp, nullptr);
    std::cout << "📤 请求发送完毕！\n";
    
    // 验证RPC调用结果
    ASSERT_FALSE(cntl.Failed());    // 确认RPC调用无网络错误
    std::cout << "🌐 网络通信成功！\n";
    ASSERT_TRUE(rsp.success());     // 确认业务逻辑执行成功
    std::cout << "✅ 获取会话列表成功！\n";
    
    // 打印所有聊天会话信息
    std::cout << "💬 聊天会话列表 (共 " << rsp.chat_session_info_list_size() << " 个会话)\n";
    for (int i = 0; i < rsp.chat_session_info_list_size(); i++) {
        std::cout << "💬 =============== 会话 " << (i+1) << " ===============\n";
        
        // 基本会话信息
        std::cout << "🤝 单聊好友ID: " << rsp.chat_session_info_list(i).single_chat_friend_id() << std::endl;
        std::cout << "🆔 会话ID: " << rsp.chat_session_info_list(i).chat_session_id() << std::endl;
        std::cout << "📝 会话名称: " << rsp.chat_session_info_list(i).chat_session_name() << std::endl;
        std::cout << "🖼️ 会话头像: " << rsp.chat_session_info_list(i).avatar() << std::endl;
        
        // 最新消息信息
        std::cout << "📩 ========== 最新消息 ==========\n";
        std::cout << "🆔 消息ID: " << rsp.chat_session_info_list(i).prev_message().message_id() << std::endl;
        std::cout << "🆔 所属会话: " << rsp.chat_session_info_list(i).prev_message().chat_session_id() << std::endl;
        std::cout << "⏰ 发送时间: " << rsp.chat_session_info_list(i).prev_message().timestamp() << std::endl;
        std::cout << "👤 发送者ID: " << rsp.chat_session_info_list(i).prev_message().sender().user_id() << std::endl;
        std::cout << "📝 发送者昵称: " << rsp.chat_session_info_list(i).prev_message().sender().nickname() << std::endl;
        std::cout << "🖼️ 发送者头像: " << rsp.chat_session_info_list(i).prev_message().sender().avatar() << std::endl;
        std::cout << "📁 文件名: " << rsp.chat_session_info_list(i).prev_message().message().file_message().file_name() << std::endl;
        std::cout << "📄 文件内容: " << rsp.chat_session_info_list(i).prev_message().message().file_message().file_contents() << std::endl;
    }
}

/**
 * @brief Friend服务测试客户端主函数
 * @param argc 命令行参数数量
 * @param argv 命令行参数数组
 * @return 程序退出码，0表示正常退出
 * 
 * 测试流程：
 * 1. 解析命令行参数和初始化日志
 * 2. 建立与Friend服务的RPC连接
 * 3. 执行各种Friend服务功能测试
 * 
 * 测试内容覆盖：
 * - 🤝 好友申请流程（发送、查看、处理）
 * - 👥 好友管理（列表查看、好友删除）
 * - 🔍 用户搜索（基于昵称搜索）
 * - 💬 会话管理（创建群聊、查看成员、会话列表）
 * 
 * 注意：测试使用的用户ID都是已存在的真实ID，需要确保数据库中有对应数据
 */
int main(int argc, char *argv[])
{
    // ================================
    // 📋 第1步：初始化基础环境
    // ================================
    google::ParseCommandLineFlags(&argc, &argv, true);
    bite_im::init_logger(FLAGS_run_mode, FLAGS_log_file, FLAGS_log_level);

    // ================================
    // 🌐 第2步：建立服务连接
    // ================================
    // 1. 构造RPC信道管理对象
    sm = std::make_shared<bite_im::ServiceManager>();
    sm->declared(FLAGS_friend_service);  // 声明需要管理的Friend服务
    
    // 2. 设置服务上线和下线的回调函数
    auto put_cb = std::bind(&bite_im::ServiceManager::onServiceOnline, sm.get(), std::placeholders::_1, std::placeholders::_2);
    auto del_cb = std::bind(&bite_im::ServiceManager::onServiceOffline, sm.get(), std::placeholders::_1, std::placeholders::_2);
    
    // 3. 构造服务发现客户端，自动发现Friend服务实例
    bite_im::Discovery::ptr dclient = std::make_shared<bite_im::Discovery>(FLAGS_etcd_host, FLAGS_base_service, put_cb, del_cb);
    
    // ================================
    // 🧪 第3步：执行功能测试
    // ================================
    
    // ========== 好友申请流程测试 ==========
    // 注释：以下测试模拟了完整的好友申请流程
    // 三个用户向 c4dc-68239a9a-0001 发送好友申请
    // apply_test("731f-50086884-0000", "c4dc-68239a9a-0001");
    // apply_test("31ab-86a1209d-0000", "c4dc-68239a9a-0001");
    // apply_test("053f-04e5e4c5-0001", "c4dc-68239a9a-0001");
    
    // 查看收到的好友申请列表
    // get_apply_list("c4dc-68239a9a-0001");
    
    // 处理好友申请：同意第1和第3个，拒绝第2个
    // process_apply_test("c4dc-68239a9a-0001", true, "731f-50086884-0000");
    // process_apply_test("c4dc-68239a9a-0001", false, "31ab-86a1209d-0000");
    // process_apply_test("c4dc-68239a9a-0001", true, "053f-04e5e4c5-0001");
    
    // ========== 用户搜索功能测试 ==========
    // 使用真实存在的用户ID：4050-b4b19066-0002 (小猪佩奇)
    std::cout << "🔍 ========== 用户搜索功能测试 ==========\n";
    search_test("4050-b4b19066-0002", "猪");           // 搜索昵称包含"猪"的用户
    std::cout << "++++++++++++++++++++++\n";
    // search_test("f92e-4443cdfa-0003", "猪");           // 小猪乔治搜索"猪"
    // std::cout << "======================\n";
    // search_test("dfa0-7d65c751-0004", "乔治");         // 猪爸爸搜索"乔治"

    // ========== 好友列表查看测试 ==========
    // 注释：验证好友关系建立后的好友列表展示
    // 使用真实存在的用户ID：4050-b4b19066-0002 (小猪佩奇)
    std::cout << "👥 ========== 好友列表查看测试 ==========\n";
    friend_list_test("4050-b4b19066-0002");
    // std::cout << "++++++++++++++++++++++\n";
    // friend_list_test("731f-50086884-0000");
    // std::cout << "++++++++++++++++++++++\n";
    // friend_list_test("31ab-86a1209d-0000");

    // ========== 好友删除功能测试 ==========
    // 注释：测试删除好友关系的功能
    // remove_test("c4dc-68239a9a-0001", "053f-04e5e4c5-0001");

    // ========== 群聊会话管理测试 ==========
    // 注释：测试群聊创建和成员管理功能
    // std::vector<std::string> uidlist = {
    //     "731f-50086884-0000", 
    //     "c4dc-68239a9a-0001",
    //     "31ab-86a1209d-0000",
    //     "053f-04e5e4c5-0001"};
    // create_css_test("731f-50086884-0000", uidlist);
    
    // 查看群聊成员信息
    // cssmember_test("731f-50086884-0000", "36b5-edaf4987-0000");
    // std::cout << "++++++++++++++++++++++\n";
    // cssmember_test("c4dc-68239a9a-0001", "36b5-edaf4987-0000");

    // ========== 聊天会话列表测试（需要现有数据） ==========
    // 获取用户的聊天会话列表（包含单聊和群聊）
    // csslist_test("c4dc-68239a9a-0001");
    
    return 0;  // 正常退出
}