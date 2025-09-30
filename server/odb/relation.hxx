/**
 * @file relation.hxx
 * @brief 用户关系表的ODB映射文件
 * 
 * 这个文件定义了relation表的数据模型，用于存储用户之间的好友关系。
 * 在聊天系统中，每个好友关系由两个用户ID组成：user_id和peer_id。
 * 
 * 数据库表结构：
 * - _id: 自增主键
 * - _user_id: 用户ID（建立索引，提高查询性能）
 * - _peer_id: 好友用户ID
 * 
 */

#pragma once
#include <string>
#include <cstddef> 
#include <odb/nullable.hxx>  // ODB可空类型支持
#include <odb/core.hxx>      // ODB核心功能

namespace bite_im {

/**
 * @class Relation
 * @brief 用户关系类 - 表示两个用户之间的好友关系
 * 
 * 这个类映射到MySQL数据库中的relation表，用于存储用户之间的好友关系。
 * 每个Relation对象代表一对好友关系，包含发起方用户ID和接收方用户ID。
 * 
 * ODB注解说明：
 * - #pragma db object table("relation"): 指定映射到relation表
 * - 支持双向好友关系管理
 */
#pragma db object table("relation")
class Relation {
    public:
        /**
         * @brief 默认构造函数
         * 创建一个空的关系对象，通常用于ODB查询结果的构造
         */
        Relation(){}
        
        /**
         * @brief 带参数构造函数
         * @param uid 用户ID（发起关系的用户）
         * @param pid 对方用户ID（关系的目标用户）
         * 
         * 用于创建一个新的好友关系记录
         */
        Relation(const std::string &uid, const std::string &pid):
            _user_id(uid),  _peer_id(pid){}
        
        /**
         * @brief 获取用户ID
         * @return 返回发起关系的用户ID
         */
        std::string user_id() const { return _user_id; }
        
        /**
         * @brief 设置用户ID
         * @param uid 要设置的用户ID
         */
        void user_id(std::string &uid)  { _user_id = uid; }
        
        /**
         * @brief 获取对方用户ID
         * @return 返回关系目标用户的ID
         */
        std::string peer_id() const { return _peer_id; }
        
        /**
         * @brief 设置对方用户ID  
         * @param uid 要设置的对方用户ID
         */
        void peer_id(std::string &uid)  { _peer_id = uid; }
        
    private:
        // 允许ODB框架访问私有成员
        friend class odb::access;
        
        /**
         * @brief 自增主键ID
         * ODB注解：#pragma db id auto 表示这是自增主键
         */
        #pragma db id auto
        unsigned long _id;
        
        /**
         * @brief 用户ID字段
         * ODB注解：
         * - type("varchar(64)"): 数据库字段类型为varchar(64)
         * - index: 为该字段建立索引，提高按用户ID查询好友的性能
         */
        #pragma db type("varchar(64)") index
        std::string _user_id;
        
        /**
         * @brief 对方用户ID字段
         * ODB注解：type("varchar(64)") 指定数据库字段类型
         */
        #pragma db type("varchar(64)")
        std::string _peer_id;
};

// ODB代码生成命令（供参考）：
// odb -d mysql --std c++11 --generate-query --generate-schema --profile boost/date-time person.hxx
}