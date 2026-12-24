#ifndef SCHEME_PRO_EVALUATOR_H
#define SCHEME_PRO_EVALUATOR_H

#include "Datum.h"
#include "Frame.h"
#include <functional>
#include <memory>
#include <optional>
#include <string>
#include <variant>
#include <vector>

namespace AST {
    class ASTNode;
    class ASTNodeBase;
}

namespace Evaluator {
    using namespace Datum_Utility;
    using namespace Frame;
    using namespace AST;
    struct TailCall {
        Datum procedure;
        std::vector<Datum> arguments;
        std::shared_ptr<Env> environment;
    };

    class EvalResult {
    public:
        std::variant<Datum, TailCall> result;

        EvalResult(Datum);//保存一个求值结果
        EvalResult(TailCall);//保存一个待执行的尾调用
        static EvalResult tail_call(Datum, std::vector<Datum>,
                                    std::shared_ptr<Env>);//构造一个尾调用结果
    };

    class ProcedureDatum : public DatumBase {
    public:
        explicit ProcedureDatum(Datum_Type);//由子类指定是原语还是闭包
        void write(std::ostream&) const override;//输出 #<procedure>
        virtual EvalResult apply(const std::vector<Datum>&, Env&) const = 0;//以实参列表调用这个过程
    };

    class PrimitiveProcedure : public ProcedureDatum {
        std::string name;
        std::function<Datum(const std::vector<Datum>&)> function;
    public:
        PrimitiveProcedure(std::string, std::function<Datum(const std::vector<Datum>&)>);//保存原语名字和底层 C++ 函数
        EvalResult apply(const std::vector<Datum>&, Env&) const override;//检查参数个数并调用底层函数
    };

    class ClosureProcedure : public ProcedureDatum {
        std::vector<std::string> parameters;
        std::optional<std::string> rest_parameter;
        std::vector<ASTNode> body;
        std::shared_ptr<Env> captured_environment;
    public:
        ClosureProcedure(std::vector<std::string>, std::optional<std::string>,
            std::vector<ASTNode>, std::shared_ptr<Env>);//保存参数表、过程体和捕获的环境
        EvalResult apply(const std::vector<Datum>&, Env&) const override;//绑定实参后顺序求值过程体
    };

    Datum evaluate(const ASTNodeBase&, Env&, bool tail_position = false);//对 AST 求值
    Datum apply(const Datum&, const std::vector<Datum>&, Env&);//调用一个过程值
    std::shared_ptr<Env> make_global_environment(CompileEnv&);//创建全局环境并注册所有原语
}

#endif
