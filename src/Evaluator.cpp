#include "Evaluator.h"
#include "Analyzer.h"

#include <ostream>
#include <stdexcept>
#include <utility>
#include "Exception.h"
#include <functional>
#include <iostream>
#include <limits>
#include <numeric>

namespace {
    [[noreturn]] void evaluation_not_implemented()//统一的“未实现”抛错入口
    {
        throw std::logic_error("TODO Evaluation: evaluator is not implemented");
    }
}

namespace Evaluator {
    /*
     * ============================================================
     * 求值器整体说明
     * ============================================================
     * 经过 Reader 和 Analyzer，一段 Scheme 程序变成了一棵 AST。
     * 每个 AST 节点都实现了 eval(env, tail_position)，并且按自己的类型
     * 写好了求值规则：
     *   - LiteralNode  : 返回字面量本身
     *   - VariableNode : 用 env.get(depth, index) 从运行时环境中取值
     *   - IfNode       : 先算条件，再只算选中的分支
     *   - BeginNode    : 顺序执行，返回最后一个表达式的结果
     *   - DefineNode   : 把值 add 进环境，返回 Void
     *   - SetNode      : 修改已存在的绑定，返回 Void
     *   - LambdaNode   : 造一个 ClosureProcedure（闭包），记下定义时的环境
     *   - ApplicationNode : 求 operator 和所有参数的值，再调用过程
     *
     * 这个文件负责的是“把 AST 跑起来”的后半部分：
     *   - evaluate()              对外入口：对一个 AST 节点求值，得到 Datum
     *   - apply()                 给定过程值 + 实参值，执行一次调用
     *   - PrimitiveProcedure::apply  执行内建过程（+、car 这样的原语）
     *   - ClosureProcedure::apply    执行用户用 lambda 定义的过程
     *   - make_global_environment()  造全局环境，并把所有原语注册进去
     *
     * Scheme 里一个表达式怎么算（以 (+ 1 2) 为例）：
     *   ApplicationNode::eval
     *     → 求值 + 得到原语过程值（PrimitiveProcedure）
     *     → 求值 1、2 得到两个整数 Datum
     *     → 调 Evaluator::apply(过程值, [1, 2], env)
     *         → 发现是 D_Primitive → 调 PrimitiveProcedure::apply
     *         → 执行 C++ 里存的函数 → 得到 Datum(3)
     *     → 把 Datum(3) 包成 EvalResult 返回
     *
     * 再以 ((lambda (x) (+ x 1)) 3) 为例：
     *   ApplicationNode::eval
     *     → 求值 operator：LambdaNode::eval 造出 ClosureProcedure（捕获当前 env）
     *     → 求值参数 3
     *     → 调 Evaluator::apply(闭包, [3], env)
     *         → ClosureProcedure::apply
     *             → 以捕获的环境为 parent 新建一帧
     *             → 把 3 放进 x 的槽位
     *             → 在新帧里求值 body (+ x 1)：x 取到 3，+ 从外层环境取到
     *             → 返回 4
     *
     * 三个概念：
     *   - 原语(primitive)：用 C++ 写死的内建过程，如 +、cons、car。
     *   - 闭包(closure)：用户用 lambda 造出来的过程：参数表 + body(AST) + 捕获的环境。
     *   - 环境(Env)：运行时变量表，values 按槽位下标存 Datum，parent 指向外层；
     *                分析阶段算好的 (depth, index) 就是用来在这里按层数、下标找到槽位的。
     */
    EvalResult::EvalResult(Datum value) : result(std::move(value)) {}//保存求值结果
    EvalResult::EvalResult(TailCall call) : result(std::move(call)) {}//保存待执行的尾调用
    EvalResult EvalResult::tail_call(Datum procedure, std::vector<Datum> arguments,
                                     std::shared_ptr<Env> environment)//构造一个尾调用结果
    {
        return TailCall{std::move(procedure), std::move(arguments), std::move(environment)};
    }

    ProcedureDatum::ProcedureDatum(Datum_Type type) : DatumBase(type) {}//交给子类指定原语/闭包的标签
    void ProcedureDatum::write(std::ostream& output) const { output << "#<procedure>"; }//输出 #<procedure>

    PrimitiveProcedure::PrimitiveProcedure(
        std::string name, std::function<Datum(const std::vector<Datum>&)> function)//保存原语名字和底层 C++ 函数
        : ProcedureDatum(Datum_Type::D_Primitive), name(std::move(name)),
          function(std::move(function)) {}
    /*
     * 【PrimitiveProcedure::apply —— 执行一个原语】
     *
     * 原语就是“用 C++ 写死的内建过程”。比如 +、car、cons 不是用户用 lambda
     * 定义的，而是在 make_global_environment 里直接注册的一段 C++ 函数。
     * PrimitiveProcedure 里存着它的名字和一个 std::function<Datum(vector<Datum>)>。
     *
     * 谁调用它：Evaluator::apply 判断过程值是 D_Primitive 后调这里。
     * 它要做的：直接执行那个 C++ 函数，把结果包成 EvalResult 返回。
     *
     * 例子：(+ 1 2) 调用到这里时，实参已经是求好值的 [Datum(1), Datum(2)]，
     * 存的 C++ 函数把它们加起来，返回 Datum(3)。
     *
     * 为什么用不到 Env：原语只拿“已经求好值的实参”做计算，不查变量名、
     * 不看作用域。所以它不关心环境；变量取值是 VariableNode::eval 的事。
     *
     * 参数个数/类型不对怎么办：每个原语自己的 lambda 里要检查（比如 car 必须
     * 恰好 1 个参数且是 Pair；+ 可以接受若干个数），不对就抛异常。
     * 也可以在这里统一检查，但不同原语参数个数不一样，按需处理。
     */
    EvalResult PrimitiveProcedure::apply(const std::vector<Datum>& args, Env& e) const//检查参数并调用原语
    {
        return EvalResult(function(args));
    }

    ClosureProcedure::ClosureProcedure(std::vector<std::string> parameters,
                                       std::optional<std::string> rest_parameter,
                                       std::vector<ASTNode> body,
                                       std::shared_ptr<Env> captured_environment)//保存参数表、过程体和捕获的环境
        : ProcedureDatum(Datum_Type::D_Closure), parameters(std::move(parameters)),
          rest_parameter(std::move(rest_parameter)), body(std::move(body)),
          captured_environment(std::move(captured_environment)) {}
    /*
     * 【ClosureProcedure::apply —— 调用一个闭包】
     *
     * 闭包是用户用 (lambda (x) (+ x 1)) 这种写法求值出来的“过程值”，它保存着：
     *   parameters          固定参数名列表
     *   rest_parameter      可选的剩余参数名（(lambda (x . rest) ...) 里的 rest）
     *   body                过程体的 AST 列表
     *   captured_environment 定义这个 lambda 时的运行时环境
     *
     * 这个函数就是“调用这个闭包时真正要做的事”：
     *   1. 检查实参个数：没有 rest 就必须正好等于 parameters.size()；
     *      有 rest 则至少要有 parameters.size() 个
     *   2. 以 captured_environment 为父环境，新建一帧（std::make_shared<Env>(captured_environment)）
     *   3. 按顺序把实参 add 进新帧（槽位顺序 = 参数声明顺序 = 分析时的顺序）；
     *      有 rest 时，把多出来的实参做成一个列表 add 进下一个槽位
     *   4. 在新帧里依次求值 body，最后一个表达式在尾位置求值，直接把它的 EvalResult 返回
     *
     * 为什么用 captured_environment 而不是参数 e（调用处的环境）：
     * 这就是“词法作用域 / 闭包”的核心。看例子：
     *   (define (make-counter n)
     *     (lambda () (set! n (+ n 1)) n))
     *   (define c (make-counter 0))
     *   (c) ; 1
     *   (c) ; 2
     * 内层 lambda 求值时捕获了 make-counter 那一帧（n = 0）。虽然 make-counter
     * 早就返回了，那一帧还在（被闭包用 shared_ptr 抓着）。之后每次调用 c，
     * 新建的帧 parent 都指向那一帧，所以 set! 改的始终是同一个 n，状态被记住。
     * 如果错用了调用处的 e，就变成动态作用域了，这是错的。
     *
     * 参数顺序为什么要对：Analyzer 在生成 VariableNode 时，把 (depth,index)
     * 算成“第几个槽位”。运行时你 add 的顺序必须和它一致（固定参数在前，
     * rest 在最后），否则 x 取到的是别的参数的值。
     *
     * 参数 e 在这里用不上（闭包不看你从哪儿被调用）。
     */
    EvalResult ClosureProcedure::apply(const std::vector<Datum>& args, Env& e) const//绑定实参后顺序求值过程体
    {
        // TODO 求值：在捕获的词法环境里绑定参数。
        // 参数个数检查
        if (!rest_parameter && args.size() != parameters.size())
            evaluation_not_implemented();
        if (rest_parameter && args.size() < parameters.size())
            evaluation_not_implemented();

        auto frame = std::make_shared<Env>(captured_environment);
        for (size_t i = 0; i < parameters.size(); ++i)
            frame->add(args[i]);

        if (rest_parameter) {
        // 把剩余参数做成列表
            Datum rest = NilAccessor::nil_datum();
            for (size_t i = args.size(); i > parameters.size(); --i)
                rest = Datum(new PairDatum(std::make_pair(args[i-1], rest)));
            frame->add(rest);
       }

        for (size_t i = 0; i + 1 < body.size(); ++i)
            body[i]->eval(*frame, false);
        return body.back()->eval(*frame, true);   // 最后一个在尾位置
    }

    /*
     * 【evaluate —— 求值器的对外入口】
     *
     * 给一个 AST 节点和一个运行时环境 Env，算出这个表达式的值（Datum），
     * 返回给调用者（oj_main.cpp 的 EVALUATOR/INTEGRATION 模式，或者 main.cpp 的 REPL）。
     *
     * 它自己不写求值规则，规则分散在各个节点的 eval() 虚函数里：
     *   return node.eval(env, tail_position) 的结果里取出 Datum。
     * 节点的 eval 返回 EvalResult（variant<Datum, TailCall>）：
     *   - 里面装 Datum：正常算完的值
     *   - 里面装 TailCall：只有实现尾递归优化时才会出现，表示“这个调用别在
     *     这里直接调，交给外层循环去执行”，避免 C++ 调用栈越堆越深
     *
     * 如果没做尾递归：每个节点都返回 EvalResult(Datum)，这里直接取 Datum 返回；
     * 万一拿到 TailCall，说明出了不该有的事，应报错，不要伪造结果。
     *
     * tail_position 参数：
     *   表示“当前这个表达式的结果是不是整个函数/程序的返回值”。
     *   顶层求值时传 true。它会一路传给 node.eval；节点再按规则决定子表达式
     *   传 true（if 选中的分支、begin 最后一个、lambda body 最后一个）
     *   还是 false（条件、参数、前几个表达式等）。
     *   没实现尾递归优化时，这个参数不影响最终结果，只是接口先留着。
     *
     * 谁在用：oj_main.cpp 里 Evaluator::evaluate(*ast.get(), *environment, true)。
     */
    Datum evaluate(const ASTNodeBase& n, Env& e, bool b)//对 AST 求值
    {
        auto t = n.eval(e,b);
        // TODO 求值：对一个 AST 求值；若实现了尾调用，这里也要一并处理。
        while(true){
            if(auto *r = std::get_if<Datum>(&t.result)) return *r;
            auto tc = std::get<TailCall>(t.result);

            // 尾调用的对象必须是过程，否则转成 ProcedureDatum 是未定义行为
            if (tc.procedure.getType() != Datum_Type::D_Primitive &&
                tc.procedure.getType() != Datum_Type::D_Closure)
                throw SchemeException::Unexpected_Type("尾调用的对象不是过程");

            auto p = std::static_pointer_cast<ProcedureDatum>(tc.procedure.base);
            t = p->apply(tc.arguments, *tc.environment);
        }
    }

    /*
     * 【apply —— 执行一次过程调用（分发）】
     *
     * 参数：
     *   proc  —— 过程值，是一个 Datum（类型应当是 D_Primitive 或 D_Closure）
     *   args  —— 已经求好值的实参列表
     *   env   —— 求值时的运行时环境
     *
     * 它负责：
     *   1. 检查 proc 是不是一个过程（D_Primitive 或 D_Closure）；不是就抛
     *      SchemeException::Unexpected_Type
     *   2. 把 proc.base 向下转成 ProcedureDatum*，调用它的虚函数 apply(args, env)
     *        - 是原语：走到 PrimitiveProcedure::apply
     *        - 是闭包：走到 ClosureProcedure::apply
     *   3. 从返回的 EvalResult 里取出 Datum 返回（没做尾递归时它一定是 Datum）
     *
     * Scheme 的一次调用分成两步，别搞混：
     *   eval   ：把 (f a b) 里的 f、a、b 这些子表达式各自求值，
     *            得到“过程值”和“实参值”。—— 这步在 ApplicationNode::eval 里做了
     *   apply  ：拿过程值 + 实参值，真正去调用它。—— 这步就是这个函数
     *
     * 例子：
     *   (+ 1 2)                 : proc 是 PrimitiveProcedure(+)，args=[1,2]
     *   ((lambda (x) (+ x 1)) 3) : proc 是 ClosureProcedure，args=[3]
     *
     * 为什么这里要“判断类型再分发”：Datum 只有一个基类指针，所有值
     * （整数、字符串、过程……）都长得一样；只有先看 getType() 知道它是
     * 哪一种过程，才能正确地转到具体子类的 apply 虚函数。
     */
    Datum apply(const Datum& proc, const std::vector<Datum>& args, Env& e)//调用一个过程值
    {
        // 检查被调用的东西是不是过程；不是就抛类型错误
        if (proc.getType() != Datum_Type::D_Primitive && proc.getType() != Datum_Type::D_Closure)
            throw SchemeException::Unexpected_Type("不是过程");

        auto p = std::static_pointer_cast<ProcedureDatum>(proc.base);
        EvalResult r = p->apply(args, e);
        while(true){
            // 算完了：从 EvalResult 里取出 Datum 返回
            if (auto* d = std::get_if<Datum>(&r.result)) return *d;

            // 是尾调用：在当前循环里继续执行，不增加 C++ 调用栈
            auto tc = std::get<TailCall>(r.result);

            // 尾调用的对象也必须是过程（比如 (1 2) 这种就会在这里被抓到）
            if (tc.procedure.getType() != Datum_Type::D_Primitive &&
                tc.procedure.getType() != Datum_Type::D_Closure)
                throw SchemeException::Unexpected_Type("尾调用的对象不是过程");

            auto ptr = std::static_pointer_cast<ProcedureDatum>(tc.procedure.base);
            r = ptr->apply(tc.arguments,*tc.environment);
        }
    }

    /*
     * 【make_global_environment —— 造全局环境、把内建过程装进环境】
     *
     * Scheme 程序里可以直接写 (+ 1 2)、(car '(1 2))、(write x) 这些名字，
     * 不用自己先 define。原因是解释器一启动就把这些“原语”（内建过程）
     * 登记进了全局环境。这个函数就是干这件事的。
     *
     * 它同时要登记两样东西，而且顺序必须严格对应：
     *   1. compile_env.add(名字)：在“分析期环境” CompileEnv 里登记名字。
     *      Analyzer 之后看到 + 这个符号，env.resolve("+") 就能得到一个
     *      (depth, index) 的词法地址。
     *   2. env->add(Datum(new PrimitiveProcedure(名字, C++函数)))：
     *      在“运行时环境” Env 的同一个槽位放下真正的函数值。
     * 为什么顺序要一致：Analyzer 算出的 index 就是在 compile_env 里 add 时的
     * 位置；运行时 Env 是按下标 values[index] 取值。两边的下标必须一一对应，
     * 错位了 + 会取成 car 的值，全乱套。
     *
     * 它要在全局 Env 里装的 22 个原语（README 要求的）：
     *   算术  : +  -  *  /
     *   比较  : =  <  >  <=  >=
     *   列表  : cons  car  cdr  list
     *   谓词  : pair?  null?  list?  not  boolean?  number?  symbol?  eq?  equal?
     *   输出  : write  newline
     * （display 不属于本作业要求）
     *
     * 返回的 shared_ptr<Env> 就是全局环境：
     * oj_main.cpp 的 run_evaluator 在求值之前调用它，之后每次 evaluate 都从
     * 这个环境开始；用户 (define x 10) 就会往这个全局环境里 add 新槽位。
     */
    namespace {
        // ---------- 小工具：造常见 Datum ----------
        ::Datum_Utility::Datum make_void()
        {
            return ::Datum_Utility::Datum(new ::Datum_Utility::VoidDatum());
        }
        ::Datum_Utility::Datum make_bool(bool b)
        {
            return ::Datum_Utility::Datum(new ::Datum_Utility::BooleanDatum(b));
        }
        void expect_argc(const std::vector<::Datum_Utility::Datum>& args,
                         size_t n, const char* who)
        {
            if (args.size() != n)
                throw ::SchemeException::Evaluator_Error(
                    std::string(who) + " 需要 " + std::to_string(n) + " 个参数");
        }

        // ---------- 数字统一成“分数” Rat ----------
        // 整数 a 看成 a/1；有理数 a/b 取分子分母。
        // 运算用 long long 算，最后 normalize 检查是否超出 int 范围。
        struct Rat { long long num; long long den; };

        Rat as_rat(const ::Datum_Utility::Datum& d)
        {
            if (d.getType() == ::Datum_Utility::Datum_Type::D_Integer) {
                auto p = std::static_pointer_cast<::Datum_Utility::IntegerDatum>(d.base);
                return Rat{p->value, 1};
            }
            if (d.getType() == ::Datum_Utility::Datum_Type::D_Rational) {
                auto p = std::static_pointer_cast<::Datum_Utility::RationalNumberDatum>(d.base);
                return Rat{p->value.first, p->value.second};
            }
            throw ::SchemeException::Unexpected_Type("需要一个数字");
        }

        Rat normalize(long long num, long long den)
        {
            if (den == 0) throw ::SchemeException::Evaluator_Error("除以零");
            if (den < 0) { num = -num; den = -den; }
            if (num == 0) return Rat{0, 1};
            long long g = std::gcd(num, den);
            num /= g; den /= g;
            if (num < std::numeric_limits<int>::min() ||
                num > std::numeric_limits<int>::max() ||
                den > std::numeric_limits<int>::max())
                throw ::SchemeException::Evaluator_Error("数值超出 int 范围");
            return Rat{num, den};
        }

        ::Datum_Utility::Datum rat_to_datum(const Rat& r)
        {
            if (r.den == 1)
                return ::Datum_Utility::Datum(new ::Datum_Utility::IntegerDatum(static_cast<int>(r.num)));
            return ::Datum_Utility::Datum(new ::Datum_Utility::RationalNumberDatum(
                std::make_pair(static_cast<int>(r.num), static_cast<int>(r.den))));
        }

        int rat_cmp(const Rat& a, const Rat& b)
        {
            long long l = a.num * b.den;
            long long r = b.num * a.den;
            return (l > r) - (l < r);
        }

        // 链式比较：1 < 2 < 3 等价于 (1<2) && (2<3)
        template <typename Pred>
        bool chain_compare(const std::vector<::Datum_Utility::Datum>& args, Pred pred)
        {
            Rat prev = as_rat(args[0]);
            for (size_t i = 1; i < args.size(); ++i) {
                Rat cur = as_rat(args[i]);
                if (!pred(rat_cmp(prev, cur))) return false;
                prev = cur;
            }
            return true;
        }

        // ---------- eq? ----------
        bool scheme_eq(const ::Datum_Utility::Datum& a, const ::Datum_Utility::Datum& b)
        {
            if (a.getType() != b.getType()) return false;
            switch (a.getType()) {
                case ::Datum_Utility::Datum_Type::D_Integer:
                    return std::static_pointer_cast<::Datum_Utility::IntegerDatum>(a.base)->value
                        == std::static_pointer_cast<::Datum_Utility::IntegerDatum>(b.base)->value;
                case ::Datum_Utility::Datum_Type::D_Boolean:
                    return std::static_pointer_cast<::Datum_Utility::BooleanDatum>(a.base)->value
                        == std::static_pointer_cast<::Datum_Utility::BooleanDatum>(b.base)->value;
                case ::Datum_Utility::Datum_Type::D_Symbol:
                    return std::static_pointer_cast<::Datum_Utility::SymbolDatum>(a.base)->value
                        == std::static_pointer_cast<::Datum_Utility::SymbolDatum>(b.base)->value;
                default:
                    return a.base == b.base;   // 其余按对象身份
            }
        }

        // ---------- equal? ----------
        bool scheme_equal(const ::Datum_Utility::Datum& a, const ::Datum_Utility::Datum& b)
        {
            bool an = a.getType() == ::Datum_Utility::Datum_Type::D_Integer ||
                      a.getType() == ::Datum_Utility::Datum_Type::D_Rational;
            bool bn = b.getType() == ::Datum_Utility::Datum_Type::D_Integer ||
                      b.getType() == ::Datum_Utility::Datum_Type::D_Rational;
            if (an || bn) {
                if (!an || !bn) return false;
                return rat_cmp(as_rat(a), as_rat(b)) == 0;
            }
            if (a.getType() != b.getType()) return false;
            switch (a.getType()) {
                case ::Datum_Utility::Datum_Type::D_Boolean:
                    return std::static_pointer_cast<::Datum_Utility::BooleanDatum>(a.base)->value
                        == std::static_pointer_cast<::Datum_Utility::BooleanDatum>(b.base)->value;
                case ::Datum_Utility::Datum_Type::D_Character:
                    return std::static_pointer_cast<::Datum_Utility::CharacterDatum>(a.base)->value
                        == std::static_pointer_cast<::Datum_Utility::CharacterDatum>(b.base)->value;
                case ::Datum_Utility::Datum_Type::D_String:
                    return std::static_pointer_cast<::Datum_Utility::StringDatum>(a.base)->value
                        == std::static_pointer_cast<::Datum_Utility::StringDatum>(b.base)->value;
                case ::Datum_Utility::Datum_Type::D_Symbol:
                    return std::static_pointer_cast<::Datum_Utility::SymbolDatum>(a.base)->value
                        == std::static_pointer_cast<::Datum_Utility::SymbolDatum>(b.base)->value;
                case ::Datum_Utility::Datum_Type::D_Pair:
                    return scheme_equal(
                               std::static_pointer_cast<::Datum_Utility::PairDatum>(a.base)->value.first,
                               std::static_pointer_cast<::Datum_Utility::PairDatum>(b.base)->value.first)
                        && scheme_equal(
                               std::static_pointer_cast<::Datum_Utility::PairDatum>(a.base)->value.second,
                               std::static_pointer_cast<::Datum_Utility::PairDatum>(b.base)->value.second);
                case ::Datum_Utility::Datum_Type::D_NIL:
                    return true;
                default:
                    return a.base == b.base;   // 过程按身份
            }
        }
    } // 匿名 namespace

    std::shared_ptr<Env> make_global_environment(CompileEnv& ce)//创建全局环境并注册所有原语
    {
        // TODO 求值：把每个原语的名字和值装进一一对应的槽位。
        auto env = std::make_shared<Env>();

        // 注册一个原语：分析期 + 运行期各登记一次，顺序由这个 lambda 保证一致
        auto reg = [&](const std::string& name,
                       std::function<::Datum_Utility::Datum(const std::vector<::Datum_Utility::Datum>&)> fn)
        {
            ce.add(name);
            env->add(::Datum_Utility::Datum(new PrimitiveProcedure(name, std::move(fn))));
        };

        // ================= 算术 =================
        reg("+", [](const std::vector<::Datum_Utility::Datum>& args) -> ::Datum_Utility::Datum {
            Rat acc{0, 1};                        // (+) = 0
            for (const auto& a : args) {
                Rat x = as_rat(a);
                acc = normalize(acc.num * x.den + x.num * acc.den, acc.den * x.den);
            }
            return rat_to_datum(acc);
        });

        reg("*", [](const std::vector<::Datum_Utility::Datum>& args) -> ::Datum_Utility::Datum {
            Rat acc{1, 1};                        // (*) = 1
            for (const auto& a : args) {
                Rat x = as_rat(a);
                acc = normalize(acc.num * x.num, acc.den * x.den);
            }
            return rat_to_datum(acc);
        });

        reg("-", [](const std::vector<::Datum_Utility::Datum>& args) -> ::Datum_Utility::Datum {
            if (args.empty())
                throw ::SchemeException::Evaluator_Error("- 至少需要 1 个参数");
            Rat acc = as_rat(args[0]);
            if (args.size() == 1)                 // (- 5) = -5
                return rat_to_datum(normalize(-acc.num, acc.den));
            for (size_t i = 1; i < args.size(); ++i) {
                Rat x = as_rat(args[i]);
                acc = normalize(acc.num * x.den - x.num * acc.den, acc.den * x.den);
            }
            return rat_to_datum(acc);
        });

        reg("/", [](const std::vector<::Datum_Utility::Datum>& args) -> ::Datum_Utility::Datum {
            if (args.empty())
                throw ::SchemeException::Evaluator_Error("/ 至少需要 1 个参数");
            Rat acc = as_rat(args[0]);
            if (args.size() == 1) {               // (/ 2) = 1/2
                if (acc.num == 0) throw ::SchemeException::Evaluator_Error("除以零");
                return rat_to_datum(normalize(acc.den, acc.num));
            }
            for (size_t i = 1; i < args.size(); ++i) {
                Rat x = as_rat(args[i]);
                if (x.num == 0) throw ::SchemeException::Evaluator_Error("除以零");
                acc = normalize(acc.num * x.den, acc.den * x.num);
            }
            return rat_to_datum(acc);
        });

        // ================= 比较 =================
        reg("=", [](const std::vector<::Datum_Utility::Datum>& args) -> ::Datum_Utility::Datum {
            if (args.size() < 2) throw ::SchemeException::Evaluator_Error("= 至少需要 2 个参数");
            return make_bool(chain_compare(args, [](int c){ return c == 0; }));
        });
        reg("<", [](const std::vector<::Datum_Utility::Datum>& args) -> ::Datum_Utility::Datum {
            if (args.size() < 2) throw ::SchemeException::Evaluator_Error("< 至少需要 2 个参数");
            return make_bool(chain_compare(args, [](int c){ return c < 0; }));
        });
        reg(">", [](const std::vector<::Datum_Utility::Datum>& args) -> ::Datum_Utility::Datum {
            if (args.size() < 2) throw ::SchemeException::Evaluator_Error("> 至少需要 2 个参数");
            return make_bool(chain_compare(args, [](int c){ return c > 0; }));
        });
        reg("<=", [](const std::vector<::Datum_Utility::Datum>& args) -> ::Datum_Utility::Datum {
            if (args.size() < 2) throw ::SchemeException::Evaluator_Error("<= 至少需要 2 个参数");
            return make_bool(chain_compare(args, [](int c){ return c <= 0; }));
        });
        reg(">=", [](const std::vector<::Datum_Utility::Datum>& args) -> ::Datum_Utility::Datum {
            if (args.size() < 2) throw ::SchemeException::Evaluator_Error(">= 至少需要 2 个参数");
            return make_bool(chain_compare(args, [](int c){ return c >= 0; }));
        });

        // ================= 列表 =================
        reg("cons", [](const std::vector<::Datum_Utility::Datum>& args) -> ::Datum_Utility::Datum {
            expect_argc(args, 2, "cons");
            return ::Datum_Utility::Datum(new ::Datum_Utility::PairDatum(
                std::make_pair(args[0], args[1])));
        });

        reg("car", [](const std::vector<::Datum_Utility::Datum>& args) -> ::Datum_Utility::Datum {
            expect_argc(args, 1, "car");
            if (args[0].getType() != ::Datum_Utility::Datum_Type::D_Pair)
                throw ::SchemeException::Unexpected_Type("car 需要一个 Pair");
            return std::static_pointer_cast<::Datum_Utility::PairDatum>(args[0].base)->value.first;
        });

        reg("cdr", [](const std::vector<::Datum_Utility::Datum>& args) -> ::Datum_Utility::Datum {
            expect_argc(args, 1, "cdr");
            if (args[0].getType() != ::Datum_Utility::Datum_Type::D_Pair)
                throw ::SchemeException::Unexpected_Type("cdr 需要一个 Pair");
            return std::static_pointer_cast<::Datum_Utility::PairDatum>(args[0].base)->value.second;
        });

        reg("list", [](const std::vector<::Datum_Utility::Datum>& args) -> ::Datum_Utility::Datum {
            ::Datum_Utility::Datum cur = ::Datum_Utility::NilAccessor::nil_datum();
            for (size_t i = args.size(); i > 0; --i)
                cur = ::Datum_Utility::Datum(new ::Datum_Utility::PairDatum(
                    std::make_pair(args[i-1], cur)));
            return cur;
        });

        // ================= 谓词 =================
        reg("pair?", [](const std::vector<::Datum_Utility::Datum>& args) -> ::Datum_Utility::Datum {
            expect_argc(args, 1, "pair?");
            return make_bool(args[0].getType() == ::Datum_Utility::Datum_Type::D_Pair);
        });

        reg("null?", [](const std::vector<::Datum_Utility::Datum>& args) -> ::Datum_Utility::Datum {
            expect_argc(args, 1, "null?");
            return make_bool(args[0].getType() == ::Datum_Utility::Datum_Type::D_NIL);
        });

        reg("list?", [](const std::vector<::Datum_Utility::Datum>& args) -> ::Datum_Utility::Datum {
            expect_argc(args, 1, "list?");
            ::Datum_Utility::Datum cur = args[0];
            while (cur.getType() == ::Datum_Utility::Datum_Type::D_Pair)
                cur = std::static_pointer_cast<::Datum_Utility::PairDatum>(cur.base)->value.second;
            return make_bool(cur.getType() == ::Datum_Utility::Datum_Type::D_NIL);
        });

        reg("not", [](const std::vector<::Datum_Utility::Datum>& args) -> ::Datum_Utility::Datum {
            expect_argc(args, 1, "not");
            bool is_false = args[0].getType() == ::Datum_Utility::Datum_Type::D_Boolean &&
                !std::static_pointer_cast<::Datum_Utility::BooleanDatum>(args[0].base)->value;
            return make_bool(is_false);
        });

        reg("boolean?", [](const std::vector<::Datum_Utility::Datum>& args) -> ::Datum_Utility::Datum {
            expect_argc(args, 1, "boolean?");
            return make_bool(args[0].getType() == ::Datum_Utility::Datum_Type::D_Boolean);
        });

        reg("number?", [](const std::vector<::Datum_Utility::Datum>& args) -> ::Datum_Utility::Datum {
            expect_argc(args, 1, "number?");
            auto t = args[0].getType();
            return make_bool(t == ::Datum_Utility::Datum_Type::D_Integer ||
                             t == ::Datum_Utility::Datum_Type::D_Rational);
        });

        reg("symbol?", [](const std::vector<::Datum_Utility::Datum>& args) -> ::Datum_Utility::Datum {
            expect_argc(args, 1, "symbol?");
            return make_bool(args[0].getType() == ::Datum_Utility::Datum_Type::D_Symbol);
        });

        reg("eq?", [](const std::vector<::Datum_Utility::Datum>& args) -> ::Datum_Utility::Datum {
            expect_argc(args, 2, "eq?");
            return make_bool(scheme_eq(args[0], args[1]));
        });

        reg("equal?", [](const std::vector<::Datum_Utility::Datum>& args) -> ::Datum_Utility::Datum {
            expect_argc(args, 2, "equal?");
            return make_bool(scheme_equal(args[0], args[1]));
        });

        // ================= 输出 =================
        reg("write", [](const std::vector<::Datum_Utility::Datum>& args) -> ::Datum_Utility::Datum {
            expect_argc(args, 1, "write");
            args[0].base->write(std::cout);   // 不自动换行
            return make_void();
        });

        reg("newline", [](const std::vector<::Datum_Utility::Datum>& args) -> ::Datum_Utility::Datum {
            expect_argc(args, 0, "newline");
            std::cout << '\n';
            return make_void();
        });

        return env;
    }
}
