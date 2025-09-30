/**
 * @file chat_session.hxx
 * @brief 聊天会话表的ODB映射文件
 * 
 * 这个文件定义了chat_session表的数据模型，用于存储聊天会话信息。
 * 聊天系统支持两种会话类型：单聊（两人对话）和群聊（多人群组）。
 * 
 * 数据库表结构：
 * - _id: 自增主键
 * - _chat_session_id: 会话唯一ID（UUID，建立唯一索引）
 * - _chat_session_name: 会话名称（群聊显示群名，单聊可为空）
 * - _chat_session_type: 会话类型（1=单聊，2=群聊）
 * 
 */

#pragma once
#include <string>
#include <cstddef> 
#include <odb/nullable.hxx>      // ODB可空类型支持
#include <odb/core.hxx>          // ODB核心功能
#include "chat_session_member.hxx" // 聊天会话成员表依赖

namespace bite_im {

/**
 * @enum ChatSessionType
 * @brief 聊天会话类型枚举
 * 
 * 定义聊天系统中支持的会话类型：
 * - SINGLE: 单聊，两个用户之间的私人对话
 * - GROUP: 群聊，多个用户参与的群组对话
 */
enum class ChatSessionType {
    SINGLE = 1,  ///< 单聊会话类型
    GROUP = 2    ///< 群聊会话类型
};

/**
 * @class ChatSession
 * @brief 聊天会话类 - 表示一个聊天会话的基本信息
 * 
 * 这个类映射到MySQL数据库中的chat_session表，用于存储聊天会话的基本信息。
 * 每个ChatSession对象代表一个聊天会话，可以是单聊或群聊。
 * 
 * ODB注解说明：
 * - #pragma db object table("chat_session"): 指定映射到chat_session表
 * - 支持单聊和群聊两种会话模式
 * - 通过chat_session_member表关联会话成员
 */
#pragma db object table("chat_session")
class ChatSession {
    public:
        /**
         * @brief 默认构造函数
         * 创建一个空的会话对象，通常用于ODB查询结果的构造
         */
        ChatSession(){}
        
        /**
         * @brief 带参数构造函数
         * @param ssid 会话唯一ID
         * @param ssname 会话名称
         * @param sstype 会话类型（单聊/群聊）
         * 
         * 用于创建一个新的聊天会话记录
         */
        ChatSession(const std::string &ssid, 
            const std::string &ssname, const ChatSessionType sstype):
            _chat_session_id(ssid),  
            _chat_session_name(ssname), 
            _chat_session_type(sstype){}
            
        /**
         * @brief 获取会话ID
         * @return 返回会话的唯一标识符
         */
        std::string chat_session_id() const { return _chat_session_id; }
        
        /**
         * @brief 设置会话ID
         * @param ssid 要设置的会话ID
         */
        void chat_session_id(std::string &ssid)  { _chat_session_id = ssid; }

        /**
         * @brief 获取会话名称
         * @return 返回会话的显示名称
         * 对于群聊，这是群名称；对于单聊，可能为空或对方昵称
         */
        std::string chat_session_name() const { return _chat_session_name; }
        
        /**
         * @brief 设置会话名称
         * @param ssname 要设置的会话名称
         */
        void chat_session_name(std::string &ssname)  { _chat_session_name = ssname; }
        
        /**
         * @brief 获取会话类型
         * @return 返回会话类型（单聊或群聊）
         */
        ChatSessionType chat_session_type() const { return _chat_session_type; }
        
        /**
         * @brief 设置会话类型
         * @param val 要设置的会话类型
         */
        void chat_session_type(ChatSessionType val) { _chat_session_type = val; }
        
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
         * @brief 会话唯一ID字段
         * ODB注解：
         * - type("varchar(64)"): 数据库字段类型为varchar(64)
         * - index: 建立索引提高查询性能
         * - unique: 唯一约束，确保会话ID不重复
         */
        #pragma db type("varchar(64)") index unique
        std::string _chat_session_id;
        
        /**
         * @brief 会话名称字段
         * 对于群聊存储群名称，对于单聊可以存储自定义名称或为空
         * ODB注解：type("varchar(64)") 指定数据库字段类型
         */
        #pragma db type("varchar(64)")
        std::string _chat_session_name;
        
        /**
         * @brief 会话类型字段
         * 存储会话类型：1=单聊，2=群聊
         * ODB注解：type("tinyint") 使用小整数类型存储枚举值
         */
        #pragma db type("tinyint")
        ChatSessionType _chat_session_type; // 1=单聊，2=群聊
};

/**
 * @struct SingleChatSession
 * @brief 单聊会话视图 - 用于查询用户的单聊会话信息
 * 
 * 这是一个ODB视图结构体，用于高效查询用户参与的单聊会话。
 * 它通过联合查询ChatSession和ChatSessionMember表来获取单聊信息。
 * 
 * 查询条件（必须在使用时指定）：
 * css::chat_session_type==1 && csm1.user_id=uid && csm2.user_id != csm1.user_id
 * 
 * 解释：
 * - css::chat_session_type==1: 只查询单聊类型的会话
 * - csm1.user_id=uid: csm1代表当前用户
 * - csm2.user_id != csm1.user_id: csm2代表对方用户（排除自己）
 * 
 * ODB注解说明：
 * - #pragma db view: 定义这是一个数据库视图
 * - object(ChatSession = css): 关联ChatSession表，别名为css
 * - object(ChatSessionMember = csm1/csm2): 关联ChatSessionMember表，别名为csm1和csm2
 * - query((??)): 允许运行时指定查询条件
 */
#pragma db view object(ChatSession = css)\
                object(ChatSessionMember = csm1 : css::_chat_session_id == csm1::_session_id)\
                object(ChatSessionMember = csm2 : css::_chat_session_id == csm2::_session_id)\
                query((?))
struct SingleChatSession {
    /**
     * @brief 单聊会话ID
     * 从ChatSession表的_chat_session_id字段获取
     */
    #pragma db column(css::_chat_session_id)
    std::string chat_session_id;
    
    /**
     * @brief 对方用户ID
     * 从ChatSessionMember表的_user_id字段获取（csm2代表对方）
     * 在单聊中，这表示与当前用户进行对话的另一个用户ID
     */
    #pragma db column(csm2::_user_id)
    std::string friend_id;
};

/**
 * @struct GroupChatSession
 * @brief 群聊会话视图 - 用于查询用户的群聊会话信息
 * 
 * 这是一个ODB视图结构体，用于高效查询用户参与的群聊会话。
 * 它通过联合查询ChatSession和ChatSessionMember表来获取群聊信息。
 * 
 * 查询条件（必须在使用时指定）：
 * css::chat_session_type==2 && csm.user_id=uid
 * 
 * 解释：
 * - css::chat_session_type==2: 只查询群聊类型的会话
 * - csm.user_id=uid: 当前用户必须是该群聊的成员
 * 
 * ODB注解说明：
 * - #pragma db view: 定义这是一个数据库视图
 * - object(ChatSession = css): 关联ChatSession表，别名为css
 * - object(ChatSessionMember = csm): 关联ChatSessionMember表，别名为csm
 * - query((??)): 允许运行时指定查询条件
 */
#pragma db view object(ChatSession = css)\
                object(ChatSessionMember = csm : css::_chat_session_id == csm::_session_id)\
                query((?))
struct GroupChatSession {
    /**
     * @brief 群聊会话ID
     * 从ChatSession表的_chat_session_id字段获取
     */
    #pragma db column(css::_chat_session_id)
    std::string chat_session_id;
    
    /**
     * @brief 群聊名称
     * 从ChatSession表的_chat_session_name字段获取
     * 在群聊中，这是群组的显示名称
     */
    #pragma db column(css::_chat_session_name)
    std::string chat_session_name;
};

}