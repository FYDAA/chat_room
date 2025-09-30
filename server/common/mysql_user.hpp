/**
 * @file mysql_user.hpp
 * @brief 用户数据库操作封装类
 * @details 基于ODB框架实现的用户数据持久化操作，包括增删改查等基础功能
 */
#include "mysql.hpp"
#include "user.hxx"
#include "user-odb.hxx"

namespace bite_im {
/**
 * @class UserTable
 * @brief 用户数据表操作类
 * @details 封装了所有与用户相关的数据库操作，包括：
 *          - 用户信息的增删改查
 *          - 基于不同字段的用户查询
 *          - 批量用户信息获取
 */
class UserTable {
    public:
        using ptr = std::shared_ptr<UserTable>;
        
        /**
         * @brief 构造函数
         * @param db ODB数据库连接对象的共享指针
         */
        UserTable(const std::shared_ptr<odb::core::database> &db):_db(db){}
        
        /**
         * @brief 插入新用户到数据库
         * @param user 要插入的用户对象
         * @return true-插入成功，false-插入失败
         * @details 使用ODB事务确保数据一致性，如果插入失败会回滚事务
         */
        bool insert(const std::shared_ptr<User> &user) {
            try {
                odb::transaction trans(_db->begin());  // 开始事务
                _db->persist(*user);                   // 持久化用户对象到数据库
                trans.commit();                        // 提交事务
            }catch (std::exception &e) {
                LOG_ERROR("新增用户失败 {}:{}！", user->nickname(),e.what());
                return false;
            }
            return true;
        }
        
        /**
         * @brief 更新用户信息
         * @param user 要更新的用户对象（需要包含正确的ID）
         * @return true-更新成功，false-更新失败
         * @details 根据用户对象的主键ID更新数据库中对应的记录
         */
        bool update(const std::shared_ptr<User> &user) {
            try {
                odb::transaction trans(_db->begin());  // 开始事务
                _db->update(*user);                    // 更新用户记录
                trans.commit();                        // 提交事务
            }catch (std::exception &e) {
                LOG_ERROR("更新用户失败 {}:{}！", user->nickname(), e.what());
                return false;
            }
            return true;
        }
        
        /**
         * @brief 通过昵称查询用户
         * @param nickname 要查询的用户昵称
         * @return User对象的共享指针，如果未找到返回nullptr
         * @details 执行SQL: SELECT * FROM user WHERE nickname = ?
         */
        std::shared_ptr<User> select_by_nickname(const std::string &nickname) {
            std::shared_ptr<User> res;
            try {
                odb::transaction trans(_db->begin());      // 开始事务
                typedef odb::query<User> query;             // 定义查询类型
                typedef odb::result<User> result;           // 定义结果类型
                // 执行查询：WHERE nickname = ?
                res.reset(_db->query_one<User>(query::nickname == nickname));
                trans.commit();                             // 提交事务
            }catch (std::exception &e) {
                LOG_ERROR("通过昵称查询用户失败 {}:{}！", nickname, e.what());
            }
            return res;
        }
        
        
        /**
         * @brief 通过用户ID查询用户
         * @param user_id 要查询的用户ID
         * @return User对象的共享指针，如果未找到返回nullptr
         * @details 执行SQL: SELECT * FROM user WHERE user_id = ?
         */
        std::shared_ptr<User> select_by_id(const std::string &user_id) {
            std::shared_ptr<User> res;
            try {
                odb::transaction trans(_db->begin());      // 开始事务
                typedef odb::query<User> query;             // 定义查询类型
                typedef odb::result<User> result;           // 定义结果类型
                // 执行查询：WHERE user_id = ?
                res.reset(_db->query_one<User>(query::user_id == user_id));
                trans.commit();                             // 提交事务
            }catch (std::exception &e) {
                LOG_ERROR("通过用户ID查询用户失败 {}:{}！", user_id, e.what());
            }
            return res;
        }
        
        /**
         * @brief 批量查询多个用户信息
         * @param id_list 用户ID列表
         * @return 用户对象的向量，按查询顺序返回
         * @details 执行SQL: SELECT * FROM user WHERE user_id IN ('id1','id2',...)
         *          使用IN语句批量查询，提高查询效率
         */
        std::vector<User> select_multi_users(const std::vector<std::string> &id_list) {
            // 边界检查：如果ID列表为空，直接返回空结果
            if (id_list.empty()) {
                return std::vector<User>();
            }
            
            std::vector<User> res;
            try {
                odb::transaction trans(_db->begin());      // 开始事务
                typedef odb::query<User> query;             // 定义查询类型
                typedef odb::result<User> result;           // 定义结果类型
                
                // 构建IN语句的条件字符串
                std::stringstream ss;
                ss << "user_id in (";
                for (const auto &id : id_list) {
                    ss << "'" << id << "',";                 // 添加每个ID到IN条件中
                }
                std::string condition = ss.str();
                condition.pop_back();                       // 移除最后一个逗号
                condition += ")";                           // 结束条件构建
                
                // 执行查询
                result r(_db->query<User>(condition));
                for (result::iterator i(r.begin()); i != r.end(); ++i) {
                    res.push_back(*i);                      // 将结果添加到返回向量中
                }
                trans.commit();                             // 提交事务
            }catch (std::exception &e) {
                LOG_ERROR("通过用户ID批量查询用户失败:{}！", e.what());
            }
            return res;
        }
        
    private:
        /**
         * @brief ODB数据库连接对象
         * @details 用于执行所有的数据库操作，包括事务管理和查询执行
         */
        std::shared_ptr<odb::core::database> _db;
};
}