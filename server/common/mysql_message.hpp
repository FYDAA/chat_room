/**
 * @file mysql_message.hpp
 * @brief 消息表的MySQL数据访问对象(DAO)
 * @details 提供对message表的完整CRUD操作，包括消息插入、删除、查询等功能
 *          支持按会话查询最近消息、按时间范围查询消息等高级查询功能
 */
#include "mysql.hpp"           // MySQL数据库工厂类
#include "message.hxx"         // Message实体类定义
#include "message-odb.hxx"     // ODB生成的数据库访问代码

namespace bite_im {

/**
 * @class MessageTable
 * @brief 💬 消息表数据访问对象
 * @details 封装对MySQL中message表的所有数据库操作
 *          提供消息的增删查功能，支持复杂的时间范围和数量限制查询
 *          主要用于消息服务中的数据持久化操作
 */
class MessageTable {
    public:
        using ptr = std::shared_ptr<MessageTable>;
        
        /**
         * @brief 🔧 构造函数 - 初始化消息表DAO
         * @param db MySQL数据库连接对象
         */
        MessageTable(const std::shared_ptr<odb::core::database> &db): _db(db){}
        
        /**
         * @brief 🔧 析构函数
         */
        ~MessageTable(){}
        
        /**
         * @brief 📝 插入新消息到数据库
         * @details 将Message对象持久化到MySQL数据库中
         *          使用事务确保数据一致性，失败时自动回滚
         * @param msg 要插入的消息对象（引用传递，插入后会更新ID等字段）
         * @return bool 插入是否成功
         *         - true: 插入成功
         *         - false: 插入失败（通常是数据库连接问题或约束冲突）
         */
        bool insert(Message &msg) {
            try {
                // 🔄 开启数据库事务
                odb::transaction trans(_db->begin());
                
                // 💾 持久化消息对象到数据库
                _db->persist(msg);
                
                // ✅ 提交事务
                trans.commit();
            }catch (std::exception &e) {
                LOG_ERROR("新增消息失败 {}:{}！", msg.message_id(),e.what());
                return false;
            }
            return true;
        }
        
        /**
         * @brief 🗑️ 删除指定会话的所有消息
         * @details 批量删除指定会话ID下的所有历史消息
         *          通常在解散群聊或删除会话时使用
         *          使用事务确保删除操作的原子性
         * @param ssid 会话ID，要删除消息的会话标识符
         * @return bool 删除是否成功
         *         - true: 删除成功（包括没有消息需要删除的情况）
         *         - false: 删除失败（通常是数据库连接问题）
         */
        bool remove(const std::string &ssid) {
            try {
                // 🔄 开启数据库事务
                odb::transaction trans(_db->begin());
                
                // 🔍 定义查询和结果类型
                typedef odb::query<Message> query;
                typedef odb::result<Message> result;
                
                // 🗑️ 批量删除指定会话的所有消息
                // SQL: DELETE FROM message WHERE session_id = 'ssid'
                _db->erase_query<Message>(query::session_id == ssid);
                
                // ✅ 提交事务
                trans.commit();
            }catch (std::exception &e) {
                LOG_ERROR("删除会话所有消息失败 {}:{}！", ssid, e.what());
                return false;
            }
            return true;
        }
        
        /**
         * @brief 🔍 获取指定会话的最近N条消息
         * @details 查询指定会话的最新消息，按时间倒序排列后取前N条
         *          返回结果会重新按时间正序排列（最早的消息在前）
         *          常用于聊天界面初始化时加载历史消息
         * @param ssid 会话ID，要查询消息的会话标识符
         * @param count 消息数量限制，返回最多count条最新消息
         * @return std::vector<Message> 消息列表
         *         - 成功时返回按时间正序排列的消息列表
         *         - 失败或无消息时返回空列表
         * @note 查询逻辑：
         *       1. 先按时间倒序查询最新的N条消息
         *       2. 再将结果反转为时间正序（聊天记录的自然顺序）
         */
        std::vector<Message> recent(const std::string &ssid, int count) {
            std::vector<Message> res;
            try {
                // 🔄 开启数据库事务
                odb::transaction trans(_db->begin());
                
                // 🔍 定义查询和结果类型
                typedef odb::query<Message> query;
                typedef odb::result<Message> result;
                
                // 🔎 构建原生SQL查询条件
                // SQL: SELECT * FROM message WHERE session_id='ssid' ORDER BY create_time DESC LIMIT count
                std::stringstream cond;
                cond << "session_id='" << ssid << "' ";
                cond << "order by create_time desc limit " << count;
                
                // 📊 执行查询
                result r(_db->query<Message>(cond.str()));
                
                // 📝 收集查询结果
                for (result::iterator i(r.begin()); i != r.end(); ++i) {
                    res.push_back(*i);
                }
                
                // 🔄 反转结果顺序，使最早的消息在前（符合聊天记录显示习惯）
                std::reverse(res.begin(), res.end());
                
                // ✅ 提交事务
                trans.commit();
            }catch (std::exception &e) {
                LOG_ERROR("获取最近消息失败:{}-{}-{}！", ssid, count, e.what());
            }
            return res;
        }
        
        /**
         * @brief 🕒 获取指定会话在指定时间范围内的消息
         * @details 查询指定会话在给定时间段内的所有消息
         *          常用于历史消息搜索、消息导出、按日期查看聊天记录等场景
         *          结果按时间自然顺序返回
         * @param ssid 会话ID，要查询消息的会话标识符
         * @param stime 开始时间（包含），时间范围的起始点
         * @param etime 结束时间（包含），时间范围的结束点
         * @return std::vector<Message> 消息列表
         *         - 成功时返回指定时间范围内的所有消息（按创建时间正序）
         *         - 失败或无消息时返回空列表
         * @note 查询条件：session_id = ssid AND create_time >= stime AND create_time <= etime
         */
        std::vector<Message> range(const std::string &ssid, 
            boost::posix_time::ptime &stime, 
            boost::posix_time::ptime &etime) {
            std::vector<Message> res;
            try {
                // 🔄 开启数据库事务
                odb::transaction trans(_db->begin());
                
                // 🔍 定义查询和结果类型
                typedef odb::query<Message> query;
                typedef odb::result<Message> result;
                
                // 🕒 执行时间范围查询
                // SQL: SELECT * FROM message WHERE session_id = ssid AND create_time >= stime AND create_time <= etime
                result r(_db->query<Message>(query::session_id == ssid && 
                    query::create_time >= stime &&
                    query::create_time <= etime));
                
                // 📝 收集查询结果
                for (result::iterator i(r.begin()); i != r.end(); ++i) {
                    res.push_back(*i);
                }
                
                // ✅ 提交事务
                trans.commit();
            }catch (std::exception &e) {
                LOG_ERROR("获取区间消息失败:{}-{}:{}-{}！", ssid, 
                    boost::posix_time::to_simple_string(stime), 
                    boost::posix_time::to_simple_string(etime), e.what());
            }
            return res;
        }
        
    private:
        /**
         * @brief 🗄️ MySQL数据库连接对象
         * @details 通过ODBFactory创建的数据库连接，用于执行所有数据库操作
         *          支持连接池和事务管理
         */
       std::shared_ptr<odb::core::database> _db; 
};
}