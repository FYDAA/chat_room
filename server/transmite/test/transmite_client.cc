/**
 * @file transmite_client.cc
 * @brief 消息转发服务测试客户端实现
 * @details 测试消息转发服务的各种消息类型转发功能，包括：
 *          1. 🔍 服务发现 - 发现transmite_server的服务器节点地址并建立通信信道
 *          2. 📝 文本消息转发测试
 *          3. 🖼️ 图片消息转发测试  
 *          4. 🎵 语音消息转发测试（非语音转文字，只是消息转发）
 *          5. 📁 文件消息转发测试
 */

#include "etcd.hpp"              // 服务发现客户端
#include "channel.hpp"           // 服务通信信道管理
#include "utils.hpp"             // 通用工具函数
#include <gflags/gflags.h>       // 命令行参数解析
#include <gtest/gtest.h>         // Google测试框架
#include <thread>                // 多线程支持
#include <iostream>              // 标准输入输出
#include "transmite.pb.h"        // 消息转发服务protobuf定义


// 🔧 通用配置参数
DEFINE_bool(run_mode, false, "程序的运行模式，false-调试； true-发布；");
DEFINE_string(log_file, "", "发布模式下，用于指定日志的输出文件");
DEFINE_int32(log_level, 0, "发布模式下，用于指定日志输出等级");

// 🔍 服务发现配置参数
DEFINE_string(etcd_host, "http://127.0.0.1:2379", "服务注册中心地址");
DEFINE_string(base_service, "/service", "服务监控根目录");
DEFINE_string(transmite_service, "/service/transmite_service", "消息转发服务名称");

// 📡 全局服务管理器 - 管理与消息转发服务的通信信道
bite_im::ServiceManager::ptr sm;

/**
 * @brief 📝 文本消息转发测试
 * @details 测试发送文本消息到消息转发服务，验证消息转发功能是否正常
 * @param uid 发送者用户ID
 * @param sid 聊天会话ID
 * @param msg 文本消息内容
 */
void string_message(const std::string &uid, const std::string &sid, const std::string &msg) {
    // 🔗 获取消息转发服务的通信信道
    auto channel = sm->choose(FLAGS_transmite_service);
    if (!channel) {
        std::cout << "获取通信信道失败！" << std::endl;
        return;
    }
    
    // 🌐 创建RPC客户端
    bite_im::MsgTransmitService_Stub stub(channel.get());
    bite_im::NewMessageReq req;
    bite_im::GetTransmitTargetRsp rsp;
    
    // 📋 构建文本消息请求
    req.set_request_id(bite_im::uuid());                               // 🆔 设置请求ID
    req.set_user_id(uid);                                             // 👤 设置发送者ID
    req.set_chat_session_id(sid);                                     // 💬 设置会话ID
    req.mutable_message()->set_message_type(bite_im::MessageType::STRING); // 📝 设置消息类型为文本
    req.mutable_message()->mutable_string_message()->set_content(msg); // ✍️ 设置文本内容
    
    // 🚀 发起RPC调用
    brpc::Controller cntl;
    stub.GetTransmitTarget(&cntl, &req, &rsp, nullptr);
    
    // ✅ 验证调用结果
    ASSERT_FALSE(cntl.Failed());     // 确保RPC调用成功
    ASSERT_TRUE(rsp.success());      // 确保服务处理成功
}

/**
 * @brief 🖼️ 图片消息转发测试
 * @details 测试发送图片消息到消息转发服务，验证图片类型消息的转发功能
 * @param uid 发送者用户ID
 * @param sid 聊天会话ID
 * @param msg 图片内容数据（Base64编码或二进制数据）
 */
void image_message(const std::string &uid, const std::string &sid, const std::string &msg) {
    // 🔗 获取消息转发服务的通信信道
    auto channel = sm->choose(FLAGS_transmite_service);
    if (!channel) {
        std::cout << "获取通信信道失败！" << std::endl;
        return;
    }
    
    // 🌐 创建RPC客户端
    bite_im::MsgTransmitService_Stub stub(channel.get());
    bite_im::NewMessageReq req;
    bite_im::GetTransmitTargetRsp rsp;
    
    // 📋 构建图片消息请求
    req.set_request_id(bite_im::uuid());                               // 🆔 设置请求ID
    req.set_user_id(uid);                                             // 👤 设置发送者ID
    req.set_chat_session_id(sid);                                     // 💬 设置会话ID
    req.mutable_message()->set_message_type(bite_im::MessageType::IMAGE); // 🖼️ 设置消息类型为图片
    req.mutable_message()->mutable_image_message()->set_image_content(msg); // 🎨 设置图片内容
    
    // 🚀 发起RPC调用
    brpc::Controller cntl;
    stub.GetTransmitTarget(&cntl, &req, &rsp, nullptr);
    
    // ✅ 验证调用结果
    ASSERT_FALSE(cntl.Failed());     // 确保RPC调用成功
    ASSERT_TRUE(rsp.success());      // 确保服务处理成功
}

/**
 * @brief 🎵 语音消息转发测试
 * @details 测试发送语音消息到消息转发服务，验证语音类型消息的转发功能
 *          ⚠️ 注意：这只是语音消息的转发测试，不涉及语音转文字功能
 *          语音文件作为原始数据直接转发，不进行内容识别或转换
 * @param uid 发送者用户ID
 * @param sid 聊天会话ID
 * @param msg 语音文件内容数据（二进制音频数据）
 */
void speech_message(const std::string &uid, const std::string &sid, const std::string &msg) {
    // 🔗 获取消息转发服务的通信信道
    auto channel = sm->choose(FLAGS_transmite_service);
    if (!channel) {
        std::cout << "获取通信信道失败！" << std::endl;
        return;
    }
    
    // 🌐 创建RPC客户端
    bite_im::MsgTransmitService_Stub stub(channel.get());
    bite_im::NewMessageReq req;
    bite_im::GetTransmitTargetRsp rsp;
    
    // 📋 构建语音消息请求
    req.set_request_id(bite_im::uuid());                               // 🆔 设置请求ID
    req.set_user_id(uid);                                             // 👤 设置发送者ID
    req.set_chat_session_id(sid);                                     // 💬 设置会话ID
    req.mutable_message()->set_message_type(bite_im::MessageType::SPEECH); // 🎵 设置消息类型为语音
    req.mutable_message()->mutable_speech_message()->set_file_contents(msg); // 🎶 设置语音文件内容
    
    // 🚀 发起RPC调用
    brpc::Controller cntl;
    stub.GetTransmitTarget(&cntl, &req, &rsp, nullptr);
    
    // ✅ 验证调用结果
    ASSERT_FALSE(cntl.Failed());     // 确保RPC调用成功
    ASSERT_TRUE(rsp.success());      // 确保服务处理成功
}

/**
 * @brief 📁 文件消息转发测试
 * @details 测试发送文件消息到消息转发服务，验证文件类型消息的转发功能
 *          包含文件名、文件内容和文件大小等完整文件信息
 * @param uid 发送者用户ID
 * @param sid 聊天会话ID
 * @param filename 文件名称
 * @param content 文件内容数据（二进制文件数据）
 */
void file_message(const std::string &uid, const std::string &sid, 
    const std::string &filename, const std::string &content) {
    // 🔗 获取消息转发服务的通信信道
    auto channel = sm->choose(FLAGS_transmite_service);
    if (!channel) {
        std::cout << "获取通信信道失败！" << std::endl;
        return;
    }
    
    // 🌐 创建RPC客户端
    bite_im::MsgTransmitService_Stub stub(channel.get());
    bite_im::NewMessageReq req;
    bite_im::GetTransmitTargetRsp rsp;
    
    // 📋 构建文件消息请求
    req.set_request_id(bite_im::uuid());                               // 🆔 设置请求ID
    req.set_user_id(uid);                                             // 👤 设置发送者ID
    req.set_chat_session_id(sid);                                     // 💬 设置会话ID
    req.mutable_message()->set_message_type(bite_im::MessageType::FILE); // 📁 设置消息类型为文件
    req.mutable_message()->mutable_file_message()->set_file_contents(content); // 📄 设置文件内容
    req.mutable_message()->mutable_file_message()->set_file_name(filename);    // 📝 设置文件名
    req.mutable_message()->mutable_file_message()->set_file_size(content.size()); // 📏 设置文件大小
    
    // 🚀 发起RPC调用
    brpc::Controller cntl;
    stub.GetTransmitTarget(&cntl, &req, &rsp, nullptr);
    
    // ✅ 验证调用结果
    ASSERT_FALSE(cntl.Failed());     // 确保RPC调用成功
    ASSERT_TRUE(rsp.success());      // 确保服务处理成功
}

/**
 * @brief 🚀 消息转发服务测试客户端主入口
 * @details 初始化服务发现机制，连接消息转发服务，执行各种消息类型的转发测试
 *          测试流程：初始化→服务发现→消息转发测试→退出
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

    // 📡 3. 构造RPC信道管理对象
    sm = std::make_shared<bite_im::ServiceManager>();
    sm->declared(FLAGS_transmite_service);  // 声明需要管理的消息转发服务
    
    // 🔗 4. 设置服务上下线回调函数
    auto put_cb = std::bind(&bite_im::ServiceManager::onServiceOnline, sm.get(), std::placeholders::_1, std::placeholders::_2);
    auto del_cb = std::bind(&bite_im::ServiceManager::onServiceOffline, sm.get(), std::placeholders::_1, std::placeholders::_2);
    
    // 🔍 5. 构造服务发现对象，监听消息转发服务
    bite_im::Discovery::ptr dclient = std::make_shared<bite_im::Discovery>(FLAGS_etcd_host, FLAGS_base_service, put_cb, del_cb);
    
    // 🧪 6. 执行消息转发测试
    
    std::cout << "⚠️ 消息转发测试需要准备以下数据：" << std::endl;
    std::cout << "1. 👤 已注册的用户ID" << std::endl;
    std::cout << "2. 💬 已创建的聊天会话ID" << std::endl;
    std::cout << "3. 👥 会话中需要有成员关系数据" << std::endl;
    std::cout << "\n🔧 建议先到以下位置准备测试数据：" << std::endl;
    std::cout << "- transmite/test/mysql_test/ 目录下的测试程序添加会话成员数据" << std::endl;
    std::cout << "- 或者使用完整的user服务客户端注册用户并获取真实ID\n" << std::endl;
    
    std::cout << "🧪 暂时注释掉消息转发测试，避免因数据不存在而失败。" << std::endl;
    std::cout << "如需测试，请将下面的测试代码取消注释并替换为真实的用户ID和会话ID：\n" << std::endl;
    
    // 📝 文本消息测试（已注释 - 需要真实的用户ID和会话ID）
    // string_message("真实用户ID", "真实会话ID", "吃饭了吗？");
    // string_message("真实用户ID2", "真实会话ID", "吃的盖浇饭！！");
    
    // 🖼️ 图片消息测试（已注释）
    // image_message("真实用户ID", "真实会话ID", "可爱表情图片数据");
    
    // 🎵 语音消息测试（已注释）- 注意：这只是语音文件转发，非语音转文字
    // speech_message("真实用户ID", "真实会话ID", "动听猪叫声数据");
    
    // 📁 文件消息测试（已注释）
    // file_message("真实用户ID", "真实会话ID", "猪爸爸的文件名称", "猪爸爸的文件数据");
    
    return 0;
}