/**
 * @file mysql.hpp
 * @brief MySQL数据库连接工厂类
 * @details 提供ODB框架下MySQL数据库连接的创建和管理功能
 */
#pragma once
#include <string>
#include <memory> // std::auto_ptr
#include <cstdlib> // std::exit
#include <iostream>
#include <odb/database.hxx>
#include <odb/mysql/database.hxx>
#include "logger.hpp"

/**
 * 用户服务支持的功能列表：
 * ✅ 用户注册 (用户名密码方式)
 * ✅ 用户登录 (用户名密码方式)  
 * ✅ 获取用户信息
 * ✅ 用户信息修改
 * ✅ 用户信息新增
 * ✅ 通过昵称获取用户信息
 * ✅ 通过用户ID获取用户信息
 * ✅ 通过多个用户ID获取多个用户信息
 * ✅ 用户信息修改
 */
namespace bite_im {
/**
 * @class ODBFactory
 * @brief ODB数据库连接工厂类
 * @details 使用工厂模式创建MySQL数据库连接，支持连接池管理
 */
class ODBFactory {
    public:
        /**
         * @brief 创建MySQL数据库连接
         * @param user 数据库用户名
         * @param pswd 数据库密码  
         * @param host 数据库主机地址
         * @param db 数据库名称
         * @param cset 字符集设置 (如 "utf8")
         * @param port 数据库端口号
         * @param conn_pool_count 连接池最大连接数
         * @return ODB数据库对象的共享指针
         * @details 创建带连接池的MySQL数据库连接，提高并发访问性能
         */
        //创建一个连接到MySQL的客户端对象
        static std::shared_ptr<odb::core::database> create(
            const std::string &user,
            const std::string &pswd,
            const std::string &host,
            const std::string &db,
            const std::string &cset,
            int port,
            int conn_pool_count) {
            // 创建MySQL连接池工厂
            // 参数：最大连接数, 最小连接数(0表示按需创建)
            std::unique_ptr<odb::mysql::connection_pool_factory> cpf(
                new odb::mysql::connection_pool_factory(conn_pool_count, 0));
            
            // 创建MySQL数据库对象
            // 参数：用户名, 密码, 数据库名, 主机, 端口, socket, 字符集, 选项, 连接池工厂
            auto res = std::make_shared<odb::mysql::database>(user, pswd, 
                db, host, port, "", cset, 0, std::move(cpf));
            return res;
        }
};
}