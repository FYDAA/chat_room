/**
 * @file user_client.cc
 * @brief 用户服务测试客户端（在transmite目录下）
 * @details 这是一个用于测试用户服务功能的独立客户端程序
 *          主要测试用户注册和用户头像设置等基础功能
 *          通过服务发现机制连接到用户服务进行测试
 */

#include "etcd.hpp"              // 服务发现客户端
#include "channel.hpp"           // 服务通信信道管理
#include "utils.hpp"             // 通用工具函数
#include <gflags/gflags.h>       // 命令行参数解析
#include <gtest/gtest.h>         // Google测试框架
#include <thread>                // 多线程支持
#include <iostream>              // 标准输入输出
#include "user.pb.h"             // 用户服务protobuf定义
#include "base.pb.h"             // 基础protobuf定义

// 🔧 通用配置参数
DEFINE_bool(run_mode, false, "程序的运行模式，false-调试； true-发布；");
DEFINE_string(log_file, "", "发布模式下，用于指定日志的输出文件");
DEFINE_int32(log_level, 0, "发布模式下，用于指定日志输出等级");

// 🔍 服务发现配置参数
DEFINE_string(etcd_host, "http://127.0.0.1:2379", "服务注册中心地址");
DEFINE_string(base_service, "/service", "服务监控根目录");
DEFINE_string(user_service, "/service/user_service", "用户服务名称");

// 📡 全局用户服务信道管理器 - 管理与用户服务的通信信道
bite_im::ServiceManager::ptr user_channels;

/**
 * @brief 👤 用户注册测试
 * @details 测试用户服务的用户注册功能，验证用户注册流程是否正常
 *          使用昵称和密码进行注册，不涉及手机号验证
 * @param nickname 用户昵称
 * @param pswd 用户密码
 */
void reg_user(const std::string &nickname, const std::string &pswd) {
    // 🔗 获取用户服务的通信信道
    auto channel = user_channels->choose(FLAGS_user_service);
    ASSERT_TRUE(channel);

    // 📋 构建用户注册请求
    bite_im::UserRegisterReq req;
    req.set_request_id(bite_im::uuid());    // 🆔 设置请求ID
    req.set_nickname(nickname);             // 👤 设置用户昵称
    req.set_password(pswd);                 // 🔐 设置用户密码

    // 🌐 发起用户注册RPC调用
    bite_im::UserRegisterRsp rsp;
    brpc::Controller cntl;
    bite_im::UserService_Stub stub(channel.get());
    stub.UserRegister(&cntl, &req, &rsp, nullptr);
    
    // ✅ 验证注册结果
    ASSERT_FALSE(cntl.Failed());     // 确保RPC调用成功
    ASSERT_TRUE(rsp.success());      // 确保注册成功
}

/**
 * @brief 🖼️ 用户头像设置测试
 * @details 测试用户服务的头像设置功能，验证用户头像更新流程是否正常
 *          需要提供用户ID和头像数据进行更新
 * @param uid 用户ID
 * @param avatar 头像数据（Base64编码或二进制数据）
 */
void set_user_avatar(const std::string &uid, const std::string &avatar) {
    // 🔗 获取用户服务的通信信道
    auto channel = user_channels->choose(FLAGS_user_service);
    ASSERT_TRUE(channel);
    
    // 📋 构建头像设置请求
    bite_im::SetUserAvatarReq req;
    req.set_request_id(bite_im::uuid());         // 🆔 设置请求ID
    req.set_user_id(uid);                        // 👤 设置用户ID
    req.set_session_id("测试登录会话ID");          // 🔑 设置会话ID（测试用）
    req.set_avatar(avatar);                      // 🖼️ 设置头像数据
    
    // 🌐 发起头像设置RPC调用
    bite_im::SetUserAvatarRsp rsp;
    brpc::Controller cntl;
    bite_im::UserService_Stub stub(channel.get());
    stub.SetUserAvatar(&cntl, &req, &rsp, nullptr);
    
    // ✅ 验证设置结果
    ASSERT_FALSE(cntl.Failed());     // 确保RPC调用成功
    ASSERT_TRUE(rsp.success());      // 确保头像设置成功
}

/**
 * @brief 🚀 用户服务测试客户端主入口
 * @details 初始化服务发现机制，连接用户服务，执行用户注册和头像设置测试
 *          测试流程：初始化→服务发现→用户功能测试→退出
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

    // 📡 3. 构造用户服务信道管理对象
    user_channels = std::make_shared<bite_im::ServiceManager>();

    // 🔗 4. 声明需要管理的用户服务并设置回调
    user_channels->declared(FLAGS_user_service);
    auto put_cb = std::bind(&bite_im::ServiceManager::onServiceOnline, user_channels.get(), std::placeholders::_1, std::placeholders::_2);
    auto del_cb = std::bind(&bite_im::ServiceManager::onServiceOffline, user_channels.get(), std::placeholders::_1, std::placeholders::_2);
    
    // 🔍 5. 构造服务发现对象，监听用户服务
    bite_im::Discovery::ptr dclient = std::make_shared<bite_im::Discovery>(FLAGS_etcd_host, FLAGS_base_service, put_cb, del_cb);
    
    // 🧪 6. 执行用户服务测试（分步进行：先注册，再设置头像）
    
    // 👤 第1步：用户注册测试（必须先注册用户）
    std::cout << "🔧 第1步：注册测试用户..." << std::endl;
    reg_user("小猪佩奇", "123456");
    reg_user("小猪乔治", "123456");
    std::cout << "✅ 用户注册完成！" << std::endl;
    
    std::cout << "\n📋 现在请到user服务的测试客户端查看生成的用户ID," << std::endl;
    std::cout << "然后修改下面的硬编码用户ID为实际生成的ID。" << std::endl;
    std::cout << "或者注释掉头像设置测试，只测试注册功能。\n" << std::endl;
    
    // 🖼️ 第2步：用户头像设置测试（需要使用真实的用户ID）
    // ⚠️ 注意：下面的用户ID是硬编码的，需要替换为实际注册后生成的用户ID
    // set_user_avatar("731f-50086884-0000", "猪爸爸头像数据");
    // set_user_avatar("c4dc-68239a9a-0001", "猪妈妈头像数据");
    
    return 0;
}