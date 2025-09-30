/**
 * @file data_redis.hpp
 * @brief Redis数据库操作封装类
 * @details 基于redis++库实现的Redis操作封装，包括会话管理、用户状态管理等功能
 */
#include <sw/redis++/redis.h>
#include <iostream>

/**
 * 聊天系统Redis功能支持列表：
 * ✅ 用户会话管理 (Session ID <-> User ID映射)
 * ✅ 用户在线状态管理 (在线用户列表)
 */
namespace bite_im {
    /**
     * @class RedisClientFactory
     * @brief Redis客户端连接工厂类
     * @details 使用工厂模式创建和配置Redis客户端连接，支持连接池和长连接设置
     */
    class RedisClientFactory {
        public:
            /**
             * @brief 创建Redis客户端连接
             * @param host Redis服务器主机地址 (如 "127.0.0.1")
             * @param port Redis服务器端口号 (默认6379)
             * @param db Redis数据库索引 (0-15)
             * @param keep_alive 是否保持长连接
             * @return Redis客户端对象的共享指针
             * @details 创建配置完整的Redis连接，支持连接复用和自动重连
             */
            static std::shared_ptr<sw::redis::Redis> create(
                const std::string &host,
                int port,
                int db,
                bool keep_alive) {
                // 配置Redis连接选项
                sw::redis::ConnectionOptions opts;
                opts.host = host;           // 设置服务器地址
                opts.port = port;           // 设置端口号
                opts.db = db;               // 选择数据库索引
                opts.keep_alive = keep_alive; // 设置长连接选项
                
                // 创建Redis客户端实例
                auto res = std::make_shared<sw::redis::Redis>(opts);
                return res;
            }
    };
    /**
     * @class Session
     * @brief 用户会话管理类
     * @details 管理用户登录会话，维护SessionID与UserID的映射关系
     *          用于实现用户身份认证和会话状态跟踪
     */
    class Session {
        public:
            using ptr = std::shared_ptr<Session>;
            
            /**
             * @brief 构造函数
             * @param redis_client Redis客户端连接对象
             * @details 通过依赖注入的方式接收Redis连接，实现松耦合设计
             */
            Session(const std::shared_ptr<sw::redis::Redis> &redis_client):
                _redis_client(redis_client){}
            
            /**
             * @brief 添加会话映射
             * @param ssid 会话ID (Session ID)
             * @param uid 用户ID (User ID)
             * @details 在Redis中存储 ssid -> uid 的映射关系
             *          Redis命令: SET ssid uid
             */
            void append(const std::string &ssid, const std::string &uid) {
                _redis_client->set(ssid, uid);
            }
            
            /**
             * @brief 删除会话
             * @param ssid 要删除的会话ID
             * @details 从Redis中删除指定的会话记录，通常在用户登出时调用
             *          Redis命令: DEL ssid
             */
            void remove(const std::string &ssid) {
                _redis_client->del(ssid);
            }
            
            /**
             * @brief 根据会话ID获取用户ID
             * @param ssid 会话ID
             * @return 可选的用户ID字符串，如果会话不存在则返回空
             * @details 通过会话ID查找对应的用户ID，用于身份验证
             *          Redis命令: GET ssid
             */
            sw::redis::OptionalString uid(const std::string &ssid) {
                return _redis_client->get(ssid);
            }
            
        private:
            /**
             * @brief Redis客户端连接对象
             * @details 用于执行所有Redis操作的客户端实例
             */
            std::shared_ptr<sw::redis::Redis> _redis_client;
    };
    /**
     * @class Status
     * @brief 用户在线状态管理类
     * @details 管理用户的在线/离线状态，维护当前在线用户列表
     *          用于实现即时通讯中的用户状态显示和消息推送路由
     */
    class Status {
        public:
            using ptr = std::shared_ptr<Status>;
            
            /**
             * @brief 构造函数
             * @param redis_client Redis客户端连接对象
             * @details 接收Redis连接实例，用于执行状态相关的操作
             */
            Status(const std::shared_ptr<sw::redis::Redis> &redis_client):
                _redis_client(redis_client){}
            
            /**
             * @brief 标记用户为在线状态
             * @param uid 用户ID
             * @details 在Redis中设置用户在线标记，值为空字符串表示仅作为标记使用
             *          Redis命令: SET uid ""
             *          应用场景: 用户登录成功后调用
             */
            void append(const std::string &uid) {
                _redis_client->set(uid, "");
            }
            
            /**
             * @brief 移除用户在线状态
             * @param uid 用户ID  
             * @details 从Redis中删除用户在线标记，表示用户离线
             *          Redis命令: DEL uid
             *          应用场景: 用户主动登出或连接断开时调用
             */
            void remove(const std::string &uid) {
                _redis_client->del(uid);
            }
            
            /**
             * @brief 检查用户是否在线
             * @param uid 用户ID
             * @return true-用户在线，false-用户离线
             * @details 通过检查Redis中是否存在用户ID的键来判断在线状态
             *          Redis命令: GET uid
             *          应用场景: 发送消息前检查目标用户是否在线
             */
            bool exists(const std::string &uid) {
                auto res = _redis_client->get(uid);
                if (res) return true;      // 存在键值，用户在线
                return false;              // 不存在键值，用户离线
            }
            
        private:
            /**
             * @brief Redis客户端连接对象
             * @details 执行用户状态相关Redis操作的客户端实例
             */
            std::shared_ptr<sw::redis::Redis> _redis_client;
    };
    
}