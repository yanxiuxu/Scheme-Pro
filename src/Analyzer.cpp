#include "Analyzer.h"
#include "Exception.h"
#include "Frame.h"

#include <optional>
#include <stdexcept>
#include <string>
#include <unordered_set>
#include <utility>
#include <vector>

namespace AST {
    ASTNode::ASTNode(ASTNodeBase* value) : root(value) {}//接管一棵新建的 AST
    ASTNode::ASTNode(std::shared_ptr<ASTNodeBase> value) : root(std::move(value)) {}//从已有的共享指针构造
    ASTNodeBase* ASTNode::operator->() const { return root.get(); }//像指针一样访问节点
    ASTNodeBase& ASTNode::operator*() const { return *root; }//解引用得到节点对象
    ASTNodeBase* ASTNode::get() const { return root.get(); }//取裸指针
}

namespace Analyzer {
namespace {
    // ===================== 各种 AST 节点 =====================

    // 字面量节点：数字、布尔、字符、字符串。
    // quote 的结果也用它（两者都是“原样返回那个 datum”）。
    struct LiteralNode : ::AST::ASTNodeBase {
        ::Datum_Utility::Datum value;   // 存这个常量本身

        explicit LiteralNode(::Datum_Utility::Datum d)
            : value(std::move(d)) {}    // Datum 没有默认构造，必须在初始化列表里构造

        ::Evaluator::EvalResult eval(::Frame::Env &e, bool b) const override
        {
            return ::Evaluator::EvalResult(value);           // Subtask 3：return EvalResult(value);
        }
    };

    // 变量引用节点：x
    // 不存名字，存分析阶段算好的词法地址 (depth, index)
    struct VariableNode : ::AST::ASTNodeBase {
        int depth;                      // 往上走几层环境
        int index;                      // 那一层的第几个槽位

        VariableNode(int d, int i) : depth(d), index(i) {}

        ::Evaluator::EvalResult eval(::Frame::Env& e, bool b) const override
        {
            return ::Evaluator::EvalResult(e.get(depth,index));                // Subtask 3：return EvalResult(env.get(depth, index));
        }
    };

    // if 节点：条件 + 真分支 + 可选假分支
    struct IfNode : ::AST::ASTNodeBase {
        ::AST::ASTNode test;
        ::AST::ASTNode consequent;
        std::optional<::AST::ASTNode> alternative;   // (if test yes) 时没有假分支

        IfNode(::AST::ASTNode t, ::AST::ASTNode c, std::optional<::AST::ASTNode> a)
            : test(std::move(t)), consequent(std::move(c)), alternative(std::move(a)) {}

        ::Evaluator::EvalResult eval(::Frame::Env& e, bool b) const override{
            ::Evaluator::EvalResult testResult = test->eval(e,false);
            ::Datum_Utility::Datum tv = std::get<::Datum_Utility::Datum>(testResult.result);

            bool is_false = false;
            if (tv.getType() == ::Datum_Utility::Datum_Type::D_Boolean) {
                auto p = std::static_pointer_cast<::Datum_Utility::BooleanDatum>(tv.base);
                is_false = !p->value;       // p->value 是 bool
            }

            if(is_false){
                if (alternative.has_value()) {
                    return (*alternative)->eval(e, b);          // (if test yes no) 的 no
                }
        // (if test yes) 且条件为假 -> 返回 Void
                return ::Evaluator::EvalResult(::Datum_Utility::Datum(new ::Datum_Utility::VoidDatum()));
            }
                return consequent->eval(e, b); 
        }
        
    };

    // begin 节点：一串顺序执行的表达式，返回最后一个的值
    struct BeginNode : ::AST::ASTNodeBase {
        std::vector<::AST::ASTNode> body;

        explicit BeginNode(std::vector<::AST::ASTNode> b) : body(std::move(b)) {}

        ::Evaluator::EvalResult eval(::Frame::Env& e, bool b) const override
        {
            // 分析阶段已经保证 body 非空，这里可以直接取最后一个
            for (size_t i = 0; i + 1 < body.size(); ++i) {
                body[i]->eval(e, false);        // 中间表达式不在尾位置，结果丢掉
            }
            return body.back()->eval(e, b);     // 最后一个继承 tail_position，返回它的结果
        }
    };

    // define 节点：定义全局变量 / 过程
    struct DefineNode : ::AST::ASTNodeBase {
        std::string name;               // 被定义的名字（调试用；求值主要用 init）
        ::AST::ASTNode init;            // 初始化表达式

        DefineNode(std::string n, ::AST::ASTNode i)
            : name(std::move(n)), init(std::move(i)) {}

        ::Evaluator::EvalResult eval(::Frame::Env& e, bool b) const override
        {
            /*Frame::Env::add(init->eval(e,b).result);   
            return init->eval(e,b);    */         // Subtask 3：eval init 后 add 进全局环境
            // 1. 求初始化式（只求一次）
            ::Evaluator::EvalResult r = init->eval(e, false);
            ::Datum_Utility::Datum v = std::get<::Datum_Utility::Datum>(r.result);

            // 2. 把值加进环境（顶层就是全局帧）
            e.add(std::move(v));

            // 3. define 返回 Void
            return ::Evaluator::EvalResult(::Datum_Utility::Datum(new ::Datum_Utility::VoidDatum()));
        }
    };

    // set! 节点：修改已有绑定
    struct SetNode : ::AST::ASTNodeBase {
        int depth;                      // 目标变量所在环境深度
        int index;                      // 目标变量槽位
        ::AST::ASTNode value;           // 右侧新值表达式

        SetNode(int d, int i, ::AST::ASTNode v)
            : depth(d), index(i), value(std::move(v)) {}

        ::Evaluator::EvalResult eval(::Frame::Env& e, bool b) const override
        {
            ::Evaluator::EvalResult env = value->eval(e,false);
            ::Datum_Utility::Datum d = std::get<::Datum_Utility::Datum>(env.result);
            e.set(depth,index,d);     
            return ::Evaluator::EvalResult(::Datum_Utility::Datum(new ::Datum_Utility::VoidDatum()));          // Subtask 3：eval value 后 env.set(depth, index, 值)
        }
    };

    // lambda 节点：匿名函数
    //   (lambda (x y) ...)       -> params={"x","y"}, rest=nullopt
    //   (lambda (x . r) ...)     -> params={"x"},     rest="r"
    //   (lambda args ...)        -> params={},        rest="args"
    struct LambdaNode : ::AST::ASTNodeBase {
        std::vector<std::string> params;        // 固定参数
        std::optional<std::string> rest;        // 可选的剩余参数名
        std::vector<::AST::ASTNode> body;       // 过程体

        LambdaNode(std::vector<std::string> p,
                   std::optional<std::string> r,
                   std::vector<::AST::ASTNode> b)
            : params(std::move(p)), rest(std::move(r)), body(std::move(b)) {}

        ::Evaluator::EvalResult eval(::Frame::Env& e, bool b) const override
        {
            auto* ptr = new ::Evaluator::ClosureProcedure{params,rest,body,e.shared_from_this()};
            return ::Evaluator::EvalResult(::Datum_Utility::Datum(ptr));            
            // Subtask 3：造 ClosureProcedure，捕获当前环境
        }
    };

    // 过程调用节点：(f arg1 arg2 ...)
    struct ApplicationNode : ::AST::ASTNodeBase {
        ::AST::ASTNode function;        // 被调用的表达式
        std::vector<::AST::ASTNode> args;// 各实参表达式

        ApplicationNode(::AST::ASTNode f, std::vector<::AST::ASTNode> a)
            : function(std::move(f)), args(std::move(a)) {}

        ::Evaluator::EvalResult eval(::Frame::Env& e, bool b) const override
        {
            auto d = std::get<::Datum_Utility::Datum>(function->eval(e,false).result);
            std::vector<::Datum_Utility::Datum> values;
            for(int i = 0;i < (int)args.size();i ++){
                values.emplace_back(std::get<::Datum_Utility::Datum>(args[i]->eval(e,false).result));
            }
            // 在尾位置：不直接调用，把这次调用打包成 TailCall 交给外层循环
            if (b) {
                return ::Evaluator::EvalResult::tail_call(
                    d, std::move(values), e.shared_from_this());
            }
            return ::Evaluator::EvalResult(::Evaluator::apply(d,values,e));                // Subtask 3：eval function、eval 各参数、apply
        }
    };

    // ===================== 操作 Datum 的小工具 =====================

    // 取 Pair 的 car。调用前必须确认 d 的类型是 D_Pair
    ::Datum_Utility::Datum car_of(const ::Datum_Utility::Datum& d)
    {
        return std::static_pointer_cast<::Datum_Utility::PairDatum>(d.base)->value.first;
    }

    // 取 Pair 的 cdr。调用前必须确认 d 的类型是 D_Pair
    ::Datum_Utility::Datum cdr_of(const ::Datum_Utility::Datum& d)
    {
        return std::static_pointer_cast<::Datum_Utility::PairDatum>(d.base)->value.second;
    }

    // 取符号的名字。调用前必须确认 d 的类型是 D_Symbol
    std::string symbol_name(const ::Datum_Utility::Datum& d)
    {
        return std::static_pointer_cast<::Datum_Utility::SymbolDatum>(d.base)->value;
    }

    // 把规范列表摊成 vector。不是规范列表（例如点对 (a . b)）就报错
    std::vector<::Datum_Utility::Datum> as_list(const ::Datum_Utility::Datum& d)
    {
        std::vector<::Datum_Utility::Datum> out;
        ::Datum_Utility::Datum cur = d;

        while (cur.getType() == ::Datum_Utility::Datum_Type::D_Pair) {
            out.push_back(car_of(cur));     // 取当前元素
            cur = cdr_of(cur);              // 沿着链往后走
        }

        if (cur.getType() != ::Datum_Utility::Datum_Type::D_NIL) {
            throw ::SchemeException::Analyzer_Error("不是规范的列表");
        }

        return out;
    }

    // ===================== lambda 参数表 =====================

    // 把参数表拆成“固定参数 + 可选 rest”
    struct Formals {
        std::vector<std::string> params;
        std::optional<std::string> rest;
    };

    Formals parse_formals(const ::Datum_Utility::Datum& formals)
    {
        Formals out;
        ::Datum_Utility::Datum cur = formals;

        // 沿 Pair 链收集固定参数
        while (cur.getType() == ::Datum_Utility::Datum_Type::D_Pair) {
            ::Datum_Utility::Datum item = car_of(cur);
            if (item.getType() != ::Datum_Utility::Datum_Type::D_Symbol) {
                throw ::SchemeException::Analyzer_Error("参数名必须是符号");
            }
            out.params.push_back(symbol_name(item));
            cur = cdr_of(cur);
        }

        // 列表结束：
        //   D_NIL    -> 没有 rest
        //   D_Symbol -> 点号后面是 rest 参数
        //   其它     -> 形状不对
        if (cur.getType() == ::Datum_Utility::Datum_Type::D_Symbol) {
            out.rest = symbol_name(cur);
        } else if (cur.getType() != ::Datum_Utility::Datum_Type::D_NIL) {
            throw ::SchemeException::Analyzer_Error("lambda 参数表形状不合法");
        }

        // 参数名不能重复（固定参数之间，以及固定参数与 rest 之间）
        std::unordered_set<std::string> seen;
        for (const std::string& name : out.params) {
            if (!seen.insert(name).second) {
                throw ::SchemeException::Analyzer_Error("lambda 参数重复: " + name);
            }
        }
        if (out.rest && !seen.insert(*out.rest).second) {
            throw ::SchemeException::Analyzer_Error("lambda 参数重复: " + *out.rest);
        }

        return out;
    }

    // 分析 lambda：新开一层 CompileEnv 登记参数，再在子环境里分析 body
    ::AST::ASTNode analyze_lambda(const Formals& formals,
                                  const std::vector<::Datum_Utility::Datum>& body_datums,
                                  ::Frame::CompileEnv& env)
    {
        if (body_datums.empty()) {
            throw ::SchemeException::Analyzer_Error("lambda 缺少过程体");
        }

        // 子环境的槽位顺序：先固定参数，再 rest（如果有）
        std::vector<std::string> locals = formals.params;
        if (formals.rest) {
            locals.push_back(*formals.rest);
        }

        // 构造子环境：parent 指向当前环境
        ::Frame::CompileEnv child(&env, locals);

        // 过程体在子环境里分析
        std::vector<::AST::ASTNode> body;
        for (const ::Datum_Utility::Datum& d : body_datums) {
            body.push_back(analyze(d, child));
        }

        return ::AST::ASTNode(new LambdaNode(formals.params,
                                             formals.rest,
                                             std::move(body)));
    }

    // ===================== 特殊形式 =====================

    // (define x e) 或 (define (f args...) body ...)
    ::AST::ASTNode analyze_define(const std::vector<::Datum_Utility::Datum>& args,
                                  ::Frame::CompileEnv& env)
    {
        // define 只允许在顶层
        if (!env.is_global()) {
            throw ::SchemeException::Analyzer_Error("define 只能出现在顶层");
        }
        if (args.size() < 2) {
            throw ::SchemeException::Analyzer_Error("define 参数太少");
        }

        std::string name;
        const bool is_function_form =
            (args[0].getType() == ::Datum_Utility::Datum_Type::D_Pair);

        if (!is_function_form) {
            // (define x e)
            if (args[0].getType() != ::Datum_Utility::Datum_Type::D_Symbol) {
                throw ::SchemeException::Analyzer_Error("define 的名字必须是符号");
            }
            if (args.size() != 2) {
                throw ::SchemeException::Analyzer_Error("define 的参数个数不对");
            }
            name = symbol_name(args[0]);
        } else {
            // (define (f args...) body ...)
            const ::Datum_Utility::Datum name_datum = car_of(args[0]);
            if (name_datum.getType() != ::Datum_Utility::Datum_Type::D_Symbol) {
                throw ::SchemeException::Analyzer_Error("define 的函数名必须是符号");
            }
            name = symbol_name(name_datum);
        }

        // 重复定义检查
        if (env.resolve(name).first >= 0) {
            throw ::SchemeException::Analyzer_Error("重复定义: " + name);
        }

        // 先登记名字，再分析初始化式：这样直接递归可以解析到自己
        env.add(name);

        try {
            if (!is_function_form) {
                // 普通变量定义
                ::AST::ASTNode init = analyze(args[1], env);
                return ::AST::ASTNode(new DefineNode(name, std::move(init)));
            }

            // 把 (define (f args...) body ...) 当成绑定一个 lambda
            Formals formals = parse_formals(cdr_of(args[0]));
            std::vector<::Datum_Utility::Datum> body_datums(args.begin() + 1,
                                                           args.end());
            ::AST::ASTNode init = analyze_lambda(formals, body_datums, env);
            return ::AST::ASTNode(new DefineNode(name, std::move(init)));
        } catch (...) {
            // 初始化式分析失败：撤销刚才登记的名字，避免污染环境
            env.remove_last();
            throw;
        }
    }

    // (set! x e)
    ::AST::ASTNode analyze_set(const std::vector<::Datum_Utility::Datum>& args,
                               ::Frame::CompileEnv& env)
    {
        if (args.size() != 2) {
            throw ::SchemeException::Analyzer_Error("set! 需要恰好两个参数");
        }
        if (args[0].getType() != ::Datum_Utility::Datum_Type::D_Symbol) {
            throw ::SchemeException::Analyzer_Error("set! 的目标必须是符号");
        }

        const std::string name = symbol_name(args[0]);
        auto [depth, index] = env.resolve(name);
        if (depth < 0) {
            throw ::SchemeException::Analyzer_Error("set! 的变量未绑定: " + name);
        }

        ::AST::ASTNode value = analyze(args[1], env);
        return ::AST::ASTNode(new SetNode(depth, index, std::move(value)));
    }

    // 处理所有“列表形式”的 datum：先看 car 是不是特殊形式关键字
    ::AST::ASTNode analyze_pair(const ::Datum_Utility::Datum& d,
                                ::Frame::CompileEnv& env)
    {
        const ::Datum_Utility::Datum head = car_of(d);
        const std::vector<::Datum_Utility::Datum> args = as_list(cdr_of(d));

        if (head.getType() == ::Datum_Utility::Datum_Type::D_Symbol) {
            const std::string name = symbol_name(head);

            // quote：参数原样当数据，不分析
            if (name == "quote") {
                if (args.size() != 1) {
                    throw ::SchemeException::Analyzer_Error("quote 只能有一个参数");
                }
                return ::AST::ASTNode(new LiteralNode(args[0]));
            }

            // if：(if test yes) 或 (if test yes no)
            if (name == "if") {
                if (args.size() != 2 && args.size() != 3) {
                    throw ::SchemeException::Analyzer_Error("if 需要 2 或 3 个参数");
                }
                ::AST::ASTNode test = analyze(args[0], env);
                ::AST::ASTNode consequent = analyze(args[1], env);
                std::optional<::AST::ASTNode> alternative;
                if (args.size() == 3) {
                    alternative = analyze(args[2], env);
                }
                return ::AST::ASTNode(new IfNode(std::move(test),
                                                 std::move(consequent),
                                                 std::move(alternative)));
            }

            // begin：至少一个表达式
            if (name == "begin") {
                if (args.empty()) {
                    throw ::SchemeException::Analyzer_Error("begin 至少需要一个表达式");
                }
                std::vector<::AST::ASTNode> body;
                for (const ::Datum_Utility::Datum& e : args) {
                    body.push_back(analyze(e, env));
                }
                return ::AST::ASTNode(new BeginNode(std::move(body)));
            }

            // define
            if (name == "define") {
                return analyze_define(args, env);
            }

            // set!
            if (name == "set!") {
                return analyze_set(args, env);
            }

            // lambda：参数表 + 至少一个过程体
            if (name == "lambda") {
                if (args.size() < 2) {
                    throw ::SchemeException::Analyzer_Error("lambda 缺少参数表或过程体");
                }
                Formals formals = parse_formals(args[0]);
                std::vector<::Datum_Utility::Datum> body_datums(args.begin() + 1,
                                                               args.end());
                return analyze_lambda(formals, body_datums, env);
            }
        }

        // 不是特殊形式 -> 普通过程调用
        ::AST::ASTNode function = analyze(head, env);

        std::vector<::AST::ASTNode> arguments;
        arguments.reserve(args.size());
        for (const ::Datum_Utility::Datum& a : args) {
            arguments.push_back(analyze(a, env));
        }

        return ::AST::ASTNode(new ApplicationNode(std::move(function),
                                                  std::move(arguments)));
    }

} // 匿名 namespace

// 对外入口：把 Datum 分析成 AST
::AST::ASTNode analyze(const ::Datum_Utility::Datum& d,
                       ::Frame::CompileEnv& env)
{
    switch (d.getType()) {
        // 五种字面量 -> LiteralNode
        case ::Datum_Utility::Datum_Type::D_Boolean:
        case ::Datum_Utility::Datum_Type::D_Integer:
        case ::Datum_Utility::Datum_Type::D_Rational:
        case ::Datum_Utility::Datum_Type::D_Character:
        case ::Datum_Utility::Datum_Type::D_String:
            return ::AST::ASTNode(new LiteralNode(d));

        // 符号 -> 解析成词法地址
        case ::Datum_Utility::Datum_Type::D_Symbol: {
            const std::string name = symbol_name(d);
            auto [depth, index] = env.resolve(name);    // 找不到返回 {-1,-1}
            if (depth < 0) {
                throw ::SchemeException::Analyzer_Error("未绑定变量: " + name);
            }
            return ::AST::ASTNode(new VariableNode(depth, index));
        }

        // 列表 -> 再看 car 是关键字还是普通调用
        case ::Datum_Utility::Datum_Type::D_Pair:
            return analyze_pair(d, env);

        // D_NIL 不是表达式；D_Primitive / D_Closure / D_Void 不会出现在源码里
        default:
            throw ::SchemeException::Analyzer_Error("不是合法的表达式");
    }
}

} // namespace Analyzer
