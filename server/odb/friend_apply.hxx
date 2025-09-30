/**
 * @file friend_apply.hxx
 * @brief 好友申请表的ODB映射文件
 * 
 * 这个文件定义了friend_apply表的数据模型，用于存储用户之间的好友申请信息。
 * 在聊天系统中，当用户A向用户B发送好友申请时，会在此表中创建一条记录。
 * 
 * 数据库表结构：
 * - _id: 自增主键
 * - _event_id: 申请事件唯一ID（UUID，建立唯一索引防重复申请）
 * - _user_id: 申请发起人用户ID（建立索引，提高查询性能）
 * - _peer_id: 申请接收人用户ID（建立索引，提高查询性能）
 * 
 */

#pragma once
#include <string>
#include <cstddef> 
#include <odb/core.hxx>    // ODB核心功能

namespace bite_im {

/**
 * @class FriendApply
 * @brief 好友申请类 - 表示一个好友申请的完整信息
 * 
 * 这个类映射到MySQL数据库中的friend_apply表，用于存储好友申请的详细信息。
 * 每个FriendApply对象代表一个好友申请事件，包含申请发起人、接收人和唯一事件ID。
 * 
 * 好友申请的生命周期：
 * 1. 用户A向用户B发送好友申请 → 创建FriendApply记录
 * 2. 用户B收到申请通知 → 可以同意或拒绝
 * 3. 申请被处理后 → 删除FriendApply记录，根据结果更新relation表
 * 
 * ODB注解说明：
 * - #pragma db object table("friend_apply"): 指定映射到friend_apply表
 * - 通过索引提高好友申请的查询和管理性能
 */
#pragma db object table("friend_apply")
class FriendApply{
    public:
        /**
         * @brief 默认构造函数
         * 创建一个空的好友申请对象，通常用于ODB查询结果的构造
         */
        FriendApply() {}
        
        /**
         * @brief 带参数构造函数
         * @param eid 申请事件唯一ID
         * @param uid 申请发起人用户ID
         * @param pid 申请接收人用户ID
         * 
         * 用于创建一个新的好友申请记录
         */
        FriendApply(const std::string &eid, 
            const std::string &uid, const std::string &pid):
            _user_id(uid),  _peer_id(pid), _event_id(eid){}
            
        /**
         * @brief 获取申请事件ID
         * @return 返回好友申请的唯一标识符
         * 
         * 事件ID用于防止重复申请和追踪申请状态
         */
        std::string event_id() const { return _event_id; }
        
        /**
         * @brief 设置申请事件ID
         * @param eid 要设置的事件ID
         */
        void event_id(std::string &eid)  { _event_id = eid; }

        /**
         * @brief 获取申请发起人用户ID
         * @return 返回发送好友申请的用户ID
         */
        std::string user_id() const { return _user_id; }
        
        /**
         * @brief 设置申请发起人用户ID
         * @param uid 要设置的发起人用户ID
         */
        void user_id(std::string &uid)  { _user_id = uid; }
        
        /**
         * @brief 获取申请接收人用户ID
         * @return 返回接收好友申请的用户ID
         */
        std::string peer_id() const { return _peer_id; }
        
        /**
         * @brief 设置申请接收人用户ID
         * @param uid 要设置的接收人用户ID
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
         * @brief 申请事件唯一ID字段
         * ODB注解：
         * - type("varchar(64)"): 数据库字段类型为varchar(64)
         * - index: 建立索引提高查询性能
         * - unique: 唯一约束，防止重复的好友申请事件
         * 
         * 用途：确保同一个好友申请事件只能存在一次，避免重复申请
         */
        #pragma db type("varchar(64)") index unique
        std::string _event_id;
        
        /**
         * @brief 申请发起人用户ID字段
         * ODB注解：
         * - type("varchar(64)"): 数据库字段类型为varchar(64)
         * - index: 建立索引，提高按发起人查询申请的性能
         * 
         * 用途：快速查询某用户发送的所有好友申请
         */
        #pragma db type("varchar(64)") index 
        std::string _user_id;
        
        /**
         * @brief 申请接收人用户ID字段
         * ODB注解：
         * - type("varchar(64)"): 数据库字段类型为varchar(64)
         * - index: 建立索引，提高按接收人查询申请的性能
         * 
         * 用途：快速查询某用户收到的所有好友申请
         */
        #pragma db type("varchar(64)") index 
        std::string _peer_id;
};
}