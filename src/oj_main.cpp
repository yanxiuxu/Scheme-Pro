#include "Analyzer.h"
#include "Evaluator.h"
#include "Expander.h"
#include "Reader.h"

#include <cctype>
#include <iostream>
#include <optional>
#include <string>

namespace {
    using namespace Datum_Utility;

    bool skip_trivia(Reader::CharStream& input)//跳过空白和分号注释，返回是否还有内容
    {
        while (input.peek() != -1) {
            const int character = input.peek();
            if (std::isspace(static_cast<unsigned char>(character))) {
                input.get();
            } else if (character == ';') {
                while (input.peek() != -1 && input.get() != '\n') {}
            } else {
                return true;
            }
        }
        return false;
    }

    bool read_next(Reader::CharStream& input, Datum& value)//读取下一个 datum；到 EOF 返回 false
    {
        if (!skip_trivia(input)) return false;
        value = Reader::read_datum(input);
        return true;
    }

    void write_error()//按 OJ 协议输出一行 ERROR
    {
        std::cout << "ERROR\n";
    }

    void run_reader(Reader::CharStream& input)//READER 模式：逐个读出并打印 datum
    {
        bool read_any = false;
        try {
            Datum value(NilAccessor::nil_datum());
            while (read_next(input, value)) {
                value.base->write(std::cout);
                std::cout << '\n';
                read_any = true;
            }
            if (!read_any) write_error();
        } catch (const std::exception&) {
            write_error();
        }
    }

    void run_analyzer(Reader::CharStream& input)//ANALYZER 模式：分析成功打印 OK，失败打印 ERROR
    {
        Frame::CompileEnv environment;
        for (const std::string name : {
                 "+", "-", "*", "/", "=", "<", ">", "<=", ">=",
                 "cons", "car", "cdr", "list", "null?", "pair?", "list?",
                 "not", "boolean?", "number?", "symbol?", "eq?", "equal?",
                 "write", "newline"})
            environment.add(name);

        try {
            Datum source(NilAccessor::nil_datum());
            while (read_next(input, source)) {
                try {
                    (void)Analyzer::analyze(source, environment);
                    std::cout << "OK\n";
                } catch (const std::exception&) {
                    write_error();
                }
            }
        } catch (const std::exception&) {
            write_error();
        }
    }

    void run_evaluator(Reader::CharStream& input, bool use_expander)//EVALUATOR / INTEGRATION 模式：分析并求值
    {
        Frame::CompileEnv compile_environment;
        std::shared_ptr<Frame::Env> environment;
        try {
            environment = Evaluator::make_global_environment(compile_environment);
        } catch (const std::exception&) {
            write_error();
            return;
        }

        std::optional<Expander::Expander> expander;
        try {
            if (use_expander) expander.emplace();
            Datum source(NilAccessor::nil_datum());
            while (read_next(input, source)) {
                try {
                    Datum expression = source;
                    if (use_expander) {
                        auto expanded = expander->expand_top_level(source);
                        if (!expanded) continue;
                        expander->register_aliases(compile_environment);
                        expression = *expanded;
                    }
                    const auto ast = Analyzer::analyze(expression, compile_environment);
                    const auto value = Evaluator::evaluate(*ast.get(), *environment, true);
                    if (value.getType() != Datum_Type::D_Void) {
                        value.base->write(std::cout);
                        std::cout << '\n';
                    }
                } catch (const std::exception&) {
                    write_error();
                }
            }
        } catch (const std::exception&) {
            write_error();
        }
    }
}

int main()//OJ 入口：第一行选择模式，之后逐个处理 datum
{
    std::string mode;
    if (!std::getline(std::cin, mode)) {
        write_error();
        return 0;
    }
    if (!mode.empty() && mode.back() == '\r') mode.pop_back();

    Reader::CharStream input(std::cin);
    if (mode == "READER") run_reader(input);
    else if (mode == "ANALYZER") run_analyzer(input);
    else if (mode == "EVALUATOR") run_evaluator(input, false);
    else if (mode == "INTEGRATION") run_evaluator(input, true);
    else write_error();
    return 0;
}
