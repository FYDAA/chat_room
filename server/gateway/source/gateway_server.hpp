/**
 * @file gateway_server.hpp
 * @brief 网关服务器核心实现 - 聊天系统的统一API网关
 * 
 * 本文件实现了聊天系统的API Gateway，作为所有客户端请求的统一入口。
 * 主要功能包括：
 * 
 * 🌐 **双协议支持**
 * - HTTP/HTTPS：用于RESTful API调用（用户管理、好友管理、消息操作等）
 * - WebSocket：用于实时通信（消息推送、通知、连接保活等）
 * 
 * 🔐 **统一认证与鉴权**
 * - 基于Redis的会话管理
 * - 统一的用户身份验证
 * - 请求权限控制
 * 
 * 🚀 **微服务代理**
 * - 请求路由与负载均衡
 * - 服务发现与健康检查
 * - 跨服务通信协调
 * 
 * 📨 **实时通知系统**
 * - WebSocket长连接管理
 * - 好友申请/处理通知
 * - 消息实时推送
 * - 会话创建通知
 * 
 * 🏗️ **系统架构特点**
 * - 使用Builder模式构建服务器
 * - 基于WebSocketPP和httplib库
 * - 支持高并发处理
 * - 线程安全设计
 * 
 * ⚠️ **功能范围说明**
 * - ✅ 核心聊天功能完整支持（用户注册登录、好友管理、消息存储、文件传输）
 * - 🎯 专注于基于用户名的聊天系统，提供完整的即时通讯能力
 * 
 * @author 系统架构组
 * @date 2024
 */

#include "data_redis.hpp"      // redis数据管理客户端封装
#include "etcd.hpp"     // 服务注册模块封装
#include "logger.hpp"   // 日志模块封装
#include "channel.hpp"  // 信道管理模块封装

#include "user.pb.h"  // protobuf框架代码
#include "base.pb.h"  // protobuf框架代码
#include "file.pb.h"  // protobuf框架代码
#include "friend.pb.h"  // protobuf框架代码
#include "gateway.pb.h"  // protobuf框架代码
#include "message.pb.h"  // protobuf框架代码
#include "speech.pb.h"  // protobuf框架代码
#include "transmite.pb.h"  // protobuf框架代码
#include "notify.pb.h"  // protobuf框架代码

#include <websocketpp/config/asio_no_tls.hpp>
#include <websocketpp/server.hpp>
#include "httplib.h"
#include "connection.hpp"  // WebSocket连接管理

namespace bite_im{
    // ========================================
    // 用户管理相关API路径定义
    // ========================================
    
    /** @brief 获取手机短信验证码 - 用于手机号注册和登录 */
    #define GET_PHONE_VERIFY_CODE   "/service/user/get_phone_verify_code"
    
    /** @brief 用户名注册 - 基于用户名+密码的注册方式 */
    #define USERNAME_REGISTER       "/service/user/username_register"
    
    /** @brief 用户名登录 - 基于用户名+密码的登录方式 */
    #define USERNAME_LOGIN          "/service/user/username_login"
    
    /** @brief 手机号注册 - 基于手机号+验证码的注册方式 */
    #define PHONE_REGISTER          "/service/user/phone_register"
    
    /** @brief 手机号登录 - 基于手机号+验证码的登录方式 */
    #define PHONE_LOGIN             "/service/user/phone_login"
    
    /** @brief 获取用户信息 - 查询用户详细资料 */
    #define GET_USERINFO            "/service/user/get_user_info"
    
    /** @brief 设置用户头像 - 更新用户头像信息 */
    #define SET_USER_AVATAR         "/service/user/set_avatar"
    
    /** @brief 设置用户昵称 - 更新用户显示名称 */
    #define SET_USER_NICKNAME       "/service/user/set_nickname"
    
    /** @brief 设置用户个性签名 - 更新用户描述信息 */
    #define SET_USER_DESC           "/service/user/set_description"
    
    /** @brief 设置用户手机号 - 更新或绑定手机号 */
    #define SET_USER_PHONE          "/service/user/set_phone"
    
    // ========================================
    // 好友管理相关API路径定义
    // ========================================
    
    /** @brief 获取好友列表 - 查询当前用户的所有好友 */
    #define FRIEND_GET_LIST         "/service/friend/get_friend_list"
    
    /** @brief 发送好友申请 - 向其他用户发起好友请求 */
    #define FRIEND_APPLY            "/service/friend/add_friend_apply"
    
    /** @brief 处理好友申请 - 同意或拒绝好友请求 */
    #define FRIEND_APPLY_PROCESS    "/service/friend/add_friend_process"
    
    /** @brief 删除好友关系 - 移除好友关系 */
    #define FRIEND_REMOVE           "/service/friend/remove_friend"
    
    /** @brief 搜索用户 - 根据昵称等信息搜索用户 */
    #define FRIEND_SEARCH           "/service/friend/search_friend"
    
    /** @brief 获取待处理好友申请列表 - 查询收到的好友申请 */
    #define FRIEND_GET_PENDING_EV   "/service/friend/get_pending_friend_events"
    
    // ========================================
    // 聊天会话管理相关API路径定义
    // ========================================
    
    /** @brief 获取聊天会话列表 - 查询用户参与的所有聊天会话 */
    #define CSS_GET_LIST            "/service/friend/get_chat_session_list"
    
    /** @brief 创建聊天会话 - 创建群聊或单聊会话 */
    #define CSS_CREATE              "/service/friend/create_chat_session"
    
    /** @brief 获取会话成员列表 - 查询聊天会话的所有成员 */
    #define CSS_GET_MEMBER          "/service/friend/get_chat_session_member"
    
    // ========================================
    // 消息存储管理相关API路径定义
    // ========================================
    
    /** @brief 获取历史消息 - 分页查询指定时间范围的消息 */
    #define MSG_GET_RANGE           "/service/message_storage/get_history"
    
    /** @brief 获取最近消息 - 查询会话的最新消息列表 */
    #define MSG_GET_RECENT          "/service/message_storage/get_recent"
    
    /** @brief 关键字搜索消息 - 基于内容检索历史消息 */
    #define MSG_KEY_SEARCH          "/service/message_storage/search_history"
    
    /** @brief 发送新消息 - 发送文本、图片、文件、语音等消息 */
    #define NEW_MESSAGE             "/service/message_transmit/new_message"
    
    // ========================================
    // 文件存储管理相关API路径定义
    // ========================================
    
    /** @brief 下载单个文件 - 获取指定文件内容 */
    #define FILE_GET_SINGLE         "/service/file/get_single_file"
    
    /** @brief 批量下载文件 - 获取多个文件内容 */
    #define FILE_GET_MULTI          "/service/file/get_multi_file"
    
    /** @brief 上传单个文件 - 存储单个文件（头像、图片、文档等） */
    #define FILE_PUT_SINGLE         "/service/file/put_single_file"
    
    /** @brief 批量上传文件 - 存储多个文件 */
    #define FILE_PUT_MULTI          "/service/file/put_multi_file"
    
    // ========================================
    // 语音识别服务相关API路径定义
    // ========================================
    
    /** @brief 语音识别转文字 - 将语音消息转换为文本（辅助聊天功能） */
    #define SPEECH_RECOGNITION      "/service/speech/recognition"
    /**
     * @class GatewayServer
     * @brief 网关服务器核心类 - 聊天系统的统一访问入口
     * 
     * GatewayServer是整个聊天系统的API网关，负责：
     * 1. 🌐 HTTP/WebSocket双协议服务
     * 2. 🔐 统一身份认证与会话管理
     * 3. 🚀 微服务请求路由与代理
     * 4. 📨 实时消息推送与通知
     * 5. 🛡️ 请求验证与权限控制
     * 
     * **设计模式：** 
     * - API Gateway模式：统一外部访问入口
     * - 代理模式：转发请求到后端微服务
     * - 观察者模式：WebSocket连接事件处理
     * 
     * **技术栈：**
     * - WebSocketPP：WebSocket长连接管理
     * - httplib：HTTP服务器实现
     * - Redis：会话状态缓存
     * - Protobuf：服务间通信协议
     * - BRPC：微服务RPC调用
     */
    class GatewayServer {
        public:
            /** @brief GatewayServer智能指针类型定义，便于内存管理 */
            using ptr = std::shared_ptr<GatewayServer>;
            
            /**
             * @brief GatewayServer构造函数
             * 
             * 初始化网关服务器，包括WebSocket服务器、HTTP服务器及所有路由配置。
             * 这个构造函数会：
             * 1. 初始化Redis会话管理和状态管理
             * 2. 配置WebSocket服务器（连接事件、消息处理、保活机制）
             * 3. 设置所有HTTP API路由（用户、好友、消息、文件、语音等）
             * 4. 启动HTTP服务器线程
             * 
             * @param websocket_port WebSocket服务器监听端口
             * @param http_port HTTP服务器监听端口
             * @param redis_client Redis客户端，用于会话和状态管理
             * @param channels 服务管理器，用于微服务发现和负载均衡
             * @param service_discoverer 服务发现客户端，用于监控服务上下线
             * @param user_service_name 用户服务名称（用于服务发现）
             * @param file_service_name 文件服务名称（用于服务发现）
             * @param speech_service_name 语音识别服务名称（用于服务发现）
             * @param message_service_name 消息存储服务名称（用于服务发现）
             * @param transmite_service_name 消息转发服务名称（用于服务发现）
             * @param friend_service_name 好友管理服务名称（用于服务发现）
             * 
             * @note 构造完成后需要调用start()方法启动WebSocket服务器
             */
            GatewayServer(
                int websocket_port,
                int http_port,
                const std::shared_ptr<sw::redis::Redis> &redis_client,
                const ServiceManager::ptr &channels,
                const Discovery::ptr &service_discoverer,
                const std::string user_service_name,
                const std::string file_service_name,
                const std::string speech_service_name,
                const std::string message_service_name,
                const std::string transmite_service_name,
                const std::string friend_service_name)
                // 初始化Redis相关组件
                :_redis_session(std::make_shared<Session>(redis_client)),    // 会话管理：用户登录状态、会话ID管理
                _redis_status(std::make_shared<Status>(redis_client)),       // 状态管理：用户在线状态缓存
                // 初始化微服务相关组件
                _mm_channels(channels),                    // 服务管理器：负载均衡和服务调用
                _service_discoverer(service_discoverer),  // 服务发现：监控微服务上下线
                // 保存各微服务名称（用于服务发现和路由）
                _user_service_name(user_service_name),
                _file_service_name(file_service_name),
                _speech_service_name(speech_service_name),
                _message_service_name(message_service_name),
                _transmite_service_name(transmite_service_name),
                _friend_service_name(friend_service_name),
                // 初始化WebSocket长连接管理器
                _connections(std::make_shared<Connection>()){
                
                // ========================================
                // WebSocket服务器配置
                // ========================================
                
                // 禁用WebSocket访问日志（减少日志噪音）
                _ws_server.set_access_channels(websocketpp::log::alevel::none);
                
                // 初始化ASIO事件循环（异步IO处理）
                _ws_server.init_asio();
                
                // 设置WebSocket连接建立事件处理器
                _ws_server.set_open_handler(std::bind(&GatewayServer::onOpen, this, std::placeholders::_1));
                
                // 设置WebSocket连接断开事件处理器（负责清理会话和状态信息）
                _ws_server.set_close_handler(std::bind(&GatewayServer::onClose, this, std::placeholders::_1));
                
                // 设置WebSocket消息接收事件处理器（用于身份验证和连接管理）
                auto wscb = std::bind(&GatewayServer::onMessage, this, 
                    std::placeholders::_1, std::placeholders::_2);
                _ws_server.set_message_handler(wscb);
                
                // 启用地址重用（避免端口占用问题）
                _ws_server.set_reuse_addr(true);
                
                // 绑定WebSocket监听端口
                _ws_server.listen(websocket_port);
                
                // 开始接受WebSocket连接
                _ws_server.start_accept();

                // ========================================
                // HTTP API路由配置 - 用户管理相关接口
                // ========================================
                
                // 手机验证码相关API（用于手机号注册和登录）
                _http_server.Post(GET_PHONE_VERIFY_CODE  , (httplib::Server::Handler)std::bind(&GatewayServer::GetPhoneVerifyCode         , this, std::placeholders::_1, std::placeholders::_2));
                
                // 用户注册API（支持用户名和手机号两种方式）
                _http_server.Post(USERNAME_REGISTER      , (httplib::Server::Handler)std::bind(&GatewayServer::UserRegister               , this, std::placeholders::_1, std::placeholders::_2));
                _http_server.Post(PHONE_REGISTER         , (httplib::Server::Handler)std::bind(&GatewayServer::PhoneRegister              , this, std::placeholders::_1, std::placeholders::_2));
                
                // 用户登录API（支持用户名+密码和手机号+验证码两种方式）
                _http_server.Post(USERNAME_LOGIN         , (httplib::Server::Handler)std::bind(&GatewayServer::UserLogin                  , this, std::placeholders::_1, std::placeholders::_2));
                _http_server.Post(PHONE_LOGIN            , (httplib::Server::Handler)std::bind(&GatewayServer::PhoneLogin                 , this, std::placeholders::_1, std::placeholders::_2));
                
                // 用户信息管理API
                _http_server.Post(GET_USERINFO           , (httplib::Server::Handler)std::bind(&GatewayServer::GetUserInfo                , this, std::placeholders::_1, std::placeholders::_2));
                _http_server.Post(SET_USER_AVATAR        , (httplib::Server::Handler)std::bind(&GatewayServer::SetUserAvatar              , this, std::placeholders::_1, std::placeholders::_2));
                _http_server.Post(SET_USER_NICKNAME      , (httplib::Server::Handler)std::bind(&GatewayServer::SetUserNickname            , this, std::placeholders::_1, std::placeholders::_2));
                _http_server.Post(SET_USER_DESC          , (httplib::Server::Handler)std::bind(&GatewayServer::SetUserDescription         , this, std::placeholders::_1, std::placeholders::_2));
                _http_server.Post(SET_USER_PHONE         , (httplib::Server::Handler)std::bind(&GatewayServer::SetUserPhoneNumber         , this, std::placeholders::_1, std::placeholders::_2));
                // ========================================
                // HTTP API路由配置 - 好友管理相关接口
                // ========================================
                
                // 好友基础操作API
                _http_server.Post(FRIEND_GET_LIST        , (httplib::Server::Handler)std::bind(&GatewayServer::GetFriendList              , this, std::placeholders::_1, std::placeholders::_2));
                _http_server.Post(FRIEND_SEARCH          , (httplib::Server::Handler)std::bind(&GatewayServer::FriendSearch               , this, std::placeholders::_1, std::placeholders::_2));
                _http_server.Post(FRIEND_REMOVE          , (httplib::Server::Handler)std::bind(&GatewayServer::FriendRemove               , this, std::placeholders::_1, std::placeholders::_2));
                
                // 好友申请流程API（申请 -> 处理 -> 通知）
                _http_server.Post(FRIEND_APPLY           , (httplib::Server::Handler)std::bind(&GatewayServer::FriendAdd                  , this, std::placeholders::_1, std::placeholders::_2));
                _http_server.Post(FRIEND_APPLY_PROCESS   , (httplib::Server::Handler)std::bind(&GatewayServer::FriendAddProcess           , this, std::placeholders::_1, std::placeholders::_2));
                _http_server.Post(FRIEND_GET_PENDING_EV  , (httplib::Server::Handler)std::bind(&GatewayServer::GetPendingFriendEventList  , this, std::placeholders::_1, std::placeholders::_2));
                
                // ========================================
                // HTTP API路由配置 - 聊天会话管理接口
                // ========================================
                
                _http_server.Post(CSS_GET_LIST           , (httplib::Server::Handler)std::bind(&GatewayServer::GetChatSessionList         , this, std::placeholders::_1, std::placeholders::_2));
                _http_server.Post(CSS_CREATE             , (httplib::Server::Handler)std::bind(&GatewayServer::ChatSessionCreate          , this, std::placeholders::_1, std::placeholders::_2));
                _http_server.Post(CSS_GET_MEMBER         , (httplib::Server::Handler)std::bind(&GatewayServer::GetChatSessionMember       , this, std::placeholders::_1, std::placeholders::_2));
                
                // ========================================
                // HTTP API路由配置 - 消息存储与传输接口
                // ========================================
                
                // 消息历史查询API
                _http_server.Post(MSG_GET_RANGE          , (httplib::Server::Handler)std::bind(&GatewayServer::GetHistoryMsg              , this, std::placeholders::_1, std::placeholders::_2));
                _http_server.Post(MSG_GET_RECENT         , (httplib::Server::Handler)std::bind(&GatewayServer::GetRecentMsg               , this, std::placeholders::_1, std::placeholders::_2));
                _http_server.Post(MSG_KEY_SEARCH         , (httplib::Server::Handler)std::bind(&GatewayServer::MsgSearch                  , this, std::placeholders::_1, std::placeholders::_2));
                
                // 消息发送API（支持文本、图片、文件、语音等多种消息类型）
                _http_server.Post(NEW_MESSAGE            , (httplib::Server::Handler)std::bind(&GatewayServer::NewMessage                 , this, std::placeholders::_1, std::placeholders::_2));
                
                // ========================================
                // HTTP API路由配置 - 文件存储管理接口
                // ========================================
                
                // 文件下载API
                _http_server.Post(FILE_GET_SINGLE        , (httplib::Server::Handler)std::bind(&GatewayServer::GetSingleFile              , this, std::placeholders::_1, std::placeholders::_2));
                _http_server.Post(FILE_GET_MULTI         , (httplib::Server::Handler)std::bind(&GatewayServer::GetMultiFile               , this, std::placeholders::_1, std::placeholders::_2));
                
                // 文件上传API
                _http_server.Post(FILE_PUT_SINGLE        , (httplib::Server::Handler)std::bind(&GatewayServer::PutSingleFile              , this, std::placeholders::_1, std::placeholders::_2));
                _http_server.Post(FILE_PUT_MULTI         , (httplib::Server::Handler)std::bind(&GatewayServer::PutMultiFile               , this, std::placeholders::_1, std::placeholders::_2));
                
                // ========================================
                // HTTP API路由配置 - 语音识别服务接口
                // ========================================
                
                // 语音转文字API（辅助聊天功能）
                _http_server.Post(SPEECH_RECOGNITION     , (httplib::Server::Handler)std::bind(&GatewayServer::SpeechRecognition          , this, std::placeholders::_1, std::placeholders::_2));
                // ========================================
                // HTTP服务器启动
                // ========================================
                
                // 在独立线程中启动HTTP服务器（非阻塞方式）
                _http_thread = std::thread([this, http_port](){
                    // 监听所有网络接口的HTTP端口
                    _http_server.listen("0.0.0.0", http_port);
                });
                
                // 分离HTTP服务器线程，使其独立运行
                _http_thread.detach();
            }
            
            /**
             * @brief 启动网关服务器
             * 
             * 启动WebSocket服务器的事件循环，开始处理WebSocket连接和消息。
             * 这个方法会阻塞当前线程，直到服务器停止运行。
             * 
             * @note 在调用此方法之前，HTTP服务器已经在构造函数中启动
             * @note 这个方法应该在主线程中调用，且只能调用一次
             */
        void start() {
            _ws_server.run();
        }
        private:
            // ========================================
            // WebSocket事件处理方法
            // ========================================
            
            /**
             * @brief WebSocket连接建立事件处理器
             * 
             * 当客户端成功建立WebSocket连接时被调用。此时只是物理连接建立，
             * 用户身份验证将在接收到第一条消息时进行。
             * 
             * @param hdl WebSocket连接句柄
             * 
             * @note 连接建立后，客户端需要发送身份认证消息（包含session_id）
             * @note 只有通过身份验证的连接才会被加入到连接管理器中
             */
            void onOpen(websocketpp::connection_hdl hdl) {
                LOG_DEBUG("websocket长连接建立成功 {}", (size_t)_ws_server.get_con_from_hdl(hdl).get());
            }
            
            /**
             * @brief WebSocket连接断开事件处理器
             * 
             * 当WebSocket连接断开时进行完整的清理工作，包括：
             * 1. 清理Redis中的用户会话信息
             * 2. 清理Redis中的用户在线状态
             * 3. 从连接管理器中移除连接记录
             * 
             * 这个清理过程确保用户状态的一致性，避免数据泄露和资源占用。
             * 
             * @param hdl WebSocket连接句柄
             * 
             * @note 如果连接未经过身份验证，清理操作会跳过（因为没有关联的用户信息）
             * @note 清理失败不会影响其他连接的正常运行
             */
            void onClose(websocketpp::connection_hdl hdl) {
                // 0. 通过连接对象获取对应的用户ID与登录会话ID
                auto conn = _ws_server.get_con_from_hdl(hdl);
                std::string uid, ssid;
                bool ret = _connections->client(conn, uid, ssid);
                if (ret == false) {
                    LOG_WARN("长连接断开，未找到长连接对应的客户端信息！");
                    return ;
                }
                
                // 1. 移除Redis中的登录会话信息（会话ID -> 用户ID映射）
                _redis_session->remove(ssid);
                
                // 2. 移除Redis中的用户在线状态信息
                _redis_status->remove(uid);
                
                // 3. 从WebSocket连接管理器中移除连接记录
                _connections->remove(conn);
                
                LOG_DEBUG("{} {} {} 长连接断开，清理缓存数据!", ssid, uid, (size_t)conn.get());
            }
            
            /**
             * @brief WebSocket连接保活机制
             * 
             * 定期向客户端发送ping消息，保持连接活跃状态。
             * 这可以：
             * 1. 检测连接是否仍然有效
             * 2. 防止网络设备（如NAT、防火墙）因超时而关闭连接
             * 3. 及时发现断开的连接
             * 
             * @param conn WebSocket连接智能指针
             * 
             * @note 保活间隔设置为60秒，适合大多数网络环境
             * @note 如果连接状态异常，保活机制会自动停止
             * @note 这是一个递归调用，会持续进行直到连接断开
             */
            void keepAlive(websocketpp::server<websocketpp::config::asio>::connection_ptr conn) {
                // 检查连接状态，如果连接已断开或状态异常则停止保活
                if (!conn || conn->get_state() != websocketpp::session::state::value::open) {
                    LOG_DEBUG("非正常连接状态，结束连接保活");
                    return;
                }
                
                // 发送ping帧到客户端
                conn->ping("");
                
                // 设置60秒后再次执行保活检查（递归调用）
                _ws_server.set_timer(60000, std::bind(&GatewayServer::keepAlive, this, conn));
            }
            /**
             * @brief WebSocket消息接收事件处理器（身份验证）
             * 
             * 处理客户端通过WebSocket发送的第一条身份验证消息。
             * 这个方法实现了WebSocket连接的身份验证流程：
             * 
             * 1. 解析客户端发送的认证请求（包含session_id）
             * 2. 验证会话ID的有效性（查询Redis缓存）
             * 3. 建立用户ID与WebSocket连接的映射关系
             * 4. 启动连接保活机制
             * 
             * 只有通过身份验证的连接才能：
             * - 接收实时消息推送
             * - 接收好友申请通知
             * - 接收会话创建通知
             * 
             * @param hdl WebSocket连接句柄
             * @param msg 客户端发送的消息（应包含ClientAuthenticationReq）
             * 
             * @note 如果身份验证失败，连接会被立即关闭
             * @note 一个连接只需要进行一次身份验证
             * @note 验证成功后，连接会被加入实时通知系统
             */
            void onMessage(websocketpp::connection_hdl hdl, websocketpp::server<websocketpp::config::asio>::message_ptr msg) {
                // 1. 获取长连接对应的连接对象
                auto conn = _ws_server.get_con_from_hdl(hdl);
                
                // 2. 反序列化客户端身份认证请求，提取登录会话ID
                ClientAuthenticationReq request;
                bool ret = request.ParseFromString(msg->get_payload());
                if (ret == false) {
                    LOG_ERROR("长连接身份识别失败：正文反序列化失败！");
                    _ws_server.close(hdl, websocketpp::close::status::unsupported_data, "正文反序列化失败!");
                    return;
                }
                
                // 3. 在Redis会话缓存中查找会话信息（验证session_id有效性）
                std::string ssid = request.session_id();
                auto uid = _redis_session->uid(ssid);
                
                // 4. 会话信息不存在则拒绝连接（可能是会话过期或无效session_id）
                if (!uid) {
                    LOG_ERROR("长连接身份识别失败：未找到会话信息 {}！", ssid);
                    _ws_server.close(hdl, websocketpp::close::status::unsupported_data, "未找到会话信息!");
                    return;
                }
                
                // 5. 会话验证成功，将连接加入管理器（建立用户ID与连接的映射）
                _connections->insert(conn, *uid, ssid);
                LOG_DEBUG("新增长连接管理：{}-{}-{}", ssid, *uid, (size_t)conn.get());
                
                // 6. 启动连接保活机制
                keepAlive(conn);
            }
            // ========================================
            // 用户管理相关HTTP接口实现
            // ========================================
            
            /**
             * @brief 获取手机短信验证码接口
             * 
             * 处理客户端请求手机短信验证码的HTTP请求。这个接口用于：
             * - 手机号注册前的验证码获取
             * - 手机号登录前的验证码获取
             * - 更换手机号时的验证码获取
             * 
             * **处理流程：**
             * 1. 反序列化HTTP请求正文（PhoneVerifyCodeReq）
             * 2. 验证请求参数（手机号格式等）
             * 3. 转发请求到用户服务进行验证码生成和发送
             * 4. 返回处理结果给客户端
             * 
             * **注意事项：**
             * - 这是一个无需身份验证的公开接口
             * - 实际的短信发送由用户服务负责
             * - 需要考虑防刷策略和频率限制
             * 
             * @param request HTTP请求对象，包含手机号等信息
             * @param response HTTP响应对象，返回操作结果
             * 
             * @note 功能说明：这属于现有业务需求的手机号验证功能
             */
            void GetPhoneVerifyCode(const httplib::Request &request, httplib::Response &response) {
                // ❌ 功能已禁用：手机号验证码功能不再使用
                PhoneVerifyCodeReq req;
                PhoneVerifyCodeRsp rsp;
                
                // 直接返回功能未启用的响应
                rsp.set_success(false);
                rsp.set_errmsg("手机号验证码功能已禁用");
                response.set_content(rsp.SerializeAsString(), "application/x-protbuf");
                
                /*
                // === 原始功能实现（已禁用）===
                // 1. 反序列化HTTP请求正文，提取手机号等信息
                auto err_response = [&req, &rsp, &response](const std::string &errmsg) -> void {
                    rsp.set_success(false);
                    rsp.set_errmsg(errmsg);
                    response.set_content(rsp.SerializeAsString(), "application/x-protbuf");
                };
                
                bool ret = req.ParseFromString(request.body);
                if (ret == false) {
                    LOG_ERROR("获取短信验证码请求正文反序列化失败！");
                    return err_response("获取短信验证码请求正文反序列化失败！");
                }
                
                // 2. 通过服务发现选择可用的用户子服务节点
                auto channel = _mm_channels->choose(_user_service_name);
                if (!channel) {
                    LOG_ERROR("{} 未找到可提供业务处理的用户子服务节点！", req.request_id());
                    return err_response("未找到可提供业务处理的用户子服务节点！");
                }
                
                // 3. 创建RPC调用，转发请求到用户服务
                bite_im::UserService_Stub stub(channel.get());
                brpc::Controller cntl;
                stub.GetPhoneVerifyCode(&cntl, &req, &rsp, nullptr);
                if (cntl.Failed()) {
                    LOG_ERROR("{} 用户子服务调用失败！", req.request_id());
                    return err_response("用户子服务调用失败！");
                }
                
                // 4. 将用户服务的响应序列化后返回给客户端
                response.set_content(rsp.SerializeAsString(), "application/x-protbuf");
                */
            }
            /**
             * @brief 用户名注册接口
             * 
             * 处理基于用户名+密码的用户注册请求。这个接口允许用户通过提供：
             * - 用户名（唯一标识）
             * - 密码（经过客户端加密）
             * - 昵称（显示名称）
             * - 其他可选信息（头像、描述等）
             * 
             * **处理流程：**
             * 1. 反序列化注册请求数据
             * 2. 转发到用户服务进行业务处理（用户名唯一性检查、密码加密存储等）
             * 3. 返回注册结果（成功时包含用户ID和基本信息）
             * 
             * **注意事项：**
             * - 这是公开接口，无需预先登录
             * - 用户名在系统中必须唯一
             * - 密码安全性由用户服务负责（加盐hash等）
             * 
             * @param request HTTP请求对象，包含注册信息
             * @param response HTTP响应对象，返回注册结果
             */
            void UserRegister(const httplib::Request &request, httplib::Response &response) {
                // 1. 反序列化HTTP请求正文，提取注册信息
                UserRegisterReq req;
                UserRegisterRsp rsp;
                
                // 定义统一错误响应处理
                auto err_response = [&req, &rsp, &response](const std::string &errmsg) -> void {
                    rsp.set_success(false);
                    rsp.set_errmsg(errmsg);
                    response.set_content(rsp.SerializeAsString(), "application/x-protbuf");
                };
                
                // 解析注册请求数据
                bool ret = req.ParseFromString(request.body);
                if (ret == false) {
                    LOG_ERROR("用户名注册请求正文反序列化失败！");
                    return err_response("用户名注册请求正文反序列化失败！");
                }
                
                // 2. 选择可用的用户子服务节点进行请求转发
                auto channel = _mm_channels->choose(_user_service_name);
                if (!channel) {
                    LOG_ERROR("{} 未找到可提供业务处理的用户子服务节点！", req.request_id());
                    return err_response("未找到可提供业务处理的用户子服务节点！");
                }
                
                // 3. 执行RPC调用，处理用户注册业务逻辑
                bite_im::UserService_Stub stub(channel.get());
                brpc::Controller cntl;
                stub.UserRegister(&cntl, &req, &rsp, nullptr);
                if (cntl.Failed()) {
                    LOG_ERROR("{} 用户子服务调用失败！", req.request_id());
                    return err_response("用户子服务调用失败！");
                }
                
                // 4. 返回注册结果给客户端
                response.set_content(rsp.SerializeAsString(), "application/x-protbuf");
            }
            /**
             * @brief 用户名登录接口
             * 
             * 处理基于用户名+密码的用户登录请求。成功登录后会：
             * - 生成登录会话ID（session_id）
             * - 在Redis中缓存会话信息
             * - 设置用户在线状态
             * - 返回用户基本信息和会话凭证
             * 
             * **处理流程：**
             * 1. 解析登录请求（用户名+密码）
             * 2. 转发到用户服务进行身份验证
             * 3. 验证成功后生成会话信息
             * 4. 返回登录结果和会话凭证
             * 
             * **安全特性：**
             * - 密码验证由用户服务处理
             * - 会话ID具有时效性
             * - 支持多设备登录管理
             * 
             * @param request HTTP请求对象，包含用户名和密码
             * @param response HTTP响应对象，返回登录结果和会话信息
             */
            void UserLogin(const httplib::Request &request, httplib::Response &response) {
                // 1. 反序列化登录请求数据
                UserLoginReq req;
                UserLoginRsp rsp;
                
                auto err_response = [&req, &rsp, &response](const std::string &errmsg) -> void {
                    rsp.set_success(false);
                    rsp.set_errmsg(errmsg);
                    response.set_content(rsp.SerializeAsString(), "application/x-protbuf");
                };
                
                bool ret = req.ParseFromString(request.body);
                if (ret == false) {
                    LOG_ERROR("用户登录请求正文反序列化失败！");
                    return err_response("用户登录请求正文反序列化失败！");
                }
                
                // 2. 转发请求到用户服务进行身份验证
                auto channel = _mm_channels->choose(_user_service_name);
                if (!channel) {
                    LOG_ERROR("{} 未找到可提供业务处理的用户子服务节点！", req.request_id());
                    return err_response("未找到可提供业务处理的用户子服务节点！");
                }
                
                bite_im::UserService_Stub stub(channel.get());
                brpc::Controller cntl;
                stub.UserLogin(&cntl, &req, &rsp, nullptr);
                if (cntl.Failed()) {
                    LOG_ERROR("{} 用户子服务调用失败！", req.request_id());
                    return err_response("用户子服务调用失败！");
                }
                
                // 3. 返回登录结果（包含会话ID和用户信息）
                response.set_content(rsp.SerializeAsString(), "application/x-protbuf");
            }
            /**
             * @brief 手机号注册接口
             * 
             * 处理基于手机号+验证码的用户注册请求。这个接口特点：
             * - 使用手机号作为主要身份标识
             * - 通过短信验证码验证手机号所有权
             * - 注册成功后手机号即为登录凭证
             * - 提供更便捷的注册体验
             * 
             * **处理流程：**
             * 1. 解析注册请求（手机号+验证码+昵称等）
             * 2. 转发到用户服务进行验证码校验和注册处理
             * 3. 验证成功后创建用户账户
             * 4. 返回注册结果和用户信息
             * 
             * **安全特性：**
             * - 验证码有时效性（通常5-10分钟）
             * - 手机号在系统中唯一
             * - 支持注册后直接登录
             * 
             * @param request HTTP请求对象，包含手机号和验证码
             * @param response HTTP响应对象，返回注册结果
             * 
             * @note 功能说明：这属于现有业务需求的手机号注册功能
             */
            void PhoneRegister(const httplib::Request &request, httplib::Response &response) {
                // ❌ 功能已禁用：手机号注册功能不再使用，请使用用户名注册
                PhoneRegisterReq req;
                PhoneRegisterRsp rsp;
                
                // 直接返回功能未启用的响应
                rsp.set_success(false);
                rsp.set_errmsg("手机号注册功能已禁用，请使用用户名注册");
                response.set_content(rsp.SerializeAsString(), "application/x-protbuf");
                
                /*
                // === 原始功能实现（已禁用）===
                // 1. 反序列化手机号注册请求
                auto err_response = [&req, &rsp, &response](const std::string &errmsg) -> void {
                    rsp.set_success(false);
                    rsp.set_errmsg(errmsg);
                    response.set_content(rsp.SerializeAsString(), "application/x-protbuf");
                };
                
                bool ret = req.ParseFromString(request.body);
                if (ret == false) {
                    LOG_ERROR("手机号注册请求正文反序列化失败！");
                    return err_response("手机号注册请求正文反序列化失败！");
                }
                
                // 2. 转发请求到用户服务进行验证码校验和注册处理
                auto channel = _mm_channels->choose(_user_service_name);
                if (!channel) {
                    LOG_ERROR("{} 未找到可提供业务处理的用户子服务节点！", req.request_id());
                    return err_response("未找到可提供业务处理的用户子服务节点！");
                }
                
                bite_im::UserService_Stub stub(channel.get());
                brpc::Controller cntl;
                stub.PhoneRegister(&cntl, &req, &rsp, nullptr);
                if (cntl.Failed()) {
                    LOG_ERROR("{} 用户子服务调用失败！", req.request_id());
                    return err_response("用户子服务调用失败！");
                }
                
                // 3. 返回注册结果
                response.set_content(rsp.SerializeAsString(), "application/x-protbuf");
                */
            }
            
            /**
             * @brief 手机号登录接口
             * 
             * 处理基于手机号+验证码的用户登录请求。这个接口特点：
             * - 无需记忆密码，使用验证码即可登录
             * - 适合移动端用户的使用习惯
             * - 安全性高，每次登录都需要新的验证码
             * - 登录成功后生成会话凭证
             * 
             * **处理流程：**
             * 1. 解析登录请求（手机号+验证码）
             * 2. 转发到用户服务进行验证码校验
             * 3. 验证成功后生成登录会话
             * 4. 返回登录结果和会话信息
             * 
             * **安全特性：**
             * - 每个验证码只能使用一次
             * - 验证码具有时效性
             * - 支持登录后的会话管理
             * 
             * @param request HTTP请求对象，包含手机号和验证码
             * @param response HTTP响应对象，返回登录结果和会话信息
             * 
             * @note 功能说明：这属于现有业务需求的手机号登录功能
             */
            void PhoneLogin(const httplib::Request &request, httplib::Response &response) {
                // ❌ 功能已禁用：手机号登录功能不再使用，请使用用户名登录
                PhoneLoginReq req;
                PhoneLoginRsp rsp;
                
                // 直接返回功能未启用的响应
                rsp.set_success(false);
                rsp.set_errmsg("手机号登录功能已禁用，请使用用户名登录");
                response.set_content(rsp.SerializeAsString(), "application/x-protbuf");
                
                /*
                // === 原始功能实现（已禁用）===
                // 1. 反序列化手机号登录请求
                auto err_response = [&req, &rsp, &response](const std::string &errmsg) -> void {
                    rsp.set_success(false);
                    rsp.set_errmsg(errmsg);
                    response.set_content(rsp.SerializeAsString(), "application/x-protbuf");
                };
                
                bool ret = req.ParseFromString(request.body);
                if (ret == false) {
                    LOG_ERROR("手机号登录请求正文反序列化失败！");
                    return err_response("手机号登录请求正文反序列化失败！");
                }
                
                // 2. 转发请求到用户服务进行验证码校验和身份验证
                auto channel = _mm_channels->choose(_user_service_name);
                if (!channel) {
                    LOG_ERROR("{} 未找到可提供业务处理的用户子服务节点！", req.request_id());
                    return err_response("未找到可提供业务处理的用户子服务节点！");
                }
                
                bite_im::UserService_Stub stub(channel.get());
                brpc::Controller cntl;
                stub.PhoneLogin(&cntl, &req, &rsp, nullptr);
                if (cntl.Failed()) {
                    LOG_ERROR("{} 用户子服务调用失败！", req.request_id());
                    return err_response("用户子服务调用失败！");
                }
                
                // 3. 返回登录结果（包含会话ID和用户信息）
                response.set_content(rsp.SerializeAsString(), "application/x-protbuf");
                */
            }
            /**
             * @brief 获取用户信息接口
             * 
             * 获取当前登录用户的详细信息。这是一个需要身份验证的接口，主要用于：
             * - 用户个人资料页面展示
             * - 客户端缓存用户基本信息
             * - 验证用户当前的登录状态
             * - 获取用户权限和配置信息
             * 
             * **处理流程：**
             * 1. 解析请求，提取session_id
             * 2. 通过session_id验证用户身份（Redis查询）
             * 3. 获取用户ID，转发请求到用户服务
             * 4. 返回用户详细信息
             * 
             * **身份验证：**
             * - 必须提供有效的session_id
             * - 会话过期会导致鉴权失败
             * - 只能获取当前登录用户自己的信息
             * 
             * @param request HTTP请求对象，包含session_id
             * @param response HTTP响应对象，返回用户详细信息
             */
            void GetUserInfo(const httplib::Request &request, httplib::Response &response) {
                // 1. 反序列化请求，提取会话信息
                GetUserInfoReq req;
                GetUserInfoRsp rsp;
                
                auto err_response = [&req, &rsp, &response](const std::string &errmsg) -> void {
                    rsp.set_success(false);
                    rsp.set_errmsg(errmsg);
                    response.set_content(rsp.SerializeAsString(), "application/x-protbuf");
                };
                
                bool ret = req.ParseFromString(request.body);
                if (ret == false) {
                    LOG_ERROR("获取用户信息请求正文反序列化失败！");
                    return err_response("获取用户信息请求正文反序列化失败！");
                }
                
                // 2. 客户端身份识别与鉴权（通过session_id验证用户身份）
                std::string ssid = req.session_id();
                auto uid = _redis_session->uid(ssid);
                if (!uid) {
                    LOG_ERROR("{} 获取登录会话关联用户信息失败！", ssid);
                    return err_response("获取登录会话关联用户信息失败！");
                }
                
                // 将验证后的用户ID设置到请求中
                req.set_user_id(*uid);
                
                // 3. 转发请求到用户子服务获取用户详细信息
                auto channel = _mm_channels->choose(_user_service_name);
                if (!channel) {
                    LOG_ERROR("{} 未找到可提供业务处理的用户子服务节点！", req.request_id());
                    return err_response("未找到可提供业务处理的用户子服务节点！");
                }
                
                bite_im::UserService_Stub stub(channel.get());
                brpc::Controller cntl;
                stub.GetUserInfo(&cntl, &req, &rsp, nullptr);
                if (cntl.Failed()) {
                    LOG_ERROR("{} 用户子服务调用失败！", req.request_id());
                    return err_response("用户子服务调用失败！");
                }
                
                // 4. 返回用户信息给客户端
                response.set_content(rsp.SerializeAsString(), "application/x-protbuf");
            }
            /**
             * @brief 设置用户头像接口
             * 
             * 允许用户更新自己的头像信息。头像通常是图片文件的URL或文件ID。
             * 
             * **处理流程：**
             * 1. 验证用户身份（session_id）
             * 2. 解析头像信息（URL或文件ID）
             * 3. 转发到用户服务进行头像更新
             * 4. 返回更新结果
             * 
             * **注意事项：**
             * - 需要有效的用户会话
             * - 头像文件需要先通过文件服务上传
             * - 更新后可能影响其他用户看到的头像显示
             * 
             * @param request HTTP请求对象，包含session_id和新头像信息
             * @param response HTTP响应对象，返回更新结果
             */
            void SetUserAvatar(const httplib::Request &request, httplib::Response &response) {
                // 1. 反序列化头像设置请求
                SetUserAvatarReq req;
                SetUserAvatarRsp rsp;
                
                auto err_response = [&req, &rsp, &response](const std::string &errmsg) -> void {
                    rsp.set_success(false);
                    rsp.set_errmsg(errmsg);
                    response.set_content(rsp.SerializeAsString(), "application/x-protbuf");
                };
                
                bool ret = req.ParseFromString(request.body);
                if (ret == false) {
                    LOG_ERROR("用户头像设置请求正文反序列化失败！");
                    return err_response("用户头像设置请求正文反序列化失败！");
                }
                
                // 2. 客户端身份识别与鉴权
                std::string ssid = req.session_id();
                auto uid = _redis_session->uid(ssid);
                if (!uid) {
                    LOG_ERROR("{} 获取登录会话关联用户信息失败！", ssid);
                    return err_response("获取登录会话关联用户信息失败！");
                }
                req.set_user_id(*uid);
                
                // 3. 转发请求到用户子服务进行头像更新
                auto channel = _mm_channels->choose(_user_service_name);
                if (!channel) {
                    LOG_ERROR("{} 未找到可提供业务处理的用户子服务节点！", req.request_id());
                    return err_response("未找到可提供业务处理的用户子服务节点！");
                }
                
                bite_im::UserService_Stub stub(channel.get());
                brpc::Controller cntl;
                stub.SetUserAvatar(&cntl, &req, &rsp, nullptr);
                if (cntl.Failed()) {
                    LOG_ERROR("{} 用户子服务调用失败！", req.request_id());
                    return err_response("用户子服务调用失败！");
                }
                
                // 4. 返回头像更新结果
                response.set_content(rsp.SerializeAsString(), "application/x-protbuf");
            }
            /**
             * @brief 设置用户昵称接口
             * 
             * 允许用户更新自己的显示昵称。昵称是用户在聊天中显示的名称。
             * 
             * **处理流程：**
             * 1. 验证用户身份（session_id）
             * 2. 解析新昵称信息
             * 3. 转发到用户服务进行昵称更新
             * 4. 返回更新结果
             * 
             * **注意事项：**
             * - 昵称长度和格式需要符合系统规则
             * - 昵称更新后在聊天中立即生效
             * - 昵称不需要唯一性（与用户名不同）
             * 
             * @param request HTTP请求对象，包含session_id和新昵称
             * @param response HTTP响应对象，返回更新结果
             */
            void SetUserNickname(const httplib::Request &request, httplib::Response &response) {
                // 1. 反序列化昵称设置请求
                SetUserNicknameReq req;
                SetUserNicknameRsp rsp;
                
                auto err_response = [&req, &rsp, &response](const std::string &errmsg) -> void {
                    rsp.set_success(false);
                    rsp.set_errmsg(errmsg);
                    response.set_content(rsp.SerializeAsString(), "application/x-protbuf");
                };
                
                bool ret = req.ParseFromString(request.body);
                if (ret == false) {
                    LOG_ERROR("用户昵称设置请求正文反序列化失败！");
                    return err_response("用户昵称设置请求正文反序列化失败！");
                }
                
                // 2. 客户端身份识别与鉴权
                std::string ssid = req.session_id();
                auto uid = _redis_session->uid(ssid);
                if (!uid) {
                    LOG_ERROR("{} 获取登录会话关联用户信息失败！", ssid);
                    return err_response("获取登录会话关联用户信息失败！");
                }
                req.set_user_id(*uid);
                
                // 3. 转发请求到用户子服务进行昵称更新
                auto channel = _mm_channels->choose(_user_service_name);
                if (!channel) {
                    LOG_ERROR("{} 未找到可提供业务处理的用户子服务节点！", req.request_id());
                    return err_response("未找到可提供业务处理的用户子服务节点！");
                }
                
                bite_im::UserService_Stub stub(channel.get());
                brpc::Controller cntl;
                stub.SetUserNickname(&cntl, &req, &rsp, nullptr);
                if (cntl.Failed()) {
                    LOG_ERROR("{} 用户子服务调用失败！", req.request_id());
                    return err_response("用户子服务调用失败！");
                }
                
                // 4. 返回昵称更新结果
                response.set_content(rsp.SerializeAsString(), "application/x-protbuf");
            }
            /**
             * @brief 设置用户个性签名接口
             * 
             * 允许用户更新自己的个性签名或描述信息。签名通常用于展示个性化内容。
             * 
             * **处理流程：**
             * 1. 验证用户身份（session_id）
             * 2. 解析新的个性签名内容
             * 3. 转发到用户服务进行签名更新
             * 4. 返回更新结果
             * 
             * **注意事项：**
             * - 签名长度需要符合系统限制
             * - 支持多种字符和表情符号
             * - 签名不强制要求，可以为空
             * 
             * @param request HTTP请求对象，包含session_id和新签名
             * @param response HTTP响应对象，返回更新结果
             */
            void SetUserDescription(const httplib::Request &request, httplib::Response &response) {
                // 1. 反序列化签名设置请求
                SetUserDescriptionReq req;
                SetUserDescriptionRsp rsp;
                
                auto err_response = [&req, &rsp, &response](const std::string &errmsg) -> void {
                    rsp.set_success(false);
                    rsp.set_errmsg(errmsg);
                    response.set_content(rsp.SerializeAsString(), "application/x-protbuf");
                };
                
                bool ret = req.ParseFromString(request.body);
                if (ret == false) {
                    LOG_ERROR("用户签名设置请求正文反序列化失败！");
                    return err_response("用户签名设置请求正文反序列化失败！");
                }
                
                // 2. 客户端身份识别与鉴权
                std::string ssid = req.session_id();
                auto uid = _redis_session->uid(ssid);
                if (!uid) {
                    LOG_ERROR("{} 获取登录会话关联用户信息失败！", ssid);
                    return err_response("获取登录会话关联用户信息失败！");
                }
                req.set_user_id(*uid);
                
                // 3. 转发请求到用户子服务进行签名更新
                auto channel = _mm_channels->choose(_user_service_name);
                if (!channel) {
                    LOG_ERROR("{} 未找到可提供业务处理的用户子服务节点！", req.request_id());
                    return err_response("未找到可提供业务处理的用户子服务节点！");
                }
                
                bite_im::UserService_Stub stub(channel.get());
                brpc::Controller cntl;
                stub.SetUserDescription(&cntl, &req, &rsp, nullptr);
                if (cntl.Failed()) {
                    LOG_ERROR("{} 用户子服务调用失败！", req.request_id());
                    return err_response("用户子服务调用失败！");
                }
                
                // 4. 返回签名更新结果
                response.set_content(rsp.SerializeAsString(), "application/x-protbuf");
            }
            /**
             * @brief 设置用户手机号接口
             * 
             * 允许用户更新或绑定自己的手机号。这是一个高安全性操作，通常需要验证码确认。
             * 
             * **处理流程：**
             * 1. 验证用户身份（session_id）
             * 2. 解析新手机号和验证码
             * 3. 转发到用户服务进行验证和更新
             * 4. 返回更新结果
             * 
             * **安全特性：**
             * - 通常需要短信验证码确认
             * - 手机号在系统中保持唯一性
             * - 支持手机号登录和找回密码
             * 
             * @param request HTTP请求对象，包含session_id、新手机号和验证码
             * @param response HTTP响应对象，返回更新结果
             * 
             * @note 功能说明：这属于现有业务需求的手机号管理功能
             */
            void SetUserPhoneNumber(const httplib::Request &request, httplib::Response &response) {
                // ❌ 功能已禁用：手机号设置功能不再使用
                SetUserPhoneNumberReq req;
                SetUserPhoneNumberRsp rsp;
                
                // 直接返回功能未启用的响应
                rsp.set_success(false);
                rsp.set_errmsg("手机号设置功能已禁用");
                response.set_content(rsp.SerializeAsString(), "application/x-protbuf");
                
                /*
                // === 原始功能实现（已禁用）===
                // 1. 反序列化手机号设置请求
                auto err_response = [&req, &rsp, &response](const std::string &errmsg) -> void {
                    rsp.set_success(false);
                    rsp.set_errmsg(errmsg);
                    response.set_content(rsp.SerializeAsString(), "application/x-protbuf");
                };
                
                bool ret = req.ParseFromString(request.body);
                if (ret == false) {
                    LOG_ERROR("用户手机号设置请求正文反序列化失败！");
                    return err_response("用户手机号设置请求正文反序列化失败！");
                }
                
                // 2. 客户端身份识别与鉴权
                std::string ssid = req.session_id();
                auto uid = _redis_session->uid(ssid);
                if (!uid) {
                    LOG_ERROR("{} 获取登录会话关联用户信息失败！", ssid);
                    return err_response("获取登录会话关联用户信息失败！");
                }
                req.set_user_id(*uid);
                
                // 3. 转发请求到用户子服务进行手机号更新
                auto channel = _mm_channels->choose(_user_service_name);
                if (!channel) {
                    LOG_ERROR("{} 未找到可提供业务处理的用户子服务节点！", req.request_id());
                    return err_response("未找到可提供业务处理的用户子服务节点！");
                }
                
                bite_im::UserService_Stub stub(channel.get());
                brpc::Controller cntl;
                stub.SetUserPhoneNumber(&cntl, &req, &rsp, nullptr);
                if (cntl.Failed()) {
                    LOG_ERROR("{} 用户子服务调用失败！", req.request_id());
                    return err_response("用户子服务调用失败！");
                }
                
                // 4. 返回手机号更新结果
                response.set_content(rsp.SerializeAsString(), "application/x-protbuf");
                */
            }
            // ========================================
            // 好友管理相关HTTP接口实现
            // ========================================
            
            /**
             * @brief 获取好友列表接口
             * 
             * 获取当前用户的所有好友信息列表。返回的好友信息包括：
             * - 好友基本资料（用户ID、昵称、头像、签名等）
             * - 好友在线状态
             * - 最后活跃时间
             * - 好友关系建立时间
             * 
             * **处理流程：**
             * 1. 验证用户身份（session_id）
             * 2. 转发请求到好友服务获取好友列表
             * 3. 返回完整的好友信息列表
             * 
             * **返回数据：**
             * - 好友列表按字母顺序或活跃度排序
             * - 包含好友的最新状态信息
             * - 支持分页加载（如果好友数量较多）
             * 
             * @param request HTTP请求对象，包含session_id
             * @param response HTTP响应对象，返回好友列表
             */
            void GetFriendList(const httplib::Request &request, httplib::Response &response) {
                // 1. 反序列化好友列表获取请求
                GetFriendListReq req;
                GetFriendListRsp rsp;
                
                auto err_response = [&req, &rsp, &response](const std::string &errmsg) -> void {
                    rsp.set_success(false);
                    rsp.set_errmsg(errmsg);
                    response.set_content(rsp.SerializeAsString(), "application/x-protbuf");
                };
                
                bool ret = req.ParseFromString(request.body);
                if (ret == false) {
                    LOG_ERROR("获取好友列表请求正文反序列化失败！");
                    return err_response("获取好友列表请求正文反序列化失败！");
                }
                
                // 2. 客户端身份识别与鉴权
                std::string ssid = req.session_id();
                auto uid = _redis_session->uid(ssid);
                if (!uid) {
                    LOG_ERROR("{} 获取登录会话关联用户信息失败！", ssid);
                    return err_response("获取登录会话关联用户信息失败！");
                }
                req.set_user_id(*uid);
                
                // 3. 转发请求到好友子服务获取好友列表
                auto channel = _mm_channels->choose(_friend_service_name);
                if (!channel) {
                    LOG_ERROR("{} 未找到可提供业务处理的好友子服务节点！", req.request_id());
                    return err_response("未找到可提供业务处理的好友子服务节点！");
                }
                
                bite_im::FriendService_Stub stub(channel.get());
                brpc::Controller cntl;
                stub.GetFriendList(&cntl, &req, &rsp, nullptr);
                if (cntl.Failed()) {
                    LOG_ERROR("{} 好友子服务调用失败！", req.request_id());
                    return err_response("好友子服务调用失败！");
                }
                
                // 4. 返回好友列表给客户端
                response.set_content(rsp.SerializeAsString(), "application/x-protbuf");
            }

            /**
             * @brief 内部辅助方法：获取用户信息
             * 
             * 这是一个内部使用的辅助方法，用于在好友申请、会话创建等场景中
             * 获取用户的详细信息。与公开的GetUserInfo接口不同，这个方法：
             * - 不需要session_id验证（内部调用）
             * - 可以获取任意用户的信息（不仅限于当前用户）
             * - 主要用于实时通知中填充用户资料
             * 
             * **使用场景：**
             * - 好友申请通知时获取申请人信息
             * - 好友申请处理结果通知
             * - 会话创建通知中的用户信息填充
             * - 其他需要用户资料的内部操作
             * 
             * @param rid 请求ID，用于日志追踪
             * @param uid 要查询的用户ID
             * @return 用户信息响应的智能指针，失败时返回空指针
             * 
             * @note 这是私有方法，仅供Gateway内部使用
             */
            std::shared_ptr<GetUserInfoRsp> _GetUserInfo(const std::string &rid, const std::string &uid) {
                GetUserInfoReq req;
                auto rsp = std::make_shared<GetUserInfoRsp>();
                req.set_request_id(rid);
                req.set_user_id(uid);
                
                // 转发请求到用户子服务获取用户信息
                auto channel = _mm_channels->choose(_user_service_name);
                if (!channel) {
                    LOG_ERROR("{} 未找到可提供业务处理的用户子服务节点！", req.request_id());
                    return std::shared_ptr<GetUserInfoRsp>();
                }
                
                bite_im::UserService_Stub stub(channel.get());
                brpc::Controller cntl;
                stub.GetUserInfo(&cntl, &req, rsp.get(), nullptr);
                if (cntl.Failed()) {
                    LOG_ERROR("{} 用户子服务调用失败！", req.request_id());
                    return std::shared_ptr<GetUserInfoRsp>();
                }
                
                return rsp;
            }
            /**
             * @brief 发送好友申请接口
             * 
             * 处理用户向其他用户发送好友申请的请求。这个接口的特殊之处在于：
             * 除了处理好友申请的数据库操作，还负责实时通知功能。
             * 
             * **处理流程：**
             * 1. 验证申请人身份（session_id）
             * 2. 转发申请到好友服务进行数据库操作
             * 3. 如果申请成功且被申请人在线，发送实时通知
             * 4. 返回申请结果给客户端
             * 
             * **实时通知功能：**
             * - 检查被申请人是否在线（有WebSocket连接）
             * - 如果在线，通过WebSocket发送好友申请通知
             * - 通知包含申请人的完整用户信息
             * - 被申请人可以实时收到好友请求
             * 
             * **网关职责：**
             * - 好友服务负责业务逻辑和数据存储
             * - 网关负责连接管理和实时通知
             * - 这种分工实现了关注点分离
             * 
             * @param request HTTP请求对象，包含session_id和被申请人ID
             * @param response HTTP响应对象，返回申请结果
             */
            void FriendAdd(const httplib::Request &request, httplib::Response &response) {
                // 1. 反序列化好友申请请求
                FriendAddReq req;
                FriendAddRsp rsp;
                
                auto err_response = [&req, &rsp, &response](const std::string &errmsg) -> void {
                    rsp.set_success(false);
                    rsp.set_errmsg(errmsg);
                    response.set_content(rsp.SerializeAsString(), "application/x-protbuf");
                };
                
                bool ret = req.ParseFromString(request.body);
                if (ret == false) {
                    LOG_ERROR("申请好友请求正文反序列化失败！");
                    return err_response("申请好友请求正文反序列化失败！");
                }
                
                // 2. 客户端身份识别与鉴权
                std::string ssid = req.session_id();
                auto uid = _redis_session->uid(ssid);
                if (!uid) {
                    LOG_ERROR("{} 获取登录会话关联用户信息失败！", ssid);
                    return err_response("获取登录会话关联用户信息失败！");
                }
                req.set_user_id(*uid);
                
                // 3. 转发请求到好友子服务进行业务处理（数据库操作）
                auto channel = _mm_channels->choose(_friend_service_name);
                if (!channel) {
                    LOG_ERROR("{} 未找到可提供业务处理的好友子服务节点！", req.request_id());
                    return err_response("未找到可提供业务处理的好友子服务节点！");
                }
                
                bite_im::FriendService_Stub stub(channel.get());
                brpc::Controller cntl;
                stub.FriendAdd(&cntl, &req, &rsp, nullptr);
                if (cntl.Failed()) {
                    LOG_ERROR("{} 好友子服务调用失败！", req.request_id());
                    return err_response("好友子服务调用失败！");
                }
                
                // 4. 实时通知功能：如果申请成功且被申请人在线，发送通知
                auto conn = _connections->connection(req.respondent_id());
                if (rsp.success() && conn) {
                    LOG_DEBUG("找到被申请人 {} 长连接，对其进行好友申请通知", req.respondent_id());
                    
                    // 获取申请人的用户信息用于通知
                    auto user_rsp = _GetUserInfo(req.request_id(), *uid);
                    if (!user_rsp) {
                        LOG_ERROR("{} 获取当前客户端用户信息失败！", req.request_id());
                        return err_response("获取当前客户端用户信息失败！");
                    }
                    
                    // 构造好友申请通知消息
                    NotifyMessage notify;
                    notify.set_notify_type(NotifyType::FRIEND_ADD_APPLY_NOTIFY);
                    notify.mutable_friend_add_apply()->mutable_user_info()->CopyFrom(user_rsp->user_info());
                    
                    // 通过WebSocket发送实时通知
                    conn->send(notify.SerializeAsString(), websocketpp::frame::opcode::value::binary);
                }
                
                // 5. 返回申请结果给客户端
                response.set_content(rsp.SerializeAsString(), "application/x-protbuf");
            }
            /**
             * @brief 处理好友申请接口（同意/拒绝）
             * 
             * 这是好友系统中最复杂的接口之一，负责处理用户对收到的好友申请的响应。
             * 当用户同意好友申请时，会触发一系列连锁操作：
             * 
             * **主要功能：**
             * 1. 处理好友申请的同意/拒绝决定
             * 2. 自动创建好友关系（如果同意）
             * 3. 自动创建单聊会话（如果同意）
             * 4. 向申请人发送处理结果通知
             * 5. 向双方发送新会话创建通知（如果同意）
             * 
             * **复杂的实时通知逻辑：**
             * - 申请处理结果通知：无论同意还是拒绝，都通知申请人
             * - 会话创建通知：只有同意时才创建会话并通知双方
             * - 双向通知：申请人和处理人都会收到相应通知
             * 
             * **网关协调职责：**
             * - 好友服务负责数据库操作（关系创建、会话创建）
             * - 网关负责连接管理和多重实时通知
             * - 保证通知的及时性和准确性
             * 
             * @param request HTTP请求对象，包含申请ID和处理决定（同意/拒绝）
             * @param response HTTP响应对象，返回处理结果
             */
            void FriendAddProcess(const httplib::Request &request, httplib::Response &response) {
                // 1. 反序列化好友申请处理请求
                FriendAddProcessReq req;
                FriendAddProcessRsp rsp;
                
                auto err_response = [&req, &rsp, &response](const std::string &errmsg) -> void {
                    rsp.set_success(false);
                    rsp.set_errmsg(errmsg);
                    response.set_content(rsp.SerializeAsString(), "application/x-protbuf");
                };
                
                bool ret = req.ParseFromString(request.body);
                if (ret == false) {
                    LOG_ERROR("好友申请处理请求正文反序列化失败！");
                    return err_response("好友申请处理请求正文反序列化失败！");
                }
                
                // 2. 客户端身份识别与鉴权（处理人身份验证）
                std::string ssid = req.session_id();
                auto uid = _redis_session->uid(ssid);
                if (!uid) {
                    LOG_ERROR("{} 获取登录会话关联用户信息失败！", ssid);
                    return err_response("获取登录会话关联用户信息失败！");
                }
                req.set_user_id(*uid);
                
                // 3. 转发请求到好友子服务进行业务处理（创建好友关系和会话）
                auto channel = _mm_channels->choose(_friend_service_name);
                if (!channel) {
                    LOG_ERROR("{} 未找到可提供业务处理的好友子服务节点！", req.request_id());
                    return err_response("未找到可提供业务处理的好友子服务节点！");
                }
                
                bite_im::FriendService_Stub stub(channel.get());
                brpc::Controller cntl;
                stub.FriendAddProcess(&cntl, &req, &rsp, nullptr);
                if (cntl.Failed()) {
                    LOG_ERROR("{} 好友子服务调用失败！", req.request_id());
                    return err_response("好友子服务调用失败！");
                }
                
                // 4. 实时通知逻辑：如果处理成功，进行多重通知
                if (rsp.success()) {
                    // 获取处理人（当前用户）和申请人的用户信息
                    auto process_user_rsp = _GetUserInfo(req.request_id(), *uid);
                    if (!process_user_rsp) {
                        LOG_ERROR("{} 获取处理人用户信息失败！", req.request_id());
                        return err_response("获取处理人用户信息失败！");
                    }
                    
                    auto apply_user_rsp = _GetUserInfo(req.request_id(), req.apply_user_id());
                    if (!apply_user_rsp) {
                        LOG_ERROR("{} 获取申请人用户信息失败！", req.request_id());
                        return err_response("获取申请人用户信息失败！");
                    }
                    
                    // 检查双方的在线状态（WebSocket连接）
                    auto process_conn = _connections->connection(*uid);
                    auto apply_conn = _connections->connection(req.apply_user_id());
                    
                    LOG_DEBUG("处理人连接状态: {}", process_conn ? "在线" : "离线");
                    LOG_DEBUG("申请人连接状态: {}", apply_conn ? "在线" : "离线");
                    
                    // 5. 向申请人发送处理结果通知（无论同意还是拒绝）
                    if (apply_conn) {
                        NotifyMessage notify;
                        notify.set_notify_type(NotifyType::FRIEND_ADD_PROCESS_NOTIFY);
                        auto process_result = notify.mutable_friend_process_result();
                        process_result->mutable_user_info()->CopyFrom(process_user_rsp->user_info());
                        process_result->set_agree(req.agree());
                        
                        apply_conn->send(notify.SerializeAsString(), 
                            websocketpp::frame::opcode::value::binary);
                        LOG_DEBUG("对申请人进行申请处理结果通知！");
                    }
                    
                    // 6. 如果同意申请，向双方发送会话创建通知
                    if (req.agree()) {
                        // 向申请人发送会话创建通知（会话信息以处理人为主）
                        if (apply_conn) {
                            NotifyMessage notify;
                            notify.set_notify_type(NotifyType::CHAT_SESSION_CREATE_NOTIFY);
                            auto chat_session = notify.mutable_new_chat_session_info();
                            chat_session->mutable_chat_session_info()->set_single_chat_friend_id(*uid);
                            chat_session->mutable_chat_session_info()->set_chat_session_id(rsp.new_session_id());
                            chat_session->mutable_chat_session_info()->set_chat_session_name(process_user_rsp->user_info().nickname());
                            chat_session->mutable_chat_session_info()->set_avatar(process_user_rsp->user_info().avatar());
                            
                            apply_conn->send(notify.SerializeAsString(), websocketpp::frame::opcode::value::binary);
                            LOG_DEBUG("对申请人进行会话创建通知！");
                        }
                        
                        // 向处理人发送会话创建通知（会话信息以申请人为主）
                        if (process_conn) {
                            NotifyMessage notify;
                            notify.set_notify_type(NotifyType::CHAT_SESSION_CREATE_NOTIFY);
                            auto chat_session = notify.mutable_new_chat_session_info();
                            chat_session->mutable_chat_session_info()->set_single_chat_friend_id(req.apply_user_id());
                            chat_session->mutable_chat_session_info()->set_chat_session_id(rsp.new_session_id());
                            chat_session->mutable_chat_session_info()->set_chat_session_name(apply_user_rsp->user_info().nickname());
                            chat_session->mutable_chat_session_info()->set_avatar(apply_user_rsp->user_info().avatar());
                            
                            process_conn->send(notify.SerializeAsString(), websocketpp::frame::opcode::value::binary);
                            LOG_DEBUG("对处理人进行会话创建通知！");
                        }
                    }
                }
                
                // 7. 返回处理结果给客户端
                response.set_content(rsp.SerializeAsString(), "application/x-protbuf");
            }
            /**
             * @brief 删除好友接口
             * 
             * 处理用户删除好友关系的请求。删除好友是单向操作，但会通知被删除的一方。
             * 
             * **处理流程：**
             * 1. 验证删除者身份（session_id）
             * 2. 转发请求到好友服务删除关系
             * 3. 如果被删除人在线，发送删除通知
             * 4. 返回删除结果
             * 
             * **业务特点：**
             * - 单向操作：只有发起人才能删除好友
             * - 实时通知：被删除人会立即收到通知
             * - 数据清理：同时清理相关的聊天会话
             * - 不可逆操作：删除后需要重新申请好友
             * 
             * @param request HTTP请求对象，包含session_id和被删除人ID
             * @param response HTTP响应对象，返回删除结果
             */
            void FriendRemove(const httplib::Request &request, httplib::Response &response) {
                // 1. 反序列化删除好友请求
                FriendRemoveReq req;
                FriendRemoveRsp rsp;
                
                auto err_response = [&req, &rsp, &response](const std::string &errmsg) -> void {
                    rsp.set_success(false);
                    rsp.set_errmsg(errmsg);
                    response.set_content(rsp.SerializeAsString(), "application/x-protbuf");
                };
                
                bool ret = req.ParseFromString(request.body);
                if (ret == false) {
                    LOG_ERROR("删除好友请求正文反序列化失败！");
                    return err_response("删除好友请求正文反序列化失败！");
                }
                
                // 2. 客户端身份识别与鉴权
                std::string ssid = req.session_id();
                auto uid = _redis_session->uid(ssid);
                if (!uid) {
                    LOG_ERROR("{} 获取登录会话关联用户信息失败！", ssid);
                    return err_response("获取登录会话关联用户信息失败！");
                }
                req.set_user_id(*uid);
                
                // 3. 转发请求到好友子服务进行关系删除
                auto channel = _mm_channels->choose(_friend_service_name);
                if (!channel) {
                    LOG_ERROR("{} 未找到可提供业务处理的好友子服务节点！", req.request_id());
                    return err_response("未找到可提供业务处理的好友子服务节点！");
                }
                
                bite_im::FriendService_Stub stub(channel.get());
                brpc::Controller cntl;
                stub.FriendRemove(&cntl, &req, &rsp, nullptr);
                if (cntl.Failed()) {
                    LOG_ERROR("{} 好友子服务调用失败！", req.request_id());
                    return err_response("好友子服务调用失败！");
                }
                
                // 4. 实时通知：如果删除成功且被删除人在线，发送通知
                auto conn = _connections->connection(req.peer_id());
                if (rsp.success() && conn) {
                    LOG_DEBUG("对被删除人 {} 进行好友删除通知！", req.peer_id());
                    
                    NotifyMessage notify;
                    notify.set_notify_type(NotifyType::FRIEND_REMOVE_NOTIFY);
                    notify.mutable_friend_remove()->set_user_id(*uid);
                    
                    conn->send(notify.SerializeAsString(), websocketpp::frame::opcode::value::binary);
                }
                
                // 5. 返回删除结果给客户端
                response.set_content(rsp.SerializeAsString(), "application/x-protbuf");
            }
            /**
             * @brief 用户搜索接口
             * 
             * 提供用户搜索功能，允许用户通过关键字查找其他用户。
             * 这是好友系统的入口功能，用户可以搜索到目标用户后发送好友申请。
             * 
             * **搜索能力：**
             * - 按照昵称进行模糊搜索
             * - 支持部分匹配和关键字高亮
             * - 过滤已成为好友的用户（避免重复申请）
             * - 支持分页查询（防止结果过多）
             * 
             * **搜索范围：**
             * - 主要通过昵称进行搜索
             * - 不包含敏感信息（如邮箱、手机号）
             * 
             * @param request HTTP请求对象，包含session_id和搜索关键字
             * @param response HTTP响应对象，返回搜索结果列表
             */
            void FriendSearch(const httplib::Request &request, httplib::Response &response) {
                // 1. 反序列化用户搜索请求
                FriendSearchReq req;
                FriendSearchRsp rsp;
                
                auto err_response = [&req, &rsp, &response](const std::string &errmsg) -> void {
                    rsp.set_success(false);
                    rsp.set_errmsg(errmsg);
                    response.set_content(rsp.SerializeAsString(), "application/x-protbuf");
                };
                
                bool ret = req.ParseFromString(request.body);
                if (ret == false) {
                    LOG_ERROR("用户搜索请求正文反序列化失败！");
                    return err_response("用户搜索请求正文反序列化失败！");
                }
                
                // 2. 客户端身份识别与鉴权
                std::string ssid = req.session_id();
                auto uid = _redis_session->uid(ssid);
                if (!uid) {
                    LOG_ERROR("{} 获取登录会话关联用户信息失败！", ssid);
                    return err_response("获取登录会话关联用户信息失败！");
                }
                req.set_user_id(*uid);
                
                // 3. 转发请求到好友子服务进行搜索处理
                auto channel = _mm_channels->choose(_friend_service_name);
                if (!channel) {
                    LOG_ERROR("{} 未找到可提供业务处理的好友子服务节点！", req.request_id());
                    return err_response("未找到可提供业务处理的好友子服务节点！");
                }
                
                bite_im::FriendService_Stub stub(channel.get());
                brpc::Controller cntl;
                stub.FriendSearch(&cntl, &req, &rsp, nullptr);
                if (cntl.Failed()) {
                    LOG_ERROR("{} 好友子服务调用失败！", req.request_id());
                    return err_response("好友子服务调用失败！");
                }
                
                // 4. 返回搜索结果给客户端
                response.set_content(rsp.SerializeAsString(), "application/x-protbuf");
            }
            /**
             * @brief 获取待处理好友申请列表接口
             * 
             * 获取当前用户收到的所有待处理好友申请。这些申请需要用户做出同意或拒绝的决定。
             * 
             * **功能特点：**
             * - 获取所有待处理的好友申请
             * - 包含申请人的详细信息
             * - 按申请时间倒序排列
             * - 支持分页加载
             * 
             * **返回信息：**
             * - 申请人ID和姓名
             * - 申请人头像和签名
             * - 申请时间
             * - 申请附加信息（如申请理由）
             * 
             * **使用场景：**
             * - 用户登录后查看新的好友申请
             * - 好友申请管理页面
             * - 通知小红点的数据源
             * 
             * @param request HTTP请求对象，包含session_id
             * @param response HTTP响应对象，返回待处理申请列表
             */
            void GetPendingFriendEventList(const httplib::Request &request, httplib::Response &response) {
                // 1. 反序列化获取待处理申请列表请求
                GetPendingFriendEventListReq req;
                GetPendingFriendEventListRsp rsp;
                
                auto err_response = [&req, &rsp, &response](const std::string &errmsg) -> void {
                    rsp.set_success(false);
                    rsp.set_errmsg(errmsg);
                    response.set_content(rsp.SerializeAsString(), "application/x-protbuf");
                };
                
                bool ret = req.ParseFromString(request.body);
                if (ret == false) {
                    LOG_ERROR("获取待处理好友申请请求正文反序列化失败！");
                    return err_response("获取待处理好友申请请求正文反序列化失败！");
                }
                
                // 2. 客户端身份识别与鉴权
                std::string ssid = req.session_id();
                auto uid = _redis_session->uid(ssid);
                if (!uid) {
                    LOG_ERROR("{} 获取登录会话关联用户信息失败！", ssid);
                    return err_response("获取登录会话关联用户信息失败！");
                }
                req.set_user_id(*uid);
                
                // 3. 转发请求到好友子服务获取待处理申请
                auto channel = _mm_channels->choose(_friend_service_name);
                if (!channel) {
                    LOG_ERROR("{} 未找到可提供业务处理的好友子服务节点！", req.request_id());
                    return err_response("未找到可提供业务处理的好友子服务节点！");
                }
                
                bite_im::FriendService_Stub stub(channel.get());
                brpc::Controller cntl;
                stub.GetPendingFriendEventList(&cntl, &req, &rsp, nullptr);
                if (cntl.Failed()) {
                    LOG_ERROR("{} 好友子服务调用失败！", req.request_id());
                    return err_response("好友子服务调用失败！");
                }
                
                // 4. 返回待处理申请列表给客户端
                response.set_content(rsp.SerializeAsString(), "application/x-protbuf");
            }
            // ========================================
            // 聊天会话管理相关HTTP接口实现
            // ========================================
            
            /**
             * @brief 获取聊天会话列表接口
             * 
             * 获取当前用户参与的所有聊天会话列表，包括单聊和群聊。
             * 这是聊天主界面的核心数据源。
             * 
             * **会话类型：**
             * - 单聊会话：与好友的一对一聊天
             * - 群聊会话：多人参与的群组聊天
             * 
             * **返回信息：**
             * - 会话ID和名称
             * - 会话类型（单聊/群聊）
             * - 最后一条消息和时间
             * - 未读消息数量
             * - 会话头像和成员信息
             * 
             * **排序逻辑：**
             * - 按最后消息时间倒序排列
             * - 置顶会话优先显示
             * 
             * @param request HTTP请求对象，包含session_id
             * @param response HTTP响应对象，返回会话列表
             */
            void GetChatSessionList(const httplib::Request &request, httplib::Response &response) {
                // 1. 反序列化获取会话列表请求
                GetChatSessionListReq req;
                GetChatSessionListRsp rsp;
                
                auto err_response = [&req, &rsp, &response](const std::string &errmsg) -> void {
                    rsp.set_success(false);
                    rsp.set_errmsg(errmsg);
                    response.set_content(rsp.SerializeAsString(), "application/x-protbuf");
                };
                
                bool ret = req.ParseFromString(request.body);
                if (ret == false) {
                    LOG_ERROR("获取聊天会话列表请求正文反序列化失败！");
                    return err_response("获取聊天会话列表请求正文反序列化失败！");
                }
                
                // 2. 客户端身份识别与鉴权
                std::string ssid = req.session_id();
                auto uid = _redis_session->uid(ssid);
                if (!uid) {
                    LOG_ERROR("{} 获取登录会话关联用户信息失败！", ssid);
                    return err_response("获取登录会话关联用户信息失败！");
                }
                req.set_user_id(*uid);
                
                // 3. 转发请求到好友子服务获取会话列表
                auto channel = _mm_channels->choose(_friend_service_name);
                if (!channel) {
                    LOG_ERROR("{} 未找到可提供业务处理的好友子服务节点！", req.request_id());
                    return err_response("未找到可提供业务处理的好友子服务节点！");
                }
                
                bite_im::FriendService_Stub stub(channel.get());
                brpc::Controller cntl;
                stub.GetChatSessionList(&cntl, &req, &rsp, nullptr);
                if (cntl.Failed()) {
                    LOG_ERROR("{} 好友子服务调用失败！", req.request_id());
                    return err_response("好友子服务调用失败！");
                }
                
                // 4. 返回会话列表给客户端
                response.set_content(rsp.SerializeAsString(), "application/x-protbuf");
            }
            /**
             * @brief 获取聊天会话成员列表接口
             * 
             * 获取指定聊天会话的所有成员信息。主要用于群聊会话的成员管理。
             * 
             * **功能特点：**
             * - 获取会话内所有成员的详细信息
             * - 支持单聊和群聊会话
             * - 返回成员的角色信息（群主、管理员、普通成员）
             * 
             * **返回信息：**
             * - 成员用户ID、昵称、头像
             * - 成员在群中的角色
             * - 加入时间
             * - 在线状态
             * 
             * **使用场景：**
             * - 群聊成员管理页面
             * - @某人功能的用户列表
             * - 群信息页面显示
             * 
             * @param request HTTP请求对象，包含session_id和会话ID
             * @param response HTTP响应对象，返回成员列表
             */
            void GetChatSessionMember(const httplib::Request &request, httplib::Response &response) {
                // 1. 反序列化获取会话成员请求
                GetChatSessionMemberReq req;
                GetChatSessionMemberRsp rsp;
                
                auto err_response = [&req, &rsp, &response](const std::string &errmsg) -> void {
                    rsp.set_success(false);
                    rsp.set_errmsg(errmsg);
                    response.set_content(rsp.SerializeAsString(), "application/x-protbuf");
                };
                
                bool ret = req.ParseFromString(request.body);
                if (ret == false) {
                    LOG_ERROR("获取聊天会话成员请求正文反序列化失败！");
                    return err_response("获取聊天会话成员请求正文反序列化失败！");
                }
                
                // 2. 客户端身份识别与鉴权
                std::string ssid = req.session_id();
                auto uid = _redis_session->uid(ssid);
                if (!uid) {
                    LOG_ERROR("{} 获取登录会话关联用户信息失败！", ssid);
                    return err_response("获取登录会话关联用户信息失败！");
                }
                req.set_user_id(*uid);
                
                // 3. 转发请求到好友子服务获取成员列表
                auto channel = _mm_channels->choose(_friend_service_name);
                if (!channel) {
                    LOG_ERROR("{} 未找到可提供业务处理的好友子服务节点！", req.request_id());
                    return err_response("未找到可提供业务处理的好友子服务节点！");
                }
                
                bite_im::FriendService_Stub stub(channel.get());
                brpc::Controller cntl;
                stub.GetChatSessionMember(&cntl, &req, &rsp, nullptr);
                if (cntl.Failed()) {
                    LOG_ERROR("{} 好友子服务调用失败！", req.request_id());
                    return err_response("好友子服务调用失败！");
                }
                
                // 4. 返回成员列表给客户端
                response.set_content(rsp.SerializeAsString(), "application/x-protbuf");
            }
            /**
             * @brief 创建聊天会话接口
             * 
             * 创建新的聊天会话，主要用于创建群聊。单聊会话通常在好友申请通过时自动创庺。
             * 
             * **创建流程：**
             * 1. 验证创建者身份和权限
             * 2. 创建群聊会话并设置成员
             * 3. 向所有成员发送会话创建通知
             * 4. 返回创建结果
             * 
             * **实时通知功能：**
             * - 向所有被邀请的成员发送通知
             * - 只通知在线的用户（有WebSocket连接）
             * - 通知包含完整的会话信息
             * 
             * **注意事项：**
             * - 只能邀请好友参加群聊
             * - 创建者自动成为群主
             * - 返回给客户端时会清除敏感信息
             * 
             * @param request HTTP请求对象，包含session_id、会话名称和成员列表
             * @param response HTTP响应对象，返回创建结果
             */
            void ChatSessionCreate(const httplib::Request &request, httplib::Response &response) {
                // 1. 反序列化创建会话请求
                ChatSessionCreateReq req;
                ChatSessionCreateRsp rsp;
                
                auto err_response = [&req, &rsp, &response](const std::string &errmsg) -> void {
                    rsp.set_success(false);
                    rsp.set_errmsg(errmsg);
                    response.set_content(rsp.SerializeAsString(), "application/x-protbuf");
                };
                
                bool ret = req.ParseFromString(request.body);
                if (ret == false) {
                    LOG_ERROR("创建聊天会话请求正文反序列化失败！");
                    return err_response("创建聊天会话请求正文反序列化失败！");
                }
                
                // 2. 客户端身份识别与鉴权
                std::string ssid = req.session_id();
                auto uid = _redis_session->uid(ssid);
                if (!uid) {
                    LOG_ERROR("{} 获取登录会话关联用户信息失败！", ssid);
                    return err_response("获取登录会话关联用户信息失败！");
                }
                req.set_user_id(*uid);
                
                // 3. 转发请求到好友子服务创建会话
                auto channel = _mm_channels->choose(_friend_service_name);
                if (!channel) {
                    LOG_ERROR("{} 未找到可提供业务处理的好友子服务节点！", req.request_id());
                    return err_response("未找到可提供业务处理的好友子服务节点！");
                }
                
                bite_im::FriendService_Stub stub(channel.get());
                brpc::Controller cntl;
                stub.ChatSessionCreate(&cntl, &req, &rsp, nullptr);
                if (cntl.Failed()) {
                    LOG_ERROR("{} 好友子服务调用失败！", req.request_id());
                    return err_response("好友子服务调用失败！");
                }
                
                // 4. 实时通知：向所有群成员发送会话创建通知
                if (rsp.success()) {
                    for (int i = 0; i < req.member_id_list_size(); i++) {
                        auto conn = _connections->connection(req.member_id_list(i));
                        if (!conn) { 
                            LOG_DEBUG("未找到群聊成员 {} 长连接", req.member_id_list(i));
                            continue;
                        }
                        
                        // 构造会话创建通知
                        NotifyMessage notify;
                        notify.set_notify_type(NotifyType::CHAT_SESSION_CREATE_NOTIFY);
                        auto chat_session = notify.mutable_new_chat_session_info();
                        chat_session->mutable_chat_session_info()->CopyFrom(rsp.chat_session_info());
                        
                        // 发送WebSocket通知
                        conn->send(notify.SerializeAsString(), websocketpp::frame::opcode::value::binary);
                        LOG_DEBUG("对群聊成员 {} 进行会话创建通知", req.member_id_list(i));
                    }
                }
                
                // 5. 返回结果给客户端（清除敏感信息）
                rsp.clear_chat_session_info();
                response.set_content(rsp.SerializeAsString(), "application/x-protbuf");
            }
            // ========================================
            // 消息存储管理相关HTTP接口实现
            // ========================================
            
            /**
             * @brief 获取历史消息接口
             * 
             * 获取指定聊天会话的历史消息记录。支持分页加载，用于聊天界面的历史消息查看。
             * 
             * **功能特点：**
             * - 按时间倒序返回历史消息
             * - 支持分页加载（避免一次加载过多消息）
             * - 支持指定时间范围查询
             * - 包含消息的完整元数据
             * 
             * **返回消息类型：**
             * - 文本消息：纯文本内容
             * - 图片消息：图片文件URL和缩略图
             * - 语音消息：语音文件URL和时长
             * - 文件消息：文件名、大小、下载URL
             * 
             * **权限控制：**
             * - 只能查看用户参与的会话消息
             * - 会话成员身份验证
             * - 消息可见性控制
             * 
             * @param request HTTP请求对象，包含session_id、会话ID、分页参数
             * @param response HTTP响应对象，返回历史消息列表
             * 
             * @note 语音消息仅用于文件传输和存储，不涉及语音转文字功能
             */
            void GetHistoryMsg(const httplib::Request &request, httplib::Response &response) {
                // 1. 反序列化获取历史消息请求
                GetHistoryMsgReq req;
                GetHistoryMsgRsp rsp;
                
                auto err_response = [&req, &rsp, &response](const std::string &errmsg) -> void {
                    rsp.set_success(false);
                    rsp.set_errmsg(errmsg);
                    response.set_content(rsp.SerializeAsString(), "application/x-protbuf");
                };
                
                bool ret = req.ParseFromString(request.body);
                if (ret == false) {
                    LOG_ERROR("获取历史消息请求正文反序列化失败！");
                    return err_response("获取历史消息请求正文反序列化失败！");
                }
                
                // 2. 客户端身份识别与鉴权
                std::string ssid = req.session_id();
                auto uid = _redis_session->uid(ssid);
                if (!uid) {
                    LOG_ERROR("{} 获取登录会话关联用户信息失败！", ssid);
                    return err_response("获取登录会话关联用户信息失败！");
                }
                req.set_user_id(*uid);
                
                // 3. 转发请求到消息子服务进行历史消息查询
                auto channel = _mm_channels->choose(_message_service_name);
                if (!channel) {
                    LOG_ERROR("{} 未找到可提供业务处理的消息子服务节点！", req.request_id());
                    return err_response("未找到可提供业务处理的消息子服务节点！");
                }
                
                bite_im::MsgStorageService_Stub stub(channel.get());
                brpc::Controller cntl;
                stub.GetHistoryMsg(&cntl, &req, &rsp, nullptr);
                if (cntl.Failed()) {
                    LOG_ERROR("{} 消息存储子服务调用失败！", req.request_id());
                    return err_response("消息存储子服务调用失败！");
                }
                
                // 4. 返回历史消息列表给客户端
                response.set_content(rsp.SerializeAsString(), "application/x-protbuf");
            }
            /**
             * @brief 获取最近消息接口
             * 
             * 获取指定聊天会话的最近消息，通常用于初次进入聊天界面时加载最新的消息。
             * 
             * **与历史消息的区别：**
             * - 最近消息：由新到旧，用于初始加载
             * - 历史消息：用于向上翻页，查看更早的消息
             * 
             * **功能特点：**
             * - 返回最新的N条消息
             * - 按时间正序排列（便于直接显示）
             * - 支持指定消息数量限制
             * - 包含未读消息标记
             * 
             * **优化特性：**
             * - 数据库索引优化，查询速度快
             * - 支持缓存机制
             * - 减少网络传输数据量
             * 
             * **使用场景：**
             * - 初次进入聊天界面
             * - 切换聊天会话
             * - 刷新最新消息
             * 
             * @param request HTTP请求对象，包含session_id、会话ID、消息数量
             * @param response HTTP响应对象，返回最近消息列表
             */
            void GetRecentMsg(const httplib::Request &request, httplib::Response &response) {
                // 1. 反序列化获取最近消息请求
                GetRecentMsgReq req;
                GetRecentMsgRsp rsp;
                
                auto err_response = [&req, &rsp, &response](const std::string &errmsg) -> void {
                    rsp.set_success(false);
                    rsp.set_errmsg(errmsg);
                    response.set_content(rsp.SerializeAsString(), "application/x-protbuf");
                };
                
                bool ret = req.ParseFromString(request.body);
                if (ret == false) {
                    LOG_ERROR("获取最近消息请求正文反序列化失败！");
                    return err_response("获取最近消息请求正文反序列化失败！");
                }
                
                // 2. 客户端身份识别与鉴权
                std::string ssid = req.session_id();
                auto uid = _redis_session->uid(ssid);
                if (!uid) {
                    LOG_ERROR("{} 获取登录会话关联用户信息失败！", ssid);
                    return err_response("获取登录会话关联用户信息失败！");
                }
                req.set_user_id(*uid);
                
                // 3. 转发请求到消息子服务获取最近消息
                auto channel = _mm_channels->choose(_message_service_name);
                if (!channel) {
                    LOG_ERROR("{} 未找到可提供业务处理的消息子服务节点！", req.request_id());
                    return err_response("未找到可提供业务处理的消息子服务节点！");
                }
                
                bite_im::MsgStorageService_Stub stub(channel.get());
                brpc::Controller cntl;
                stub.GetRecentMsg(&cntl, &req, &rsp, nullptr);
                if (cntl.Failed()) {
                    LOG_ERROR("{} 消息存储子服务调用失败！", req.request_id());
                    return err_response("消息存储子服务调用失败！");
                }
                
                // 4. 返回最近消息列表给客户端
                response.set_content(rsp.SerializeAsString(), "application/x-protbuf");
            }
            /**
             * @brief 消息搜索接口
             * 
             * 在指定的聊天会话中搜索包含特定关键词的消息。基于Elasticsearch实现高性能全文搜索。
             * 
             * **搜索能力：**
             * - 全文搜索：在消息内容中查找关键词
             * - 智能分词：支持中文分词和模糊匹配
             * - 多类型支持：搜索文本消息和文件名称
             * - 时间范围：支持指定时间段搜索
             * 
             * **性能优化：**
             * - 使用Elasticsearch倒排索引
             * - 支持高亮显示匹配关键词
             * - 分页结果返回，避免大量数据传输
             * - 相关性排序，精确的结果优先
             * 
             * **权限控制：**
             * - 只能搜索用户有权访问的会话消息
             * - 会话成员身份验证
             * - 搜索范围限制在参与的会话内
             * 
             * @param request HTTP请求对象，包含session_id、会话ID、搜索关键词
             * @param response HTTP响应对象，返回搜索结果列表
             */
            void MsgSearch(const httplib::Request &request, httplib::Response &response) {
                // 1. 反序列化消息搜索请求
                MsgSearchReq req;
                MsgSearchRsp rsp;
                
                auto err_response = [&req, &rsp, &response](const std::string &errmsg) -> void {
                    rsp.set_success(false);
                    rsp.set_errmsg(errmsg);
                    response.set_content(rsp.SerializeAsString(), "application/x-protbuf");
                };
                
                bool ret = req.ParseFromString(request.body);
                if (ret == false) {
                    LOG_ERROR("消息搜索请求正文反序列化失败！");
                    return err_response("消息搜索请求正文反序列化失败！");
                }
                
                // 2. 客户端身份识别与鉴权
                std::string ssid = req.session_id();
                auto uid = _redis_session->uid(ssid);
                if (!uid) {
                    LOG_ERROR("{} 获取登录会话关联用户信息失败！", ssid);
                    return err_response("获取登录会话关联用户信息失败！");
                }
                req.set_user_id(*uid);
                
                // 3. 转发请求到消息子服务进行全文搜索
                auto channel = _mm_channels->choose(_message_service_name);
                if (!channel) {
                    LOG_ERROR("{} 未找到可提供业务处理的消息子服务节点！", req.request_id());
                    return err_response("未找到可提供业务处理的消息子服务节点！");
                }
                
                bite_im::MsgStorageService_Stub stub(channel.get());
                brpc::Controller cntl;
                stub.MsgSearch(&cntl, &req, &rsp, nullptr);
                if (cntl.Failed()) {
                    LOG_ERROR("{} 消息存储子服务调用失败！", req.request_id());
                    return err_response("消息存储子服务调用失败！");
                }
                
                // 4. 返回搜索结果给客户端
                response.set_content(rsp.SerializeAsString(), "application/x-protbuf");
            }
            // ========================================
            // 文件存储管理相关HTTP接口实现
            // ========================================
            
            /**
             * @brief 单文件下载接口
             * 
             * 提供单个文件的下载服务，支持各种类型的文件下载。
             * 
             * **支持的文件类型：**
             * - 图片文件：支持常见格式（JPG、PNG、GIF等）
             * - 语音文件：支持音频格式（MP3、WAV等）
             * - 文档文件：支持办公文档和普通文本
             * - 其他文件：任意类型的二进制文件
             * 
             * **功能特点：**
             * - 支持断点续传下载
             * - 文件权限验证（只能下载有权访问的文件）
             * - 下载计数统计
             * - 支持大文件下载
             * 
             * **安全控制：**
             * - 文件访问权限验证
             * - 用户身份验证
             * - 防盗链保护
             * 
             * @param request HTTP请求对象，包含session_id和文件ID
             * @param response HTTP响应对象，返回文件内容或下载链接
             * 
             * @note 语音文件仅用于存储和传输，不涉及语音识别功能
             */
            void GetSingleFile(const httplib::Request &request, httplib::Response &response) {
                // 1. 反序列化单文件下载请求
                GetSingleFileReq req;
                GetSingleFileRsp rsp;
                
                auto err_response = [&req, &rsp, &response](const std::string &errmsg) -> void {
                    rsp.set_success(false);
                    rsp.set_errmsg(errmsg);
                    response.set_content(rsp.SerializeAsString(), "application/x-protbuf");
                };
                
                bool ret = req.ParseFromString(request.body);
                if (ret == false) {
                    LOG_ERROR("单文件下载请求正文反序列化失败！");
                    return err_response("单文件下载请求正文反序列化失败！");
                }
                
                // 2. 客户端身份识别与鉴权
                std::string ssid = req.session_id();
                auto uid = _redis_session->uid(ssid);
                if (!uid) {
                    LOG_ERROR("{} 获取登录会话关联用户信息失败！", ssid);
                    return err_response("获取登录会话关联用户信息失败！");
                }
                req.set_user_id(*uid);
                
                // 3. 转发请求到文件子服务进行文件下载
                auto channel = _mm_channels->choose(_file_service_name);
                if (!channel) {
                    LOG_ERROR("{} 未找到可提供业务处理的文件子服务节点！", req.request_id());
                    return err_response("未找到可提供业务处理的文件子服务节点！");
                }
                
                bite_im::FileService_Stub stub(channel.get());
                brpc::Controller cntl;
                stub.GetSingleFile(&cntl, &req, &rsp, nullptr);
                if (cntl.Failed()) {
                    LOG_ERROR("{} 文件存储子服务调用失败！", req.request_id());
                    return err_response("文件存储子服务调用失败！");
                }
                
                // 4. 返回文件下载结果给客户端
                response.set_content(rsp.SerializeAsString(), "application/x-protbuf");
            }
            /**
             * @brief 批量文件下载接口
             * 
             * 支持一次性下载多个文件，提高批量操作的效率。
             * 
             * **功能特点：**
             * - 一次请求下载多个文件
             * - 支持文件打包压缩
             * - 批量权限验证
             * - 防止内存溢出（文件数量限制）
             * 
             * **使用场景：**
             * - 聊天记录导出（批量下载图片和文件）
             * - 文件夹整体下载
             * - 批量备份操作
             * 
             * **性能优化：**
             * - 支持并发下载
             * - 流式打包（边下载边压缩）
             * - 大文件分段处理
             * 
             * @param request HTTP请求对象，包含session_id和文件ID列表
             * @param response HTTP响应对象，返回打包文件或下载链接
             */
            void GetMultiFile(const httplib::Request &request, httplib::Response &response) {
                // 1. 反序列化批量文件下载请求
                GetMultiFileReq req;
                GetMultiFileRsp rsp;
                
                auto err_response = [&req, &rsp, &response](const std::string &errmsg) -> void {
                    rsp.set_success(false);
                    rsp.set_errmsg(errmsg);
                    response.set_content(rsp.SerializeAsString(), "application/x-protbuf");
                };
                
                bool ret = req.ParseFromString(request.body);
                if (ret == false) {
                    LOG_ERROR("批量文件下载请求正文反序列化失败！");
                    return err_response("批量文件下载请求正文反序列化失败！");
                }
                
                // 2. 客户端身份识别与鉴权
                std::string ssid = req.session_id();
                auto uid = _redis_session->uid(ssid);
                if (!uid) {
                    LOG_ERROR("{} 获取登录会话关联用户信息失败！", ssid);
                    return err_response("获取登录会话关联用户信息失败！");
                }
                req.set_user_id(*uid);
                
                // 3. 转发请求到文件子服务进行批量下载
                auto channel = _mm_channels->choose(_file_service_name);
                if (!channel) {
                    LOG_ERROR("{} 未找到可提供业务处理的文件子服务节点！", req.request_id());
                    return err_response("未找到可提供业务处理的文件子服务节点！");
                }
                
                bite_im::FileService_Stub stub(channel.get());
                brpc::Controller cntl;
                stub.GetMultiFile(&cntl, &req, &rsp, nullptr);
                if (cntl.Failed()) {
                    LOG_ERROR("{} 文件存储子服务调用失败！", req.request_id());
                    return err_response("文件存储子服务调用失败！");
                }
                
                // 4. 返回批量下载结果给客户端
                response.set_content(rsp.SerializeAsString(), "application/x-protbuf");
            }
            void PutSingleFile(const httplib::Request &request, httplib::Response &response) {
                PutSingleFileReq req;
                PutSingleFileRsp rsp;
                auto err_response = [&req, &rsp, &response](const std::string &errmsg) -> void {
                    rsp.set_success(false);
                    rsp.set_errmsg(errmsg);
                    response.set_content(rsp.SerializeAsString(), "application/x-protbuf");
                };
                bool ret = req.ParseFromString(request.body);
                if (ret == false) {
                    LOG_ERROR("单文件上传请求正文反序列化失败！");
                    return err_response("单文件上传请求正文反序列化失败！");
                }
                // 2. 客户端身份识别与鉴权
                std::string ssid = req.session_id();
                auto uid = _redis_session->uid(ssid);
                if (!uid) {
                    LOG_ERROR("{} 获取登录会话关联用户信息失败！", ssid);
                    return err_response("获取登录会话关联用户信息失败！");
                }
                req.set_user_id(*uid);
                // 3. 将请求转发给好友子服务进行业务处理
                auto channel = _mm_channels->choose(_file_service_name);
                if (!channel) {
                    LOG_ERROR("{} 未找到可提供业务处理的用户子服务节点！", req.request_id());
                    return err_response("未找到可提供业务处理的用户子服务节点！");
                }
                bite_im::FileService_Stub stub(channel.get());
                brpc::Controller cntl;
                stub.PutSingleFile(&cntl, &req, &rsp, nullptr);
                if (cntl.Failed()) {
                    LOG_ERROR("{} 文件存储子服务调用失败！", req.request_id());
                    return err_response("文件存储子服务调用失败！");
                }
                // 5. 向客户端进行响应
                response.set_content(rsp.SerializeAsString(), "application/x-protbuf");
            }
            void PutMultiFile(const httplib::Request &request, httplib::Response &response) {
                PutMultiFileReq req;
                PutMultiFileRsp rsp;
                auto err_response = [&req, &rsp, &response](const std::string &errmsg) -> void {
                    rsp.set_success(false);
                    rsp.set_errmsg(errmsg);
                    response.set_content(rsp.SerializeAsString(), "application/x-protbuf");
                };
                bool ret = req.ParseFromString(request.body);
                if (ret == false) {
                    LOG_ERROR("批量文件上传请求正文反序列化失败！");
                    return err_response("批量文件上传请求正文反序列化失败！");
                }
                // 2. 客户端身份识别与鉴权
                std::string ssid = req.session_id();
                auto uid = _redis_session->uid(ssid);
                if (!uid) {
                    LOG_ERROR("{} 获取登录会话关联用户信息失败！", ssid);
                    return err_response("获取登录会话关联用户信息失败！");
                }
                req.set_user_id(*uid);
                // 3. 将请求转发给好友子服务进行业务处理
                auto channel = _mm_channels->choose(_file_service_name);
                if (!channel) {
                    LOG_ERROR("{} 未找到可提供业务处理的用户子服务节点！", req.request_id());
                    return err_response("未找到可提供业务处理的用户子服务节点！");
                }
                bite_im::FileService_Stub stub(channel.get());
                brpc::Controller cntl;
                stub.PutMultiFile(&cntl, &req, &rsp, nullptr);
                if (cntl.Failed()) {
                    LOG_ERROR("{} 文件存储子服务调用失败！", req.request_id());
                    return err_response("文件存储子服务调用失败！");
                }
                // 5. 向客户端进行响应
                response.set_content(rsp.SerializeAsString(), "application/x-protbuf");
            }
            /**
             * @brief 语音识别接口（已禁用）
             * 
             * ❌ **功能已禁用**：语音转文字功能不再使用
             * 
             * 原本用于将语音文件转换为文字的接口，支持多种音频格式的语音识别。
             * 现在系统只支持语音文件的存储和传输，不提供语音转文字功能。
             * 
             * **原始功能说明：**
             * - 接收音频文件数据
             * - 调用语音识别服务进行转换
             * - 返回识别后的文字内容
             * 
             * @param request HTTP请求对象，包含语音文件数据
             * @param response HTTP响应对象，返回功能禁用提示
             */
            void SpeechRecognition(const httplib::Request &request, httplib::Response &response) {
                // ❌ 功能已禁用：语音转文字功能不再使用
                SpeechRecognitionReq req;
                SpeechRecognitionRsp rsp;
                
                LOG_DEBUG("收到语音转文字请求，但该功能已被禁用");
                
                // 直接返回功能未启用的响应
                rsp.set_success(false);
                rsp.set_errmsg("语音识别功能已禁用，仅支持语音文件存储和传输");
                response.set_content(rsp.SerializeAsString(), "application/x-protbuf");
                
                /*
                // === 原始功能实现（已禁用）===
                auto err_response = [&req, &rsp, &response](const std::string &errmsg) -> void {
                    rsp.set_success(false);
                    rsp.set_errmsg(errmsg);
                    response.set_content(rsp.SerializeAsString(), "application/x-protbuf");
                };
                
                bool ret = req.ParseFromString(request.body);
                if (ret == false) {
                    LOG_ERROR("语音识别请求正文反序列化失败！");
                    return err_response("语音识别请求正文反序列化失败！");
                }
                
                // 2. 客户端身份识别与鉴权
                std::string ssid = req.session_id();
                auto uid = _redis_session->uid(ssid);
                if (!uid) {
                    LOG_ERROR("{} 获取登录会话关联用户信息失败！", ssid);
                    return err_response("获取登录会话关联用户信息失败！");
                }
                req.set_user_id(*uid);
                
                // 3. 将请求转发给语音子服务进行业务处理
                auto channel = _mm_channels->choose(_speech_service_name);
                if (!channel) {
                    LOG_ERROR("{} 未找到可提供业务处理的语音子服务节点！", req.request_id());
                    return err_response("未找到可提供业务处理的语音子服务节点！");
                }
                
                bite_im::SpeechService_Stub stub(channel.get());
                brpc::Controller cntl;
                stub.SpeechRecognition(&cntl, &req, &rsp, nullptr);
                if (cntl.Failed()) {
                    LOG_ERROR("{} 语音识别子服务调用失败！", req.request_id());
                    return err_response("语音识别子服务调用失败！");
                }
                
                // 5. 向客户端进行响应
                response.set_content(rsp.SerializeAsString(), "application/x-protbuf");
                */
            }

            void NewMessage(const httplib::Request &request, httplib::Response &response) {
                NewMessageReq req;
                NewMessageRsp rsp;//这是给客户端的响应
                GetTransmitTargetRsp target_rsp;//这是请求子服务的响应
                auto err_response = [&req, &rsp, &response](const std::string &errmsg) -> void {
                    rsp.set_success(false);
                    rsp.set_errmsg(errmsg);
                    response.set_content(rsp.SerializeAsString(), "application/x-protbuf");
                };
                bool ret = req.ParseFromString(request.body);
                if (ret == false) {
                    LOG_ERROR("新消息请求正文反序列化失败！");
                    return err_response("新消息请求正文反序列化失败！");
                }
                // 2. 客户端身份识别与鉴权
                std::string ssid = req.session_id();
                auto uid = _redis_session->uid(ssid);
                if (!uid) {
                    LOG_ERROR("{} 获取登录会话关联用户信息失败！", ssid);
                    return err_response("获取登录会话关联用户信息失败！");
                }
                req.set_user_id(*uid);
                // 3. 将请求转发给好友子服务进行业务处理
                auto channel = _mm_channels->choose(_transmite_service_name);
                if (!channel) {
                    LOG_ERROR("{} 未找到可提供业务处理的用户子服务节点！", req.request_id());
                    return err_response("未找到可提供业务处理的用户子服务节点！");
                }
                bite_im::MsgTransmitService_Stub stub(channel.get());
                brpc::Controller cntl;
                stub.GetTransmitTarget(&cntl, &req, &target_rsp, nullptr);
                if (cntl.Failed()) {
                    LOG_ERROR("{} 消息转发子服务调用失败！", req.request_id());
                    return err_response("消息转发子服务调用失败！");
                }
                // 4. 若业务处理成功 --- 且获取被申请方长连接成功，则向被申请放进行好友申请事件通知
                if (target_rsp.success()){
                    for (int i = 0; i < target_rsp.target_id_list_size(); i++) {
                        std::string notify_uid = target_rsp.target_id_list(i);
                        if (notify_uid == *uid) continue; //不通知自己
                        auto conn = _connections->connection(notify_uid);
                        if (!conn) { continue;}
                        NotifyMessage notify;
                        notify.set_notify_type(NotifyType::CHAT_MESSAGE_NOTIFY);
                        auto msg_info = notify.mutable_new_message_info();
                        msg_info->mutable_message_info()->CopyFrom(target_rsp.message());
                        conn->send(notify.SerializeAsString(), websocketpp::frame::opcode::value::binary);
                    }
                }
                // 5. 向客户端进行响应
                rsp.set_request_id(req.request_id());
                rsp.set_success(target_rsp.success());
                rsp.set_errmsg(target_rsp.errmsg());
                response.set_content(rsp.SerializeAsString(), "application/x-protbuf");
            }
        private:
            // ========================================
            // Redis客户端组件 - 会话和状态管理
            // ========================================
            
            /** @brief Redis会话管理客户端，负责用户登录会话的存储和验证 */
            Session::ptr _redis_session;
            
            /** @brief Redis状态管理客户端，负责用户在线状态的维护和查询 */
            Status::ptr _redis_status;

            // ========================================
            // 微服务名称配置 - 用于服务发现和RPC调用
            // ========================================
            
            /** @brief 用户服务名称，处理用户注册、登录、信息管理等 */
            std::string _user_service_name;
            
            /** @brief 文件服务名称，处理文件上传、下载、存储等 */
            std::string _file_service_name;
            
            /** @brief 语音服务名称，处理语音识别功能（已禁用，仅保留配置） */
            std::string _speech_service_name;
            
            /** @brief 消息服务名称，处理消息存储、历史查询、搜索等 */
            std::string _message_service_name;
            
            /** @brief 消息传输服务名称，处理实时消息推送和传输 */
            std::string _transmite_service_name;
            
            /** @brief 好友服务名称，处理好友关系、申请、会话管理等 */
            std::string _friend_service_name;

            // ========================================
            // 服务发现和通信组件
            // ========================================
            
            /** @brief 微服务信道管理器，负责服务发现、负载均衡、健康检查 */
            ServiceManager::ptr _mm_channels;
            
            /** @brief 服务发现客户端，监听服务注册中心的服务变更事件 */
            Discovery::ptr _service_discoverer;

            // ========================================
            // 连接管理组件
            // ========================================
            
            /** @brief WebSocket长连接管理器，维护用户ID与连接的映射关系 */
            Connection::ptr _connections;

            // ========================================
            // 网络服务器组件
            // ========================================
            
            /** @brief WebSocket服务器实例，处理实时通信连接 */
            websocketpp::server<websocketpp::config::asio> _ws_server; 
            
            /** @brief HTTP服务器实例，处理RESTful API请求 */
            httplib::Server _http_server;
            
            /** @brief HTTP服务器运行线程，实现WebSocket和HTTP的并发处理 */
            std::thread _http_thread;
    };

    /**
     * @brief Gateway服务器构建器类
     * 
     * 使用Builder设计模式构建复杂的Gateway服务器实例。
     * 该类封装了Gateway服务器的创建过程，确保所有必要的组件都正确初始化。
     * 
     * **设计模式特点：**
     * - Builder模式：分步骤构建复杂对象
     * - 流式接口：支持链式调用
     * - 参数验证：在构建时检查必要参数
     * - 错误处理：如果缺少必要组件会终止程序
     * 
     * **构建步骤：**
     * 1. make_redis_object() - 配置Redis客户端
     * 2. make_discovery_object() - 配置服务发现和微服务名称
     * 3. make_server_object() - 配置服务器端口
     * 4. build() - 创建Gateway服务器实例
     * 
     * **使用示例：**
     * ```cpp
     * GatewayServerBuilder builder;
     * builder.make_redis_object("127.0.0.1", 6379, 0, true)
     *        .make_discovery_object("http://etcd:2379", "/service", ...)
     *        .make_server_object(8080, 9090);
     * auto gateway = builder.build();
     * gateway->start();
     * ```
     * 
     * @author 系统架构组
     * @date 2024
     */
    class GatewayServerBuilder {
        public:
            /**
             * @brief 构造Redis客户端对象
             * 
             * 初始化Redis连接，用于会话管理和用户状态存储。
             * 
             * @param host Redis服务器地址
             * @param port Redis服务器端口（通常为6379）
             * @param db Redis数据库编号（0-15）
             * @param keep_alive 是否启用连接保活
             */
            void make_redis_object(const std::string &host,
                int port,
                int db,
                bool keep_alive) {
                _redis_client = RedisClientFactory::create(host, port, db, keep_alive);
            }
            
            /**
             * @brief 构造服务发现客户端和信道管理对象
             * 
             * 配置微服务发现机制，注册所有需要调用的子服务。
             * 建立与etcd注册中心的连接，监听服务上下线事件。
             * 
             * **功能特点：**
             * - 自动服务发现和负载均衡
             * - 服务健康检查和故障转移
             * - 动态服务列表更新
             * 
             * @param reg_host 服务注册中心地址（etcd地址）
             * @param base_service_name 服务发现的基础路径
             * @param file_service_name 文件服务名称
             * @param speech_service_name 语音服务名称（已禁用功能）
             * @param message_service_name 消息服务名称
             * @param friend_service_name 好友服务名称
             * @param user_service_name 用户服务名称
             * @param transmite_service_name 消息传输服务名称
             */
            void make_discovery_object(const std::string &reg_host,
                const std::string &base_service_name,
                const std::string &file_service_name,
                const std::string &speech_service_name,
                const std::string &message_service_name,
                const std::string &friend_service_name,
                const std::string &user_service_name,
                const std::string &transmite_service_name) {
                
                // 保存所有微服务名称配置
                _file_service_name      = file_service_name;
                _speech_service_name    = speech_service_name;
                _message_service_name   = message_service_name;
                _friend_service_name    = friend_service_name;
                _user_service_name      = user_service_name;
                _transmite_service_name = transmite_service_name;
                
                // 创建服务管理器并声明所有需要的服务
                _mm_channels = std::make_shared<ServiceManager>();
                _mm_channels->declared(file_service_name);
                _mm_channels->declared(speech_service_name);
                _mm_channels->declared(message_service_name);
                _mm_channels->declared(friend_service_name);
                _mm_channels->declared(user_service_name);
                _mm_channels->declared(transmite_service_name);
                
                // 配置服务发现回调函数
                auto put_cb = std::bind(&ServiceManager::onServiceOnline, _mm_channels.get(), std::placeholders::_1, std::placeholders::_2);
                auto del_cb = std::bind(&ServiceManager::onServiceOffline, _mm_channels.get(), std::placeholders::_1, std::placeholders::_2);
                _service_discoverer = std::make_shared<Discovery>(reg_host, base_service_name, put_cb, del_cb);
            }
            
            /**
             * @brief 配置服务器端口信息
             * 
             * 设置Gateway服务器监听的端口。
             * 
             * @param websocket_port WebSocket服务器端口（用于实时通信）
             * @param http_port HTTP服务器端口（用于RESTful API）
             */
            void make_server_object(int websocket_port, int http_port) {
                _websocket_port = websocket_port;
                _http_port = http_port;
            }
            
            /**
             * @brief 构建Gateway服务器对象
             * 
             * 执行最终的服务器构建，检查所有必要组件是否已初始化。
             * 如果缺少关键组件，程序将终止运行。
             * 
             * **验证检查：**
             * - Redis客户端是否已初始化
             * - 服务发现组件是否已配置
             * - 信道管理器是否已创建
             * 
             * **错误处理：**
             * - 如果任何关键组件未初始化，将记录错误并调用abort()
             * - 确保服务器不会在不完整状态下启动
             * 
             * @return 完全配置好的Gateway服务器智能指针
             * @throws std::abort 如果缺少必要组件
             */
            GatewayServer::ptr build() {
                // 验证所有必要组件是否已初始化
                if (!_redis_client) {
                    LOG_ERROR("还未初始化Redis客户端模块！");
                    abort();
                }
                if (!_service_discoverer) {
                    LOG_ERROR("还未初始化服务发现模块！");
                    abort();
                }
                if (!_mm_channels) {
                    LOG_ERROR("还未初始化信道管理模块！");
                    abort();
                }
                
                // 创建并返回Gateway服务器实例
                GatewayServer::ptr server = std::make_shared<GatewayServer>(
                    _websocket_port, _http_port, _redis_client, _mm_channels, 
                    _service_discoverer, _user_service_name, _file_service_name,
                    _speech_service_name, _message_service_name, 
                    _transmite_service_name, _friend_service_name);
                return server;
            }
            
        private:
            // ========================================
            // 服务器端口配置
            // ========================================
            
            /** @brief WebSocket服务器监听端口 */
            int _websocket_port;
            
            /** @brief HTTP服务器监听端口 */
            int _http_port;

            // ========================================
            // Redis客户端配置
            // ========================================
            
            /** @brief Redis客户端连接对象 */
            std::shared_ptr<sw::redis::Redis> _redis_client;

            // ========================================
            // 微服务名称配置
            // ========================================
            
            /** @brief 文件服务名称 */
            std::string _file_service_name;
            
            /** @brief 语音服务名称（功能已禁用） */
            std::string _speech_service_name;
            
            /** @brief 消息服务名称 */
            std::string _message_service_name;
            
            /** @brief 好友服务名称 */
            std::string _friend_service_name;
            
            /** @brief 用户服务名称 */
            std::string _user_service_name;
            
            /** @brief 消息传输服务名称 */
            std::string _transmite_service_name;

            // ========================================
            // 服务发现和通信组件
            // ========================================
            
            /** @brief 微服务信道管理器 */
            ServiceManager::ptr _mm_channels;
            
            /** @brief 服务发现客户端 */
            Discovery::ptr _service_discoverer;
    };
}