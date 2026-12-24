//
// 由 Albus 创建于 2026/11/29。
//

#ifndef SCHEME_PRO_EXCEPTION_H
#define SCHEME_PRO_EXCEPTION_H
#include <optional>
#include <stdexcept>
#include <string>
namespace SchemeException
{
    enum class Position
    {
        Reader,
        Expander,
        Analyzer,
        Evaluator,
    };
    class Fatal_Error:public std::runtime_error
    {
    protected:
        std::optional<Position> position;
    public:
        Fatal_Error(const std::string&,std::optional<Position> ={});//致命错误，保存消息和位置
    };
    class Infinite_Loop:public std::runtime_error
    {
    protected:
        std::optional<Position> position;
    public:
        Infinite_Loop(const std::string&,std::optional<Position> ={});//死循环错误，保存消息和位置
    };


    class Reader_Error:public std::runtime_error
    {
    protected:
        std::optional<Position> position;
    public:
        Reader_Error(const std::string&,std::optional<Position> ={});//Reader 阶段错误，保存消息和位置
    };
    class Unexpected_Token:public Reader_Error
    {
        using Reader_Error::Reader_Error;
    };
    class Invalid_Token:public Reader_Error
    {
        using Reader_Error::Reader_Error;
    };
    class Reading_Error:public Reader_Error
    {
        using Reader_Error::Reader_Error;
    };

    class Analyzer_Error:public std::runtime_error
    {
    protected:
        std::optional<Position> position;
    public:
        Analyzer_Error(const std::string&,std::optional<Position> ={});//Analyzer 阶段错误，保存消息和位置
    };
    class Incorrect_Form:public Analyzer_Error
    {
        using Analyzer_Error::Analyzer_Error;
    };
    class Double_Definition:public Analyzer_Error
    {
        using Analyzer_Error::Analyzer_Error;
    };

    class Evaluator_Error:public std::runtime_error
    {
        using std::runtime_error::runtime_error;
    };
    class Unexpected_Type:public Evaluator_Error
    {
        using Evaluator_Error::Evaluator_Error;
    };

    class Expander_Error:public std::runtime_error
    {
        using std::runtime_error::runtime_error;
    };
}
#endif //SCHEME_PRO_EXCEPTION_H
