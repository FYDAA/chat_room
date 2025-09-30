/**
 * @file connection.hpp
 * @brief WebSocket长连接管理模块 - 网关服务核心连接管理组件
 * 
 * 本文件定义了Gateway服务中用于管理WebSocket长连接的核心类。
 * 主要功能包括：
 * - 维护用户ID与WebSocket连接的双向映射关系
 * - 提供线程安全的连接增删查操作
 * - 支持基于用户ID的连接查找和基于连接的用户信息获取
 * 
 * 技术特点：
 * - 使用WebSocketPP库实现WebSocket服务器功能
 * - 采用ASIO无TLS配置，适合内网高性能通信
 * - 线程安全设计，支持并发访问
 * - 双向索引设计，提高查找效率

 * 
 * @author 系统架构组
 * @date 2024
 */

#include <websocketpp/config/asio_no_tls.hpp>
#include <websocketpp/server.hpp>
#include "logger.hpp"

namespace bite_im {

/** @brief WebSocket服务器类型定义，使用ASIO无TLS配置 */
typedef websocketpp::server<websocketpp::config::asio> server_t;

/**
 * @class Connection
 * @brief WebSocket长连接管理器
 * 
 * 这个类负责管理Gateway服务中的所有WebSocket长连接，提供用户ID与连接之间的双向映射。
 * 主要解决以下问题：
 * 1. 根据用户ID快速找到对应的WebSocket连接（用于消息推送）
 * 2. 根据WebSocket连接快速获取用户信息（用于连接管理）
 * 3. 线程安全的连接生命周期管理
 * 
 * 设计模式：
 * - 使用RAII管理资源生命周期
 * - 采用双向索引提高查找效率
 * - 使用互斥锁保证线程安全
 */
class Connection {
    public:
        /**
         * @struct Client
         * @brief 客户端信息结构体
         * 
         * 存储与WebSocket连接关联的客户端基本信息，包括用户ID和会话ID。
         * 这些信息用于：
         * - 用户身份识别
         * - 会话状态管理
         * - 消息路由和权限控制
         */
        struct Client {
            /**
             * @brief 构造函数，初始化客户端信息
             * @param u 用户唯一标识符
             * @param s 会话唯一标识符（用于会话管理和安全验证）
             */
            Client(const std::string &u, const std::string &s):uid(u), ssid(s){}
            
            std::string uid;  ///< 用户唯一标识符，用于用户识别和消息路由
            std::string ssid; ///< 会话唯一标识符，用于会话状态管理和安全验证
        };
        
        /** @brief Connection智能指针类型定义，便于内存管理 */
        using ptr = std::shared_ptr<Connection>;
        
        /**
         * @brief 默认构造函数
         * 
         * 初始化Connection对象，创建空的连接映射表。
         * 互斥锁会自动初始化为未锁定状态。
         */
        Connection(){}
        
        /**
         * @brief 析构函数
         * 
         * 清理资源，所有连接映射会自动释放。
         * 注意：这里不主动关闭WebSocket连接，连接的关闭应该由上层逻辑处理。
         */
        ~Connection() {}
        
        /**
         * @brief 新增WebSocket长连接
         * 
         * 将新的WebSocket连接与用户信息建立映射关系。
         * 这个方法会在用户成功建立WebSocket连接并通过身份验证后调用。
         * 
         * @param conn WebSocket连接智能指针
         * @param uid 用户唯一标识符
         * @param ssid 会话唯一标识符
         * 
         * 操作流程：
         * 1. 获取互斥锁（保证线程安全）
         * 2. 在用户ID映射表中添加 uid -> conn 的映射
         * 3. 在连接映射表中添加 conn -> Client(uid,ssid) 的映射
         * 4. 记录调试日志
         * 
         * 注意：如果用户已存在连接，会覆盖旧连接（支持用户多设备登录的最后登录策略）
         */
        void insert(const server_t::connection_ptr &conn, 
            const std::string &uid, const std::string &ssid) {
            std::unique_lock<std::mutex> lock(_mutex);
            _uid_connections.insert(std::make_pair(uid, conn));
            _conn_clients.insert(std::make_pair(conn, Client(uid, ssid)));
            LOG_DEBUG("新增长连接用户信息：{}-{}-{}", (size_t)conn.get(), uid, ssid);
        }
        
        /**
         * @brief 根据用户ID获取WebSocket连接
         * 
         * 用于消息推送场景，根据目标用户ID找到对应的WebSocket连接。
         * 
         * @param uid 用户唯一标识符
         * @return WebSocket连接智能指针，如果用户不在线则返回空指针
         * 
         * 使用场景：
         * - 实时消息推送
         * - 好友状态变更通知
         * - 系统通知推送
         * 
         * @note 返回空指针表示用户当前不在线或连接已断开
         */
        server_t::connection_ptr connection(const std::string &uid) {
            std::unique_lock<std::mutex> lock(_mutex);
            auto it = _uid_connections.find(uid);
            if (it == _uid_connections.end()) {
                LOG_ERROR("未找到 {} 客户端的长连接！", uid);
                return server_t::connection_ptr();
            }
            LOG_DEBUG("找到 {} 客户端的长连接！", uid);
            return it->second;
        }
        
        /**
         * @brief 根据WebSocket连接获取客户端信息
         * 
         * 用于连接管理场景，根据WebSocket连接获取对应的用户信息。
         * 
         * @param conn WebSocket连接智能指针
         * @param uid [输出参数] 用户唯一标识符
         * @param ssid [输出参数] 会话唯一标识符
         * @return bool 成功返回true，失败返回false
         * 
         * 使用场景：
         * - 连接断开时的清理工作
         * - 消息接收时的用户身份验证
         * - 权限检查和会话管理
         * 
         * @note 如果连接不存在，uid和ssid参数不会被修改
         */
        bool client(const server_t::connection_ptr &conn, std::string &uid, std::string &ssid) {
            std::unique_lock<std::mutex> lock(_mutex);
            auto it = _conn_clients.find(conn);
            if (it == _conn_clients.end()) {
                LOG_ERROR("获取-未找到长连接 {} 对应的客户端信息！", (size_t)conn.get());
                return false;
            }
            uid = it->second.uid;
            ssid = it->second.ssid;
            LOG_DEBUG("获取长连接客户端信息成功！");
            return true;
        }
        
        /**
         * @brief 移除WebSocket长连接
         * 
         * 当WebSocket连接断开时，清理相关的映射关系。
         * 这个方法通常在连接断开事件处理中被调用。
         * 
         * @param conn 要移除的WebSocket连接智能指针
         * 
         * 操作流程：
         * 1. 获取互斥锁（保证线程安全）
         * 2. 根据连接查找对应的客户端信息
         * 3. 从用户ID映射表中移除对应的条目
         * 4. 从连接映射表中移除对应的条目
         * 5. 记录调试日志
         * 
         * 注意：如果连接不存在，会记录错误日志但不会抛出异常
         */
        void remove(const server_t::connection_ptr &conn) {
            std::unique_lock<std::mutex> lock(_mutex);
            auto it = _conn_clients.find(conn);
            if (it == _conn_clients.end()) {
                LOG_ERROR("删除-未找到长连接 {} 对应的客户端信息！", (size_t)conn.get());
                return;
            }
            _uid_connections.erase(it->second.uid);
            _conn_clients.erase(it);
            LOG_DEBUG("删除长连接信息完毕！");
        }
        
    private:
        /** @brief 互斥锁，保护共享数据结构的线程安全访问 */
        std::mutex _mutex;
        
        /** 
         * @brief 用户ID到WebSocket连接的映射表
         * 
         * 键：用户唯一标识符（string）
         * 值：WebSocket连接智能指针
         * 
         * 用途：根据用户ID快速找到对应的WebSocket连接，主要用于消息推送场景
         */
        std::unordered_map<std::string, server_t::connection_ptr> _uid_connections;
        
        /**
         * @brief WebSocket连接到客户端信息的映射表
         * 
         * 键：WebSocket连接智能指针
         * 值：客户端信息结构体（包含用户ID和会话ID）
         * 
         * 用途：根据WebSocket连接快速获取用户信息，主要用于连接管理和身份验证场景
         */
        std::unordered_map<server_t::connection_ptr, Client> _conn_clients;
};
}