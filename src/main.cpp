#include "Reader.h"
#include "Analyzer.h"
#include "Evaluator.h"
#include "Expander.h"
#include "Exception.h"

#include <iostream>
#include <memory>
#include <optional>
#include <string>

namespace {

    // 跳过空白和 ; 行注释；只剩空白/注释到 EOF 时返回 false
    bool skip_trivia(::Reader::CharStream& input)
    {
        while (input.peek() != -1) {
            const int c = input.peek();
            if (c == ' ' || c == '\t' || c == '\n' || c == '\r' || c == '\f' || c == '\v') {
                input.get();
            } else if (c == ';') {
                while (input.peek() != -1 && input.get() != '\n') {}
            } else {
                return true;
            }
        }
        return false;
    }

    // 尝试读一个 datum；流已到 EOF 返回 false
    bool read_next(::Reader::CharStream& input, ::Datum_Utility::Datum& value)
    {
        if (!skip_trivia(input)) return false;
        value = ::Reader::read_datum(input);
        return true;
    }

} // namespace

int main()
{
    ::Frame::CompileEnv compile_env;
    std::shared_ptr<::Frame::Env> env;
    try {
        env = ::Evaluator::make_global_environment(compile_env);
    } catch (const std::exception& e) {
        std::cerr << e.what() << '\n';
        return 1;
    }

    // Expander 也跨行保留
    ::Expander::Expander expander;
    ::Reader::CharStream input(std::cin);

    while (true) {
        // 每轮都打提示符；管道输入时测试脚本会自动剥离行首的 "scheme> "
        std::cout << "scheme> " << std::flush;

        ::Datum_Utility::Datum source = ::Datum_Utility::NilAccessor::nil_datum();

        //1. 读一个 datum
        try {
            if (!read_next(input, source)) break;   // 正常 EOF，退出
        } catch (const std::exception& e) {
            std::cerr << e.what() << '\n';
            if (input.peek() == -1) break;          // 已到 EOF，别再循环
            input.get();                            // 跳过坏字符，避免死循环
            continue;
        }

        //2. 展开 → 分析 → 求值
        try {
            auto expanded = expander.expand_top_level(source);
            expander.register_aliases(compile_env);
            if (!expanded) continue;                // 宏定义本身不产生值

            ::AST::ASTNode ast = ::Analyzer::analyze(*expanded, compile_env);
            ::Datum_Utility::Datum value = ::Evaluator::evaluate(*ast.get(), *env, true);

            if (value.getType() != ::Datum_Utility::Datum_Type::D_Void) {
                value.base->write(std::cout);
                std::cout << '\n';
            }
        } catch (const std::exception& e) {
            std::cerr << e.what() << '\n';
        }
    }

    return 0;
}
