/**
 * @file data_es.hpp
 * @brief Elasticsearch搜索引擎操作封装类
 * @details 基于elasticlient库实现的ES操作封装，包括用户搜索、消息搜索等功能
 *          为聊天系统提供高效的全文检索和模糊搜索服务
 */
#include "icsearch.hpp"        // ES操作封装工具类
#include "../odb/user.hxx"     // 用户数据模型  
#include "../odb/message.hxx"  // 消息数据模型
#include <boost/date_time/posix_time/posix_time.hpp>  // boost时间处理

/**
 * 聊天系统Elasticsearch功能支持列表：
 * ✅ 用户搜索 (按昵称、用户ID模糊搜索)
 * ✅ 消息搜索 (聊天会话内消息内容搜索)
 */
namespace bite_im {
    /**
     * @class ESClientFactory
     * @brief Elasticsearch客户端连接工厂类
     * @details 使用工厂模式创建和配置ES客户端连接，支持集群模式
     */
    class ESClientFactory {
        public:
            /**
             * @brief 创建Elasticsearch客户端连接
             * @param host_list ES集群主机列表 (如 {"http://127.0.0.1:9200", "http://127.0.0.1:9201"})
             * @return ES客户端对象的共享指针
             * @details 支持ES集群连接，自动负载均衡和故障转移
             */
            static std::shared_ptr<elasticlient::Client> create(const std::vector<std::string> host_list) {
                return std::make_shared<elasticlient::Client>(host_list);
            }
    };
    /**
     * @class ESUser
     * @brief 用户搜索管理类
     * @details 管理用户数据在Elasticsearch中的索引、插入和搜索操作
     *          支持按用户ID、昵称等字段进行模糊搜索，用于实现用户查找功能
     */
    class ESUser {
        public:
            using ptr = std::shared_ptr<ESUser>;
            
            /**
             * @brief 构造函数
             * @param client ES客户端连接对象
             * @details 通过依赖注入接收ES连接，实现松耦合设计
             */
            ESUser(const std::shared_ptr<elasticlient::Client> &client):
                _es_client(client){}
            
            /**
             * @brief 创建用户索引
             * @return true-创建成功，false-创建失败
             * @details 在ES中创建user索引，定义字段映射和分析器配置
             *          索引结构：用户ID(keyword)、昵称(text)、描述(text)、头像ID(keyword)
             */
            bool createIndex() {
                bool ret = ESIndex(_es_client, "user")
                    .append("user_id", "keyword", "standard", true)      // 用户ID：精确匹配
                    .append("nickname")                                  // 昵称：全文搜索(默认text类型)
                    .append("description", "text", "standard", false)   // 描述：全文搜索，不建索引
                    .append("avatar_id", "keyword", "standard", false)  // 头像ID：精确匹配
                    .create();
                if (ret == false) {
                    LOG_INFO("用户信息索引创建失败!");
                    return false;
                }
                LOG_INFO("用户信息索引创建成功!");
                return true;
            }
            /**
             * @brief 添加/更新用户数据到ES索引
             * @param uid 用户ID
             * @param nickname 用户昵称
             * @param description 用户描述/签名
             * @param avatar_id 用户头像文件ID
             * @return true-操作成功，false-操作失败
             * @details 将用户数据插入到ES的user索引中，支持插入和更新操作
             *          使用用户ID作为文档ID，确保数据唯一性
             */
            bool appendData(const std::string &uid,
                const std::string &nickname,
                const std::string &description,
                const std::string &avatar_id) {
                bool ret = ESInsert(_es_client, "user")
                    .append("user_id", uid)
                    .append("nickname", nickname)
                    .append("description", description)
                    .append("avatar_id", avatar_id)
                    .insert(uid);                              // 使用uid作为文档ID
                if (ret == false) {
                    LOG_ERROR("用户数据插入/更新失败!");
                    return false;
                }
                LOG_INFO("用户数据新增/更新成功!");
                return true;
            }
            /**
             * @brief 搜索用户
             * @param key 搜索关键词 (支持用户ID、昵称模糊匹配)
             * @param uid_list 排除的用户ID列表 (避免搜索到自己或已添加的好友)
             * @return 匹配的用户对象列表
             * @details 在ES的user索引中进行多字段搜索，支持以下搜索策略：
             *          - 用户ID精确匹配 (should条件)
             *          - 昵称模糊匹配 (should条件)
             *          - 排除指定用户ID (must_not条件)
             */
            std::vector<User> search(const std::string &key, const std::vector<std::string> &uid_list) {
                std::vector<User> res;
                Json::Value json_user = ESSearch(_es_client, "user")
                    .append_should_match("user_id.keyword", key)         // 按用户ID精确匹配
                    .append_should_match("nickname", key)                // 按昵称模糊匹配
                    .append_must_not_terms("user_id.keyword", uid_list) // 排除指定用户ID列表
                    .search();
                if (json_user.isArray() == false) {
                    LOG_ERROR("用户搜索结果为空，或者结果不是数组类型");
                    return res;
                }
                int sz = json_user.size();
                LOG_DEBUG("检索结果条目数量：{}", sz);
                for (int i = 0; i < sz; i++) {
                    User user;
                    user.user_id(json_user[i]["_source"]["user_id"].asString());
                    user.nickname(json_user[i]["_source"]["nickname"].asString());
                    user.description(json_user[i]["_source"]["description"].asString());
                    user.avatar_id(json_user[i]["_source"]["avatar_id"].asString());
                    res.push_back(user);
                }
                return res;
            }
        private:
            
            /**
             * @brief ES客户端连接对象
             * @details 用于执行所有用户相关的ES操作
             */
            std::shared_ptr<elasticlient::Client> _es_client;
    };

    /**
     * @class ESMessage
     * @brief 消息搜索管理类
     * @details 管理聊天消息在Elasticsearch中的索引、插入、删除和搜索操作
     *          支持在指定聊天会话中按消息内容进行全文搜索，用于实现聊天记录搜索功能
     */
    class ESMessage {
        public:
            using ptr = std::shared_ptr<ESMessage>;
            
            /**
             * @brief 构造函数
             * @param es_client ES客户端连接对象
             * @details 通过依赖注入接收ES连接，用于执行消息相关操作
             */
            ESMessage(const std::shared_ptr<elasticlient::Client> &es_client):
                _es_client(es_client){}
            /**
             * @brief 创建消息索引
             * @return true-创建成功，false-创建失败
             * @details 在ES中创建message索引，定义消息相关字段的映射配置
             *          索引结构：用户ID、消息ID、创建时间、会话ID、消息内容
             */
            bool createIndex() {
                bool ret = ESIndex(_es_client, "message")
                    .append("user_id", "keyword", "standard", false)        // 发送者用户ID
                    .append("message_id", "keyword", "standard", false)     // 消息唯一标识
                    .append("create_time", "long", "standard", false)       // 消息创建时间戳
                    .append("chat_session_id", "keyword", "standard", true) // 聊天会话ID(建索引)
                    .append("content")                                      // 消息内容(text类型,支持全文搜索)
                    .create();
                if (ret == false) {
                    LOG_INFO("消息信息索引创建失败!");
                    return false;
                }
                LOG_INFO("消息信息索引创建成功!");
                return true;
            }
            /**
             * @brief 添加/更新消息数据到ES索引
             * @param user_id 发送消息的用户ID
             * @param message_id 消息唯一标识
             * @param create_time 消息创建时间戳
             * @param chat_session_id 所属聊天会话ID
             * @param content 消息内容
             * @return true-操作成功，false-操作失败
             * @details 将消息数据插入到ES的message索引中，使用消息ID作为文档ID
             */
            bool appendData(const std::string &user_id,
                const std::string &message_id,
                const long create_time,
                const std::string &chat_session_id,
                const std::string &content) {
                bool ret = ESInsert(_es_client, "message")
                    .append("message_id", message_id)           // 消息ID
                    .append("create_time", create_time)         // 创建时间
                    .append("user_id", user_id)                // 发送者用户ID
                    .append("chat_session_id", chat_session_id)// 会话ID
                    .append("content", content)                // 消息内容
                    .insert(message_id);                       // 使用message_id作为文档ID
                if (ret == false) {
                    LOG_ERROR("消息数据插入/更新失败!");
                    return false;
                }
                LOG_INFO("消息数据新增/更新成功!");
                return true;
            }
            /**
             * @brief 删除消息数据
             * @param mid 要删除的消息ID
             * @return true-删除成功，false-删除失败
             * @details 从ES的message索引中删除指定的消息文档
             *          用于实现消息撤回等功能
             */
            bool remove(const std::string &mid) {
                bool ret = ESRemove(_es_client, "message").remove(mid);
                if (ret == false) {
                    LOG_ERROR("消息数据删除失败!");
                    return false;
                }
                LOG_INFO("消息数据删除成功!");
                return true;
            }
            /**
             * @brief 在指定会话中搜索消息
             * @param key 搜索关键词 (在消息内容中进行全文搜索)
             * @param ssid 聊天会话ID (限定搜索范围)
             * @return 匹配的消息对象列表
             * @details 在ES的message索引中搜索消息，搜索策略：
             *          - 必须匹配指定的会话ID (must条件)
             *          - 消息内容包含关键词 (must条件，全文搜索)
             *          用于实现聊天记录内的消息搜索功能
             */
            std::vector<bite_im::Message> search(const std::string &key, const std::string &ssid) {
                std::vector<bite_im::Message> res;
                Json::Value json_message = ESSearch(_es_client, "message")
                    .append_must_term("chat_session_id.keyword", ssid)    // 必须匹配会话ID
                    .append_must_match("content", key)                    // 消息内容包含关键词
                    .search();
                if (json_message.isArray() == false) {
                    LOG_ERROR("消息搜索结果为空，或者结果不是数组类型");
                    return res;
                }
                int sz = json_message.size();
                LOG_DEBUG("检索结果条目数量：{}", sz);
                // 遍历搜索结果，构造Message对象
                for (int i = 0; i < sz; i++) {
                    bite_im::Message message;
                    message.user_id(json_message[i]["_source"]["user_id"].asString());
                    message.message_id(json_message[i]["_source"]["message_id"].asString());
                    // 将时间戳转换为boost::posix_time::ptime格式
                    boost::posix_time::ptime ctime(boost::posix_time::from_time_t(
                        json_message[i]["_source"]["create_time"].asInt64()));
                    message.create_time(ctime);
                    message.session_id(json_message[i]["_source"]["chat_session_id"].asString());
                    message.content(json_message[i]["_source"]["content"].asString());
                    res.push_back(message);
                }
                return res;
            }
            
        private:
            /**
             * @brief ES客户端连接对象
             * @details 用于执行所有消息相关的ES操作
             */
            std::shared_ptr<elasticlient::Client> _es_client;
    };
}