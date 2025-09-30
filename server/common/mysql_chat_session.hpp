/**
 * @file mysql_chat_session.hpp
 * @brief 聊天会话表的MySQL数据访问层封装
 * 
 * 这个文件定义了ChatSessionTable类，提供了对chat_session表的完整CRUD操作。
 * 该类封装了聊天会话的数据库操作，包括创建会话、删除会话、查询会话和获取会话列表。
 * 
 * 核心特性：
 * - 会话管理：支持单聊和群聊两种会话类型的完整生命周期管理
 * - 级联删除：删除会话时自动删除相关的会话成员记录
 * - 复杂查询：通过ODB视图支持高效的联表查询
 * - 事务安全：所有数据库操作都在事务中进行，确保数据一致性
 * 
 */

#pragma once
#include "mysql.hpp"                     // MySQL数据库连接和基础设施
#include "chat_session.hxx"              // ChatSession ODB映射类和视图结构
#include "chat_session-odb.hxx"          // ODB自动生成的聊天会话表操作代码
#include "mysql_chat_session_member.hpp" // 聊天会话成员表的数据访问层

namespace bite_im {

/**
 * @class ChatSessionTable
 * @brief 聊天会话表数据访问对象 (DAO)
 * 
 * 这个类提供了对chat_session表的完整数据访问接口，封装了所有与聊天会话相关的数据库操作。
 * 采用DAO模式将业务逻辑与数据库操作分离，提供简洁、安全的API接口。
 * 
 * 聊天会话的管理范围：
 * 1. 单聊会话：两个用户之间的私人对话
 * 2. 群聊会话：多个用户参与的群组对话
 * 3. 会话成员：管理会话的参与用户
 * 4. 级联操作：删除会话时同时清理相关数据
 * 
 * 设计特点：
 * - 智能指针：通过shared_ptr管理实例生命周期
 * - 事务管理：所有写操作都在事务中执行，保证原子性
 * - 视图查询：利用ODB视图进行高效的联表查询
 * - 级联删除：确保数据完整性，避免孤立数据
 */
class ChatSessionTable {
    public:
        /// 类型别名：智能指针类型，便于内存管理
        using ptr = std::shared_ptr<ChatSessionTable>;
        
        /**
         * @brief 构造函数
         * @param db ODB数据库连接对象的智能指针
         * 
         * 初始化ChatSessionTable实例，建立与数据库的连接。
         * 通过依赖注入的方式接收数据库连接，提高了代码的可测试性。
         */
        ChatSessionTable(const std::shared_ptr<odb::core::database> &db):_db(db){}
        
        /**
         * @brief 插入新的聊天会话记录
         * @param cs 聊天会话对象的引用，包含会话的完整信息
         * @return true 成功插入会话记录，false 插入失败
         * 
         * 在数据库中创建一条新的聊天会话记录。该方法接收一个ChatSession对象，
         * 其中包含chat_session_id、chat_session_name、chat_session_type等会话信息。
         * 
         * 执行过程：
         * 1. 开启数据库事务
         * 2. 持久化ChatSession对象到数据库
         * 3. 提交事务（如果成功）或回滚（如果异常）
         * 
         * 使用场景：
         * - 建立新的单聊会话（好友申请通过后）
         * - 创建新的群聊会话（群组创建时）
         * - 通常配合ChatSessionMemberTable使用，同时添加会话成员
         * 
         * 注意：此方法只创建会话记录，会话成员需要单独添加
         */
        bool insert(ChatSession &cs) {
            try {
                // 开启数据库事务，确保插入操作的原子性
                odb::transaction trans(_db->begin());
                
                // 持久化聊天会话对象到数据库
                _db->persist(cs);
                
                // 提交事务，使更改生效
                trans.commit();
                
            } catch (std::exception &e) {
                // 异常处理：记录错误日志并返回失败状态
                LOG_ERROR("新增会话失败 {}:{}！", cs.chat_session_name(), e.what());
                return false;
            }
            return true;
        }
        
        /**
         * @brief 通过会话ID删除聊天会话（级联删除）
         * @param ssid 聊天会话ID
         * @return true 成功删除会话，false 删除失败
         * 
         * 从数据库中删除指定的聊天会话及其所有相关数据。该方法执行级联删除，
         * 确保删除会话的同时也删除所有会话成员记录，维护数据完整性。
         * 
         * 执行过程：
         * 1. 开启数据库事务
         * 2. 删除chat_session表中的会话记录
         * 3. 删除chat_session_member表中的所有成员记录
         * 4. 提交事务
         * 
         * 级联删除的必要性：
         * - 避免孤立的会话成员记录
         * - 保持数据库的参照完整性
         * - 防止内存泄漏和数据污染
         * 
         * 使用场景：
         * - 群聊解散时删除群聊会话
         * - 管理员清理无效会话
         * - 系统维护时批量清理数据
         */
        bool remove(const std::string &ssid) {
            try {
                // 开启数据库事务
                odb::transaction trans(_db->begin());
                
                // 定义ChatSession查询类型别名
                typedef odb::query<ChatSession> query;
                typedef odb::result<ChatSession> result;
                
                // 删除聊天会话记录
                _db->erase_query<ChatSession>(query::chat_session_id == ssid);
                
                // 定义ChatSessionMember查询类型别名，进行级联删除
                typedef odb::query<ChatSessionMember> mquery;
                // 删除所有相关的会话成员记录
                _db->erase_query<ChatSessionMember>(mquery::session_id == ssid);
                
                // 提交事务
                trans.commit();
                
            } catch (std::exception &e) {
                // 异常处理：记录错误日志并返回失败状态
                LOG_ERROR("删除会话失败 {}:{}！", ssid, e.what());
                return false;
            }
            return true;
        }
        
        /**
         * @brief 通过用户ID对删除单聊会话（重载方法）
         * @param uid 用户ID（单聊参与者之一）
         * @param pid 对方用户ID（单聊参与者之一）
         * @return true 成功删除单聊会话，false 删除失败
         * 
         * 根据单聊会话的两个参与者删除对应的单聊会话。该方法首先通过
         * SingleChatSession视图查找对应的会话ID，然后执行级联删除。
         * 
         * 执行过程：
         * 1. 开启数据库事务
         * 2. 使用SingleChatSession视图查询会话ID
         * 3. 根据查询到的会话ID删除chat_session记录
         * 4. 删除相关的chat_session_member记录
         * 5. 提交事务
         * 
         * 查询逻辑：
         * - 会话类型必须是SINGLE（单聊）
         * - csm1.user_id == uid（用户1）
         * - csm2.user_id == pid（用户2）
         * - 确保找到的是指定两人之间的单聊
         * 
         * 使用场景：
         * - 删除好友关系时同时删除单聊会话
         * - 用户主动删除与某人的聊天记录
         * - 隐私保护：彻底清除聊天痕迹
         * 
         * 注意：此方法专用于单聊，群聊请使用会话ID删除
         */
        bool remove(const std::string &uid, const std::string &pid) {
            try {
                // 开启数据库事务
                odb::transaction trans(_db->begin());
                
                // 定义SingleChatSession视图查询类型别名
                typedef odb::query<SingleChatSession> query;
                typedef odb::result<SingleChatSession> result;
                
                // 通过SingleChatSession视图查找指定两人的单聊会话
                // 查询条件：单聊类型 + 两个特定用户
                auto res = _db->query_one<SingleChatSession>(
                    query::csm1::user_id == uid && 
                    query::csm2::user_id == pid && 
                    query::css::chat_session_type == ChatSessionType::SINGLE);
                
                // 获取查询到的会话ID
                std::string cssid = res->chat_session_id;
                
                // 定义ChatSession查询类型别名
                typedef odb::query<ChatSession> cquery;
                // 删除聊天会话记录
                _db->erase_query<ChatSession>(cquery::chat_session_id == cssid);
                
                // 定义ChatSessionMember查询类型别名，进行级联删除
                typedef odb::query<ChatSessionMember> mquery;
                // 删除所有相关的会话成员记录
                _db->erase_query<ChatSessionMember>(mquery::session_id == cssid);
                
                // 提交事务
                trans.commit();
                
            } catch (std::exception &e) {
                // 异常处理：记录错误日志并返回失败状态
                LOG_ERROR("删除会话失败 {}-{}:{}！", uid, pid, e.what());
                return false;
            }
            return true;
        }
        
        /**
         * @brief 通过会话ID查询聊天会话信息
         * @param ssid 聊天会话ID
         * @return 聊天会话对象的智能指针，如果不存在或出错则返回空指针
         * 
         * 根据会话ID从数据库中查询对应的聊天会话详细信息。返回完整的
         * ChatSession对象，包含会话的所有属性。
         * 
         * 执行过程：
         * 1. 开启数据库事务（只读事务）
         * 2. 根据会话ID查询chat_session表
         * 3. 将查询结果封装到智能指针中
         * 4. 提交事务并返回结果
         * 
         * 返回值处理：
         * - 成功：返回包含ChatSession对象的智能指针
         * - 失败/不存在：返回空的智能指针
         * - 调用方可通过指针的有效性判断查询结果
         * 
         * 使用场景：
         * - 消息发送前验证会话存在性
         * - 获取会话详细信息用于界面显示
         * - 权限检查：验证用户是否有访问该会话的权限
         * - 会话管理：获取会话配置和设置
         * 
         * 性能优化：
         * - 利用chat_session_id字段的唯一索引，查询速度快
         * - 使用query_one优化，确保最多只返回一条记录
         */
        std::shared_ptr<ChatSession> select(const std::string &ssid) {
            std::shared_ptr<ChatSession> res;  // 存储查询结果的智能指针
            
            try {
                // 开启只读事务
                odb::transaction trans(_db->begin());
                
                // 定义ODB查询和结果类型别名
                typedef odb::query<ChatSession> query;
                typedef odb::result<ChatSession> result;
                
                // 查询指定ID的聊天会话，使用query_one确保唯一性
                res.reset(_db->query_one<ChatSession>(query::chat_session_id == ssid));
                
                // 提交事务
                trans.commit();
                
            } catch (std::exception &e) {
                // 异常处理：记录错误日志，返回空指针
                LOG_ERROR("通过会话ID获取会话信息失败 {}:{}！", ssid, e.what());
            }
            
            return res;
        }
        
        /**
         * @brief 获取指定用户的所有单聊会话列表
         * @param uid 用户ID
         * @return SingleChatSession视图对象的vector，包含会话ID和对方用户ID
         * 
         * 查询指定用户参与的所有单聊会话，返回SingleChatSession视图的列表。
         * 该视图包含会话ID和对方用户ID，便于界面显示和消息路由。
         * 
         * 执行过程：
         * 1. 开启数据库事务
         * 2. 使用SingleChatSession视图进行联表查询
         * 3. 查询条件：单聊类型 + 指定用户参与 + 排除自己
         * 4. 遍历查询结果，收集到vector中
         * 5. 提交事务并返回结果
         * 
         * 查询逻辑详解：
         * - chat_session_type == SINGLE：只查询单聊会话
         * - csm1.user_id == uid：当前用户是会话成员
         * - csm2.user_id != csm1.user_id：排除自己，获取对方信息
         * 
         * 返回数据结构：
         * - chat_session_id：会话唯一标识
         * - friend_id：对方用户ID（即聊天对象）
         * 
         * 使用场景：
         * - 聊天列表界面：显示所有单聊对话
         * - 快速访问：通过对方用户ID快速定位会话
         * - 消息路由：根据用户关系找到对应会话
         * - 状态同步：更新单聊会话的未读状态
         * 
         * 性能优化：
         * - 利用ODB视图的预编译查询，性能较高
         * - 使用索引优化的联表查询
         * - 迭代器遍历，内存效率良好
         */
        std::vector<SingleChatSession> singleChatSession(const std::string &uid) {
            std::vector<SingleChatSession> res;  // 存储单聊会话的结果容器
            
            try {
                // 开启数据库事务
                odb::transaction trans(_db->begin());
                
                // 定义SingleChatSession视图查询类型别名
                typedef odb::query<SingleChatSession> query;
                typedef odb::result<SingleChatSession> result;
                
                // 查询指定用户的所有单聊会话
                // 查询条件：单聊类型 + 用户参与 + 排除自己
                result r(_db->query<SingleChatSession>(
                    query::css::chat_session_type == ChatSessionType::SINGLE && 
                    query::csm1::user_id == uid && 
                    query::csm2::user_id != query::csm1::user_id));
                
                // 遍历查询结果，收集单聊会话信息
                for (result::iterator i(r.begin()); i != r.end(); ++i) {
                    res.push_back(*i);  // 将SingleChatSession对象添加到结果列表
                }
                
                // 提交事务
                trans.commit();
                
            } catch (std::exception &e) {
                // 异常处理：记录错误日志，返回空列表
                LOG_ERROR("获取用户 {} 的单聊会话失败:{}！", uid, e.what());
            }
            
            return res;
        }
        
        /**
         * @brief 获取指定用户的所有群聊会话列表
         * @param uid 用户ID
         * @return GroupChatSession视图对象的vector，包含会话ID和群聊名称
         * 
         * 查询指定用户参与的所有群聊会话，返回GroupChatSession视图的列表。
         * 该视图包含会话ID和群聊名称，便于界面显示和群组管理。
         * 
         * 执行过程：
         * 1. 开启数据库事务
         * 2. 使用GroupChatSession视图进行联表查询
         * 3. 查询条件：群聊类型 + 指定用户是群成员
         * 4. 遍历查询结果，收集到vector中
         * 5. 提交事务并返回结果
         * 
         * 查询逻辑详解：
         * - chat_session_type == GROUP：只查询群聊会话
         * - csm.user_id == uid：当前用户是群组成员
         * 
         * 返回数据结构：
         * - chat_session_id：群聊会话唯一标识
         * - chat_session_name：群聊名称
         * 
         * 使用场景：
         * - 聊天列表界面：显示所有群聊对话
         * - 群组管理：获取用户参与的群组列表
         * - 消息推送：向用户的所有群组发送通知
         * - 权限管理：验证用户的群组成员身份
         * - 统计分析：用户的群组参与度分析
         * 
         * 性能优化：
         * - 利用ODB视图的预编译查询，性能较高
         * - 使用索引优化的联表查询
         * - 迭代器遍历，内存效率良好
         * 
         * 注意：查询结果按数据库存储顺序返回，如需排序请在业务层处理
         */
        std::vector<GroupChatSession> groupChatSession(const std::string &uid) {
            std::vector<GroupChatSession> res;  // 存储群聊会话的结果容器
            
            try {
                // 开启数据库事务
                odb::transaction trans(_db->begin());
                
                // 定义GroupChatSession视图查询类型别名
                typedef odb::query<GroupChatSession> query;
                typedef odb::result<GroupChatSession> result;
                
                // 查询指定用户的所有群聊会话
                // 查询条件：群聊类型 + 用户是群成员
                result r(_db->query<GroupChatSession>(
                    query::css::chat_session_type == ChatSessionType::GROUP && 
                    query::csm::user_id == uid ));
                
                // 遍历查询结果，收集群聊会话信息
                for (result::iterator i(r.begin()); i != r.end(); ++i) {
                    res.push_back(*i);  // 将GroupChatSession对象添加到结果列表
                }
                
                // 提交事务
                trans.commit();
                
            } catch (std::exception &e) {
                // 异常处理：记录错误日志，返回空列表
                LOG_ERROR("获取用户 {} 的群聊会话失败:{}！", uid, e.what());
            }
            
            return res;
        }
        
    private:
        /// 数据库连接对象，用于执行所有数据库操作
        std::shared_ptr<odb::core::database> _db;
};
}