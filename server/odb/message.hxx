/**
 * @file message.hxx
 * @brief 聊天消息数据模型定义
 * @details 定义Message类，用于映射MySQL中的message表
 *          支持多种消息类型：文本、图片、文件、语音消息的存储
 *          使用ODB进行对象关系映射，支持nullable字段处理
 */
#pragma once
#include <string>                                    // 标准字符串类型
#include <cstddef>                                   // 标准定义
#include <odb/nullable.hxx>                          // ODB可空字段支持
#include <odb/core.hxx>                             // ODB核心功能
#include <boost/date_time/posix_time/posix_time.hpp> // Boost时间处理

namespace bite_im {

/**
 * @class Message
 * @brief 💬 聊天消息实体类
 * @details 映射到MySQL的message表，存储聊天系统中的所有消息信息
 *          支持文本、图片、文件、语音等多种消息类型的统一存储
 *          使用ODB pragma指令定义数据库映射关系
 */
#pragma db object table("message")
class Message {
    public:
        /**
         * @brief 🔧 默认构造函数
         */
        Message(){}
        
        /**
         * @brief 🔧 参数化构造函数 - 创建消息对象
         * @param mid 消息唯一标识符
         * @param ssid 所属聊天会话ID
         * @param uid 发送者用户ID
         * @param mtype 消息类型 (0-文本, 1-图片, 2-文件, 3-语音)
         * @param ctime 消息创建时间戳
         */
        Message(const std::string &mid,
            const std::string &ssid,
            const std::string &uid,
            const unsigned char mtype,
            const boost::posix_time::ptime &ctime):
            _message_id(mid), _session_id(ssid),
            _user_id(uid), _message_type(mtype),
            _create_time(ctime){}
        
        // 🆔 消息ID相关访问器
        /**
         * @brief 获取消息唯一标识符
         * @return std::string 消息ID
         */
        std::string message_id() const { return _message_id; }
        
        /**
         * @brief 设置消息唯一标识符
         * @param val 消息ID值
         */
        void message_id(const std::string &val) { _message_id = val; }

        // 💬 会话ID相关访问器
        /**
         * @brief 获取所属聊天会话ID
         * @return std::string 会话ID
         */
        std::string session_id() const { return _session_id; }
        
        /**
         * @brief 设置所属聊天会话ID
         * @param val 会话ID值
         */
        void session_id(const std::string &val) { _session_id = val; }
        
        // 👤 用户ID相关访问器
        /**
         * @brief 获取发送者用户ID
         * @return std::string 用户ID
         */
        std::string user_id() const { return _user_id; }
        
        /**
         * @brief 设置发送者用户ID
         * @param val 用户ID值
         */
        void user_id(const std::string &val) { _user_id = val; }
        
        // 📝 消息类型相关访问器
        /**
         * @brief 获取消息类型
         * @return unsigned char 消息类型 (0-文本, 1-图片, 2-文件, 3-语音)
         */
        unsigned char message_type() const { return _message_type; }
        
        /**
         * @brief 设置消息类型
         * @param val 消息类型值 (0-文本, 1-图片, 2-文件, 3-语音)
         */
        void message_type(unsigned char val) { _message_type = val; }
        
        // ⏰ 创建时间相关访问器
        /**
         * @brief 获取消息创建时间
         * @return boost::posix_time::ptime 创建时间戳
         */
        boost::posix_time::ptime create_time() const { return _create_time; }
        
        /**
         * @brief 设置消息创建时间
         * @param val 创建时间戳
         */
        void create_time(const boost::posix_time::ptime &val) { _create_time = val; }

        // 📝 消息内容相关访问器（可空字段）
        /**
         * @brief 获取文本消息内容
         * @details 仅对文本消息有效，其他类型消息返回空字符串
         * @return std::string 消息文本内容，如果为空则返回空字符串
         */
        std::string content() const { 
            if (!_content) return std::string();
            return *_content; 
        }
        
        /**
         * @brief 设置文本消息内容
         * @param val 消息文本内容
         */
        void content(const std::string &val) { _content = val; }

        // 📁 文件ID相关访问器（可空字段）
        /**
         * @brief 获取文件消息的文件ID
         * @details 仅对文件、图片、语音消息有效，文本消息返回空字符串
         * @return std::string 文件ID，如果为空则返回空字符串
         */
        std::string file_id() const { 
            if (!_file_id) return std::string();
            return *_file_id; 
        }
        
        /**
         * @brief 设置文件消息的文件ID
         * @param val 文件ID值
         */
        void file_id(const std::string &val) { _file_id = val; }
        
        // 📄 文件名相关访问器（可空字段）
        /**
         * @brief 获取文件消息的文件名称
         * @details 仅对文件类型消息有效，其他类型返回空字符串
         * @return std::string 文件名称，如果为空则返回空字符串
         */
        std::string file_name() const { 
            if (!_file_name) return std::string();
            return *_file_name; 
        }
        
        /**
         * @brief 设置文件消息的文件名称
         * @param val 文件名称
         */
        void file_name(const std::string &val) { _file_name = val; }
        
        // 📏 文件大小相关访问器（可空字段）
        /**
         * @brief 获取文件消息的文件大小（字节）
         * @details 仅对文件类型消息有效，其他类型返回0
         * @return unsigned int 文件大小（字节），如果为空则返回0
         */
        unsigned int file_size() const { 
            if (!_file_size) return 0;
            return *_file_size; 
        }
        
        /**
         * @brief 设置文件消息的文件大小
         * @param val 文件大小（字节）
         */
        void file_size(unsigned int val) { _file_size = val; }
        
    private:
        friend class odb::access;
        
        // 🔑 主键字段 - 数据库自增ID
        #pragma db id auto
        unsigned long _id;
        
        // 🆔 核心标识字段
        #pragma db type("varchar(64)") index unique
        std::string _message_id;                           // 消息唯一标识符（唯一索引）
        
        #pragma db type("varchar(64)") index
        std::string _session_id;                           // 所属聊天会话ID（索引优化查询）
        
        #pragma db type("varchar(64)")
        std::string _user_id;                              // 发送者用户ID
        
        // 📝 消息基本信息
        unsigned char _message_type;                       // 消息类型：0-文本，1-图片，2-文件，3-语音
        
        #pragma db type("TIMESTAMP")
        boost::posix_time::ptime _create_time;             // 消息创建时间戳

        // 📄 可空字段 - 根据消息类型选择性使用
        odb::nullable<std::string> _content;               // 文本消息内容（仅文本消息使用）
        
        #pragma db type("varchar(64)")
        odb::nullable<std::string> _file_id;               // 文件ID（图片/文件/语音消息使用）
        
        #pragma db type("varchar(128)")
        odb::nullable<std::string> _file_name;             // 文件名称（仅文件消息使用）
        
        odb::nullable<unsigned int> _file_size;            // 文件大小字节数（仅文件消息使用）
};

/**
 * @note ODB编译命令
 * odb -d mysql --std c++11 --generate-query --generate-schema --profile boost/date-time message.hxx
 */
}