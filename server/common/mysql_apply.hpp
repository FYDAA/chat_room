/**
 * @file mysql_apply.hpp
 * @brief 好友申请表的MySQL数据访问层封装
 * 
 * 这个文件定义了FriendApplyTable类，提供了对friend_apply表的完整CRUD操作。
 * 该类封装了好友申请的数据库操作，包括创建申请、检查申请状态、删除申请和查询申请列表。
 * 
 * 核心特性：
 * - 好友申请管理：创建、查询、删除好友申请记录
 * - 事务安全：所有数据库操作都在事务中进行，确保数据一致性
 * - 异常处理：完善的错误处理和日志记录
 * - 高效查询：基于索引的快速申请状态查询
 * 
 */

#pragma once
#include "mysql.hpp"              // MySQL数据库连接和基础设施
#include "friend_apply.hxx"       // FriendApply ODB映射类
#include "friend_apply-odb.hxx"   // ODB自动生成的好友申请表操作代码

namespace bite_im {

/**
 * @class FriendApplyTable
 * @brief 好友申请表数据访问对象 (DAO)
 * 
 * 这个类提供了对friend_apply表的完整数据访问接口，封装了所有与好友申请相关的数据库操作。
 * 采用DAO模式将业务逻辑与数据库操作分离，提供简洁、安全的API接口。
 * 
 * 好友申请的生命周期管理：
 * 1. 用户A向用户B发送申请 → insert() 创建申请记录
 * 2. 检查申请状态 → exists() 防止重复申请
 * 3. 查询待处理申请 → applyUsers() 获取申请列表
 * 4. 处理申请结果 → remove() 删除申请记录
 * 
 * 设计特点：
 * - 单例模式：通过shared_ptr管理实例生命周期
 * - 事务管理：所有写操作都在事务中执行，保证原子性
 * - 单向申请：A向B申请，只需要一条记录{A, B}
 * - 异常安全：完善的异常处理，不会因异常导致数据不一致
 */
class FriendApplyTable {
    public:
        /// 类型别名：智能指针类型，便于内存管理
        using ptr = std::shared_ptr<FriendApplyTable>;
        
        /**
         * @brief 构造函数
         * @param db ODB数据库连接对象的智能指针
         * 
         * 初始化FriendApplyTable实例，建立与数据库的连接。
         * 通过依赖注入的方式接收数据库连接，提高了代码的可测试性。
         */
        FriendApplyTable(const std::shared_ptr<odb::core::database> &db) : _db(db){}
        
        /**
         * @brief 插入新的好友申请记录
         * @param ev 好友申请对象的引用，包含申请的完整信息
         * @return true 成功插入申请记录，false 插入失败
         * 
         * 在数据库中创建一条新的好友申请记录。该方法接收一个FriendApply对象，
         * 其中包含event_id、user_id、peer_id等申请信息。
         * 
         * 执行过程：
         * 1. 开启数据库事务
         * 2. 持久化FriendApply对象到数据库
         * 3. 提交事务（如果成功）或回滚（如果异常）
         * 
         * 使用场景：
         * - 用户发送好友申请时调用
         * - 通常配合exists()检查，防止重复申请
         * 
         * 注意：该方法只插入单向申请记录，不像RelationTable需要双向插入
         */
        bool insert(FriendApply &ev) {
            try {
                // 开启数据库事务，确保插入操作的原子性
                odb::transaction trans(_db->begin());
                
                // 持久化好友申请对象到数据库
                _db->persist(ev);
                
                // 提交事务，使更改生效
                trans.commit();
                
            } catch (std::exception &e) {
                // 异常处理：记录错误日志并返回失败状态
                LOG_ERROR("新增好友申请事件失败 {}-{}:{}！", ev.user_id(), ev.peer_id(), e.what());
                return false;
            }
            return true;
        }
        
        /**
         * @brief 检查好友申请是否存在
         * @param uid 申请发起人用户ID
         * @param pid 申请接收人用户ID
         * @return true 申请记录存在，false 申请记录不存在
         * 
         * 检查指定的用户之间是否存在待处理的好友申请。该方法用于防止重复申请，
         * 确保同一对用户之间不会有多个未处理的申请记录。
         * 
         * 执行过程：
         * 1. 开启数据库事务（只读事务）
         * 2. 查询 user_id == uid && peer_id == pid 的申请记录
         * 3. 检查查询结果是否为空
         * 4. 记录调试日志，显示申请数量
         * 5. 提交事务并返回结果
         * 
         * 该方法常用于：
         * - 发送申请前检查是否已经申请过
         * - 界面状态显示（是否已发送申请）
         * - 防止重复申请的业务逻辑验证
         */
        bool exists(const std::string &uid, const std::string &pid) {
            bool flag = false;
            
            try {
                // 定义ODB查询和结果类型别名
                typedef odb::query<FriendApply> query;
                typedef odb::result<FriendApply> result;
                
                // 开启只读事务
                odb::transaction trans(_db->begin());
                
                // 查询指定的好友申请记录
                result r(_db->query<FriendApply>(query::user_id == uid && query::peer_id == pid));
                
                // 记录调试日志，显示申请事件数量（便于调试和监控）
                LOG_DEBUG("{} - {} 好友事件数量：{}", uid, pid, r.size());
                
                // 检查查询结果是否为空（空表示申请不存在）
                flag = !r.empty();
                
                // 提交事务
                trans.commit();
                
            } catch (std::exception &e) {
                // 异常处理：记录错误日志，返回false（安全的默认值）
                LOG_ERROR("获取好友申请事件失败:{}-{}-{}！", uid, pid, e.what());
            }
            
            return flag;
        }
        
        /**
         * @brief 删除好友申请记录
         * @param uid 申请发起人用户ID
         * @param pid 申请接收人用户ID
         * @return true 成功删除申请记录，false 删除失败
         * 
         * 从数据库中删除指定的好友申请记录。该方法在申请被处理后调用，
         * 无论申请是被同意还是被拒绝，都需要删除对应的申请记录。
         * 
         * 执行过程：
         * 1. 开启数据库事务
         * 2. 使用条件删除，删除匹配的申请记录
         * 3. 提交事务
         * 
         * 使用场景：
         * - 申请被同意：删除申请记录，同时在RelationTable中添加好友关系
         * - 申请被拒绝：仅删除申请记录
         * - 申请被撤回：发起人主动删除申请记录
         * 
         * 注意：使用ODB的erase_query进行条件删除，比先查询再删除更高效
         */
        bool remove(const std::string &uid, const std::string &pid) {
            try {
                // 开启数据库事务
                odb::transaction trans(_db->begin());
                
                // 定义ODB查询和结果类型别名
                typedef odb::query<FriendApply> query;
                typedef odb::result<FriendApply> result;
                
                // 使用条件删除，删除指定的好友申请记录
                _db->erase_query<FriendApply>(query::user_id == uid && query::peer_id == pid);
                
                // 提交事务
                trans.commit();
                
            } catch (std::exception &e) {
                // 异常处理：记录错误日志并返回失败状态
                LOG_ERROR("删除好友申请事件失败 {}-{}:{}！", uid, pid, e.what());
                return false;
            }
            return true;
        }
        
        /**
         * @brief 获取指定用户收到的所有好友申请者ID列表
         * @param uid 用户ID（申请接收人）
         * @return 申请发起人ID列表的vector，如果没有申请或出错则返回空vector
         * 
         * 查询指定用户收到的所有待处理好友申请，返回发起申请的用户ID列表。
         * 这是一个核心方法，用于好友申请列表显示、申请通知等场景。
         * 
         * 执行过程：
         * 1. 开启数据库事务
         * 2. 查询所有 peer_id == uid 的申请记录（uid作为接收人）
         * 3. 遍历查询结果，提取user_id（申请发起人）
         * 4. 将所有申请发起人ID收集到vector中返回
         * 
         * 查询逻辑说明：
         * - peer_id == uid：表示uid是申请的接收人
         * - 返回user_id列表：表示所有向uid发送申请的用户
         * 
         * 使用场景：
         * - 好友申请列表界面：显示"谁想加我为好友"
         * - 申请通知推送：获取待处理申请数量
         * - 申请管理功能：批量处理申请
         * 
         * 性能优化：
         * - 利用peer_id字段的索引，查询性能较高
         * - 使用迭代器遍历结果，内存效率较好
         */
        std::vector<std::string> applyUsers(const std::string &uid){
            std::vector<std::string> res;  // 存储申请发起人ID的结果容器
            
            try {
                // 开启数据库事务
                odb::transaction trans(_db->begin());
                
                // 定义ODB查询和结果类型别名
                typedef odb::query<FriendApply> query;
                typedef odb::result<FriendApply> result;
                
                // 查询所有向当前用户发送好友申请的记录
                // 当前的uid是被申请者的用户ID（peer_id），我们要找出所有申请者（user_id）
                result r(_db->query<FriendApply>(query::peer_id == uid));
                
                // 遍历查询结果，提取申请发起人的用户ID
                for (result::iterator i(r.begin()); i != r.end(); ++i) {
                    res.push_back(i->user_id());  // 将申请发起人ID添加到结果列表
                }
                
                // 提交事务
                trans.commit();
                
            } catch (std::exception &e) {
                // 异常处理：记录错误日志，返回空列表
                LOG_ERROR("通过用户{}的好友申请者失败:{}！", uid, e.what());
            }
            
            return res;
        }
        
    private:
        /// 数据库连接对象，用于执行所有数据库操作
        std::shared_ptr<odb::core::database> _db;
};
}