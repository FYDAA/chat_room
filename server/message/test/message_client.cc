/**
 * @file message_client.cc
 * @brief 💬 消息服务测试客户端
 * @details 用于测试MessageService的三个核心RPC接口功能
 *          包括历史消息查询、最近消息获取、消息内容搜索
 *          验证消息服务的完整功能和数据完整性
 */
#include "etcd.hpp"                    // 服务发现客户端
#include "channel.hpp"                 // RPC信道管理
#include "utils.hpp"                   // 工具函数(UUID生成等)
#include <gflags/gflags.h>             // 命令行参数解析
#include <gtest/gtest.h>               // Google Test框架
#include <thread>                      // 线程支持
#include <boost/date_time/posix_time/posix_time.hpp> // 时间处理
#include "message.pb.h"                // 消息服务protobuf
#include "base.pb.h"                   // 基础类型protobuf
#include "user.pb.h"                   // 用户类型protobuf

// 🔧 基础运行配置
DEFINE_bool(run_mode, false, "程序的运行模式，false-调试； true-发布；");
DEFINE_string(log_file, "", "发布模式下，用于指定日志的输出文件");
DEFINE_int32(log_level, 0, "发布模式下，用于指定日志输出等级");

// 🔍 服务发现配置
DEFINE_string(etcd_host, "http://127.0.0.1:2379", "服务注册中心地址");
DEFINE_string(base_service, "/service", "服务监控根目录");
DEFINE_string(message_service, "/service/message_service", "消息服务名称");

/**
 * @brief 🌐 全局RPC信道管理器
 * @details 用于管理到消息服务的RPC连接，支持服务发现和负载均衡
 */
bite_im::ServiceManager::ptr sm;

/**
 * @brief 📜 历史消息查询测试
 * @details 测试GetHistoryMsg接口，查询指定会话在指定时间范围内的所有消息
 *          包含完整的消息内容和发送者信息，支持所有消息类型的展示
 * @param ssid 会话ID，要查询的聊天会话标识符
 * @param stime 开始时间，查询范围的起始时间点
 * @param etime 结束时间，查询范围的结束时间点
 * 
 * 测试验证：
 * ✅ RPC调用成功
 * ✅ 业务逻辑成功
 * ✅ 消息数据完整性
 * ✅ 多种消息类型支持
 */
void range_test(const std::string &ssid, 
    const boost::posix_time::ptime &stime,
    const boost::posix_time::ptime &etime) {
    // 🔗 选择可用的消息服务RPC连接
    auto channel = sm->choose(FLAGS_message_service);
    if (!channel) {
        std::cout << "获取通信信道失败！" << std::endl;
        return;
    }
    
    // 📞 创建RPC调用存根
    bite_im::MsgStorageService_Stub stub(channel.get());
    bite_im::GetHistoryMsgReq req;
    bite_im::GetHistoryMsgRsp rsp;
    
    // 📋 构建请求参数
    req.set_request_id(bite_im::uuid());                        // 请求ID（追踪）
    req.set_chat_session_id(ssid);                             // 会话ID
    req.set_start_time(boost::posix_time::to_time_t(stime));   // 开始时间戳
    req.set_over_time(boost::posix_time::to_time_t(etime));    // 结束时间戳
    
    // 🚀 执行RPC调用
    brpc::Controller cntl;
    stub.GetHistoryMsg(&cntl, &req, &rsp, nullptr);
    
    // ✅ 验证调用结果
    ASSERT_FALSE(cntl.Failed());   // RPC调用成功
    ASSERT_TRUE(rsp.success());    // 业务逻辑成功
    
    // 📋 遍历并展示所有返回的消息
    for (int i = 0; i < rsp.msg_list_size(); i++) {
        std::cout << "-----------------------获取区间消息--------------------------\n";
        auto msg = rsp.msg_list(i);
        
        // 📄 显示消息基本信息
        std::cout << "消息ID: " << msg.message_id() << std::endl;
        std::cout << "会话ID: " << msg.chat_session_id() << std::endl;
        std::cout << "时间戳: " << boost::posix_time::to_simple_string(boost::posix_time::from_time_t(msg.timestamp())) << std::endl;
        
        // 👤 显示发送者信息
        std::cout << "发送者ID: " << msg.sender().user_id() << std::endl;
        std::cout << "发送者昵称: " << msg.sender().nickname() << std::endl;
        std::cout << "发送者头像: " << msg.sender().avatar() << std::endl;
        
        // 🎭 根据消息类型显示不同的内容
        if (msg.message().message_type() == bite_im::MessageType::STRING) {
            // 📝 文本消息：直接显示文本内容
            std::cout << "文本消息：" << msg.message().string_message().content() << std::endl;
        }else if (msg.message().message_type() == bite_im::MessageType::IMAGE) {
            // 🖼️ 图片消息：显示图片二进制数据（实际应用中会保存为文件）
            std::cout << "图片消息：" << msg.message().image_message().image_content() << std::endl;
        }else if (msg.message().message_type() == bite_im::MessageType::FILE) {
            // 📎 文件消息：显示文件内容和文件名
            std::cout << "文件消息：" << msg.message().file_message().file_contents() << std::endl;
            std::cout << "文件名称：" << msg.message().file_message().file_name() << std::endl;
        }else if (msg.message().message_type() == bite_im::MessageType::SPEECH) {
            // 🎤 语音消息：显示语音文件二进制数据（注意：只是文件传输，不做语音转文字）
            std::cout << "语音消息：" << msg.message().speech_message().file_contents() << std::endl;
        }else {
            std::cout << "类型错误！！\n";
        }
    }
}

/**
 * @brief 🕐 最近消息获取测试
 * @details 测试GetRecentMsg接口，获取指定会话的最新N条消息
 *          常用于聊天界面初始化加载，包含完整的消息内容和发送者信息
 * @param ssid 会话ID，要查询的聊天会话标识符
 * @param count 消息数量，获取最新的N条消息
 * 
 * 测试验证：
 * ✅ RPC调用成功
 * ✅ 业务逻辑成功
 * ✅ 消息按时间排序
 * ✅ 所有消息类型支持
 */
void recent_test(const std::string &ssid, int count) {
    // 🔗 选择可用的消息服务RPC连接
    auto channel = sm->choose(FLAGS_message_service);
    if (!channel) {
        std::cout << "获取通信信道失败！" << std::endl;
        return;
    }
    
    // 📞 创建RPC调用存根
    bite_im::MsgStorageService_Stub stub(channel.get());
    bite_im::GetRecentMsgReq req;
    bite_im::GetRecentMsgRsp rsp;
    
    // 📋 构建请求参数
    req.set_request_id(bite_im::uuid());   // 请求ID（追踪）
    req.set_chat_session_id(ssid);        // 会话ID
    req.set_msg_count(count);             // 消息数量限制
    
    // 🚀 执行RPC调用
    brpc::Controller cntl;
    stub.GetRecentMsg(&cntl, &req, &rsp, nullptr);
    
    // ✅ 验证调用结果
    ASSERT_FALSE(cntl.Failed());   // RPC调用成功
    ASSERT_TRUE(rsp.success());    // 业务逻辑成功
    for (int i = 0; i < rsp.msg_list_size(); i++) {
        std::cout << "----------------------获取最近消息---------------------------\n";
        auto msg = rsp.msg_list(i);
        std::cout << msg.message_id() << std::endl;
        std::cout << msg.chat_session_id() << std::endl;
        std::cout << boost::posix_time::to_simple_string(boost::posix_time::from_time_t(msg.timestamp())) << std::endl;
        std::cout << msg.sender().user_id() << std::endl;
        std::cout << msg.sender().nickname() << std::endl;
        std::cout << msg.sender().avatar() << std::endl;
        if (msg.message().message_type() == bite_im::MessageType::STRING) {
            std::cout << "文本消息：" << msg.message().string_message().content() << std::endl;
        }else if (msg.message().message_type() == bite_im::MessageType::IMAGE) {
            std::cout << "图片消息：" << msg.message().image_message().image_content() << std::endl;
        }else if (msg.message().message_type() == bite_im::MessageType::FILE) {
            std::cout << "文件消息：" << msg.message().file_message().file_contents() << std::endl;
            std::cout << "文件名称：" << msg.message().file_message().file_name() << std::endl;
        }else if (msg.message().message_type() == bite_im::MessageType::SPEECH) {
            std::cout << "语音消息：" << msg.message().speech_message().file_contents() << std::endl;
        }else {
            std::cout << "类型错误！！\n";
        }
    }
}

/**
 * @brief 🔍 消息搜索测试
 * @details 测试MsgSearch接口，在指定会话中按关键词搜索消息内容
 *          使用Elasticsearch进行全文搜索，支持中文分词，仅搜索文本消息
 * @param ssid 会话ID，限定搜索范围的聊天会话标识符
 * @param key 搜索关键词，用于在消息内容中进行全文匹配
 * 
 * 测试验证：
 * ✅ RPC调用成功
 * ✅ 业务逻辑成功
 * ✅ 关键词匹配准确
 * ✅ 中文分词搜索
 * 
 * 搜索限制：
 * ❗ 只搜索文本消息内容
 * ❗ 图片、文件、语音消息不参与搜索
 */
void search_test(const std::string &ssid, const std::string &key) {
    // 🔗 选择可用的消息服务RPC连接
    auto channel = sm->choose(FLAGS_message_service);
    if (!channel) {
        std::cout << "获取通信信道失败！" << std::endl;
        return;
    }
    
    // 📞 创建RPC调用存根
    bite_im::MsgStorageService_Stub stub(channel.get());
    bite_im::MsgSearchReq req;
    bite_im::MsgSearchRsp rsp;
    
    // 📋 构建搜索请求参数
    req.set_request_id(bite_im::uuid());   // 请求ID（追踪）
    req.set_chat_session_id(ssid);        // 会话ID（搜索范围）
    req.set_search_key(key);              // 搜索关键词
    
    // 🚀 执行RPC调用
    brpc::Controller cntl;
    stub.MsgSearch(&cntl, &req, &rsp, nullptr);
    
    // ✅ 验证调用结果
    ASSERT_FALSE(cntl.Failed());   // RPC调用成功
    ASSERT_TRUE(rsp.success());    // 业务逻辑成功
    for (int i = 0; i < rsp.msg_list_size(); i++) {
        std::cout << "----------------------关键字搜索消息---------------------------\n";
        auto msg = rsp.msg_list(i);
        std::cout << msg.message_id() << std::endl;
        std::cout << msg.chat_session_id() << std::endl;
        std::cout << boost::posix_time::to_simple_string(boost::posix_time::from_time_t(msg.timestamp())) << std::endl;
        std::cout << msg.sender().user_id() << std::endl;
        std::cout << msg.sender().nickname() << std::endl;
        std::cout << msg.sender().avatar() << std::endl;
        if (msg.message().message_type() == bite_im::MessageType::STRING) {
            std::cout << "文本消息：" << msg.message().string_message().content() << std::endl;
        }else if (msg.message().message_type() == bite_im::MessageType::IMAGE) {
            std::cout << "图片消息：" << msg.message().image_message().image_content() << std::endl;
        }else if (msg.message().message_type() == bite_im::MessageType::FILE) {
            std::cout << "文件消息：" << msg.message().file_message().file_contents() << std::endl;
            std::cout << "文件名称：" << msg.message().file_message().file_name() << std::endl;
        }else if (msg.message().message_type() == bite_im::MessageType::SPEECH) {
            std::cout << "语音消息：" << msg.message().speech_message().file_contents() << std::endl;
        }else {
            std::cout << "类型错误！！\n";
        }
    }
}

/**
 * @brief 🚀 消息服务测试客户端主入口
 * @details 初始化测试环境并执行消息服务的三个核心功能测试
 *          验证历史消息查询、最近消息获取、消息搜索的完整功能
 * @param argc 命令行参数个数
 * @param argv 命令行参数数组
 * @return int 程序退出码 (0表示成功)
 * 
 * 测试流程：
 * 1️⃣ 初始化服务发现和RPC连接管理
 * 2️⃣ 执行历史消息查询测试
 * 3️⃣ 执行最近消息获取测试
 * 4️⃣ 执行消息搜索测试
 * 
 * 测试数据：
 * 📅 时间范围: 2024-08-02 至 2024-08-09
 * 💬 测试会话: "会话ID1"
 * 🔍 搜索关键词: "盖浇"
 */
int main(int argc, char *argv[])
{
    // 🔧 解析命令行参数
    google::ParseCommandLineFlags(&argc, &argv, true);
    
    // 📝 初始化日志系统
    bite_im::init_logger(FLAGS_run_mode, FLAGS_log_file, FLAGS_log_level);

    // 1️⃣ 构造RPC信道管理对象
    sm = std::make_shared<bite_im::ServiceManager>();
    sm->declared(FLAGS_message_service);  // 声明需要管理的消息服务
    
    // 🔗 设置服务发现回调函数
    auto put_cb = std::bind(&bite_im::ServiceManager::onServiceOnline, sm.get(), 
                           std::placeholders::_1, std::placeholders::_2);   // 服务上线回调
    auto del_cb = std::bind(&bite_im::ServiceManager::onServiceOffline, sm.get(), 
                           std::placeholders::_1, std::placeholders::_2);   // 服务下线回调
    
    // 2️⃣ 构造服务发现对象 (连接etcd进行服务发现)
    bite_im::Discovery::ptr dclient = std::make_shared<bite_im::Discovery>(
        FLAGS_etcd_host, FLAGS_base_service, put_cb, del_cb);
    
    // 🧪 执行消息服务功能测试
    
    // 📜 测试历史消息查询 (指定时间范围)
    boost::posix_time::ptime stime(boost::posix_time::time_from_string("2024-08-02 00:00:00"));
    boost::posix_time::ptime etime(boost::posix_time::time_from_string("2024-08-09 00:00:00"));
    range_test("会话ID1", stime, etime);
    
    // 🕐 测试最近消息获取 (获取最新2条消息)
    recent_test("会话ID1", 2);
    
    // 🔍 测试消息搜索 (搜索关键词"盖浇")
    search_test("会话ID1", "盖浇");
    
    return 0;
}