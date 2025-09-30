/**
 * @file transmite_server.hpp
 * @brief 消息转发子服务实现
 * @details 基于brpc框架实现的消息转发微服务，负责处理聊天消息的转发逻辑
 *          包括获取发送者信息、查找会话成员、发布消息到队列等核心功能
 */
#include <brpc/server.h>        // brpc RPC框架服务端
#include <butil/logging.h>      // brpc日志模块

#include "etcd.hpp"             // 服务注册发现模块
#include "logger.hpp"           // 日志系统封装
#include "rabbitmq.hpp"         // RabbitMQ消息队列客户端
#include "channel.hpp"          // 服务通信信道管理
#include "utils.hpp"            // 通用工具函数
#include "mysql_chat_session_member.hpp" // 聊天会话成员表DAO

#include "base.pb.h"            // 基础protobuf定义
#include "user.pb.h"            // 用户服务protobuf定义  
#include "transmite.pb.h"       // 消息转发服务protobuf定义

namespace bite_im{

/**
 * @class TransmiteServiceImpl
 * @brief 消息转发服务RPC实现类
 * @details 继承自MsgTransmitService，实现消息转发的核心业务逻辑
 *          负责处理客户端的消息转发请求，协调各个子服务完成消息传递
 */
class TransmiteServiceImpl : public bite_im::MsgTransmitService {
    public:
        /**
         * @brief 构造函数 - 初始化消息转发服务
         * @param user_service_name 用户服务名称，用于服务发现
         * @param channels 服务通信信道管理器，管理与其他微服务的连接
         * @param mysql_client MySQL数据库连接客户端
         * @param exchange_name RabbitMQ交换机名称
         * @param routing_key 消息队列路由键
         * @param mq_client RabbitMQ消息队列客户端
         */
        TransmiteServiceImpl(const std::string &user_service_name,
            const ServiceManager::ptr &channels,
            const std::shared_ptr<odb::core::database> &mysql_client,
            const std::string &exchange_name,
            const std::string &routing_key,
            const MQClient::ptr &mq_client):
            _user_service_name(user_service_name),
            _mm_channels(channels),
            _mysql_session_member_table(std::make_shared<ChatSessionMemeberTable>(mysql_client)),
            _exchange_name(exchange_name),
            _routing_key(routing_key),
            _mq_client(mq_client){}
        
        /**
         * @brief 析构函数
         */
        ~TransmiteServiceImpl(){}
        /**
         * @brief 🎯 获取消息转发目标 - 核心消息转发处理方法
         * @details 处理新消息转发请求的完整流程：
         *          1. 📋 解析请求参数（用户ID、会话ID、消息内容）
         *          2. 👤 调用用户服务获取发送者信息
         *          3. 📦 组织完整的消息对象（ID、时间戳、发送者、内容）
         *          4. 🔍 查询会话成员列表作为转发目标
         *          5. 📮 将消息发布到消息队列供持久化
         *          6. ✅ 返回转发目标列表和完整消息信息
         * 
         * @param controller RPC控制器
         * @param request 新消息请求，包含用户ID、会话ID、消息内容
         * @param response 转发目标响应，返回目标用户列表和完整消息
         * @param done RPC完成回调
         */
        void GetTransmitTarget(google::protobuf::RpcController* controller,
                       const ::bite_im::NewMessageReq* request,
                       ::bite_im::GetTransmitTargetRsp* response,
                       ::google::protobuf::Closure* done) override {
            // 🔐 自动管理RPC生命周期
            brpc::ClosureGuard rpc_guard(done);
            
            // 🚨 错误响应lambda函数 - 统一的错误处理
            auto err_response = [this, response](const std::string &rid, 
                const std::string &errmsg) -> void {
                response->set_request_id(rid);
                response->set_success(false);
                response->set_errmsg(errmsg);
                return;
            };
            
            // 📋 1. 从请求中提取关键信息
            std::string rid = request->request_id();        // 🆔 请求ID
            std::string uid = request->user_id();          // 👤 发送者用户ID
            std::string chat_ssid = request->chat_session_id(); // 💬 会话ID
            const MessageContent &content = request->message(); // 📝 消息内容
            // 👤 2. 调用用户服务获取发送者详细信息
            auto channel = _mm_channels->choose(_user_service_name);
            if (!channel) {
                LOG_ERROR("{}-{} 没有可供访问的用户子服务节点！", rid, _user_service_name);
                return err_response(rid, "没有可供访问的用户子服务节点！");
            }
            
            // 🌐 创建用户服务RPC客户端并发起调用
            UserService_Stub stub(channel.get());
            GetUserInfoReq req;
            GetUserInfoRsp rsp;
            req.set_request_id(rid);
            req.set_user_id(uid);
            brpc::Controller cntl;
            stub.GetUserInfo(&cntl, &req, &rsp, nullptr);
            
            // ❌ 检查用户服务调用结果
            if (cntl.Failed() == true || rsp.success() == false) {
                LOG_ERROR("{} - 用户子服务调用失败：{}！", request->request_id(), cntl.ErrorText());
                return err_response(request->request_id(), "用户子服务调用失败!");
            }
            // 📦 3. 组织完整的消息对象
            MessageInfo message;
            message.set_message_id(uuid());                     // 🆔 生成唯一消息ID
            message.set_chat_session_id(chat_ssid);            // 💬 设置会话ID
            message.set_timestamp(time(nullptr));              // ⏰ 设置当前时间戳
            message.mutable_sender()->CopyFrom(rsp.user_info()); // 👤 复制发送者信息
            message.mutable_message()->CopyFrom(content);       // 📝 复制消息内容
            
            // 🔍 4. 获取消息转发目标用户列表（会话中的所有成员）
            auto target_list = _mysql_session_member_table->members(chat_ssid);
            
            // 📮 5. 将完整消息发布到消息队列，供消息存储服务持久化
            bool ret = _mq_client->publish(_exchange_name, message.SerializeAsString(), _routing_key);
            if (ret == false) {
                LOG_ERROR("{} - 持久化消息发布失败：{}！", request->request_id(), cntl.ErrorText());
                return err_response(request->request_id(), "持久化消息发布失败：!");
            }
            
            // ✅ 6. 组织成功响应
            response->set_request_id(rid);                      // 🆔 设置请求ID
            response->set_success(true);                        // ✅ 标记成功
            response->mutable_message()->CopyFrom(message);     // 📦 返回完整消息
            
            // 👥 添加所有转发目标用户ID到响应中
            for (const auto &id : target_list) {
                response->add_target_id_list(id);
            }
        }
        
    private:
        // 🌐 用户服务调用相关组件
        std::string _user_service_name;                    // 👤 用户服务名称，用于服务发现
        ServiceManager::ptr _mm_channels;                  // 📡 服务通信信道管理器

        // 🗄️ 数据库操作组件
        ChatSessionMemeberTable::ptr _mysql_session_member_table; // 💬 聊天会话成员表DAO

        // 📮 消息队列组件
        std::string _exchange_name;                        // 🔗 RabbitMQ交换机名称
        std::string _routing_key;                          // 🗝️ 消息路由键
        MQClient::ptr _mq_client;                         // 📬 消息队列客户端
};

/**
 * @class TransmiteServer  
 * @brief 消息转发服务器包装类
 * @details 封装消息转发服务的完整服务器实例，管理服务生命周期
 *          集成服务发现、注册、数据库连接等核心组件
 */
class TransmiteServer {
    public:
        using ptr = std::shared_ptr<TransmiteServer>;
        
        /**
         * @brief 构造函数 - 初始化消息转发服务器
         * @param mysql_client MySQL数据库连接客户端
         * @param discovery_client 服务发现客户端，用于发现其他微服务
         * @param registry_client 服务注册客户端，用于向注册中心注册自己
         * @param server brpc服务器实例
         */
        TransmiteServer(
            const std::shared_ptr<odb::core::database> &mysql_client,
            const Discovery::ptr discovery_client,
            const Registry::ptr &registry_client,
            const std::shared_ptr<brpc::Server> &server):
            _service_discoverer(discovery_client),
            _registry_client(registry_client),
            _mysql_client(mysql_client),
            _rpc_server(server){}
            
        /**
         * @brief 析构函数
         */
        ~TransmiteServer(){}
        
        /**
         * @brief 🚀 启动消息转发服务器
         * @details 启动RPC服务器并保持运行，直到收到退出信号
         */
        void start() {
            _rpc_server->RunUntilAskedToQuit();
        }
        
    private:
        Discovery::ptr _service_discoverer;                    // 🔍 服务发现客户端
        Registry::ptr _registry_client;                        // 📝 服务注册客户端  
        std::shared_ptr<odb::core::database> _mysql_client;    // 🗄️ MySQL数据库客户端
        std::shared_ptr<brpc::Server> _rpc_server;            // 🌐 brpc RPC服务器实例
};

/**
 * @class TransmiteServerBuilder
 * @brief 消息转发服务器建造者类
 * @details 使用建造者模式逐步构建消息转发服务器的各个组件
 *          包括数据库连接、服务发现/注册、消息队列、RPC服务器等
 */
class TransmiteServerBuilder {
    public:
        /**
         * @brief 🗄️ 构造MySQL数据库客户端对象
         * @details 创建ODB数据库连接池，用于访问聊天会话成员等数据
         * @param user 数据库用户名
         * @param pswd 数据库密码  
         * @param host 数据库主机地址
         * @param db 数据库名称
         * @param cset 字符集（如utf8）
         * @param port 数据库端口
         * @param conn_pool_count 连接池大小
         */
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
        
        /**
         * @brief 🔍 构造服务发现客户端和信道管理对象
         * @details 初始化服务发现机制，监听其他微服务（如用户服务）的上下线状态
         *          设置服务上线和下线的回调处理函数
         * @param reg_host 注册中心主机地址（etcd）
         * @param base_service_name 基础服务名称前缀
         * @param user_service_name 用户服务的完整名称
         */
        void make_discovery_object(const std::string &reg_host,
            const std::string &base_service_name,
            const std::string &user_service_name) {
            _user_service_name = user_service_name;
            
            // 📡 创建服务信道管理器
            _mm_channels = std::make_shared<ServiceManager>();
            _mm_channels->declared(user_service_name);
            LOG_DEBUG("设置用户子服务为需添加管理的子服务：{}", user_service_name);
            
            // 🔗 设置服务上下线回调函数
            auto put_cb = std::bind(&ServiceManager::onServiceOnline, _mm_channels.get(), std::placeholders::_1, std::placeholders::_2);
            auto del_cb = std::bind(&ServiceManager::onServiceOffline, _mm_channels.get(), std::placeholders::_1, std::placeholders::_2);
            
            // 🎯 创建服务发现客户端
            _service_discoverer = std::make_shared<Discovery>(reg_host, base_service_name, put_cb, del_cb);
        }
        
        /**
         * @brief 📝 构造服务注册客户端对象
         * @details 创建服务注册客户端，将当前消息转发服务注册到etcd注册中心
         *          使其能被其他服务发现和调用
         * @param reg_host 注册中心主机地址（etcd）
         * @param service_name 当前服务的注册名称
         * @param access_host 当前服务的访问地址（供其他服务调用）
         */
        void make_registry_object(const std::string &reg_host,
            const std::string &service_name,
            const std::string &access_host) {
            _registry_client = std::make_shared<Registry>(reg_host);
            _registry_client->registry(service_name, access_host);
        }
        
        /**
         * @brief 📮 构造RabbitMQ消息队列客户端对象
         * @details 初始化消息队列连接，声明交换机、队列和绑定关系
         *          用于将消息发布到队列供消息存储服务处理
         * @param user RabbitMQ用户名
         * @param passwd RabbitMQ密码
         * @param host RabbitMQ服务器地址
         * @param exchange_name 交换机名称
         * @param queue_name 队列名称  
         * @param binding_key 绑定键（路由键）
         */
        void make_mq_object(const std::string &user, 
            const std::string &passwd,
            const std::string &host,
            const std::string &exchange_name,
            const std::string &queue_name,
            const std::string &binding_key) {
            _routing_key = binding_key;
            _exchange_name = exchange_name;
            _mq_client = std::make_shared<MQClient>(user, passwd, host);
            _mq_client->declareComponents(exchange_name, queue_name, binding_key);
        }
        
        /**
         * @brief 🌐 构造并启动RPC服务器对象
         * @details 创建brpc服务器，添加消息转发服务实现，配置服务器参数并启动
         *          在启动前会检查所有依赖组件是否已正确初始化
         * @param port 服务器监听端口
         * @param timeout 连接空闲超时时间（秒）
         * @param num_threads 服务器工作线程数
         */
        void make_rpc_server(uint16_t port, int32_t timeout, uint8_t num_threads) {
            // ✅ 检查依赖组件是否已初始化
            if (!_mq_client) {
                LOG_ERROR("还未初始化消息队列客户端模块！");
                abort();
            }
            if (!_mm_channels) {
                LOG_ERROR("还未初始化信道管理模块！");
                abort();
            }
            if (!_mysql_client) {
                LOG_ERROR("还未初始化Mysql数据库模块！");
                abort();
            }

            // 🎯 创建brpc服务器实例
            _rpc_server = std::make_shared<brpc::Server>();

            // 🔧 创建消息转发服务实现并添加到服务器
            TransmiteServiceImpl *transmite_service = new TransmiteServiceImpl(
                _user_service_name, _mm_channels, _mysql_client, _exchange_name, _routing_key, _mq_client);

            int ret = _rpc_server->AddService(transmite_service, 
                brpc::ServiceOwnership::SERVER_OWNS_SERVICE);
            if (ret == -1) {
                LOG_ERROR("添加Rpc服务失败！");
                abort();
            }
            
            // ⚙️ 配置服务器选项并启动
            brpc::ServerOptions options;
            options.idle_timeout_sec = timeout;     // 设置连接空闲超时
            options.num_threads = num_threads;      // 设置工作线程数
            ret = _rpc_server->Start(port, &options);
            if (ret == -1) {
                LOG_ERROR("服务启动失败！");
                abort();
            }
        }
        
        /**
         * @brief 🏗️ 构建最终的消息转发服务器实例
         * @details 检查所有组件是否已正确初始化，然后创建TransmiteServer实例
         *          这是建造者模式的最后一步，返回完整可用的服务器对象
         * @return TransmiteServer::ptr 完整的消息转发服务器智能指针
         */
        TransmiteServer::ptr build() {
            // ✅ 最终检查所有必需组件是否已初始化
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
            
            // 🎯 创建完整的消息转发服务器实例
            TransmiteServer::ptr server = std::make_shared<TransmiteServer>(
                _mysql_client, _service_discoverer, _registry_client, _rpc_server);
            return server;
        }
        
    private:
        // 🌐 服务发现相关组件
        std::string _user_service_name;                        // 👤 用户服务名称
        ServiceManager::ptr _mm_channels;                      // 📡 服务信道管理器
        Discovery::ptr _service_discoverer;                    // 🔍 服务发现客户端
        
        // 📮 消息队列相关组件
        std::string _routing_key;                              // 🗝️ 消息路由键
        std::string _exchange_name;                            // 🔗 交换机名称
        MQClient::ptr _mq_client;                             // 📬 消息队列客户端

        // 🏗️ 服务器核心组件
        Registry::ptr _registry_client;                        // 📝 服务注册客户端
        std::shared_ptr<odb::core::database> _mysql_client;    // 🗄️ MySQL数据库客户端
        std::shared_ptr<brpc::Server> _rpc_server;            // 🌐 brpc RPC服务器
};
}