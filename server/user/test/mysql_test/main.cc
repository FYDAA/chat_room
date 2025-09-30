#include "../../../common/mysql_user.hpp"  // UserTable类定义
#include "../../../common/mysql.hpp"       // ODBFactory类定义  
#include "../../../common/logger.hpp"      // init_logger函数定义
#include "user.hxx"                        // User数据模型 (通过-I../../../odb/包含)
#include "user-odb.hxx"                    // ODB生成的持久化代码 (通过-I./包含)
#include <gflags/gflags.h>                 // 命令行参数解析
#include <iostream>                        // std::cout


DEFINE_bool(run_mode, false, "程序的运行模式，false-调试； true-发布；");
DEFINE_string(log_file, "", "发布模式下，用于指定日志的输出文件");
DEFINE_int32(log_level, 0, "发布模式下，用于指定日志输出等级");


void insert(bite_im::UserTable &user) {
    auto user1 = std::make_shared<bite_im::User>("uid1", "昵称1", "123456");
    user.insert(user1);
    
    // 🚫 手机号注册功能已禁用
    // auto user2 = std::make_shared<bite_im::User>("uid2", "15566667777");
    // user.insert(user2);
    
    // ✅ 使用用户名密码方式创建用户2
    auto user2 = std::make_shared<bite_im::User>("uid2", "昵称2", "password456");
    user.insert(user2);
}

void update_by_id(bite_im::UserTable &user_tb) {
    auto user = user_tb.select_by_id("uid1");
    user->description("我是一个风一样的男子！！");
    user_tb.update(user);
}
/*
// 🚫 手机号查询功能已禁用
void update_by_phone(bite_im::UserTable &user_tb) {
    auto user = user_tb.select_by_phone("15566667777");
    user->password("22223333");
    user_tb.update(user);
}
*/
void update_by_nickname(bite_im::UserTable &user_tb) {
    auto user = user_tb.select_by_nickname("昵称2");
    user->description("通过昵称查询并更新描述");
    user_tb.update(user);
}
void select_users(bite_im::UserTable &user_tb) {
    std::vector<std::string> id_list = {"uid1", "uid2"};
    auto res = user_tb.select_multi_users(id_list);
    for (auto user : res) {
        std::cout << user.nickname() << std::endl;
    }
}

int main(int argc, char *argv[])
{
    google::ParseCommandLineFlags(&argc, &argv, true);
    bite_im::init_logger(FLAGS_run_mode, FLAGS_log_file, FLAGS_log_level);

    auto db = bite_im::ODBFactory::create("root", "123456", "127.0.0.1", "bite_im", "utf8", 0, 1);
    
    bite_im::UserTable user(db);

    insert(user);
    //update_by_id(user);
    //update_by_phone(user);  // 🚫 手机号功能已禁用
    //update_by_nickname(user);
    //select_users(user);
    return 0;
}