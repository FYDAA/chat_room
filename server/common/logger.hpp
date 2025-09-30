#pragma once
#include <spdlog/spdlog.h>
#include <spdlog/sinks/stdout_color_sinks.h>
#include <spdlog/sinks/basic_file_sink.h>
#include <spdlog/async.h>
#include <iostream>

// mode - 运行模式： true-发布模式； false调试模式

namespace bite_im{
std::shared_ptr<spdlog::logger> g_default_logger;
void init_logger(bool mode, const std::string &file, int32_t level)
{
    if (mode == false) {
        //如果是调试模式，则创建标准输出日志器，输出等级为最低
        g_default_logger = spdlog::stdout_color_mt("default-logger");
        g_default_logger->set_level(spdlog::level::level_enum::trace);
        g_default_logger->flush_on(spdlog::level::level_enum::trace);
    }else {
        //否则是发布模式，则创建文件输出日志器，输出等级根据参数而定
        g_default_logger = spdlog::basic_logger_mt("default-logger", file);
        g_default_logger->set_level((spdlog::level::level_enum)level);
        g_default_logger->flush_on((spdlog::level::level_enum)level);
    }
    g_default_logger->set_pattern("[%n][%H:%M:%S][%t][%-8l]%v");
}

#define LOG_TRACE(format, ...) bite_im::g_default_logger->trace(std::string("[{}:{}] ") + format, __FILE__, __LINE__, ##__VA_ARGS__)
#define LOG_DEBUG(format, ...) bite_im::g_default_logger->debug(std::string("[{}:{}] ") + format, __FILE__, __LINE__, ##__VA_ARGS__)
#define LOG_INFO(format, ...) bite_im::g_default_logger->info(std::string("[{}:{}] ") + format, __FILE__, __LINE__, ##__VA_ARGS__)
#define LOG_WARN(format, ...) bite_im::g_default_logger->warn(std::string("[{}:{}] ") + format, __FILE__, __LINE__, ##__VA_ARGS__)
#define LOG_ERROR(format, ...) bite_im::g_default_logger->error(std::string("[{}:{}] ") + format, __FILE__, __LINE__, ##__VA_ARGS__)
#define LOG_FATAL(format, ...) bite_im::g_default_logger->critical(std::string("[{}:{}] ") + format, __FILE__, __LINE__, ##__VA_ARGS__)
}


// 1. 日志器创建功能
// spdlog::stdout_color_mt()- 创建带颜色输出的控制台日志器

// spdlog::basic_logger_mt()- 创建基本文件日志器

// 2. 日志级别控制
// logger->set_level()- 设置日志记录级别

// spdlog::level::level_enum- 日志级别枚举

// 3. 日志输出控制
// logger->flush_on()- 设置立即刷新的日志级别

// 各级别日志函数：trace(), debug(), info(), warn(), error(), critical()



// 1. 初始化封装 (init_logger函数)
// ​​原始 spdlog 操作流程​​:

// 选择创建控制台或文件日志器

// 设置日志级别

// 设置刷新策略

// 设置输出格式

// 封装特点​​:

// 通过 mode参数自动选择日志输出方式

// 调试模式固定使用 trace 级别，发布模式可配置级别

// 统一设置了包含日志器名、时间、线程ID和级别的格式