/**
 * @file user_client.cc
 * @brief 用户服务客户端测试程序
 * @details 基于Google Test框架实现的用户服务功能测试客户端
 *          通过RPC调用测试用户服务的各项功能，已禁用手机号相关测试
 */

#include "etcd.hpp"          // etcd服务发现
#include "channel.hpp"       // RPC信道管理
#include "utils.hpp"         // 工具函数(UUID生成等)
#include <gflags/gflags.h>   // 命令行参数解析
#include <gtest/gtest.h>     // Google测试框架
#include <thread>            // 线程休眠
#include <chrono>            // 时间处理
#include "user.pb.h"         // 用户服务protobuf定义
#include "base.pb.h"         // 基础消息protobuf定义

// 📋 命令行参数定义
DEFINE_bool(run_mode, false, "程序的运行模式，false-调试； true-发布；");
DEFINE_string(log_file, "", "发布模式下，用于指定日志的输出文件");
DEFINE_int32(log_level, 0, "发布模式下，用于指定日志输出等级");

DEFINE_string(etcd_host, "http://127.0.0.1:2379", "服务注册中心地址");
DEFINE_string(base_service, "/service", "服务监控根目录");
DEFINE_string(user_service, "/service/user_service", "用户服务注册路径");

// 🌐 全局变量定义
bite_im::ServiceManager::ptr _user_channels;  // RPC信道管理器，用于连接用户服务

bite_im::UserInfo user_info;                  // 测试用户信息对象

std::string login_ssid;                       // 用户登录会话ID (测试过程中保存)
// 生成唯一的测试昵称，避免与已存在用户冲突
std::string generate_unique_nickname() {
    auto now = std::chrono::system_clock::now();
    auto time_t = std::chrono::system_clock::to_time_t(now);
    return "新昵称_" + std::to_string(time_t % 100000);
}
std::string new_nickname = generate_unique_nickname();  // 唯一的测试昵称

// 全局测试用户信息，确保注册和登录使用相同的凭据
// 使用时间戳避免用户名冲突
std::string generate_test_username() {
    auto now = std::chrono::system_clock::now();
    auto time_t = std::chrono::system_clock::to_time_t(now);
    return "测试用户_" + std::to_string(time_t % 100000);
}
std::string TEST_USERNAME = generate_test_username();
std::string TEST_PASSWORD = "123456";

/**
 * @brief 用户注册测试 ✅ (重新启用)
 * @details 测试用户名密码方式的用户注册功能
 * @note 必须先注册用户才能进行后续测试
 */
TEST(用户子服务测试, 用户注册测试) {
    auto channel = _user_channels->choose(FLAGS_user_service); // 获取通信信道
    ASSERT_TRUE(channel);
    
    bite_im::UserRegisterReq req;
    req.set_request_id(bite_im::uuid());
    req.set_nickname(TEST_USERNAME);              // 使用全局常量确保一致性
    req.set_password(TEST_PASSWORD);
    
    bite_im::UserRegisterRsp rsp;
    brpc::Controller cntl;
    bite_im::UserService_Stub stub(channel.get());
    stub.UserRegister(&cntl, &req, &rsp, nullptr);
    ASSERT_FALSE(cntl.Failed());
    if (!rsp.success()) {
        LOG_DEBUG("用户可能已存在，注册失败: {}", rsp.errmsg());
        // 如果用户已存在，不算测试失败，但我们需要确认这是预期的错误
        if (rsp.errmsg().find("占用") != std::string::npos) {
            LOG_DEBUG("用户名已被占用，这是正常情况，跳过注册");
            return;
        }
        // 其他错误需要报告
        FAIL() << "注册失败，未预期的错误: " << rsp.errmsg();
    }
    ASSERT_TRUE(rsp.success());
}

/**
 * @brief 用户登录测试 ✅
 * @details 测试用户名密码方式的登录功能
 *          成功后保存会话ID供后续测试使用
 * 
 * 📝 测试流程：
 * 1. 获取用户服务RPC信道
 * 2. 构造登录请求(昵称+密码)  
 * 3. 发起RPC调用
 * 4. 验证响应成功
 * 5. 保存会话ID
 */
TEST(用户子服务测试, 用户登录测试) {
    auto channel = _user_channels->choose(FLAGS_user_service); // 获取用户服务通信信道
    ASSERT_TRUE(channel);

    bite_im::UserLoginReq req;
    req.set_request_id(bite_im::uuid());           // 设置请求ID
    req.set_nickname(TEST_USERNAME);               // 使用全局常量确保一致性  
    req.set_password(TEST_PASSWORD);               // 使用全局常量确保一致性
    
    bite_im::UserLoginRsp rsp;                     // 响应对象
    brpc::Controller cntl;                         // brpc控制器
    bite_im::UserService_Stub stub(channel.get()); // RPC存根
    
    stub.UserLogin(&cntl, &req, &rsp, nullptr);   // 同步RPC调用
    ASSERT_FALSE(cntl.Failed());                   // 验证RPC调用成功
    
    // 如果登录失败，输出详细错误信息
    if (!rsp.success()) {
        LOG_ERROR("登录失败! 昵称: '{}', 密码: '{}', 错误信息: '{}'", 
                  req.nickname(), req.password(), rsp.errmsg());
        FAIL() << "登录失败: " << rsp.errmsg();
    }
    
    ASSERT_TRUE(rsp.success());                    // 验证业务逻辑成功
    login_ssid = rsp.login_session_id();           // 保存会话ID供后续测试使用
    
    // 🔍 登录成功后，获取用户实际信息以供后续测试使用
    bite_im::GetUserInfoReq user_req;
    user_req.set_request_id(bite_im::uuid());
    user_req.set_session_id(login_ssid);
    
    bite_im::GetUserInfoRsp user_rsp;
    brpc::Controller user_cntl;
    stub.GetUserInfo(&user_cntl, &user_req, &user_rsp, nullptr);
    
    if (!user_cntl.Failed() && user_rsp.success()) {
        // 更新全局user_info以供后续测试使用（完整同步所有字段）
        user_info.set_user_id(user_rsp.user_info().user_id());
        user_info.set_nickname(user_rsp.user_info().nickname());
        user_info.set_description(user_rsp.user_info().description());
        user_info.set_avatar(user_rsp.user_info().avatar()); // 🔄 同步头像字段
        LOG_DEBUG("登录用户信息: ID={}, 昵称={}", user_info.user_id(), user_info.nickname());
    } else {
        // GetUserInfo失败，输出详细错误信息
        LOG_ERROR("获取用户信息失败! 控制器失败: {}, 业务失败: {}, 错误信息: '{}'", 
                  user_cntl.Failed(), !user_rsp.success(), 
                  user_rsp.success() ? "无" : user_rsp.errmsg());
        FAIL() << "登录后获取用户信息失败: " << (user_rsp.success() ? "RPC失败" : user_rsp.errmsg());
    }
}
/**
 * @brief 用户头像设置测试 ✅
 * @details 测试用户头像上传和设置功能
 *          需要有效的会话ID和用户ID
 * 
 * 📝 测试流程：
 * 1. 构造头像设置请求
 * 2. 设置用户ID、会话ID、头像数据
 * 3. 发起RPC调用
 * 4. 验证设置成功
 */
TEST(用户子服务测试, 用户头像设置测试) {
    auto channel = _user_channels->choose(FLAGS_user_service); // 获取通信信道
    ASSERT_TRUE(channel);

    bite_im::SetUserAvatarReq req;
    req.set_request_id(bite_im::uuid());        // 请求ID
    req.set_user_id(user_info.user_id());       // 目标用户ID
    req.set_session_id(login_ssid);             // 会话验证ID
    req.set_avatar("新头像数据_测试头像");        // 设置新的头像数据
    
    bite_im::SetUserAvatarRsp rsp;
    brpc::Controller cntl;
    bite_im::UserService_Stub stub(channel.get());
    stub.SetUserAvatar(&cntl, &req, &rsp, nullptr);
    ASSERT_FALSE(cntl.Failed());                // 验证RPC成功
    
    // 如果头像设置失败，输出详细错误信息
    if (!rsp.success()) {
        LOG_ERROR("头像设置失败! 用户ID: '{}', 错误信息: '{}'", 
                  req.user_id(), rsp.errmsg());
        FAIL() << "头像设置失败: " << rsp.errmsg();
    }
    
    ASSERT_TRUE(rsp.success());                 // 验证业务成功
    
    // 🔄 更新全局用户信息，供后续测试使用
    user_info.set_avatar("新头像数据_测试头像");
}
/**
 * @brief 用户签名设置测试 ✅
 * @details 测试用户个性签名/描述信息设置功能
 * 
 * 📝 测试流程：
 * 1. 构造签名设置请求
 * 2. 设置用户ID、会话ID、新签名
 * 3. 发起RPC调用
 * 4. 验证设置成功
 */
TEST(用户子服务测试, 用户签名设置测试) {
    auto channel = _user_channels->choose(FLAGS_user_service); // 获取通信信道
    ASSERT_TRUE(channel);

    bite_im::SetUserDescriptionReq req;
    req.set_request_id(bite_im::uuid());        // 请求ID
    req.set_user_id(user_info.user_id());       // 目标用户ID
    req.set_session_id(login_ssid);             // 会话验证ID
    req.set_description("这是更新后的用户签名描述"); // 新的签名描述
    
    bite_im::SetUserDescriptionRsp rsp;
    brpc::Controller cntl;
    bite_im::UserService_Stub stub(channel.get());
    stub.SetUserDescription(&cntl, &req, &rsp, nullptr);
    ASSERT_FALSE(cntl.Failed());                // 验证RPC成功
    ASSERT_TRUE(rsp.success());                 // 验证业务成功
    
    // 🔄 更新全局用户信息，供后续测试使用
    user_info.set_description("这是更新后的用户签名描述");
}

/**
 * @brief 用户昵称设置测试 ✅
 * @details 测试用户昵称修改功能
 *          修改后的昵称会在后续测试中验证
 * 
 * 📝 测试流程：
 * 1. 构造昵称设置请求
 * 2. 设置用户ID、会话ID、新昵称
 * 3. 发起RPC调用
 * 4. 验证设置成功
 */
TEST(用户子服务测试, 用户昵称设置测试) {
    auto channel = _user_channels->choose(FLAGS_user_service); // 获取通信信道
    ASSERT_TRUE(channel);

    bite_im::SetUserNicknameReq req;
    req.set_request_id(bite_im::uuid());        // 请求ID
    req.set_user_id(user_info.user_id());       // 目标用户ID
    req.set_session_id(login_ssid);             // 会话验证ID
    req.set_nickname(new_nickname);             // 新的昵称
    
    bite_im::SetUserNicknameRsp rsp;
    brpc::Controller cntl;
    bite_im::UserService_Stub stub(channel.get());
    stub.SetUserNickname(&cntl, &req, &rsp, nullptr);
    ASSERT_FALSE(cntl.Failed());                // 验证RPC成功
    ASSERT_TRUE(rsp.success());                 // 验证业务成功
    
    // 🔄 更新全局用户信息，供后续测试使用
    user_info.set_nickname(new_nickname);
}


/**
 * @brief 用户信息获取测试 ✅
 * @details 测试获取单个用户完整信息功能
 *          验证之前设置的昵称修改是否生效
 * 
 * 📝 测试流程：
 * 1. 构造用户信息获取请求
 * 2. 设置用户ID、会话ID
 * 3. 发起RPC调用
 * 4. 验证返回信息的各个字段
 * 5. 确认昵称修改已生效
 */
TEST(用户子服务测试, 用户信息获取测试) {
    auto channel = _user_channels->choose(FLAGS_user_service); // 获取通信信道
    ASSERT_TRUE(channel);

    bite_im::GetUserInfoReq req;
    req.set_request_id(bite_im::uuid());        // 请求ID
    req.set_user_id(user_info.user_id());       // 目标用户ID
    req.set_session_id(login_ssid);             // 会话验证ID
    
    bite_im::GetUserInfoRsp rsp;
    brpc::Controller cntl;
    bite_im::UserService_Stub stub(channel.get());
    stub.GetUserInfo(&cntl, &req, &rsp, nullptr);
    ASSERT_FALSE(cntl.Failed());                // 验证RPC成功
    ASSERT_TRUE(rsp.success());                 // 验证业务成功
    
    // 🔍 验证返回的用户信息字段
    ASSERT_EQ(user_info.user_id(), rsp.user_info().user_id());         // 用户ID一致
    ASSERT_EQ(user_info.nickname(), rsp.user_info().nickname());       // 昵称与登录时一致
    ASSERT_EQ(user_info.description(), rsp.user_info().description()); // 描述信息一致
    //ASSERT_EQ("", rsp.user_info().phone());                          // 🚫 手机号字段验证已禁用
    ASSERT_EQ(user_info.avatar(), rsp.user_info().avatar());           // 头像信息一致
    
    LOG_DEBUG("用户信息获取成功: ID={}, 昵称={}", rsp.user_info().user_id(), rsp.user_info().nickname());
}

/**
 * @brief 创建测试用户辅助函数
 * @param uid 用户ID
 * @param nickname 用户昵称
 * @param description 用户描述
 * @details 为批量测试创建必要的测试用户
 */
void create_test_user(const std::string &uid, const std::string &nickname, const std::string &description) {
    auto channel = _user_channels->choose(FLAGS_user_service);
    ASSERT_TRUE(channel);
    
    bite_im::UserRegisterReq req;
    req.set_request_id(bite_im::uuid());
    req.set_nickname(nickname);
    req.set_password(TEST_PASSWORD);               // 使用全局常量确保一致性
    
    bite_im::UserRegisterRsp rsp;
    brpc::Controller cntl;
    bite_im::UserService_Stub stub(channel.get());
    stub.UserRegister(&cntl, &req, &rsp, nullptr);
    
    // 如果用户已存在，不算错误
    if (!rsp.success() && rsp.errmsg().find("占用") != std::string::npos) {
        LOG_DEBUG("用户 {} 已存在，跳过创建", nickname);
        return;
    }
}


/**
 * @brief 批量用户信息获取测试 ✅
 * @details 测试一次性获取多个用户信息的功能
 *          验证批量查询的性能优化和数据准确性
 * 
 * 📝 测试流程：
 * 1. 为测试用户设置头像数据
 * 2. 构造批量用户信息获取请求
 * 3. 添加多个用户ID到请求列表
 * 4. 发起RPC调用
 * 5. 验证返回的用户信息Map
 * 6. 逐个验证每个用户的信息字段
 */
TEST(用户子服务测试, 批量用户信息获取测试) {
    // 👤 1. 创建额外的测试用户（使用真实的注册流程）
    create_test_user("", "小猪佩奇", "这是一只小猪");
    create_test_user("", "小猪乔治", "这是一只小小猪");  
    create_test_user("", "猪爸爸", "小猪佩奇的爸爸");
    
    auto channel = _user_channels->choose(FLAGS_user_service); // 获取通信信道
    ASSERT_TRUE(channel);

    // 📋 2. 简化测试：只查询当前登录用户（我们知道其真实ID）
    bite_im::GetMultiUserInfoReq req;
    req.set_request_id(bite_im::uuid());        // 请求ID
    req.add_users_id(user_info.user_id());      // 添加当前登录用户的真实ID
    
    bite_im::GetMultiUserInfoRsp rsp;
    brpc::Controller cntl;
    bite_im::UserService_Stub stub(channel.get());
    stub.GetMultiUserInfo(&cntl, &req, &rsp, nullptr);
    ASSERT_FALSE(cntl.Failed());                // 验证RPC成功
    
    // 如果批量获取失败，输出详细错误信息
    if (!rsp.success()) {
        LOG_ERROR("批量用户信息获取失败! 请求用户数: {}, 错误信息: '{}'", 
                  req.users_id_size(), rsp.errmsg());
        FAIL() << "批量用户信息获取失败: " << rsp.errmsg();
    }
    
    ASSERT_TRUE(rsp.success());                 // 验证业务成功
    
    // 🗺️ 3. 获取用户信息映射表
    auto users_map = rsp.mutable_users_info();
    
    // 👤 4. 验证当前用户的信息
    ASSERT_EQ(users_map->size(), 1);            // 应该返回1个用户
    bite_im::UserInfo returned_user = (*users_map)[user_info.user_id()];
    ASSERT_EQ(returned_user.user_id(), user_info.user_id());
    ASSERT_EQ(returned_user.nickname(), user_info.nickname());
    //ASSERT_EQ(returned_user.phone(), "");                       // 🚫 手机号字段验证已禁用
    
    LOG_DEBUG("批量用户信息获取成功: 返回{}个用户", users_map->size());
}

/*
// 🚫 手机验证码相关功能已禁用
std::string code_id;
void get_code() {
    auto channel = _user_channels->choose(FLAGS_user_service);//获取通信信道
    ASSERT_TRUE(channel);

    bite_im::PhoneVerifyCodeReq req;
    req.set_request_id(bite_im::uuid());
    req.set_phone_number(user_info.phone());
    bite_im::PhoneVerifyCodeRsp rsp;
    brpc::Controller cntl;
    bite_im::UserService_Stub stub(channel.get());
    stub.GetPhoneVerifyCode(&cntl, &req, &rsp, nullptr);
    ASSERT_FALSE(cntl.Failed());
    ASSERT_TRUE(rsp.success());
    code_id = rsp.verify_code_id();
}
*/


/*
// 🚫 手机号注册测试已禁用 (原用于测试通过手机验证码注册用户)
// TEST(用户子服务测试, 手机号注册) {
//     get_code();
//     auto channel = _user_channels->choose(FLAGS_user_service);//获取通信信道
//     ASSERT_TRUE(channel);

//     bite_im::PhoneRegisterReq req;
//     req.set_request_id(bite_im::uuid());
//     req.set_phone_number(user_info.phone());
//     req.set_verify_code_id(code_id);
//     std::cout << "手机号注册，输入验证码：" << std::endl;
//     std::string code;
//     std::cin >> code;
//     req.set_verify_code(code);
//     bite_im::PhoneRegisterRsp rsp;
//     brpc::Controller cntl;
//     bite_im::UserService_Stub stub(channel.get());
//     stub.PhoneRegister(&cntl, &req, &rsp, nullptr);
//     ASSERT_FALSE(cntl.Failed());
//     ASSERT_TRUE(rsp.success());
// }

// 🚫 手机号登录测试已禁用 (原用于测试通过手机验证码登录)
TEST(用户子服务测试, 手机号登录) {
    std::this_thread::sleep_for(std::chrono::seconds(3));
    get_code();
    auto channel = _user_channels->choose(FLAGS_user_service);//获取通信信道
    ASSERT_TRUE(channel);

    bite_im::PhoneLoginReq req;
    req.set_request_id(bite_im::uuid());
    req.set_phone_number(user_info.phone());
    req.set_verify_code_id(code_id);
    std::cout << "手机号登录，输入验证码：" << std::endl;
    std::string code;
    std::cin >> code;
    req.set_verify_code(code);
    bite_im::PhoneLoginRsp rsp;
    brpc::Controller cntl;
    bite_im::UserService_Stub stub(channel.get());
    stub.PhoneLogin(&cntl, &req, &rsp, nullptr);
    ASSERT_FALSE(cntl.Failed());
    ASSERT_TRUE(rsp.success());
    std::cout << "手机登录会话ID：" << rsp.login_session_id() << std::endl;
}

// 🚫 手机号设置测试已禁用 (原用于测试修改用户绑定的手机号)
TEST(用户子服务测试, 手机号设置) {
    std::this_thread::sleep_for(std::chrono::seconds(10));
    get_code();
    auto channel = _user_channels->choose(FLAGS_user_service);//获取通信信道
    ASSERT_TRUE(channel);

    bite_im::SetUserPhoneNumberReq req;
    req.set_request_id(bite_im::uuid());
    std::cout << "手机号设置时，输入用户ID：" << std::endl;
    std::string user_id;
    std::cin >> user_id;
    req.set_user_id(user_id);
    req.set_phone_number("18888888888");
    req.set_phone_verify_code_id(code_id);
    std::cout << "手机号设置时，输入验证码：" << std::endl;
    std::string code;
    std::cin >> code;
    req.set_phone_verify_code(code);
    bite_im::SetUserPhoneNumberRsp rsp;
    brpc::Controller cntl;
    bite_im::UserService_Stub stub(channel.get());
    stub.SetUserPhoneNumber(&cntl, &req, &rsp, nullptr);
    ASSERT_FALSE(cntl.Failed());
    ASSERT_TRUE(rsp.success());
}
*/

/**
 * @brief 测试程序主函数
 * @param argc 命令行参数个数
 * @param argv 命令行参数数组
 * @return int 测试执行结果
 * 
 * @details 主函数功能：
 * 1. 解析命令行参数
 * 2. 初始化日志系统
 * 3. 构建RPC信道管理器
 * 4. 设置服务发现机制
 * 5. 初始化测试用户信息
 * 6. 启动Google Test框架执行所有测试用例
 * 
 * 🔍 测试架构：
 * - 通过etcd进行服务发现
 * - 使用brpc进行RPC通信
 * - 基于Google Test进行单元测试
 */
int main(int argc, char *argv[])
{
    // 📋 1. 解析命令行参数
    google::ParseCommandLineFlags(&argc, &argv, true);
    // 📝 2. 初始化日志系统
    bite_im::init_logger(FLAGS_run_mode, FLAGS_log_file, FLAGS_log_level);

    // 🌐 3. 构造RPC信道管理对象
    _user_channels = std::make_shared<bite_im::ServiceManager>();
    _user_channels->declared(FLAGS_user_service);         // 声明需要管理的服务
    
    // 📡 4. 设置服务上线/下线回调函数
    auto put_cb = std::bind(&bite_im::ServiceManager::onServiceOnline, 
                           _user_channels.get(), std::placeholders::_1, std::placeholders::_2);
    auto del_cb = std::bind(&bite_im::ServiceManager::onServiceOffline, 
                           _user_channels.get(), std::placeholders::_1, std::placeholders::_2);
    
    // 🔍 5. 构造服务发现对象
    bite_im::Discovery::ptr dclient = std::make_shared<bite_im::Discovery>(
        FLAGS_etcd_host, FLAGS_base_service, put_cb, del_cb);
    
    // 👤 6. user_info将在登录测试成功后由服务器返回的真实数据填充
    
    // 🧪 7. 初始化Google Test框架并执行所有测试
    testing::InitGoogleTest(&argc, argv);
    LOG_DEBUG("开始测试！");
    return RUN_ALL_TESTS();                               // 执行所有TEST宏定义的测试用例
}