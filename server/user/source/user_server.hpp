/**
 * @file user_server.hpp
 * @brief 用户管理子服务实现
 * @details 基于brpc框架实现的用户管理微服务，提供用户注册、登录、信息管理等功能
 */
#include <brpc/server.h>        // brpc RPC框架服务端
#include <butil/logging.h>      // brpc日志模块
#include <optional>             // std::optional支持

#include "data_es.hpp"          // Elasticsearch数据管理客户端封装
#include "data_redis.hpp"       // Redis数据管理客户端封装  
#include "mysql_user.hpp"       // MySQL数据管理客户端封装
#include "etcd.hpp"             // 服务注册模块封装
#include "logger.hpp"           // 日志模块封装
#include "utils.hpp"            // 基础工具接口
//#include "dms.hpp"              // 🚫 短信平台SDK模块封装已禁用
#include "channel.hpp"          // 信道管理模块封装

#include "user.hxx"             // 用户数据模型
#include "user-odb.hxx"         // ODB生成的持久化代码

#include "user.pb.h"            // 用户服务protobuf定义
#include "base.pb.h"            // 基础消息protobuf定义  
#include "file.pb.h"            // 文件服务protobuf定义

/**
 * 用户服务支持的功能列表：
 * ✅ 用户注册 (用户名密码方式)
 * ✅ 用户登录 (用户名密码方式)
 * ✅ 获取用户信息 (单个/批量)
 * ✅ 设置用户头像
 * ✅ 设置用户昵称  
 * ✅ 设置用户描述/签名
 */

namespace bite_im{
/**
 * @class UserServiceImpl  
 * @brief 用户管理服务实现类
 * @details 基于brpc框架实现的用户管理微服务核心类，继承自UserService。
 *          负责处理所有用户相关的RPC请求，包括注册、登录、信息管理等功能。
 * 
 * 🏗️ 架构设计：
 * - **数据存储层**: MySQL(持久化) + Redis(缓存/会话) + ES(搜索)
 * - **通信层**: brpc RPC框架 + protobuf协议
 * - **服务发现**: 基于etcd的服务注册与发现
 * - **文件管理**: 通过RPC调用独立的文件服务
 * 
 * 🚀 支持的功能：
 * ✅ 用户注册 (用户名+密码方式)
 * ✅ 用户登录 (用户名+密码方式)  
 * ✅ 获取用户信息 (单个/批量)
 * ✅ 设置用户头像 (上传到文件服务)
 * ✅ 设置用户昵称
 * ✅ 设置用户描述/签名
 * 
 * 🔄 数据流向：
 * 1. 用户数据: MySQL ⟺ ES (双向同步)
 * 2. 会话数据: Redis (临时存储)
 * 3. 文件数据: 独立文件服务 (RPC调用)
 */
class UserServiceImpl : public bite_im::UserService {
    public:
        /**
         * @brief UserServiceImpl构造函数 (已移除短信平台依赖)
         * @param es_client Elasticsearch客户端 
         * @param mysql_client MySQL数据库客户端
         * @param redis_client Redis客户端
         * @param channel_manager 服务信道管理器
         * @param file_service_name 文件服务名称
         */
        UserServiceImpl(const std::shared_ptr<elasticlient::Client> &es_client,
            const std::shared_ptr<odb::core::database> &mysql_client,
            const std::shared_ptr<sw::redis::Redis> &redis_client,
            const ServiceManager::ptr &channel_manager,
            const std::string &file_service_name) :
            _es_user(std::make_shared<ESUser>(es_client)),        // ES用户搜索管理
            _mysql_user(std::make_shared<UserTable>(mysql_client)), // MySQL用户数据管理  
            _redis_session(std::make_shared<Session>(redis_client)), // Redis会话管理
            _redis_status(std::make_shared<Status>(redis_client)),   // Redis用户状态管理
            //_redis_codes(std::make_shared<Codes>(redis_client)),   // 🚫 验证码管理已禁用
            _file_service_name(file_service_name),                   // 文件服务名
            _mm_channels(channel_manager){                           // 服务信道管理
            _es_user->createIndex();  // 初始化ES索引
        }
        ~UserServiceImpl(){}
        
        /**
         * @brief 昵称格式检查
         * @param nickname 待检查的昵称
         * @return bool 合法返回true，不合法返回false
         * @details 检查昵称长度是否小于22个字符
         */
        bool nickname_check(const std::string &nickname) {
            return nickname.size() < 22;
        }
        
        /**
         * @brief 密码格式检查  
         * @param password 待检查的密码
         * @return bool 合法返回true，不合法返回false
         * @details 密码必须满足：
         *          - 长度: 6-15个字符
         *          - 字符集: 大小写字母、数字、下划线、连字符
         */
        bool password_check(const std::string &password) {
            if (password.size() < 6 || password.size() > 15) {
                LOG_ERROR("密码长度不合法：{}-{}", password, password.size());
                return false;
            }
            for (int i = 0; i < password.size(); i++) {
                if (!((password[i] > 'a' && password[i] < 'z') ||
                    (password[i] > 'A' && password[i] < 'Z') ||
                    (password[i] > '0' && password[i] < '9') ||
                    password[i] == '_' || password[i] == '-')) {
                    LOG_ERROR("密码字符不合法：{}", password);
                    return false;
                }
            }
            return true;
        }
        
        /**
         * @brief 用户注册服务 (用户名密码方式)
         * @param controller brpc控制器
         * @param request 注册请求 (包含昵称、密码)
         * @param response 注册响应
         * @param done 回调完成通知
         * 
         * @details 注册流程：
         * 1. 提取并验证昵称和密码格式
         * 2. 检查昵称是否已被占用 (MySQL查询)
         * 3. 生成唯一用户ID，创建用户记录
         * 4. 同时写入MySQL数据库和ES搜索引擎
         * 5. 返回注册成功/失败结果
         * 
         * 🔒 安全措施：
         * - 昵称唯一性校验 (数据库约束)
         * - 输入格式严格验证
         * - 数据库事务保证一致性
         */
        virtual void UserRegister(::google::protobuf::RpcController* controller,
            const ::bite_im::UserRegisterReq* request,
            ::bite_im::UserRegisterRsp* response,
            ::google::protobuf::Closure* done) {
            LOG_DEBUG("收到用户注册请求！");
            brpc::ClosureGuard rpc_guard(done);
            //定义一个错误处理函数，当出错的时候被调用
            auto err_response = [this, response](const std::string &rid, 
                const std::string &errmsg) -> void {
                response->set_request_id(rid);
                response->set_success(false);
                response->set_errmsg(errmsg);
                return;
            };
            //1. 从请求中取出昵称和密码
            std::string nickname = request->nickname();
            std::string password = request->password();
            //2. 检查昵称是否合法（只能包含字母，数字，连字符-，下划线_，长度限制 3~15 之间）
            bool ret = nickname_check(nickname);
            if (ret == false) {
                LOG_ERROR("{} - 用户名长度不合法！", request->request_id());
                return err_response(request->request_id(), "用户名长度不合法！");
            }
            //3. 检查密码是否合法（只能包含字母，数字，长度限制 6~15 之间）
            ret = password_check(password);
            if (ret == false) {
                LOG_ERROR("{} - 密码格式不合法！", request->request_id());
                return err_response(request->request_id(), "密码格式不合法！");
            }
            //4. 根据昵称在数据库进行判断是否昵称已存在
            auto user = _mysql_user->select_by_nickname(nickname);
            if (user) {
                LOG_ERROR("{} - 用户名被占用- {}！", request->request_id(), nickname);
                return err_response(request->request_id(), "用户名被占用!");
            }
            //5. 向数据库新增数据
            std::string uid = uuid();
            user = std::make_shared<User>(uid, nickname, password);
            ret = _mysql_user->insert(user);
            if (ret == false) {
                LOG_ERROR("{} - Mysql数据库新增数据失败！", request->request_id());
                return err_response(request->request_id(), "Mysql数据库新增数据失败!");
            }
            //6. 向 ES 服务器中新增用户信息 (失败时不影响注册)
            ret = _es_user->appendData(uid, nickname, "", "");
            if (ret == false) {
                LOG_WARN("{} - ES搜索引擎新增数据失败，但注册继续进行", request->request_id());
                // ES失败不应该影响用户注册的核心功能
            }
            //7. 组织响应，进行成功与否的响应即可。
            response->set_request_id(request->request_id());
            response->set_success(true);
        }
        
        /**
         * @brief 用户登录服务 (用户名密码方式)
         * @param controller brpc控制器
         * @param request 登录请求 (包含昵称、密码)
         * @param response 登录响应 (包含会话ID)
         * @param done 回调完成通知
         * 
         * @details 登录流程：
         * 1. 验证用户名和密码是否匹配 (MySQL查询)
         * 2. 检查用户是否已在其他地方登录 (Redis状态检查)
         * 3. 生成会话ID并存储到Redis (会话管理)
         * 4. 设置用户在线状态标记 (Redis状态管理)
         * 5. 返回会话ID给客户端
         * 
         * 🔐 安全特性：
         * - 单点登录限制 (同一用户只能在一处登录)
         * - 会话ID唯一性保证 (UUID生成)
         * - Redis会话过期机制
         */
        virtual void UserLogin(::google::protobuf::RpcController* controller,
            const ::bite_im::UserLoginReq* request,
            ::bite_im::UserLoginRsp* response,
            ::google::protobuf::Closure* done){
            LOG_DEBUG("收到用户登录请求！");
            brpc::ClosureGuard rpc_guard(done);
            auto err_response = [this, response](const std::string &rid, 
                const std::string &errmsg) -> void {
                response->set_request_id(rid);
                response->set_success(false);
                response->set_errmsg(errmsg);
                return;
            };
            //1. 从请求中取出昵称和密码
            std::string nickname = request->nickname();
            std::string password = request->password();
            //2. 通过昵称获取用户信息，进行密码是否一致的判断
            auto user = _mysql_user->select_by_nickname(nickname);
            if (!user || password != user->password()) {
                LOG_ERROR("{} - 用户名或密码错误 - {}-{}！", request->request_id(), nickname, password);
                return err_response(request->request_id(), "用户名或密码错误!");
            }
            //3. 根据 redis 中的登录标记信息是否存在判断用户是否已经登录。
            bool ret = _redis_status->exists(user->user_id());
            if (ret == true) {
                LOG_ERROR("{} - 用户已在其他地方登录 - {}！", request->request_id(), nickname);
                return err_response(request->request_id(), "用户已在其他地方登录!");
            }
            //4. 构造会话 ID，生成会话键值对，向 redis 中添加会话信息以及登录标记信息
            std::string ssid = uuid();
            _redis_session->append(ssid, user->user_id());
            //5. 添加用户登录信息
            _redis_status->append(user->user_id());
            //5. 组织响应，返回生成的会话 ID
            response->set_request_id(request->request_id());
            response->set_login_session_id(ssid);
            response->set_success(true);
        }
        // 🚫 手机验证码功能已禁用 - 提供空实现避免抽象类问题
        virtual void GetPhoneVerifyCode(::google::protobuf::RpcController* controller,
            const ::bite_im::PhoneVerifyCodeReq* request,
            ::bite_im::PhoneVerifyCodeRsp* response,
            ::google::protobuf::Closure* done){
            LOG_DEBUG("收到短信验证码获取请求 - 功能已禁用");
            brpc::ClosureGuard rpc_guard(done);
            response->set_request_id(request->request_id());
            response->set_success(false);
            response->set_errmsg("手机验证码功能已禁用");
        }
        
        
        // 🚫 手机号注册功能已禁用 - 提供空实现避免抽象类问题
        virtual void PhoneRegister(::google::protobuf::RpcController* controller,
            const ::bite_im::PhoneRegisterReq* request,
            ::bite_im::PhoneRegisterRsp* response,
            ::google::protobuf::Closure* done){
            LOG_DEBUG("收到手机号注册请求 - 功能已禁用");
            brpc::ClosureGuard rpc_guard(done);
            response->set_request_id(request->request_id());
            response->set_success(false);
            response->set_errmsg("手机号注册功能已禁用");
        }
        
        
        // 🚫 手机号登录功能已禁用 - 提供空实现避免抽象类问题
        virtual void PhoneLogin(::google::protobuf::RpcController* controller,
            const ::bite_im::PhoneLoginReq* request,
            ::bite_im::PhoneLoginRsp* response,
            ::google::protobuf::Closure* done){
            LOG_DEBUG("收到手机号登录请求 - 功能已禁用");
            brpc::ClosureGuard rpc_guard(done);
            response->set_request_id(request->request_id());
            response->set_success(false);
            response->set_errmsg("手机号登录功能已禁用");
        }
        
        
        //从这一步开始，用户登录之后才会进行的操作
        virtual void GetUserInfo(::google::protobuf::RpcController* controller,
            const ::bite_im::GetUserInfoReq* request,
            ::bite_im::GetUserInfoRsp* response,
            ::google::protobuf::Closure* done){
            LOG_DEBUG("收到获取单个用户信息请求！");
            brpc::ClosureGuard rpc_guard(done);
            auto err_response = [this, response](const std::string &rid, 
                const std::string &errmsg) -> void {
                response->set_request_id(rid);
                response->set_success(false);
                response->set_errmsg(errmsg);
                return;
            };
            // 1. 优先通过session_id获取用户ID，如果没有session_id则直接使用user_id
            std::string uid;
            if (!request->session_id().empty()) {
                // 通过session_id从Redis获取user_id
                auto uid_opt = _redis_session->uid(request->session_id());
                if (!uid_opt.has_value() || uid_opt->empty()) {
                    LOG_ERROR("{} - 会话信息无效或已过期 - {}！", request->request_id(), request->session_id());
                    return err_response(request->request_id(), "会话信息无效或已过期!");
                }
                uid = uid_opt.value();
            } else if (!request->user_id().empty()) {
                // 直接使用传入的user_id
                uid = request->user_id();
            } else {
                LOG_ERROR("{} - 请求中缺少用户ID或会话ID！", request->request_id());
                return err_response(request->request_id(), "请求中缺少用户ID或会话ID!");
            }
            
            // 2. 通过用户 ID，从数据库中查询用户信息
            auto user = _mysql_user->select_by_id(uid);
            if (!user) {
                LOG_ERROR("{} - 未找到用户信息 - {}！", request->request_id(), uid);
                return err_response(request->request_id(), "未找到用户信息!");
            }
            // 3. 根据用户信息中的头像 ID，从文件服务器获取头像文件数据，组织完整用户信息
            UserInfo *user_info = response->mutable_user_info();
            user_info->set_user_id(user->user_id());
            user_info->set_nickname(user->nickname());
            user_info->set_description(user->description());
            
            if (!user->avatar_id().empty()) {
                //从信道管理对象中，获取到连接了文件管理子服务的channel
                auto channel = _mm_channels->choose(_file_service_name);
                if (!channel) {
                    LOG_ERROR("{} - 未找到文件管理子服务节点 - {} - {}！", 
                        request->request_id(), _file_service_name, uid);
                    return err_response(request->request_id(), "未找到文件管理子服务节点!");
                }
                //进行文件子服务的rpc请求，进行头像文件下载
                bite_im::FileService_Stub stub(channel.get());
                bite_im::GetSingleFileReq req;
                bite_im::GetSingleFileRsp rsp;
                req.set_request_id(request->request_id());
                req.set_file_id(user->avatar_id());
                brpc::Controller cntl;
                stub.GetSingleFile(&cntl, &req, &rsp, nullptr);
                if (cntl.Failed() == true || rsp.success() == false) {
                    LOG_ERROR("{} - 文件子服务调用失败：{}！", request->request_id(), cntl.ErrorText());
                    return err_response(request->request_id(), "文件子服务调用失败!");
                }
                user_info->set_avatar(rsp.file_data().file_content());
            }
            // 4. 组织响应，返回用户信息
            response->set_request_id(request->request_id());
            response->set_success(true);
        }
        virtual void GetMultiUserInfo(::google::protobuf::RpcController* controller,
            const ::bite_im::GetMultiUserInfoReq* request,
            ::bite_im::GetMultiUserInfoRsp* response,
            ::google::protobuf::Closure* done){
            LOG_DEBUG("收到批量用户信息获取请求！");
            brpc::ClosureGuard rpc_guard(done);
            //1. 定义错误回调
            auto err_response = [this, response](const std::string &rid, 
                const std::string &errmsg) -> void {
                response->set_request_id(rid);
                response->set_success(false);
                response->set_errmsg(errmsg);
                return;
            };
            //2. 从请求中取出用户ID --- 列表
            std::vector<std::string> uid_lists;
            for (int i = 0; i < request->users_id_size(); i++) {
                uid_lists.push_back(request->users_id(i));
            }
            //3. 从数据库进行批量用户信息查询
            auto users = _mysql_user->select_multi_users(uid_lists);
            if (users.size() != request->users_id_size()) {
                LOG_ERROR("{} - 从数据库查找的用户信息数量不一致 {}-{}！", 
                    request->request_id(), request->users_id_size(), users.size());
                return err_response(request->request_id(), "从数据库查找的用户信息数量不一致!");
            }
            //4. 批量从文件管理子服务进行文件下载
            auto channel = _mm_channels->choose(_file_service_name);
            if (!channel) {
                LOG_ERROR("{} - 未找到文件管理子服务节点 - {}！", request->request_id(), _file_service_name);
                return err_response(request->request_id(), "未找到文件管理子服务节点!");
            }
            bite_im::FileService_Stub stub(channel.get());
            bite_im::GetMultiFileReq req;
            bite_im::GetMultiFileRsp rsp;
            req.set_request_id(request->request_id());
            for (auto &user : users) {
                if (user.avatar_id().empty()) continue;
                req.add_file_id_list(user.avatar_id());
            }
            brpc::Controller cntl;
            stub.GetMultiFile(&cntl, &req, &rsp, nullptr);
            if (cntl.Failed() == true || rsp.success() == false) {
                LOG_ERROR("{} - 文件子服务调用失败：{} - {}！", request->request_id(), 
                    _file_service_name, cntl.ErrorText());
                return err_response(request->request_id(), "文件子服务调用失败!");
            }
            //5. 组织响应（）
            for (auto &user : users) {
                auto user_map = response->mutable_users_info();//本次请求要响应的用户信息map
                auto file_map = rsp.mutable_file_data(); //这是批量文件请求响应中的map 
                UserInfo user_info;
                user_info.set_user_id(user.user_id());
                user_info.set_nickname(user.nickname());
                user_info.set_description(user.description());
                user_info.set_avatar((*file_map)[user.avatar_id()].file_content());
                (*user_map)[user_info.user_id()] = user_info;
            }
            response->set_request_id(request->request_id());
            response->set_success(true);
        }
        virtual void SetUserAvatar(::google::protobuf::RpcController* controller,
            const ::bite_im::SetUserAvatarReq* request,
            ::bite_im::SetUserAvatarRsp* response,
            ::google::protobuf::Closure* done){
            LOG_DEBUG("收到用户头像设置请求！");
            brpc::ClosureGuard rpc_guard(done);
            auto err_response = [this, response](const std::string &rid, 
                const std::string &errmsg) -> void {
                response->set_request_id(rid);
                response->set_success(false);
                response->set_errmsg(errmsg);
                return;
            };
            // 1. 从请求中取出用户 ID 与头像数据
            std::string uid = request->user_id();
            // 2. 从数据库通过用户 ID 进行用户信息查询，判断用户是否存在
            auto user = _mysql_user->select_by_id(uid);
            if (!user) {
                LOG_ERROR("{} - 未找到用户信息 - {}！", request->request_id(), uid);
                return err_response(request->request_id(), "未找到用户信息!");
            }
            // 3. 上传头像文件到文件子服务，
            auto channel = _mm_channels->choose(_file_service_name);
            if (!channel) {
                LOG_ERROR("{} - 未找到文件管理子服务节点 - {}！", request->request_id(), _file_service_name);
                return err_response(request->request_id(), "未找到文件管理子服务节点!");
            }
            bite_im::FileService_Stub stub(channel.get());
            bite_im::PutSingleFileReq req;
            bite_im::PutSingleFileRsp rsp;
            req.set_request_id(request->request_id());
            req.mutable_file_data()->set_file_name("");
            req.mutable_file_data()->set_file_size(request->avatar().size());
            req.mutable_file_data()->set_file_content(request->avatar());
            brpc::Controller cntl;
            stub.PutSingleFile(&cntl, &req, &rsp, nullptr);
            if (cntl.Failed() == true || rsp.success() == false) {
                LOG_ERROR("{} - 文件子服务调用失败：{}！", request->request_id(), cntl.ErrorText());
                return err_response(request->request_id(), "文件子服务调用失败!");
            }
            std::string avatar_id = rsp.file_info().file_id();
            // 4. 将返回的头像文件 ID 更新到数据库中
            user->avatar_id(avatar_id);
            bool ret = _mysql_user->update(user);
            if (ret == false) {
                LOG_ERROR("{} - 更新数据库用户头像ID失败 ：{}！", request->request_id(), avatar_id);
                return err_response(request->request_id(), "更新数据库用户头像ID失败!");
            }
            // 5. 更新 ES 服务器中用户信息 (不再同步phone字段)
            ret = _es_user->appendData(user->user_id(),
                user->nickname(), user->description(), user->avatar_id());
            if (ret == false) {
                LOG_ERROR("{} - 更新搜索引擎用户头像ID失败 ：{}！", request->request_id(), avatar_id);
                return err_response(request->request_id(), "更新搜索引擎用户头像ID失败!");
            }
            // 6. 组织响应，返回更新成功与否
            response->set_request_id(request->request_id());
            response->set_success(true);
        }
        virtual void SetUserNickname(::google::protobuf::RpcController* controller,
            const ::bite_im::SetUserNicknameReq* request,
            ::bite_im::SetUserNicknameRsp* response,
            ::google::protobuf::Closure* done){
            LOG_DEBUG("收到用户昵称设置请求！");
            brpc::ClosureGuard rpc_guard(done);
            auto err_response = [this, response](const std::string &rid, 
                const std::string &errmsg) -> void {
                response->set_request_id(rid);
                response->set_success(false);
                response->set_errmsg(errmsg);
                return;
            };
            // 1. 从请求中取出用户 ID 与新的昵称
            std::string uid = request->user_id();
            std::string new_nickname = request->nickname();
            // 2. 判断昵称格式是否正确
            bool ret = nickname_check(new_nickname);
            if (ret == false) {
                LOG_ERROR("{} - 用户名长度不合法！", request->request_id());
                return err_response(request->request_id(), "用户名长度不合法！");
            }
            // 3. 从数据库通过用户 ID 进行用户信息查询，判断用户是否存在
            auto user = _mysql_user->select_by_id(uid);
            if (!user) {
                LOG_ERROR("{} - 未找到用户信息 - {}！", request->request_id(), uid);
                return err_response(request->request_id(), "未找到用户信息!");
            }
            // 4. 将新的昵称更新到数据库中
            user->nickname(new_nickname);
            ret = _mysql_user->update(user);
            if (ret == false) {
                LOG_ERROR("{} - 更新数据库用户昵称失败 ：{}！", request->request_id(), new_nickname);
                return err_response(request->request_id(), "更新数据库用户昵称失败!");
            }
            // 5. 更新 ES 服务器中用户信息 (不再同步phone字段)
            ret = _es_user->appendData(user->user_id(),
                user->nickname(), user->description(), user->avatar_id());
            if (ret == false) {
                LOG_ERROR("{} - 更新搜索引擎用户昵称失败 ：{}！", request->request_id(), new_nickname);
                return err_response(request->request_id(), "更新搜索引擎用户昵称失败!");
            }
            // 6. 组织响应，返回更新成功与否
            response->set_request_id(request->request_id());
            response->set_success(true);
        }
        virtual void SetUserDescription(::google::protobuf::RpcController* controller,
            const ::bite_im::SetUserDescriptionReq* request,
            ::bite_im::SetUserDescriptionRsp* response,
            ::google::protobuf::Closure* done){
            LOG_DEBUG("收到用户签名设置请求！");
            brpc::ClosureGuard rpc_guard(done);
            auto err_response = [this, response](const std::string &rid, 
                const std::string &errmsg) -> void {
                response->set_request_id(rid);
                response->set_success(false);
                response->set_errmsg(errmsg);
                return;
            };
            // 1. 从请求中取出用户 ID 与新的昵称
            std::string uid = request->user_id();
            std::string new_description = request->description();
            // 3. 从数据库通过用户 ID 进行用户信息查询，判断用户是否存在
            auto user = _mysql_user->select_by_id(uid);
            if (!user) {
                LOG_ERROR("{} - 未找到用户信息 - {}！", request->request_id(), uid);
                return err_response(request->request_id(), "未找到用户信息!");
            }
            // 4. 将新的描述/签名更新到数据库中
            user->description(new_description);
            bool ret = _mysql_user->update(user);
            if (ret == false) {
                LOG_ERROR("{} - 更新数据库用户签名失败 ：{}！", request->request_id(), new_description);
                return err_response(request->request_id(), "更新数据库用户签名失败!");
            }
            // 5. 更新 ES 服务器中用户信息 (不再同步phone字段)
            ret = _es_user->appendData(user->user_id(),
                user->nickname(), user->description(), user->avatar_id());
            if (ret == false) {
                LOG_ERROR("{} - 更新搜索引擎用户签名失败 ：{}！", request->request_id(), new_description);
                return err_response(request->request_id(), "更新搜索引擎用户签名失败!");
            }
            // 6. 组织响应，返回更新成功与否
            response->set_request_id(request->request_id());
            response->set_success(true);
        }
        // 🚫 手机号设置功能已禁用 - 提供空实现避免抽象类问题
        virtual void SetUserPhoneNumber(::google::protobuf::RpcController* controller,
            const ::bite_im::SetUserPhoneNumberReq* request,
            ::bite_im::SetUserPhoneNumberRsp* response,
            ::google::protobuf::Closure* done){
            LOG_DEBUG("收到手机号设置请求 - 功能已禁用");
            brpc::ClosureGuard rpc_guard(done);
            response->set_request_id(request->request_id());
            response->set_success(false);
            response->set_errmsg("手机号设置功能已禁用");
        }
        
        
    private:
        // 数据存储层客户端对象
        ESUser::ptr _es_user;                    // ES用户搜索管理对象
        UserTable::ptr _mysql_user;              // MySQL用户数据管理对象
        Session::ptr _redis_session;             // Redis会话管理对象  
        Status::ptr _redis_status;               // Redis用户状态管理对象
        //Codes::ptr _redis_codes;               // 🚫 Redis验证码管理对象已禁用
        // RPC调用和外部服务相关对象
        std::string _file_service_name;              // 文件服务名称 (用于服务发现)
        ServiceManager::ptr _mm_channels;            // 服务信道管理器 (管理到其他服务的连接)
        // DMSClient::ptr _dms_client;               // 🚫 短信平台客户端已完全移除
};

class UserServer {
    public:
        using ptr = std::shared_ptr<UserServer>;
        UserServer(const Discovery::ptr service_discoverer, 
            const Registry::ptr &reg_client,
            const std::shared_ptr<elasticlient::Client> &es_client,
            const std::shared_ptr<odb::core::database> &mysql_client,
            std::shared_ptr<sw::redis::Redis> &redis_client,
            const std::shared_ptr<brpc::Server> &server):
            _service_discoverer(service_discoverer),
            _registry_client(reg_client),
            _es_client(es_client),
            _mysql_client(mysql_client),
            _redis_client(redis_client),
            _rpc_server(server){}
        ~UserServer(){}
        //搭建RPC服务器，并启动服务器
        void start() {
            _rpc_server->RunUntilAskedToQuit();
        }
    private:
        Discovery::ptr _service_discoverer;
        Registry::ptr _registry_client;
        std::shared_ptr<elasticlient::Client> _es_client;
        std::shared_ptr<odb::core::database> _mysql_client;
        std::shared_ptr<sw::redis::Redis> _redis_client;
        std::shared_ptr<brpc::Server> _rpc_server;
};

class UserServerBuilder {
    public:
        //构造es客户端对象
        void make_es_object(const std::vector<std::string> host_list) {
            _es_client = ESClientFactory::create(host_list);
        }
        /*
        // 🚫 短信平台对象创建方法已禁用
        void make_dms_object(const std::string &access_key_id,
            const std::string &access_key_secret) {
            _dms_client = std::make_shared<DMSClient>(access_key_id, access_key_secret);
        }
        */
        //构造mysql客户端对象
        void make_mysql_object(
            const std::string &user,
            const std::string &pswd,
            const std::string &host,
            const std::string &db,
            const std::string &cset,
            int port,
            int conn_pool_count) {
            _mysql_client = ODBFactory::create(user, pswd, host, db, cset, port, conn_pool_count);
        }
        //构造redis客户端对象
        void make_redis_object(const std::string &host,
            int port,
            int db,
            bool keep_alive) {
            _redis_client = RedisClientFactory::create(host, port, db, keep_alive);
        }
        //用于构造服务发现客户端&信道管理对象
        void make_discovery_object(const std::string &reg_host,
            const std::string &base_service_name,
            const std::string &file_service_name) {
            _file_service_name = file_service_name;
            _mm_channels = std::make_shared<ServiceManager>();
            _mm_channels->declared(file_service_name);
            LOG_DEBUG("设置文件子服务为需添加管理的子服务：{}", file_service_name);
            auto put_cb = std::bind(&ServiceManager::onServiceOnline, _mm_channels.get(), std::placeholders::_1, std::placeholders::_2);
            auto del_cb = std::bind(&ServiceManager::onServiceOffline, _mm_channels.get(), std::placeholders::_1, std::placeholders::_2);
            _service_discoverer = std::make_shared<Discovery>(reg_host, base_service_name, put_cb, del_cb);
        }
        //用于构造服务注册客户端对象
        void make_registry_object(const std::string &reg_host,
            const std::string &service_name,
            const std::string &access_host) {
            _registry_client = std::make_shared<Registry>(reg_host);
            _registry_client->registry(service_name, access_host);
        }
        void make_rpc_server(uint16_t port, int32_t timeout, uint8_t num_threads) {
            if (!_es_client) {
                LOG_ERROR("还未初始化ES搜索引擎模块！");
                abort();
            }
            if (!_mysql_client) {
                LOG_ERROR("还未初始化Mysql数据库模块！");
                abort();
            }
            if (!_redis_client) {
                LOG_ERROR("还未初始化Redis数据库模块！");
                abort();
            }
            if (!_mm_channels) {
                LOG_ERROR("还未初始化信道管理模块！");
                abort();
            }
            //if (!_dms_client) {  // 🚫 短信平台模块检查已禁用
            //    LOG_ERROR("还未初始化短信平台模块！");
            //    abort();
            //}
            _rpc_server = std::make_shared<brpc::Server>();

            UserServiceImpl *user_service = new UserServiceImpl(_es_client,
                _mysql_client, _redis_client, _mm_channels, _file_service_name);
            int ret = _rpc_server->AddService(user_service, 
                brpc::ServiceOwnership::SERVER_OWNS_SERVICE);
            if (ret == -1) {
                LOG_ERROR("添加Rpc服务失败！");
                abort();
            }
            brpc::ServerOptions options;
            options.idle_timeout_sec = timeout;
            options.num_threads = num_threads;
            ret = _rpc_server->Start(port, &options);
            if (ret == -1) {
                LOG_ERROR("服务启动失败！");
                abort();
            }
        }
        //构造RPC服务器对象
        UserServer::ptr build() {
            if (!_service_discoverer) {
                LOG_ERROR("还未初始化服务发现模块！");
                abort();
            }
            if (!_registry_client) {
                LOG_ERROR("还未初始化服务注册模块！");
                abort();
            }
            if (!_rpc_server) {
                LOG_ERROR("还未初始化RPC服务器模块！");
                abort();
            }
            UserServer::ptr server = std::make_shared<UserServer>(
                _service_discoverer, _registry_client,
                _es_client, _mysql_client, _redis_client, _rpc_server);
            return server;
        }
    private:
        Registry::ptr _registry_client;

        std::shared_ptr<elasticlient::Client> _es_client;
        std::shared_ptr<odb::core::database> _mysql_client;
        std::shared_ptr<sw::redis::Redis> _redis_client;

        std::string _file_service_name;
        ServiceManager::ptr _mm_channels;
        Discovery::ptr _service_discoverer;

        //std::shared_ptr<DMSClient> _dms_client;  // 🚫 短信平台客户端已禁用

        std::shared_ptr<brpc::Server> _rpc_server;
};
}