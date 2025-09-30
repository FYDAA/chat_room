/**
 * @file message_server.hpp
 * @brief 💬 消息存储管理服务实现
 * @details 消息服务的核心业务逻辑，提供消息的存储、查询、搜索等功能
 *          整合MySQL持久化存储、Elasticsearch全文搜索、RabbitMQ异步处理、
 *          文件服务和用户服务的调用，实现完整的聊天消息管理系统
 */
#include <brpc/server.h>           // brpc RPC服务器框架
#include <butil/logging.h>         // brpc日志工具

#include "data_es.hpp"             // Elasticsearch数据管理客户端封装
#include "mysql_message.hpp"       // MySQL消息数据管理客户端封装
#include "etcd.hpp"               // 服务注册与发现模块封装
#include "logger.hpp"             // 统一日志模块封装
#include "utils.hpp"              // 基础工具接口
#include "channel.hpp"            // RPC信道管理模块封装
#include "rabbitmq.hpp"           // RabbitMQ消息队列封装

#include "message.pb.h"           // 消息服务protobuf生成代码
#include "base.pb.h"              // 基础类型protobuf生成代码
#include "file.pb.h"              // 文件服务protobuf生成代码
#include "user.pb.h"              // 用户服务protobuf生成代码

namespace bite_im{

/**
 * @class MessageServiceImpl
 * @brief 💬 消息存储服务RPC实现类
 * @details 实现MsgStorageService定义的所有RPC接口，提供完整的消息管理功能
 *          核心功能包括：
 *          - 📜 历史消息查询 (GetHistoryMsg)
 *          - 🕐 最近消息获取 (GetRecentMsg) 
 *          - 🔍 消息内容搜索 (MsgSearch)
 *          - 📨 异步消息处理 (onMessage)
 *          
 *          技术架构：
 *          - MySQL: 消息元数据持久化存储
 *          - Elasticsearch: 消息内容全文搜索
 *          - RabbitMQ: 异步消息处理队列
 *          - 文件服务: 图片/语音/文件存储
 *          - 用户服务: 用户信息获取
 */
class MessageServiceImpl : public bite_im::MsgStorageService {
    public:
        /**
         * @brief 🔧 构造函数 - 初始化消息服务实现
         * @param es_client Elasticsearch客户端连接
         * @param mysql_client MySQL数据库连接
         * @param channel_manager RPC服务发现与信道管理器
         * @param file_service_name 文件服务名称（用于服务发现）
         * @param user_service_name 用户服务名称（用于服务发现）
         * @details 通过依赖注入初始化所有外部依赖，采用组合模式构建服务
         *          自动创建ES索引，确保消息搜索功能可用
         */
        MessageServiceImpl(
            const std::shared_ptr<elasticlient::Client> &es_client,
            const std::shared_ptr<odb::core::database> &mysql_client,
            const ServiceManager::ptr &channel_manager,
            const std::string &file_service_name,
            const std::string &user_service_name) :
            _es_message(std::make_shared<ESMessage>(es_client)),         // ES消息搜索管理器
            _mysql_message(std::make_shared<MessageTable>(mysql_client)), // MySQL消息存储管理器
            _file_service_name(file_service_name),                      // 文件服务名称
            _user_service_name(user_service_name),                      // 用户服务名称
            _mm_channels(channel_manager){                              // RPC信道管理器
            _es_message->createIndex();  // 🏗️ 自动创建ES消息索引
        }
        
        /**
         * @brief 🔧 析构函数
         */
        ~MessageServiceImpl(){}
        
        /**
         * @brief 📜 获取历史消息RPC接口
         * @details 根据时间范围查询指定会话的历史消息，包含完整的消息内容和附件
         *          支持文本、图片、文件、语音等多种消息类型的完整数据返回
         * @param controller RPC控制器
         * @param request 请求参数（会话ID、开始时间、结束时间）
         * @param response 响应结果（消息列表及完整内容）
         * @param done RPC完成回调
         * 
         * 业务流程：
         * 1️⃣ 解析请求参数（会话ID、时间范围）
         * 2️⃣ MySQL查询时间范围内的消息元数据
         * 3️⃣ 批量下载文件类型消息的附件内容
         * 4️⃣ 批量获取消息发送者的用户信息
         * 5️⃣ 组装完整的消息响应数据
         */
        virtual void GetHistoryMsg(::google::protobuf::RpcController* controller,
            const ::bite_im::GetHistoryMsgReq* request,
            ::bite_im::GetHistoryMsgRsp* response,
            ::google::protobuf::Closure* done) {
            // 🔒 RAII风格的RPC生命周期管理
            brpc::ClosureGuard rpc_guard(done);
            
            // 🚨 错误响应处理的Lambda函数
            auto err_response = [this, response](const std::string &rid, 
                const std::string &errmsg) -> void {
                response->set_request_id(rid);
                response->set_success(false);
                response->set_errmsg(errmsg);
                return;
            };
            
            // 1️⃣ 解析请求参数 - 提取关键要素
            std::string rid = request->request_id();           // 请求ID（用于日志追踪）
            std::string chat_ssid = request->chat_session_id(); // 聊天会话ID
            boost::posix_time::ptime stime = boost::posix_time::from_time_t(request->start_time()); // 开始时间
            boost::posix_time::ptime etime = boost::posix_time::from_time_t(request->over_time());  // 结束时间
            
            // 2️⃣ MySQL查询 - 获取时间范围内的消息元数据
            auto msg_lists = _mysql_message->range(chat_ssid, stime, etime);
            if (msg_lists.empty()) {
                // 📝 无消息时返回成功但空结果
                response->set_request_id(rid);
                response->set_success(true);
                return ;
            }
            
            // 3️⃣ 文件数据准备 - 批量下载文件类型消息的附件
            std::unordered_set<std::string> file_id_lists;
            for (const auto &msg : msg_lists) {
                if (msg.file_id().empty()) continue;  // 跳过文本消息（无文件ID）
                LOG_DEBUG("需要下载的文件ID： {}", msg.file_id());
                file_id_lists.insert(msg.file_id());  // 去重收集文件ID
            }
            std::unordered_map<std::string, std::string> file_data_lists;
            bool ret = _GetFile(rid, file_id_lists, file_data_lists);
            if (ret == false) {
                LOG_ERROR("{} 批量文件数据下载失败！", rid);
                return err_response(rid, "批量文件数据下载失败!");
            }
            
            // 4️⃣ 用户信息准备 - 批量获取消息发送者信息
            std::unordered_set<std::string> user_id_lists;  // 用户ID去重集合
            for (const auto &msg : msg_lists) {
                user_id_lists.insert(msg.user_id());  // 收集所有发送者用户ID
            }
            std::unordered_map<std::string, UserInfo> user_lists;
            ret = _GetUser(rid, user_id_lists, user_lists);
            if (ret == false) {
                LOG_ERROR("{} 批量用户数据获取失败！", rid);
                return err_response(rid, "批量用户数据获取失败!");
            }
            //5. 组织响应
            response->set_request_id(rid);
            response->set_success(true);
            for (const auto &msg : msg_lists) {
                auto message_info = response->add_msg_list();
                message_info->set_message_id(msg.message_id());
                message_info->set_chat_session_id(msg.session_id());
                message_info->set_timestamp(boost::posix_time::to_time_t(msg.create_time()));
                message_info->mutable_sender()->CopyFrom(user_lists[msg.user_id()]);
                switch(msg.message_type()) {
                    case MessageType::STRING:
                        message_info->mutable_message()->set_message_type(MessageType::STRING);
                        message_info->mutable_message()->mutable_string_message()->set_content(msg.content());
                        break;
                    case MessageType::IMAGE:
                        message_info->mutable_message()->set_message_type(MessageType::IMAGE);
                        message_info->mutable_message()->mutable_image_message()->set_file_id(msg.file_id());
                        message_info->mutable_message()->mutable_image_message()->set_image_content(file_data_lists[msg.file_id()]);
                        break;
                    case MessageType::FILE:
                        message_info->mutable_message()->set_message_type(MessageType::FILE);
                        message_info->mutable_message()->mutable_file_message()->set_file_id(msg.file_id());
                        message_info->mutable_message()->mutable_file_message()->set_file_size(msg.file_size());
                        message_info->mutable_message()->mutable_file_message()->set_file_name(msg.file_name());
                        message_info->mutable_message()->mutable_file_message()->set_file_contents(file_data_lists[msg.file_id()]);
                        break;
                    case MessageType::SPEECH:
                        message_info->mutable_message()->set_message_type(MessageType::SPEECH);
                        message_info->mutable_message()->mutable_speech_message()->set_file_id(msg.file_id());
                        message_info->mutable_message()->mutable_speech_message()->set_file_contents(file_data_lists[msg.file_id()]);
                        break;
                    default:
                        LOG_ERROR("消息类型错误！！");
                        return;
                }
            }
            return;
        }
        
        /**
         * @brief 🕐 获取最近消息RPC接口
         * @details 获取指定会话的最新N条消息，包含完整的消息内容和附件
         *          常用于聊天界面初始化加载，支持所有消息类型的完整数据返回
         * @param controller RPC控制器
         * @param request 请求参数（会话ID、消息数量）
         * @param response 响应结果（最新消息列表及完整内容）
         * @param done RPC完成回调
         * 
         * 业务流程：
         * 1️⃣ 解析请求参数（会话ID、消息数量）
         * 2️⃣ MySQL查询最新N条消息元数据
         * 3️⃣ 批量下载文件类型消息的附件内容
         * 4️⃣ 批量获取消息发送者的用户信息
         * 5️⃣ 组装完整的消息响应数据
         */
        virtual void GetRecentMsg(::google::protobuf::RpcController* controller,
            const ::bite_im::GetRecentMsgReq* request,
            ::bite_im::GetRecentMsgRsp* response,
            ::google::protobuf::Closure* done) {
            // 🔒 RAII风格的RPC生命周期管理
            brpc::ClosureGuard rpc_guard(done);
            
            // 🚨 错误响应处理的Lambda函数
            auto err_response = [this, response](const std::string &rid, 
                const std::string &errmsg) -> void {
                response->set_request_id(rid);
                response->set_success(false);
                response->set_errmsg(errmsg);
                return;
            };
            //1. 提取请求中的关键要素：请求ID，会话ID，要获取的消息数量
            std::string rid = request->request_id();
            std::string chat_ssid = request->chat_session_id();
            int msg_count = request->msg_count();
            //2. 从数据库，获取最近的消息元信息
            auto msg_lists = _mysql_message->recent(chat_ssid, msg_count);
            if (msg_lists.empty()) {
                response->set_request_id(rid);
                response->set_success(true);
                return ;
            }
            //3. 统计所有消息中文件类型消息的文件ID列表，从文件子服务下载文件
            std::unordered_set<std::string> file_id_lists;
            for (const auto &msg : msg_lists) {
                if (msg.file_id().empty()) continue;
                LOG_DEBUG("需要下载的文件ID: {}", msg.file_id());
                file_id_lists.insert(msg.file_id());
            }
            std::unordered_map<std::string, std::string> file_data_lists;
            bool ret = _GetFile(rid, file_id_lists, file_data_lists);
            if (ret == false) {
                LOG_ERROR("{} 批量文件数据下载失败！", rid);
                return err_response(rid, "批量文件数据下载失败!");
            }
            //4. 统计所有消息的发送者用户ID，从用户子服务进行批量用户信息获取
            std::unordered_set<std::string> user_id_lists;
            for (const auto &msg : msg_lists) {
                user_id_lists.insert(msg.user_id());
            }
            std::unordered_map<std::string, UserInfo> user_lists;
            ret = _GetUser(rid, user_id_lists, user_lists);
            if (ret == false) {
                LOG_ERROR("{} 批量用户数据获取失败！", rid);
                return err_response(rid, "批量用户数据获取失败!");
            }
            //5. 组织响应
            response->set_request_id(rid);
            response->set_success(true);
            for (const auto &msg : msg_lists) {
                auto message_info = response->add_msg_list();
                message_info->set_message_id(msg.message_id());
                message_info->set_chat_session_id(msg.session_id());
                message_info->set_timestamp(boost::posix_time::to_time_t(msg.create_time()));
                message_info->mutable_sender()->CopyFrom(user_lists[msg.user_id()]);
                switch(msg.message_type()) {
                    case MessageType::STRING:
                        message_info->mutable_message()->set_message_type(MessageType::STRING);
                        message_info->mutable_message()->mutable_string_message()->set_content(msg.content());
                        break;
                    case MessageType::IMAGE:
                        message_info->mutable_message()->set_message_type(MessageType::IMAGE);
                        message_info->mutable_message()->mutable_image_message()->set_file_id(msg.file_id());
                        message_info->mutable_message()->mutable_image_message()->set_image_content(file_data_lists[msg.file_id()]);
                        break;
                    case MessageType::FILE:
                        message_info->mutable_message()->set_message_type(MessageType::FILE);
                        message_info->mutable_message()->mutable_file_message()->set_file_id(msg.file_id());
                        message_info->mutable_message()->mutable_file_message()->set_file_size(msg.file_size());
                        message_info->mutable_message()->mutable_file_message()->set_file_name(msg.file_name());
                        message_info->mutable_message()->mutable_file_message()->set_file_contents(file_data_lists[msg.file_id()]);
                        break;
                    case MessageType::SPEECH:
                        message_info->mutable_message()->set_message_type(MessageType::SPEECH);
                        message_info->mutable_message()->mutable_speech_message()->set_file_id(msg.file_id());
                        message_info->mutable_message()->mutable_speech_message()->set_file_contents(file_data_lists[msg.file_id()]);
                        break;
                    default:
                        LOG_ERROR("消息类型错误！！");
                        return;
                }
            }
            return;
        }
        
        /**
         * @brief 🔍 消息搜索RPC接口
         * @details 在指定会话中按关键词搜索消息内容，仅支持文本消息的全文搜索
         *          使用Elasticsearch进行高效的中文分词和模糊匹配
         * @param controller RPC控制器
         * @param request 请求参数（会话ID、搜索关键词）
         * @param response 响应结果（匹配的文本消息列表）
         * @param done RPC完成回调
         * 
         * 业务流程：
         * 1️⃣ 解析请求参数（会话ID、搜索关键词）
         * 2️⃣ Elasticsearch全文搜索匹配消息
         * 3️⃣ 批量获取消息发送者的用户信息
         * 4️⃣ 组装搜索结果响应（仅文本消息）
         * 
         * 搜索限制：
         * ❗ 只搜索文本消息内容，不搜索文件名或语音内容
         * ❗ 图片、文件、语音消息不参与搜索
         */
        virtual void MsgSearch(::google::protobuf::RpcController* controller,
            const ::bite_im::MsgSearchReq* request,
            ::bite_im::MsgSearchRsp* response,
            ::google::protobuf::Closure* done) {
            // 🔒 RAII风格的RPC生命周期管理
            brpc::ClosureGuard rpc_guard(done);
            
            // 🚨 错误响应处理的Lambda函数
            auto err_response = [this, response](const std::string &rid, 
                const std::string &errmsg) -> void {
                response->set_request_id(rid);
                response->set_success(false);
                response->set_errmsg(errmsg);
                return;
            };
            //关键字的消息搜索--只针对文本消息
            //1. 从请求中提取关键要素：请求ID，会话ID, 关键字
            std::string rid = request->request_id();
            std::string chat_ssid = request->chat_session_id();
            std::string skey = request->search_key();
            //2. 从ES搜索引擎中进行关键字消息搜索，得到消息列表
            auto msg_lists = _es_message->search(skey, chat_ssid);
            if (msg_lists.empty()) {
                response->set_request_id(rid);
                response->set_success(true);
                return ;
            }
            //3. 组织所有消息的用户ID，从用户子服务获取用户信息
            std::unordered_set<std::string> user_id_lists;
            for (const auto &msg : msg_lists) {
                user_id_lists.insert(msg.user_id());
            }
            std::unordered_map<std::string, UserInfo> user_lists;
            bool ret = _GetUser(rid, user_id_lists, user_lists);
            if (ret == false) {
                LOG_ERROR("{} 批量用户数据获取失败！", rid);
                return err_response(rid, "批量用户数据获取失败!");
            }
            //4. 组织响应 
            response->set_request_id(rid);
            response->set_success(true);
            for (const auto &msg : msg_lists) {
                auto message_info = response->add_msg_list();
                message_info->set_message_id(msg.message_id());
                message_info->set_chat_session_id(msg.session_id());
                message_info->set_timestamp(boost::posix_time::to_time_t(msg.create_time()));
                message_info->mutable_sender()->CopyFrom(user_lists[msg.user_id()]);
                message_info->mutable_message()->set_message_type(MessageType::STRING);
                message_info->mutable_message()->mutable_string_message()->set_content(msg.content());
            }
            return;
        }
        
        /**
         * @brief 📨 异步消息处理回调函数
         * @details RabbitMQ消息队列的消费回调，负责将新消息持久化存储
         *          这是消息服务的核心异步处理逻辑，支持所有类型消息的存储
         * @param body 消息体的二进制数据
         * @param sz 消息体的大小
         * 
         * 处理流程：
         * 1️⃣ 反序列化protobuf消息
         * 2️⃣ 根据消息类型进行不同处理：
         *    - 文本消息：直接存储到ES索引
         *    - 文件消息：上传到文件服务并获取file_id
         *    - 图片消息：上传到文件服务并获取file_id
         *    - 语音消息：上传到文件服务并获取file_id
         * 3️⃣ 将消息元数据存储到MySQL
         * 
         * 技术特点：
         * ✅ 异步处理：不阻塞消息发送
         * ✅ 双重存储：MySQL存元数据 + ES存搜索索引
         * ✅ 文件分离：大文件存储在文件服务中
         */
        void onMessage(const char *body, size_t sz) {
            LOG_DEBUG("收到新消息，进行存储处理！");
            
            // 1️⃣ 反序列化protobuf消息
            bite_im::MessageInfo message;
            bool ret = message.ParseFromArray(body, sz);
            if (ret == false) {
                LOG_ERROR("对消费到的消息进行反序列化失败！");
                return;
            }
            
            // 2️⃣ 根据不同的消息类型进行不同的处理
            std::string file_id, file_name, content;
            int64_t file_size;
            switch(message.message().message_type()) {
                //  1. 如果是一个文本类型消息，取元信息存储到ES中
                case MessageType::STRING:
                    content = message.message().string_message().content();
                    ret = _es_message->appendData(
                        message.sender().user_id(),
                        message.message_id(),
                        message.timestamp(),
                        message.chat_session_id(),
                        content);
                    if (ret == false) {
                        LOG_ERROR("文本消息向存储引擎进行存储失败！");
                        return;
                    }
                    break;
                //  2. 如果是一个图片/语音/文件消息，则取出数据存储到文件子服务中，并获取文件ID
                case MessageType::IMAGE:
                    {
                        const auto &msg = message.message().image_message();
                        ret = _PutFile("", msg.image_content(), msg.image_content().size(), file_id);
                        if (ret == false) {
                            LOG_ERROR("上传图片到文件子服务失败！");
                            return ;
                        }
                    }
                    break;
                case MessageType::FILE:
                    {
                        const auto &msg = message.message().file_message();
                        file_name = msg.file_name();
                        file_size = msg.file_size();
                        ret = _PutFile(file_name, msg.file_contents(), file_size, file_id);
                        if (ret == false) {
                            LOG_ERROR("上传文件到文件子服务失败！");
                            return ;
                        }
                    }
                    break;
                case MessageType::SPEECH:
                    {
                        const auto &msg = message.message().speech_message();
                        ret = _PutFile("", msg.file_contents(), msg.file_contents().size(), file_id);
                        if (ret == false) {
                            LOG_ERROR("上传语音到文件子服务失败！");
                            return ;
                        }
                    }
                    break;
                default:
                    LOG_ERROR("消息类型错误！");
                    return;
            }
            //3. 提取消息的元信息，存储到mysql数据库中
            bite_im::Message msg(message.message_id(), 
                message.chat_session_id(),
                message.sender().user_id(),
                message.message().message_type(),
                boost::posix_time::from_time_t(message.timestamp()));
            msg.content(content);
            msg.file_id(file_id);
            msg.file_name(file_name);
            msg.file_size(file_size);
            ret = _mysql_message->insert(msg);
            if (ret == false) {
                LOG_ERROR("向数据库插入新消息失败！");
                return;
            }
        }
        
    private:
        /**
         * @brief 👤 批量获取用户信息
         * @details 通过RPC调用用户服务批量获取用户详细信息
         *          用于在消息查询时附带发送者的完整用户信息
         * @param rid 请求ID，用于日志追踪
         * @param user_id_lists 用户ID集合（去重）
         * @param user_lists 输出参数：用户ID到UserInfo的映射
         * @return bool 获取是否成功
         * 
         * 技术特点：
         * ✅ 批量查询：一次RPC调用获取多个用户信息
         * ✅ 服务发现：自动选择可用的用户服务节点
         * ✅ 错误处理：完善的错误日志和异常处理
         */
        bool _GetUser(const std::string &rid,
            const std::unordered_set<std::string> &user_id_lists,
            std::unordered_map<std::string, UserInfo> &user_lists) {
            auto channel = _mm_channels->choose(_user_service_name);
            if (!channel) {
                LOG_ERROR("{} 没有可供访问的用户子服务节点！",  _user_service_name);
                return false;
            }
            UserService_Stub stub(channel.get());
            GetMultiUserInfoReq req;
            GetMultiUserInfoRsp rsp;
            req.set_request_id(rid);
            for (const auto &id : user_id_lists) {
                req.add_users_id(id);
            }
            brpc::Controller cntl;
            stub.GetMultiUserInfo(&cntl, &req, &rsp, nullptr);
            if (cntl.Failed() == true || rsp.success() == false) {
                LOG_ERROR("用户子服务调用失败：{}！", cntl.ErrorText());
                return false;
            }
            const auto &umap = rsp.users_info();
            for (auto it = umap.begin(); it != umap.end(); ++it) {
                user_lists.insert(std::make_pair(it->first, it->second));
            }
            return true;
        }
        
        /**
         * @brief 📁 批量下载文件数据
         * @details 通过RPC调用文件服务批量下载文件内容
         *          用于在消息查询时获取图片、语音、文件等附件的二进制数据
         * @param rid 请求ID，用于日志追踪
         * @param file_id_lists 文件ID集合（去重）
         * @param file_data_lists 输出参数：文件ID到文件内容的映射
         * @return bool 下载是否成功
         * 
         * 适用场景：
         * 🖼️ 图片消息：下载图片二进制数据
         * 🎤 语音消息：下载音频文件数据
         * 📎 文件消息：下载文件完整内容
         * 
         * 技术特点：
         * ✅ 批量下载：一次RPC调用获取多个文件
         * ✅ 服务发现：自动选择可用的文件服务节点
         * ✅ 错误处理：完善的错误日志和异常处理
         */
        bool _GetFile(const std::string &rid,
            const std::unordered_set<std::string> &file_id_lists,
            std::unordered_map<std::string, std::string> &file_data_lists) {
            auto channel = _mm_channels->choose(_file_service_name);
            if (!channel) {
                LOG_ERROR("{} 没有可供访问的文件子服务节点！",  _file_service_name);
                return false;
            }
            FileService_Stub stub(channel.get());
            GetMultiFileReq req;
            GetMultiFileRsp rsp;
            req.set_request_id(rid);
            for (const auto &id : file_id_lists) {
                req.add_file_id_list(id);
            }
            brpc::Controller cntl;
            stub.GetMultiFile(&cntl, &req, &rsp, nullptr);
            if (cntl.Failed() == true || rsp.success() == false) {
                LOG_ERROR("文件子服务调用失败：{}！", cntl.ErrorText());
                return false;
            }
            const auto &fmap = rsp.file_data();
            for (auto it = fmap.begin(); it != fmap.end(); ++it) {
                file_data_lists.insert(std::make_pair(it->first, it->second.file_content()));
            }
            return true;
        }
        
        /**
         * @brief 📤 上传文件到文件服务
         * @details 通过RPC调用文件服务上传文件内容并获取文件ID
         *          用于在消息处理时将图片、语音、文件等附件存储到文件服务
         * @param filename 文件名称（对于图片和语音可为空）
         * @param body 文件的二进制内容
         * @param fsize 文件大小（字节）
         * @param file_id 输出参数：上传成功后返回的文件ID
         * @return bool 上传是否成功
         * 
         * 适用场景：
         * 🖼️ 图片消息：上传图片二进制数据
         * 🎤 语音消息：上传音频文件数据（注意：只是存储音频文件，不做语音转文字）
         * 📎 文件消息：上传文件完整内容
         * 
         * 技术特点：
         * ✅ 单文件上传：一次RPC调用上传一个文件
         * ✅ 服务发现：自动选择可用的文件服务节点
         * ✅ 返回file_id：用于后续的文件引用和下载
         */
        bool _PutFile(const std::string &filename,
            const std::string &body, 
            const int64_t fsize,
            std::string &file_id) {
            // 📤 实现文件数据的上传
            auto channel = _mm_channels->choose(_file_service_name);
            if (!channel) {
                LOG_ERROR("{} 没有可供访问的文件子服务节点！",  _file_service_name);
                return false;
            }
            FileService_Stub stub(channel.get());
            PutSingleFileReq req;
            PutSingleFileRsp rsp;
            req.mutable_file_data()->set_file_name(filename);
            req.mutable_file_data()->set_file_size(fsize);
            req.mutable_file_data()->set_file_content(body);
            brpc::Controller cntl;
            stub.PutSingleFile(&cntl, &req, &rsp, nullptr);
            if (cntl.Failed() == true || rsp.success() == false) {
                LOG_ERROR("文件子服务调用失败：{}！", cntl.ErrorText());
                return false;
            }
            file_id = rsp.file_info().file_id();
            return true;
        }
    private:
        /**
         * @brief 🔍 Elasticsearch消息搜索管理器
         * @details 负责消息内容的全文搜索和索引管理
         */
        ESMessage::ptr _es_message;
        
        /**
         * @brief 💾 MySQL消息存储管理器
         * @details 负责消息元数据的持久化存储
         */
        MessageTable::ptr _mysql_message;
        
        // 🌐 RPC调用客户端相关对象
        std::string _user_service_name;      // 用户服务名称
        std::string _file_service_name;      // 文件服务名称
        ServiceManager::ptr _mm_channels;    // RPC信道管理器
};

/**
 * @class MessageServer
 * @brief 🚀 消息服务器管理类
 * @details 消息服务的顶层管理类，负责整个服务的生命周期管理
 *          封装了服务器启动、运行和所有依赖组件的管理
 *          
 *          核心职责：
 *          - 🚀 启动和管理RPC服务器
 *          - 🔗 管理所有外部依赖连接
 *          - 📋 提供服务器生命周期控制
 */
class MessageServer {
    public:
        using ptr = std::shared_ptr<MessageServer>;
        
        /**
         * @brief 🔧 构造函数 - 初始化消息服务器
         * @param mq_client RabbitMQ消息队列客户端
         * @param service_discoverer 服务发现客户端
         * @param reg_client 服务注册客户端
         * @param es_client Elasticsearch客户端
         * @param mysql_client MySQL数据库客户端
         * @param server brpc RPC服务器
         * @details 通过依赖注入接收所有外部依赖，实现松耦合设计
         */
        MessageServer(const MQClient::ptr &mq_client,
            const Discovery::ptr service_discoverer, 
            const Registry::ptr &reg_client,
            const std::shared_ptr<elasticlient::Client> &es_client,
            const std::shared_ptr<odb::core::database> &mysql_client,
            const std::shared_ptr<brpc::Server> &server):
            _mq_client(mq_client),                    // 消息队列客户端
            _service_discoverer(service_discoverer), // 服务发现客户端
            _registry_client(reg_client),            // 服务注册客户端
            _es_client(es_client),                   // ES客户端
            _mysql_client(mysql_client),             // MySQL客户端
            _rpc_server(server){}                    // RPC服务器
        
        /**
         * @brief 🔧 析构函数
         */
        ~MessageServer(){}
        
        /**
         * @brief 🚀 启动消息服务器
         * @details 启动RPC服务器并进入事件循环，阻塞等待客户端请求
         *          服务器将持续运行直到收到停止信号
         */
        void start() {
            _rpc_server->RunUntilAskedToQuit();
        }
    private:
        /**
         * @brief 🔍 服务发现客户端
         * @details 用于发现其他微服务的位置
         */
        Discovery::ptr _service_discoverer;
        
        /**
         * @brief 📋 服务注册客户端
         * @details 用于将自己注册到服务注册中心
         */
        Registry::ptr _registry_client;
        
        /**
         * @brief 🐰 RabbitMQ消息队列客户端
         * @details 用于异步消息处理
         */
        MQClient::ptr _mq_client;
        
        /**
         * @brief 🔍 Elasticsearch客户端
         * @details 用于消息内容搜索
         */
        std::shared_ptr<elasticlient::Client> _es_client;
        
        /**
         * @brief 💾 MySQL数据库客户端
         * @details 用于消息元数据存储
         */
        std::shared_ptr<odb::core::database> _mysql_client;
        
        /**
         * @brief 🌐 brpc RPC服务器
         * @details 用于提供RPC服务接口
         */
        std::shared_ptr<brpc::Server> _rpc_server;
};

/**
 * @class MessageServerBuilder
 * @brief 🏗️ 消息服务器建造者
 * @details 使用建造者模式构建MessageServer对象，提供分步骤的配置和初始化
 *          确保所有必要组件都正确配置后才能创建服务器实例
 *          
 *          构建流程：
 *          1️⃣ make_es_object() - 配置ES客户端
 *          2️⃣ make_mysql_object() - 配置MySQL连接
 *          3️⃣ make_discovery_object() - 配置服务发现
 *          4️⃣ make_registry_object() - 配置服务注册
 *          5️⃣ make_mq_object() - 配置消息队列
 *          6️⃣ make_rpc_server() - 配置RPC服务器
 *          7️⃣ build() - 构建最终服务器对象
 */
class MessageServerBuilder {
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
            const std::string &file_service_name,
            const std::string &user_service_name) {
            _user_service_name = user_service_name;
            _file_service_name = file_service_name;
            _mm_channels = std::make_shared<ServiceManager>();
            _mm_channels->declared(file_service_name);
            _mm_channels->declared(user_service_name);
            LOG_DEBUG("设置文件子服务为需添加管理的子服务：{}", file_service_name);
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
        //用于构造消息队列客户端对象
        void make_mq_object(const std::string &user, 
            const std::string &passwd,
            const std::string &host,
            const std::string &exchange_name,
            const std::string &queue_name,
            const std::string &binding_key) {
            _exchange_name = exchange_name;
            _queue_name = queue_name;
            _mq_client = std::make_shared<MQClient>(user, passwd, host);
            _mq_client->declareComponents(exchange_name, queue_name, binding_key);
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

            MessageServiceImpl *msg_service = new MessageServiceImpl(_es_client,
                _mysql_client, _mm_channels, _file_service_name, _user_service_name);
            int ret = _rpc_server->AddService(msg_service, 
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
            
            auto callback = std::bind(&MessageServiceImpl::onMessage, msg_service, 
                std::placeholders::_1, std::placeholders::_2);
            _mq_client->consume(_queue_name, callback);
        }
        //构造RPC服务器对象
        MessageServer::ptr build() {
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

            MessageServer::ptr server = std::make_shared<MessageServer>(
                _mq_client, _service_discoverer, _registry_client,
                _es_client, _mysql_client, _rpc_server);
            return server;
        }
    private:
        Registry::ptr _registry_client;

        std::shared_ptr<elasticlient::Client> _es_client;
        std::shared_ptr<odb::core::database> _mysql_client;

        std::string _user_service_name;
        std::string _file_service_name;
        ServiceManager::ptr _mm_channels;
        Discovery::ptr _service_discoverer;

        std::string _exchange_name;
        std::string _queue_name;
        MQClient::ptr _mq_client;

        std::shared_ptr<brpc::Server> _rpc_server;
};
}