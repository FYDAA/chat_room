/**
 * @file mysql_relation.hpp
 * @brief 好友关系表的MySQL数据访问层封装
 * 
 * 这个文件定义了RelationTable类，提供了对relation表的完整CRUD操作。
 * 该类封装了好友关系的数据库操作，包括添加好友、删除好友、检查好友关系和获取好友列表。
 * 
 * 核心特性：
 * - 双向好友关系：添加/删除好友时自动处理双向关系
 * - 事务安全：所有数据库操作都在事务中进行，确保数据一致性
 * - 异常处理：完善的错误处理和日志记录
 * - 高效查询：基于索引的快速好友关系查询
 * 
 */

#pragma once
#include "mysql.hpp"           // MySQL数据库连接和基础设施
#include "relation.hxx"        // Relation ODB映射类
#include "relation-odb.hxx"    // ODB自动生成的关系表操作代码

namespace bite_im {

/**
 * @class RelationTable
 * @brief 好友关系表数据访问对象 (DAO)
 * 
 * 这个类提供了对relation表的完整数据访问接口，封装了所有与好友关系相关的数据库操作。
 * 采用DAO模式将业务逻辑与数据库操作分离，提供简洁、安全的API接口。
 * 
 * 设计特点：
 * - 单例模式：通过shared_ptr管理实例生命周期
 * - 事务管理：所有写操作都在事务中执行，保证原子性
 * - 双向关系：好友关系是双向的，A是B的好友，B也是A的好友
 * - 异常安全：完善的异常处理，不会因异常导致数据不一致
 */
class RelationTable {
    public:
        /// 类型别名：智能指针类型，便于内存管理
        using ptr = std::shared_ptr<RelationTable>;
        
        /**
         * @brief 构造函数
         * @param db ODB数据库连接对象的智能指针
         * 
         * 初始化RelationTable实例，建立与数据库的连接。
         * 通过依赖注入的方式接收数据库连接，提高了代码的可测试性。
         */
        RelationTable(const std::shared_ptr<odb::core::database> &db) : _db(db){}
        
        /**
         * @brief 新增好友关系
         * @param uid 用户ID（好友关系的一方）
         * @param pid 对方用户ID（好友关系的另一方）
         * @return true 成功添加好友关系，false 添加失败
         * 
         * 在数据库中创建双向好友关系。由于好友关系是双向的，
         * 该方法会同时插入两条记录：{uid, pid} 和 {pid, uid}。
         * 
         * 执行过程：
         * 1. 创建两个Relation对象（双向关系）
         * 2. 开启数据库事务
         * 3. 持久化两个关系对象到数据库
         * 4. 提交事务（如果成功）或回滚（如果异常）
         * 
         * 示例：insert("alice", "bob") 会创建：
         * - alice -> bob 的好友关系
         * - bob -> alice 的好友关系
         */
        bool insert(const std::string &uid, const std::string &pid) {
            try {
                // 创建双向好友关系对象
                Relation r1(uid, pid);  // 用户uid的好友是pid
                Relation r2(pid, uid);  // 用户pid的好友是uid
                
                // 开启数据库事务，确保双向关系的原子性插入
                odb::transaction trans(_db->begin());
                
                // 持久化双向关系到数据库
                _db->persist(r1);  // 插入第一条关系记录
                _db->persist(r2);  // 插入第二条关系记录
                
                // 提交事务，使更改生效
                trans.commit();
                
            } catch (std::exception &e) {
                // 异常处理：记录错误日志并返回失败状态
                LOG_ERROR("新增用户好友关系信息失败 {}-{}:{}！", uid, pid, e.what());
                return false;
            }
            return true;
        }
        
        /**
         * @brief 移除好友关系
         * @param uid 用户ID（要解除关系的一方）
         * @param pid 对方用户ID（要解除关系的另一方）
         * @return true 成功删除好友关系，false 删除失败
         * 
         * 从数据库中删除双向好友关系。该方法会同时删除两条关系记录，
         * 确保好友关系的完整移除。
         * 
         * 执行过程：
         * 1. 开启数据库事务
         * 2. 删除 uid -> pid 的关系记录
         * 3. 删除 pid -> uid 的关系记录
         * 4. 提交事务
         * 
         * 使用ODB的erase_query进行条件删除，比先查询再删除更高效。
         */
        bool remove(const std::string &uid, const std::string &pid) {
            try {
                // 开启数据库事务
                odb::transaction trans(_db->begin());
                
                // 定义ODB查询和结果类型别名
                typedef odb::query<Relation> query;
                typedef odb::result<Relation> result;
                
                // 删除双向好友关系记录
                // 删除 uid -> pid 的关系
                _db->erase_query<Relation>(query::user_id == uid && query::peer_id == pid);
                // 删除 pid -> uid 的关系  
                _db->erase_query<Relation>(query::user_id == pid && query::peer_id == uid);
                
                // 提交事务
                trans.commit();
                
            } catch (std::exception &e) {
                // 异常处理：记录错误日志并返回失败状态
                LOG_ERROR("删除好友关系信息失败 {}-{}:{}！", uid, pid, e.what());
                return false;
            }
            return true;
        }
        
        /**
         * @brief 判断好友关系是否存在
         * @param uid 用户ID
         * @param pid 对方用户ID
         * @return true 好友关系存在，false 好友关系不存在
         * 
         * 检查两个用户之间是否存在好友关系。由于好友关系是双向的，
         * 只需要检查一个方向的关系即可。
         * 
         * 执行过程：
         * 1. 开启数据库事务（只读事务）
         * 2. 查询 uid -> pid 的关系记录
         * 3. 检查查询结果是否为空
         * 4. 提交事务并返回结果
         * 
         * 该方法常用于：
         * - 防止重复添加好友
         * - 权限检查（只有好友才能私聊）
         * - 界面状态显示（是否已是好友）
         */
        bool exists(const std::string &uid, const std::string &pid) {
            // 定义ODB查询和结果类型别名
            typedef odb::query<Relation> query;
            typedef odb::result<Relation> result;
            
            result r;
            bool flag = false;
            
            try {
                // 开启只读事务
                odb::transaction trans(_db->begin());
                
                // 查询指定的好友关系
                r = _db->query<Relation>(query::user_id == uid && query::peer_id == pid);
                
                // 检查查询结果是否为空（空表示关系不存在）
                flag = !r.empty();
                
                // 提交事务
                trans.commit();
                
            } catch (std::exception &e) {
                // 异常处理：记录错误日志，返回false（安全的默认值）
                LOG_ERROR("获取用户好友关系失败:{}-{}-{}！", uid, pid, e.what());
            }
            
            return flag;
        }
        
        /**
         * @brief 获取指定用户的所有好友ID列表
         * @param uid 用户ID
         * @return 好友ID列表的vector，如果没有好友或出错则返回空vector
         * 
         * 查询指定用户的所有好友，返回好友ID的列表。这是一个核心方法，
         * 用于好友列表显示、消息推送、状态同步等多个场景。
         * 
         * 执行过程：
         * 1. 开启数据库事务
         * 2. 查询所有 user_id == uid 的关系记录
         * 3. 遍历查询结果，提取peer_id
         * 4. 将所有peer_id收集到vector中返回
         * 
         * 性能优化：
         * - 利用user_id字段的索引，查询性能较高
         * - 使用迭代器遍历结果，内存效率较好
         * - 预先分配vector空间可进一步优化性能
         */
        std::vector<std::string> friends(const std::string &uid) {
            std::vector<std::string> res;  // 存储好友ID的结果容器
            
            try {
                // 开启数据库事务
                odb::transaction trans(_db->begin());
                
                // 定义ODB查询和结果类型别名
                typedef odb::query<Relation> query;
                typedef odb::result<Relation> result;
                
                // 查询指定用户的所有好友关系
                result r(_db->query<Relation>(query::user_id == uid));
                
                // 遍历查询结果，提取好友ID
                for (result::iterator i(r.begin()); i != r.end(); ++i) {
                    res.push_back(i->peer_id());  // 将好友ID添加到结果列表
                }
                
                // 提交事务
                trans.commit();
                
            } catch (std::exception &e) {
                // 异常处理：记录错误日志，返回空列表
                LOG_ERROR("通过用户-{}的所有好友ID失败:{}！", uid, e.what());
            }
            
            return res;
        }
        
    private:
        /// 数据库连接对象，用于执行所有数据库操作
        std::shared_ptr<odb::core::database> _db;
};
}