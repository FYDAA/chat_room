/**
 * @file friend_server.hpp
 * @brief 好友管理子服务的核心业务逻辑实现
 * 
 * 这个文件实现了完整的好友管理系统，包括：
 * - 好友关系管理：添加、删除、查询好友
 * - 好友申请处理：发送申请、处理申请、查询待处理申请
 * - 聊天会话管理：创建会话、查询会话列表、管理会话成员
 * - 用户搜索：基于用户名搜索潜在好友
 * 
 * 核心组件：
 * - FriendServiceImpl：好友服务的RPC接口实现
 * - FriendServer：好友服务器封装类
 * - FriendServerBuilder：好友服务器构建器（Builder模式）
 * 
 */

#include <brpc/server.h>        // brpc RPC框架服务器
#include <butil/logging.h>      // brpc日志组件

// 数据访问层组件
#include "data_es.hpp"                     // Elasticsearch数据管理客户端封装
#include "mysql_chat_session_member.hpp"  // 聊天会话成员表数据访问层
#include "mysql_chat_session.hpp"         // 聊天会话表数据访问层
#include "mysql_relation.hpp"             // 好友关系表数据访问层
#include "mysql_apply.hpp"                // 好友申请表数据访问层

// 基础设施组件
#include "etcd.hpp"     // 服务注册发现模块封装
#include "logger.hpp"   // 日志模块封装
#include "utils.hpp"    // 基础工具接口（UUID生成等）
#include "channel.hpp"  // RPC信道管理模块封装

// Protobuf生成的接口定义
#include "friend.pb.h"   // 好友服务protobuf接口定义
#include "base.pb.h"     // 基础数据结构protobuf定义
#include "user.pb.h"     // 用户服务protobuf接口定义
#include "message.pb.h"  // 消息服务protobuf接口定义

namespace bite_im{

/**
 * @class FriendServiceImpl
 * @brief 好友服务实现类 - 核心业务逻辑处理
 * 
 * 这个类实现了好友管理系统的所有RPC接口，包括：
 * - GetFriendList: 获取用户的好友列表
 * - FriendRemove: 删除好友关系
 * - FriendAdd: 发送好友申请
 * - FriendAddProcess: 处理好友申请（同意/拒绝）
 * - FriendSearch: 搜索潜在好友
 * - GetPendingFriendEventList: 获取待处理的好友申请列表
 * - GetChatSessionList: 获取用户的聊天会话列表
 * - ChatSessionCreate: 创建群聊会话
 * - GetChatSessionMember: 获取聊天会话成员信息
 * 
 * 设计特点：
 * - 依赖注入：通过构造函数注入所需的外部依赖
 * - 错误处理：统一的错误回调处理机制
 * - 服务协作：与user_service和message_service协作
 * - 数据一致性：通过事务保证操作的原子性
 */
class FriendServiceImpl : public bite_im::FriendService {
    public:
        /**
         * @brief 构造函数 - 初始化好友服务实现
         * @param es_client Elasticsearch客户端，用于用户搜索
         * @param mysql_client MySQL数据库客户端，用于数据持久化
         * @param channel_manager RPC信道管理器，用于服务间通信
         * @param user_service_name 用户服务名称，用于获取用户信息
         * @param message_service_name 消息服务名称，用于获取消息信息
         * 
         * 通过依赖注入的方式初始化所有数据访问层对象和外部服务依赖，
         * 确保服务具有良好的可测试性和可维护性。
         */
        FriendServiceImpl(
            const std::shared_ptr<elasticlient::Client> &es_client,
            const std::shared_ptr<odb::core::database> &mysql_client,
            const ServiceManager::ptr &channel_manager,
            const std::string &user_service_name,
            const std::string &message_service_name) :
            _es_user(std::make_shared<ESUser>(es_client)),                    // 初始化ES用户搜索客户端
            _mysql_apply(std::make_shared<FriendApplyTable>(mysql_client)),   // 初始化好友申请表DAO
            _mysql_chat_session(std::make_shared<ChatSessionTable>(mysql_client)), // 初始化聊天会话表DAO
            _mysql_chat_session_member(std::make_shared<ChatSessionMemeberTable>(mysql_client)), // 初始化会话成员表DAO
            _mysql_relation(std::make_shared<RelationTable>(mysql_client)),   // 初始化好友关系表DAO
            _user_service_name(user_service_name),                           // 保存用户服务名称
            _message_service_name(message_service_name),                     // 保存消息服务名称
            _mm_channels(channel_manager){}                                   // 保存RPC信道管理器
        
        /**
         * @brief 析构函数
         * 清理资源，由于使用智能指针，资源会自动释放
         */
        ~FriendServiceImpl(){}
        /**
         * @brief 获取用户的好友列表
         * @param controller RPC控制器，用于RPC调用控制
         * @param request 获取好友列表请求，包含用户ID
         * @param response 获取好友列表响应，包含好友信息列表
         * @param done RPC完成回调
         * 
         * 功能流程：
         * 1. 从好友关系表中查询用户的所有好友ID
         * 2. 通过用户服务批量获取好友的详细信息
         * 3. 组织响应数据并返回
         * 
         * 使用场景：
         * - 用户登录后展示好友列表
         * - 好友管理界面的数据获取
         */
        virtual void GetFriendList(::google::protobuf::RpcController* controller,
            const ::bite_im::GetFriendListReq* request,
            ::bite_im::GetFriendListRsp* response,
            ::google::protobuf::Closure* done) {
            // RPC自动释放资源保护
            brpc::ClosureGuard rpc_guard(done);
            
            // 定义统一的错误响应处理lambda函数
            auto err_response = [this, response](const std::string &rid, 
                const std::string &errmsg) -> void {
                response->set_request_id(rid);    // 设置请求ID
                response->set_success(false);     // 设置失败状态
                response->set_errmsg(errmsg);     // 设置错误信息
                return;
            };
            
            // 1. 提取请求中的关键要素
            std::string rid = request->request_id();  // 请求ID，用于日志追踪
            std::string uid = request->user_id();     // 当前用户ID
            
            // 2. 从数据库中查询获取用户的好友ID列表
            auto friend_id_lists = _mysql_relation->friends(uid);
            
            // 将好友ID列表转换为set，便于后续批量查询用户信息
            std::unordered_set<std::string> user_id_lists;
            for (auto &id : friend_id_lists) {
                user_id_lists.insert(id);
            }
            
            // 3. 从用户子服务批量获取好友的详细信息
            std::unordered_map<std::string, UserInfo> user_list;
            bool ret = GetUserInfo(rid, user_id_lists, user_list);
            if (ret == false) {
                LOG_ERROR("{} - 批量获取用户信息失败!", rid);
                return err_response(rid, "批量获取用户信息失败!");
            }
            
            // 4. 组织响应数据
            response->set_request_id(rid);     // 设置请求ID
            response->set_success(true);       // 设置成功状态
            
            // 将所有好友信息添加到响应中
            for (const auto & user_it : user_list) {
                auto user_info = response->add_friend_list();   // 添加好友信息条目
                user_info->CopyFrom(user_it.second);            // 复制用户详细信息
            }
        }
        /**
         * @brief 删除好友关系
         * @param controller RPC控制器
         * @param request 删除好友请求，包含当前用户ID和要删除的好友ID
         * @param response 删除好友响应
         * @param done RPC完成回调
         * 
         * 功能流程：
         * 1. 从好友关系表中删除双向好友关系
         * 2. 删除对应的单聊会话及会话成员信息（级联删除）
         * 3. 返回删除结果
         * 
         * 注意事项：
         * - 删除好友会同时清理相关的聊天会话数据
         * - 操作是双向的，两人之间的好友关系完全清除
         * - 会话删除是级联的，同时清理会话成员记录
         */
        virtual void FriendRemove(::google::protobuf::RpcController* controller,
            const ::bite_im::FriendRemoveReq* request,
            ::bite_im::FriendRemoveRsp* response,
            ::google::protobuf::Closure* done) {
            brpc::ClosureGuard rpc_guard(done);
            
            // 定义统一的错误响应处理lambda函数
            auto err_response = [this, response](const std::string &rid, 
                const std::string &errmsg) -> void {
                response->set_request_id(rid);
                response->set_success(false);
                response->set_errmsg(errmsg);
                return;
            };
            
            // 1. 提取关键要素：当前用户ID，要删除的好友ID
            std::string rid = request->request_id();  // 请求ID
            std::string uid = request->user_id();     // 当前用户ID
            std::string pid = request->peer_id();     // 要删除的好友ID
            
            // 2. 从好友关系表中删除双向好友关系信息
            bool ret = _mysql_relation->remove(uid, pid);
            if (ret == false) {
                LOG_ERROR("{} - 从数据库删除好友信息失败！", rid);
                return err_response(rid, "从数据库删除好友信息失败！");
            }
            
            // 3. 从会话信息表中删除对应的单聊会话（级联删除会话成员信息）
            ret = _mysql_chat_session->remove(uid, pid);
            if (ret == false) {
                LOG_ERROR("{}- 从数据库删除好友会话信息失败！", rid);
                return err_response(rid, "从数据库删除好友会话信息失败！");
            }
            
            // 4. 组织成功响应
            response->set_request_id(rid);
            response->set_success(true);
        }
        /**
         * @brief 发送好友申请
         * @param controller RPC控制器
         * @param request 好友申请请求，包含申请人ID和被申请人ID
         * @param response 好友申请响应，包含申请事件ID
         * @param done RPC完成回调
         * 
         * 功能流程：
         * 1. 检查两人是否已经是好友关系
         * 2. 检查是否已经发送过好友申请
         * 3. 创建新的好友申请记录
         * 4. 返回申请事件ID用于后续通知
         * 
         * 业务规则：
         * - 已经是好友的用户不能重复申请
         * - 相同的申请不能重复发送
         * - 每个申请都有唯一的事件ID用于追踪
         */
        virtual void FriendAdd(::google::protobuf::RpcController* controller,
            const ::bite_im::FriendAddReq* request,
            ::bite_im::FriendAddRsp* response,
            ::google::protobuf::Closure* done) {
            brpc::ClosureGuard rpc_guard(done);
            
            // 定义统一的错误响应处理lambda函数
            auto err_response = [this, response](const std::string &rid, 
                const std::string &errmsg) -> void {
                response->set_request_id(rid);
                response->set_success(false);
                response->set_errmsg(errmsg);
                return;
            };
            
            // 1. 提取请求中的关键要素：申请人用户ID和被申请人用户ID
            std::string rid = request->request_id();      // 请求ID
            std::string uid = request->user_id();         // 申请人用户ID
            std::string pid = request->respondent_id();   // 被申请人用户ID
            
            // 2. 判断两人是否已经是好友关系
            bool ret = _mysql_relation->exists(uid, pid);
            if (ret == true) {
                LOG_ERROR("{}- 申请好友失败-两者{}-{}已经是好友关系", rid, uid, pid);
                return err_response(rid, "两者已经是好友关系！");
            }
            
            // 3. 检查当前是否已经申请过好友
            ret = _mysql_apply->exists(uid, pid);
            if (ret == true) {
                LOG_ERROR("{}- 申请好友失败-已经申请过对方好友！", rid, uid, pid);
                return err_response(rid, "已经申请过对方好友！");
            }
            
            // 4. 向好友申请表中新增申请信息
            std::string eid = uuid();  // 生成唯一的申请事件ID
            FriendApply ev(eid, uid, pid);
            ret = _mysql_apply->insert(ev);
            if (ret == false) {
                LOG_ERROR("{} - 向数据库新增好友申请事件失败！", rid);
                return err_response(rid, "向数据库新增好友申请事件失败！");
            }
            
            // 5. 组织成功响应
            response->set_request_id(rid);        // 设置请求ID
            response->set_success(true);          // 设置成功状态
            response->set_notify_event_id(eid);   // 返回申请事件ID，用于通知系统
        }
        /**
         * @brief 处理好友申请（同意或拒绝）
         * @param controller RPC控制器
         * @param request 好友申请处理请求，包含申请事件ID、处理结果等
         * @param response 好友申请处理响应，包含新创建的会话ID（如果同意）
         * @param done RPC完成回调
         * 
         * 功能流程：
         * 1. 验证申请事件是否存在
         * 2. 删除申请记录（无论同意还是拒绝）
         * 3. 如果同意：创建好友关系、单聊会话和会话成员
         * 4. 返回处理结果和新会话ID
         * 
         * 业务逻辑：
         * - 无论同意还是拒绝，都要删除申请记录
         * - 同意时：建立双向好友关系 + 创建单聊会话
         * - 拒绝时：仅删除申请记录，不创建任何关系
         */
        virtual void FriendAddProcess(::google::protobuf::RpcController* controller,
            const ::bite_im::FriendAddProcessReq* request,
            ::bite_im::FriendAddProcessRsp* response,
            ::google::protobuf::Closure* done) {
            brpc::ClosureGuard rpc_guard(done);
            
            // 定义统一的错误响应处理lambda函数
            auto err_response = [this, response](const std::string &rid, 
                const std::string &errmsg) -> void {
                response->set_request_id(rid);
                response->set_success(false);
                response->set_errmsg(errmsg);
                return;
            };
            
            // 1. 提取请求中的关键要素
            std::string rid = request->request_id();         // 请求ID
            std::string eid = request->notify_event_id();    // 申请事件ID
            std::string uid = request->user_id();            // 被申请人（处理申请的人）
            std::string pid = request->apply_user_id();      // 申请人（发送申请的人）
            bool agree = request->agree();                   // 是否同意申请
            
            // 2. 验证申请事件是否存在
            bool ret = _mysql_apply->exists(pid, uid);
            if (ret == false) {
                LOG_ERROR("{}- 没有找到{}-{}对应的好友申请事件！", rid, pid, uid);
                return err_response(rid, "没有找到对应的好友申请事件!");
            }
            
            // 3. 删除申请事件记录（无论同意还是拒绝，申请都已被处理）
            ret = _mysql_apply->remove(pid, uid);
            if (ret == false) {
                LOG_ERROR("{}- 从数据库删除申请事件 {}-{} 失败！", rid, pid, uid);
                return err_response(rid, "从数据库删除申请事件失败!");
            }
            
            // 4. 如果同意申请，创建好友关系和单聊会话
            std::string cssid;  // 新创建的会话ID
            if (agree == true) {
                // 4.1 在好友关系表中建立双向好友关系
                ret = _mysql_relation->insert(uid, pid);
                if (ret == false) {
                    LOG_ERROR("{}- 新增好友关系信息-{}-{}！", rid, uid, pid);
                    return err_response(rid, "新增好友关系信息!");
                }
                
                // 4.2 创建单聊会话
                cssid = uuid();  // 生成新的会话ID
                ChatSession cs(cssid, "", ChatSessionType::SINGLE);  // 创建单聊会话对象
                ret = _mysql_chat_session->insert(cs);
                if (ret == false) {
                    LOG_ERROR("{}- 新增单聊会话信息-{}！", rid, cssid);
                    return err_response(rid, "新增单聊会话信息失败!");
                }
                
                // 4.3 为会话添加两个成员
                ChatSessionMember csm1(cssid, uid);  // 被申请人作为会话成员
                ChatSessionMember csm2(cssid, pid);  // 申请人作为会话成员
                std::vector<ChatSessionMember> mlist = {csm1, csm2};
                ret = _mysql_chat_session_member->append(mlist);
                if (ret == false) {
                    LOG_ERROR("{}- 新增会话成员信息失败-{}-{}！", rid, pid, uid);
                    return err_response(rid, "新增会话成员信息失败!");
                }
            }
            
            // 5. 组织成功响应
            response->set_request_id(rid);        // 设置请求ID
            response->set_success(true);          // 设置成功状态
            response->set_new_session_id(cssid);  // 返回新创建的会话ID（如果同意申请）
        }
        virtual void FriendSearch(::google::protobuf::RpcController* controller,
            const ::bite_im::FriendSearchReq* request,
            ::bite_im::FriendSearchRsp* response,
            ::google::protobuf::Closure* done) {
            brpc::ClosureGuard rpc_guard(done);
            //1. 定义错误回调
            auto err_response = [this, response](const std::string &rid, 
                const std::string &errmsg) -> void {
                response->set_request_id(rid);
                response->set_success(false);
                response->set_errmsg(errmsg);
                return;
            };
            // 1. 提取请求中的关键要素：搜索关键字（可能是用户ID或昵称的一部分）
            std::string rid = request->request_id();
            std::string uid = request->user_id();
            std::string skey = request->search_key();
            LOG_DEBUG("{} 好友搜索 ： {}", uid, skey);
            //2. 根据用户ID，获取用户的好友ID列表
            auto friend_id_lists = _mysql_relation->friends(uid);
            //3. 从ES搜索引擎进行用户信息搜索 --- 过滤掉当前的好友
            std::unordered_set<std::string> user_id_lists;
            friend_id_lists.push_back(uid);// 把自己也过滤掉
            auto search_res = _es_user->search(skey, friend_id_lists);
            for (auto &it : search_res) {
                user_id_lists.insert(it.user_id());
            }
            //4. 根据获取到的用户ID， 从用户子服务器进行批量用户信息获取
            std::unordered_map<std::string, UserInfo> user_list;
            bool ret = GetUserInfo(rid, user_id_lists, user_list);
            if (ret == false) {
                LOG_ERROR("{} - 批量获取用户信息失败!", rid);
                return err_response(rid, "批量获取用户信息失败!");
            }
            //5. 组织响应
            response->set_request_id(rid);
            response->set_success(true);
            for (const auto & user_it : user_list) {
                auto user_info = response->add_user_info();
                user_info->CopyFrom(user_it.second);
            }
        }
        virtual void GetPendingFriendEventList(::google::protobuf::RpcController* controller,
            const ::bite_im::GetPendingFriendEventListReq* request,
            ::bite_im::GetPendingFriendEventListRsp* response,
            ::google::protobuf::Closure* done) {
            brpc::ClosureGuard rpc_guard(done);
            //1. 定义错误回调
            auto err_response = [this, response](const std::string &rid, 
                const std::string &errmsg) -> void {
                response->set_request_id(rid);
                response->set_success(false);
                response->set_errmsg(errmsg);
                return;
            };
            //1. 提取关键要素：当前用户ID
            std::string rid = request->request_id();
            std::string uid = request->user_id();
            //2. 从数据库获取待处理的申请事件信息 --- 申请人用户ID列表
            auto res = _mysql_apply->applyUsers(uid);
            std::unordered_set<std::string> user_id_lists;
            for (auto &id : res) {
                user_id_lists.insert(id);
            }
            //3. 批量获取申请人用户信息、
            std::unordered_map<std::string, UserInfo> user_list;
            bool ret = GetUserInfo(rid, user_id_lists, user_list);
            if (ret == false) {
                LOG_ERROR("{} - 批量获取用户信息失败!", rid);
                return err_response(rid, "批量获取用户信息失败!");
            }
            //4. 组织响应
            response->set_request_id(rid);
            response->set_success(true);
            for (const auto & user_it : user_list) {
                auto ev = response->add_event();
                ev->mutable_sender()->CopyFrom(user_it.second);
            }
        }
        virtual void GetChatSessionList(::google::protobuf::RpcController* controller,
            const ::bite_im::GetChatSessionListReq* request,
            ::bite_im::GetChatSessionListRsp* response,
            ::google::protobuf::Closure* done) {
            brpc::ClosureGuard rpc_guard(done);
            //1. 定义错误回调
            auto err_response = [this, response](const std::string &rid, 
                const std::string &errmsg) -> void {
                response->set_request_id(rid);
                response->set_success(false);
                response->set_errmsg(errmsg);
                return;
            };
            //获取聊天会话的作用：一个用户登录成功后，能够展示自己的历史聊天信息
            //1. 提取请求中的关键要素：当前请求用户ID
            std::string rid = request->request_id();
            std::string uid = request->user_id();
            //2. 从数据库中查询出用户的单聊会话列表
            auto sf_list = _mysql_chat_session->singleChatSession(uid);
            //  1. 从单聊会话列表中，取出所有的好友ID，从用户子服务获取用户信息
            std::unordered_set<std::string> users_id_list;
            for (const auto &f : sf_list) {
                users_id_list.insert(f.friend_id);
            }
            std::unordered_map<std::string, UserInfo> user_list;
            bool ret = GetUserInfo(rid, users_id_list, user_list);
            if (ret == false) {
                LOG_ERROR("{} - 批量获取用户信息失败！", rid);
                return err_response(rid, "批量获取用户信息失败!");
            }
            //  2. 设置响应会话信息：会话名称就是好友名称；会话头像就是好友头像
            //3. 从数据库中查询出用户的群聊会话列表
            auto gc_list = _mysql_chat_session->groupChatSession(uid);

            //4. 根据所有的会话ID，从消息存储子服务获取会话最后一条消息
            //5. 组织响应
            for (const auto &f : sf_list) {
                auto chat_session_info = response->add_chat_session_info_list();
                chat_session_info->set_single_chat_friend_id(f.friend_id);
                chat_session_info->set_chat_session_id(f.chat_session_id);
                chat_session_info->set_chat_session_name(user_list[f.friend_id].nickname());
                chat_session_info->set_avatar(user_list[f.friend_id].avatar());
                MessageInfo msg;
                ret = GetRecentMsg(rid, f.chat_session_id, msg);
                if (ret == false) {continue;}
                chat_session_info->mutable_prev_message()->CopyFrom(msg);
            }
            for (const auto &f : gc_list) {
                auto chat_session_info = response->add_chat_session_info_list();
                chat_session_info->set_chat_session_id(f.chat_session_id);
                chat_session_info->set_chat_session_name(f.chat_session_name);
                MessageInfo msg;
                ret = GetRecentMsg(rid, f.chat_session_id, msg);
                if (ret == false) { continue; }
                chat_session_info->mutable_prev_message()->CopyFrom(msg);
            }
            response->set_request_id(rid);
            response->set_success(true);
        }
        virtual void ChatSessionCreate(::google::protobuf::RpcController* controller,
            const ::bite_im::ChatSessionCreateReq* request,
            ::bite_im::ChatSessionCreateRsp* response,
            ::google::protobuf::Closure* done) {
            brpc::ClosureGuard rpc_guard(done);
            //1. 定义错误回调
            auto err_response = [this, response](const std::string &rid, 
                const std::string &errmsg) -> void {
                response->set_request_id(rid);
                response->set_success(false);
                response->set_errmsg(errmsg);
                return;
            };
            //创建会话，其实针对的是用户要创建一个群聊会话
            //1. 提取请求关键要素：会话名称，会话成员
            std::string rid = request->request_id();
            std::string uid = request->user_id();
            std::string cssname = request->chat_session_name();
            
            //2. 生成会话ID，向数据库添加会话信息，添加会话成员信息
            std::string cssid = uuid();
            ChatSession cs(cssid, cssname, ChatSessionType::GROUP);
            bool ret = _mysql_chat_session->insert(cs);
            if (ret == false) {
                LOG_ERROR("{} - 向数据库添加会话信息失败: {}", rid, cssname);
                return err_response(rid, "向数据库添加会话信息失败!");
            }
            std::vector<ChatSessionMember> member_list;
            for (int i = 0; i < request->member_id_list_size(); i++) {
                ChatSessionMember csm(cssid, request->member_id_list(i));
                member_list.push_back(csm);
            }
            ret = _mysql_chat_session_member->append(member_list);
            if (ret == false) {
                LOG_ERROR("{} - 向数据库添加会话成员信息失败: {}", rid, cssname);
                return err_response(rid, "向数据库添加会话成员信息失败!");
            }
            //3. 组织响应---组织会话信息
            response->set_request_id(rid);
            response->set_success(true);
            response->mutable_chat_session_info()->set_chat_session_id(cssid);
            response->mutable_chat_session_info()->set_chat_session_name(cssname);
        }
        virtual void GetChatSessionMember(::google::protobuf::RpcController* controller,
            const ::bite_im::GetChatSessionMemberReq* request,
            ::bite_im::GetChatSessionMemberRsp* response,
            ::google::protobuf::Closure* done) {
            brpc::ClosureGuard rpc_guard(done);
            //1. 定义错误回调
            auto err_response = [this, response](const std::string &rid, 
                const std::string &errmsg) -> void {
                response->set_request_id(rid);
                response->set_success(false);
                response->set_errmsg(errmsg);
                return;
            };
            //用于用户查看群聊成员信息的时候：进行成员信息展示
            //1. 提取关键要素：聊天会话ID
            std::string rid = request->request_id();
            std::string uid = request->user_id();
            std::string cssid = request->chat_session_id();
            //2. 从数据库获取会话成员ID列表
            auto member_id_lists = _mysql_chat_session_member->members(cssid);
            std::unordered_set<std::string> uid_list;
            for (const auto &id : member_id_lists) {
                uid_list.insert(id);
            }
            //3. 从用户子服务批量获取用户信息
            std::unordered_map<std::string, UserInfo> user_list;
            bool ret = GetUserInfo(rid, uid_list, user_list);
            if (ret == false) {
                LOG_ERROR("{} - 从用户子服务获取用户信息失败！", rid);
                return err_response(rid, "从用户子服务获取用户信息失败!");
            }
            //4. 组织响应
            response->set_request_id(rid);
            response->set_success(true);
            for (const auto &uit : user_list) {
                auto user_info = response->add_member_info_list();
                user_info->CopyFrom(uit.second);
            }
        }
    private:
        bool GetRecentMsg(const std::string &rid, 
            const std::string &cssid, MessageInfo &msg) {
            auto channel = _mm_channels->choose(_message_service_name);
            if (!channel) {
                LOG_ERROR("{} - 获取消息子服务信道失败！！", rid);
                return false;
            }
            GetRecentMsgReq req;
            GetRecentMsgRsp rsp;
            req.set_request_id(rid);
            req.set_chat_session_id(cssid);
            req.set_msg_count(1);
            brpc::Controller cntl;
            bite_im::MsgStorageService_Stub stub(channel.get());
            stub.GetRecentMsg(&cntl, &req, &rsp, nullptr);
            if (cntl.Failed() == true) {
                LOG_ERROR("{} - 消息存储子服务调用失败: {}", rid, cntl.ErrorText());
                return false;
            }
            if ( rsp.success() == false) {
                LOG_ERROR("{} - 获取会话 {} 最近消息失败: {}", rid, cssid, rsp.errmsg());
                return false;
            }
            if (rsp.msg_list_size() > 0) {
                msg.CopyFrom(rsp.msg_list(0));
                return true;
            }
            return false;
        }
        bool GetUserInfo(const std::string &rid, 
            const std::unordered_set<std::string> &uid_list,
            std::unordered_map<std::string, UserInfo> &user_list) {
            auto channel = _mm_channels->choose(_user_service_name);
            if (!channel) {
                LOG_ERROR("{} - 获取用户子服务信道失败！！", rid);
                return false;
            }
            GetMultiUserInfoReq req;
            GetMultiUserInfoRsp rsp;
            req.set_request_id(rid);
            for (auto &id : uid_list) {
                req.add_users_id(id);
            }
            brpc::Controller cntl;
            bite_im::UserService_Stub stub(channel.get());
            stub.GetMultiUserInfo(&cntl, &req, &rsp, nullptr);
            if (cntl.Failed() == true) {
                LOG_ERROR("{} - 用户子服务调用失败: {}", rid, cntl.ErrorText());
                return false;
            }
            if ( rsp.success() == false) {
                LOG_ERROR("{} - 批量获取用户信息失败: {}", rid, rsp.errmsg());
                return false;
            }
            for (const auto & user_it : rsp.users_info()) {
                user_list.insert(std::make_pair(user_it.first, user_it.second));
            }
            return true;
        }

    private:
        ESUser::ptr _es_user;

        FriendApplyTable::ptr _mysql_apply;
        ChatSessionTable::ptr _mysql_chat_session;
        ChatSessionMemeberTable::ptr _mysql_chat_session_member;
        RelationTable::ptr _mysql_relation;

        //这边是rpc调用客户端相关对象
        std::string _user_service_name;
        std::string _message_service_name;
        ServiceManager::ptr _mm_channels;
};

class FriendServer {
    public:
        using ptr = std::shared_ptr<FriendServer>;
        FriendServer(const Discovery::ptr service_discoverer, 
            const Registry::ptr &reg_client,
            const std::shared_ptr<elasticlient::Client> &es_client,
            const std::shared_ptr<odb::core::database> &mysql_client,
            const std::shared_ptr<brpc::Server> &server):
            _service_discoverer(service_discoverer),
            _registry_client(reg_client),
            _es_client(es_client),
            _mysql_client(mysql_client),
            _rpc_server(server){}
        ~FriendServer(){}
        //搭建RPC服务器，并启动服务器
        void start() {
            _rpc_server->RunUntilAskedToQuit();
        }
    private:
        Discovery::ptr _service_discoverer;
        Registry::ptr _registry_client;
        std::shared_ptr<elasticlient::Client> _es_client;
        std::shared_ptr<odb::core::database> _mysql_client;
        std::shared_ptr<brpc::Server> _rpc_server;
};

class FriendServerBuilder {
    public:
        //构造es客户端对象
        void make_es_object(const std::vector<std::string> host_list) {
            _es_client = ESClientFactory::create(host_list);
        }
        //构造mysql客户端对象
        void make_mysql_object(
            const std::string &user,
            const std::string &pswd,
            const std::string &host,
            const std::string &db,
            const std::string &cset,
            int port,
            int conn_pool_count) {
            _mysql_client = ODBFactory::create(user, pswd, host, db, cset, port, conn_pool_count);
        }
        //用于构造服务发现客户端&信道管理对象
        void make_discovery_object(const std::string &reg_host,
            const std::string &base_service_name,
            const std::string &user_service_name,
            const std::string &message_service_name) {
            _user_service_name = user_service_name;
            _message_service_name = message_service_name;
            _mm_channels = std::make_shared<ServiceManager>();
            _mm_channels->declared(user_service_name);
            _mm_channels->declared(message_service_name);
            LOG_DEBUG("设置用户子服务为需添加管理的子服务：{}", user_service_name);
            LOG_DEBUG("设置消息子服务为需添加管理的子服务：{}", message_service_name);
            auto put_cb = std::bind(&ServiceManager::onServiceOnline, _mm_channels.get(), std::placeholders::_1, std::placeholders::_2);
            auto del_cb = std::bind(&ServiceManager::onServiceOffline, _mm_channels.get(), std::placeholders::_1, std::placeholders::_2);
            _service_discoverer = std::make_shared<Discovery>(reg_host, base_service_name, put_cb, del_cb);
        }
        //用于构造服务注册客户端对象
        void make_registry_object(const std::string &reg_host,
            const std::string &service_name,
            const std::string &access_host) {
            _registry_client = std::make_shared<Registry>(reg_host);
            _registry_client->registry(service_name, access_host);
        }
        void make_rpc_server(uint16_t port, int32_t timeout, uint8_t num_threads) {
            if (!_es_client) {
                LOG_ERROR("还未初始化ES搜索引擎模块！");
                abort();
            }
            if (!_mysql_client) {
                LOG_ERROR("还未初始化Mysql数据库模块！");
                abort();
            }
            if (!_mm_channels) {
                LOG_ERROR("还未初始化信道管理模块！");
                abort();
            }
            _rpc_server = std::make_shared<brpc::Server>();

            FriendServiceImpl *friend_service = new FriendServiceImpl(_es_client,
                _mysql_client, _mm_channels, _user_service_name, _message_service_name);
            int ret = _rpc_server->AddService(friend_service, 
                brpc::ServiceOwnership::SERVER_OWNS_SERVICE);
            if (ret == -1) {
                LOG_ERROR("添加Rpc服务失败！");
                abort();
            }
            brpc::ServerOptions options;
            options.idle_timeout_sec = timeout;
            options.num_threads = num_threads;
            ret = _rpc_server->Start(port, &options);
            if (ret == -1) {
                LOG_ERROR("服务启动失败！");
                abort();
            }
        }
        //构造RPC服务器对象
        FriendServer::ptr build() {
            if (!_service_discoverer) {
                LOG_ERROR("还未初始化服务发现模块！");
                abort();
            }
            if (!_registry_client) {
                LOG_ERROR("还未初始化服务注册模块！");
                abort();
            }
            if (!_rpc_server) {
                LOG_ERROR("还未初始化RPC服务器模块！");
                abort();
            }
            FriendServer::ptr server = std::make_shared<FriendServer>(
                _service_discoverer, _registry_client,
                _es_client, _mysql_client, _rpc_server);
            return server;
        }
    private:
        Registry::ptr _registry_client;

        std::shared_ptr<elasticlient::Client> _es_client;
        std::shared_ptr<odb::core::database> _mysql_client;

        std::string _user_service_name;
        std::string _message_service_name;
        ServiceManager::ptr _mm_channels;
        Discovery::ptr _service_discoverer;

        std::shared_ptr<brpc::Server> _rpc_server;
};
}