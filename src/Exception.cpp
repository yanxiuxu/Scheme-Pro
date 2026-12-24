//
// 由 Albus 创建于 2026/9/20。
//
#include "Exception.h"

namespace SchemeException
{
    /**
     * @brief Reader 抛出的基本异常类型。
     * @param msg
     * @param pos
     */
    Reader_Error::Reader_Error(const std::string& msg, std::optional<Position> pos):std::runtime_error(msg),position(pos){}

    /**
     * @brief 仅当程序执行了事先认为不可能发生的操作时使用。
     * @param msg 这条致命错误的错误消息
     * @param pos 预留给后续扩展
     */
    Fatal_Error::Fatal_Error(const std::string& msg, std::optional<Position> pos)
        : std::runtime_error(msg), position(pos) {}
    /**
     * @brief 仅当程序进入死循环时使用。
     * @param msg 死循环对应的错误消息
     * @param pos 预留给后续扩展
     */
    Infinite_Loop::Infinite_Loop(const std::string& msg, std::optional<Position> pos)
        : std::runtime_error(msg), position(pos) {}

    Analyzer_Error::Analyzer_Error(const std::string& msg, std::optional<Position> pos)//分析阶段错误，保存消息和位置
        : std::runtime_error(msg), position(pos) {}
}
