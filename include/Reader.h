//
// 由 Albus 创建于 2026/9/18。
//

#ifndef SCHEME_PRO_READER_H
#define SCHEME_PRO_READER_H
#include <iostream>
#include <optional>
#include <string>
#include <utility>
#include <variant>

#include "Datum.h"

namespace Lexer{
    /**
     * @brief CharSets 类提供字符分类的工具函数。
     * 它定义了词法分析所需的各类字符集，用于按 Scheme 的语法规则
     * 判定标识符、数字和其他 token 是否合法。
     */
    struct CharSets{
    public:
        CharSets()=delete;//全是静态函数，不允许构造
        CharSets(const CharSets&) = delete;//禁止复制
        CharSets& operator=(const CharSets&) = delete;//禁止赋值

        [[nodiscard]]static bool is_initial(char ch);//是否可以作为标识符的首字符
        [[nodiscard]]static bool is_digit(char ch);//是否是 ASCII 十进制数字
        [[nodiscard]]static bool is_hex_digit(char ch);//是否是十六进制数字
        [[nodiscard]]static bool is_special_subsequent(char ch);//标识符首字符之后允许出现的标点
        [[nodiscard]]static bool is_delimiter(char ch);//是否用作 token 分隔符（空白和标点）
        [[nodiscard]]static bool is_peculiar_identifier(char ch);//是否单个字符本身就算标识符
    };
    /**
     * @brief  下面这些函数用于校验 Scheme 语言中的符号和数字。
     */
    static bool validSymbol(const std::string& symbol);//判断 token 是否是合法符号
    static std::optional< std::variant<int,std::pair<int,int>>> validNumber(const std::string& number);//把 token 解析成整数或有理数
    static bool digit_check(size_t radix,char ch);//按指定进制判断一个字符是否是合法数字
}
namespace Reader
{
    using namespace Datum_Utility;

    /**
     * @brief CharStream 类为从输入流读取字符提供了一个简单的接口。
     * 它维护当前行号，并支持查看（peek）和消费（get）字符。
     * Reader 通过这个类逐字符读取输入源码，并据此构造 Datum 对象。
     * @method peek() 返回流中的下一个字符，但不消费它。
     * @method get() 消费并返回流中的下一个字符；遇到换行符时更新行号。
     */
    class CharStream {
    public:
        explicit CharStream(std::istream&);//绑定到一个输入流，行号从 1 开始
        [[nodiscard]]int peek() const;//查看下一个字符，不消费；EOF 返回 -1
        int get();//取走一个字符；遇到换行时行号加一
    private:
        std::istream& in_;
        int line_ = 1;
    };
    Datum read_datum(CharStream& stream);//读取一个 datum（原子、列表、注释、缩写）

}
#endif
