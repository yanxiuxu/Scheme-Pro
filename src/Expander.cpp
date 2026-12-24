#include "Expander.h"
#include "Exception.h"

#include <algorithm>
#include <memory>
#include <optional>
#include <string>
#include <unordered_map>
#include <utility>
#include <vector>

namespace Expander {
    namespace {
        // ---------- 操作 Datum 的小工具 ----------
        bool is_pair(const ::Datum_Utility::Datum& d)
        { return d.getType() == ::Datum_Utility::Datum_Type::D_Pair; }
        bool is_symbol(const ::Datum_Utility::Datum& d)
        { return d.getType() == ::Datum_Utility::Datum_Type::D_Symbol; }
        bool is_nil(const ::Datum_Utility::Datum& d)
        { return d.getType() == ::Datum_Utility::Datum_Type::D_NIL; }

        ::Datum_Utility::Datum car_of(const ::Datum_Utility::Datum& d)
        { return std::static_pointer_cast<::Datum_Utility::PairDatum>(d.base)->value.first; }
        ::Datum_Utility::Datum cdr_of(const ::Datum_Utility::Datum& d)
        { return std::static_pointer_cast<::Datum_Utility::PairDatum>(d.base)->value.second; }
        std::string symbol_name(const ::Datum_Utility::Datum& d)
        { return std::static_pointer_cast<::Datum_Utility::SymbolDatum>(d.base)->value; }

        ::Datum_Utility::Datum make_symbol(const std::string& s)
        { return ::Datum_Utility::Datum(new ::Datum_Utility::SymbolDatum(s)); }
        ::Datum_Utility::Datum make_bool(bool b)
        { return ::Datum_Utility::Datum(new ::Datum_Utility::BooleanDatum(b)); }

        // 把 vector 组装成列表（末尾是 NIL）
        ::Datum_Utility::Datum make_list(const std::vector<::Datum_Utility::Datum>& items)
        {
            ::Datum_Utility::Datum cur = ::Datum_Utility::NilAccessor::nil_datum();
            for (size_t i = items.size(); i > 0; --i)
                cur = ::Datum_Utility::Datum(new ::Datum_Utility::PairDatum(
                    std::make_pair(items[i-1], cur)));
            return cur;
        }

        // 把规范列表摊成 vector；不是规范列表就抛错
        std::vector<::Datum_Utility::Datum> to_vec(const ::Datum_Utility::Datum& d)
        {
            std::vector<::Datum_Utility::Datum> out;
            ::Datum_Utility::Datum cur = d;
            while (is_pair(cur)) {
                out.push_back(car_of(cur));
                cur = cdr_of(cur);
            }
            if (!is_nil(cur))
                throw ::SchemeException::Expander_Error("不是规范的列表");
            return out;
        }

        // 比较两个 Datum 是否结构相等（用于模式里的常量、以及重复出现的模式变量）
        bool datum_equal(const ::Datum_Utility::Datum& a, const ::Datum_Utility::Datum& b)
        {
            if (a.getType() != b.getType()) return false;
            switch (a.getType()) {
                case ::Datum_Utility::Datum_Type::D_Boolean:
                    return std::static_pointer_cast<::Datum_Utility::BooleanDatum>(a.base)->value
                        == std::static_pointer_cast<::Datum_Utility::BooleanDatum>(b.base)->value;
                case ::Datum_Utility::Datum_Type::D_Integer:
                    return std::static_pointer_cast<::Datum_Utility::IntegerDatum>(a.base)->value
                        == std::static_pointer_cast<::Datum_Utility::IntegerDatum>(b.base)->value;
                case ::Datum_Utility::Datum_Type::D_Rational:
                    return std::static_pointer_cast<::Datum_Utility::RationalNumberDatum>(a.base)->value
                        == std::static_pointer_cast<::Datum_Utility::RationalNumberDatum>(b.base)->value;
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
                    return datum_equal(car_of(a), car_of(b)) && datum_equal(cdr_of(a), cdr_of(b));
                case ::Datum_Utility::Datum_Type::D_NIL:
                    return true;
                default:
                    return a.base == b.base;
            }
        }

        // 模式变量在匹配结果里的值：
        //   要么是单个 Datum（repeated=false），
        //   要么是重复出来的若干项（repeated=true，items 里每个元素又是 SynVal）。
        // 这样嵌套的 ... 也能一层层存下来。
        struct SynVal {
            bool repeated;
            ::Datum_Utility::Datum atom;
            std::vector<SynVal> items;
            explicit SynVal(::Datum_Utility::Datum a)
                : repeated(false), atom(std::move(a)) {}
            explicit SynVal(std::vector<SynVal> v)
                : repeated(true), atom(::Datum_Utility::NilAccessor::nil_datum()), items(std::move(v)) {}
        };
    } // 匿名 namespace

    struct Expander::Impl {
        // TODO Expander：设计需要持久保存的宏表、定义段状态和卫生性状态。
        struct Rule{
            ::Datum_Utility::Datum pattern;
            ::Datum_Utility::Datum templ;
        };
        struct Macro{
            std::vector<std::string> literal;
            std::vector<Rule> rules;
        };
        std::unordered_map<std::string,Macro> macros;
        bool if_front = true;//检测是否在开头
        int gensym_counter = 0;//生成随机名字
        std::unordered_map<std::string, std::string> aliases;//重命名的名字&原来的名字

        // ---- 展开用到的成员函数 ----
        std::string fresh_name();
        ::Datum_Utility::Datum map_expand(const ::Datum_Utility::Datum& d);
        ::Datum_Utility::Datum expand(const ::Datum_Utility::Datum& d);
        ::Datum_Utility::Datum expand_and(const std::vector<::Datum_Utility::Datum>& args);
        ::Datum_Utility::Datum expand_or(const std::vector<::Datum_Utility::Datum>& args);
        ::Datum_Utility::Datum expand_let(const std::vector<::Datum_Utility::Datum>& args);
        ::Datum_Utility::Datum expand_letrec(const std::vector<::Datum_Utility::Datum>& args);
        ::Datum_Utility::Datum expand_cond(const std::vector<::Datum_Utility::Datum>& clauses);
        ::Datum_Utility::Datum expand_macro(const std::string& name,
                                            const ::Datum_Utility::Datum& call);
        bool match_pattern(const std::string& macro_name, const Macro& m,
                           const ::Datum_Utility::Datum& pat,
                           const ::Datum_Utility::Datum& dat,
                           std::unordered_map<std::string, SynVal>& bindings);
        void collect_pattern_vars(const std::string& macro_name, const Macro& m,
                                  const ::Datum_Utility::Datum& pat,
                                  std::vector<std::string>& out) const;
        ::Datum_Utility::Datum instantiate(
            const std::string& macro_name, const Macro& m,
            const ::Datum_Utility::Datum& tpl,
            const std::unordered_map<std::string, SynVal>& bindings,
            std::unordered_map<std::string, std::string>& rename);
        std::vector<::Datum_Utility::Datum> instantiate_repeated(
            const std::string& macro_name, const Macro& m,
            const ::Datum_Utility::Datum& subtpl,
            const std::unordered_map<std::string, SynVal>& bindings,
            std::unordered_map<std::string, std::string>& rename);
        std::string rename_symbol(const std::string& name, const Macro& m,
                                  std::unordered_map<std::string, std::string>& rename);
    };

    // ==================== 基本工具 ====================

    std::string Expander::Impl::fresh_name()
    {
        return "__gensym_" + std::to_string(++gensym_counter);
    }

    // 对列表的每个元素递归展开，保留点对尾部（lambda 参数表 (x . rest) 也能安全处理）
    ::Datum_Utility::Datum Expander::Impl::map_expand(const ::Datum_Utility::Datum& d)
    {
        if (!is_pair(d)) return d;

        std::vector<::Datum_Utility::Datum> elems;
        ::Datum_Utility::Datum cur = d;
        while (is_pair(cur)) {
            elems.push_back(expand(car_of(cur)));
            cur = cdr_of(cur);
        }

        ::Datum_Utility::Datum result = cur;   // 尾部（NIL 或符号）
        for (size_t i = elems.size(); i > 0; --i)
            result = ::Datum_Utility::Datum(new ::Datum_Utility::PairDatum(
                std::make_pair(elems[i-1], result)));
        return result;
    }

    // 总入口：对 datum 递归展开（宏调用 + 派生形式）
    ::Datum_Utility::Datum Expander::Impl::expand(const ::Datum_Utility::Datum& d)
    {
        if (!is_pair(d)) return d;

        const ::Datum_Utility::Datum head = car_of(d);
        if (is_symbol(head)) {
            const std::string name = symbol_name(head);

            // quote 里面的东西是数据，不能展开
            if (name == "quote") return d;

            // 1. 用户定义的宏：匹配 → 展开 → 对结果继续展开
            if (macros.find(name) != macros.end())
                return expand(expand_macro(name, d));

            // 2. 派生形式：改写成核心形式 → 对结果继续展开
            if (name == "and")    return expand(expand_and(to_vec(cdr_of(d))));
            if (name == "or")     return expand(expand_or(to_vec(cdr_of(d))));
            if (name == "let")    return expand(expand_let(to_vec(cdr_of(d))));
            if (name == "letrec") return expand(expand_letrec(to_vec(cdr_of(d))));
            if (name == "cond")   return expand(expand_cond(to_vec(cdr_of(d))));
        }

        // 3. 核心形式 / 普通调用：递归展开每个子表达式
        return map_expand(d);
    }

    // ==================== 派生形式 ====================

    ::Datum_Utility::Datum Expander::Impl::expand_and(const std::vector<::Datum_Utility::Datum>& args)
    {
        if (args.empty()) return make_bool(true);
        if (args.size() == 1) return args[0];

        std::vector<::Datum_Utility::Datum> rest;
        rest.push_back(make_symbol("and"));
        for (size_t i = 1; i < args.size(); ++i) rest.push_back(args[i]);

        // (and e1 e2 ...) -> (if e1 (and e2 ...) #f)
        std::vector<::Datum_Utility::Datum> out;
        out.push_back(make_symbol("if"));
        out.push_back(args[0]);
        out.push_back(make_list(rest));
        out.push_back(make_bool(false));
        return make_list(out);
    }

    ::Datum_Utility::Datum Expander::Impl::expand_or(const std::vector<::Datum_Utility::Datum>& args)
    {
        if (args.empty()) return make_bool(false);
        if (args.size() == 1) return args[0];

        const std::string tmp = fresh_name();

        std::vector<::Datum_Utility::Datum> rest;
        rest.push_back(make_symbol("or"));
        for (size_t i = 1; i < args.size(); ++i) rest.push_back(args[i]);

        // (or e1 e2 ...) ->
        //   (let ((tmp e1)) (if tmp tmp (or e2 ...)))
        // 用临时变量保证 e1 只求值一次
        std::vector<::Datum_Utility::Datum> one_binding;
        one_binding.push_back(make_list(std::vector<::Datum_Utility::Datum>{
            make_symbol(tmp), args[0]}));

        std::vector<::Datum_Utility::Datum> ifform;
        ifform.push_back(make_symbol("if"));
        ifform.push_back(make_symbol(tmp));
        ifform.push_back(make_symbol(tmp));
        ifform.push_back(make_list(rest));

        std::vector<::Datum_Utility::Datum> letform;
        letform.push_back(make_symbol("let"));
        letform.push_back(make_list(one_binding));
        letform.push_back(make_list(ifform));
        return make_list(letform);
    }

    ::Datum_Utility::Datum Expander::Impl::expand_let(const std::vector<::Datum_Utility::Datum>& args)
    {
        // (let ((x e) ...) body ...)
        if (args.size() < 2)
            throw ::SchemeException::Expander_Error("let 缺少绑定表或过程体");

        const std::vector<::Datum_Utility::Datum> bindings = to_vec(args[0]);
        std::vector<::Datum_Utility::Datum> names;
        std::vector<::Datum_Utility::Datum> inits;

        for (const ::Datum_Utility::Datum& b : bindings) {
            const std::vector<::Datum_Utility::Datum> pair = to_vec(b);
            if (pair.size() != 2 || !is_symbol(pair[0]))
                throw ::SchemeException::Expander_Error("let 绑定形状不对");
            names.push_back(pair[0]);
            inits.push_back(pair[1]);
        }

        // (let ((x e) ...) body ...) -> ((lambda (x ...) body ...) e ...)
        std::vector<::Datum_Utility::Datum> lambda_parts;
        lambda_parts.push_back(make_symbol("lambda"));
        lambda_parts.push_back(make_list(names));
        for (size_t i = 1; i < args.size(); ++i) lambda_parts.push_back(args[i]);

        std::vector<::Datum_Utility::Datum> call_parts;
        call_parts.push_back(make_list(lambda_parts));
        for (const auto& e : inits) call_parts.push_back(e);
        return make_list(call_parts);
    }

    ::Datum_Utility::Datum Expander::Impl::expand_letrec(const std::vector<::Datum_Utility::Datum>& args)
    {
        // (letrec ((x e) ...) body ...)
        if (args.size() < 2)
            throw ::SchemeException::Expander_Error("letrec 缺少绑定表或过程体");

        const std::vector<::Datum_Utility::Datum> bindings = to_vec(args[0]);
        std::vector<::Datum_Utility::Datum> names;
        std::vector<::Datum_Utility::Datum> inits;

        for (const ::Datum_Utility::Datum& b : bindings) {
            const std::vector<::Datum_Utility::Datum> pair = to_vec(b);
            if (pair.size() != 2 || !is_symbol(pair[0]))
                throw ::SchemeException::Expander_Error("letrec 绑定形状不对");
            names.push_back(pair[0]);
            inits.push_back(pair[1]);
        }

        // (letrec ((x e) ...) body ...)
        //   -> (let ((x #f) ...) (set! x e) ... body ...)
        std::vector<::Datum_Utility::Datum> let_bindings;
        std::vector<::Datum_Utility::Datum> body;
        for (size_t i = 0; i < names.size(); ++i) {
            let_bindings.push_back(make_list(std::vector<::Datum_Utility::Datum>{
                names[i], make_bool(false)}));
            body.push_back(make_list(std::vector<::Datum_Utility::Datum>{
                make_symbol("set!"), names[i], inits[i]}));
        }
        for (size_t i = 1; i < args.size(); ++i) body.push_back(args[i]);

        std::vector<::Datum_Utility::Datum> out;
        out.push_back(make_symbol("let"));
        out.push_back(make_list(let_bindings));
        for (const auto& b : body) out.push_back(b);
        return make_list(out);
    }

    ::Datum_Utility::Datum Expander::Impl::expand_cond(const std::vector<::Datum_Utility::Datum>& clauses)
    {
        // (cond) -> (if #f #f)  （求值得到 Void）
        if (clauses.empty()) {
            return make_list(std::vector<::Datum_Utility::Datum>{
                make_symbol("if"), make_bool(false), make_bool(false)});
        }

        const std::vector<::Datum_Utility::Datum> elems = to_vec(clauses[0]);
        if (elems.empty())
            throw ::SchemeException::Expander_Error("cond 分支不能为空");

        // else 分支：必须是最后一个分支，且至少有一个结果表达式
        if (is_symbol(elems[0]) && symbol_name(elems[0]) == "else") {
            if (clauses.size() != 1)
                throw ::SchemeException::Expander_Error("else 必须是最后一个分支");
            if (elems.size() < 2)
                throw ::SchemeException::Expander_Error("else 分支缺少表达式");
            std::vector<::Datum_Utility::Datum> begin;
            begin.push_back(make_symbol("begin"));
            for (size_t i = 1; i < elems.size(); ++i) begin.push_back(elems[i]);
            return make_list(begin);
        }

        // 剩余分支： (cond clause ...)
        std::vector<::Datum_Utility::Datum> rest;
        rest.push_back(make_symbol("cond"));
        for (size_t i = 1; i < clauses.size(); ++i) rest.push_back(clauses[i]);
        const ::Datum_Utility::Datum rest_cond = make_list(rest);

        // test-only 分支：(test) -> (let ((tmp test)) (if tmp tmp (cond rest...)))
        if (elems.size() == 1) {
            const std::string tmp = fresh_name();
            const ::Datum_Utility::Datum tmp_sym = make_symbol(tmp);

            std::vector<::Datum_Utility::Datum> let_bindings;
            let_bindings.push_back(make_list(std::vector<::Datum_Utility::Datum>{
                tmp_sym, elems[0]}));

            std::vector<::Datum_Utility::Datum> ifform;
            ifform.push_back(make_symbol("if"));
            ifform.push_back(tmp_sym);
            ifform.push_back(tmp_sym);
            ifform.push_back(rest_cond);

            return make_list(std::vector<::Datum_Utility::Datum>{
                make_symbol("let"), make_list(let_bindings), make_list(ifform)});
        }

        // => 分支：(test => proc) -> (let ((tmp test)) (if tmp (proc tmp) (cond rest...)))
        if (is_symbol(elems[1]) && symbol_name(elems[1]) == "=>") {
            if (elems.size() != 3)
                throw ::SchemeException::Expander_Error("=> 分支需要恰好一个过程表达式");
            const std::string tmp = fresh_name();
            const ::Datum_Utility::Datum tmp_sym = make_symbol(tmp);

            std::vector<::Datum_Utility::Datum> let_bindings;
            let_bindings.push_back(make_list(std::vector<::Datum_Utility::Datum>{
                tmp_sym, elems[0]}));

            std::vector<::Datum_Utility::Datum> ifform;
            ifform.push_back(make_symbol("if"));
            ifform.push_back(tmp_sym);
            ifform.push_back(make_list(std::vector<::Datum_Utility::Datum>{
                elems[2], tmp_sym}));
            ifform.push_back(rest_cond);

            return make_list(std::vector<::Datum_Utility::Datum>{
                make_symbol("let"), make_list(let_bindings), make_list(ifform)});
        }

        // 普通分支：(test e1 e2 ...) -> (if test (begin e1 e2 ...) (cond rest...))
        std::vector<::Datum_Utility::Datum> begin;
        begin.push_back(make_symbol("begin"));
        for (size_t i = 1; i < elems.size(); ++i) begin.push_back(elems[i]);

        return make_list(std::vector<::Datum_Utility::Datum>{
            make_symbol("if"), elems[0], make_list(begin), rest_cond});
    }

    // ==================== 宏 ====================

    ::Datum_Utility::Datum Expander::Impl::expand_macro(const std::string& name,
                                                        const ::Datum_Utility::Datum& call)
    {
        const Macro& m = macros.at(name);
        for (const Rule& r : m.rules) {
            std::unordered_map<std::string, SynVal> bindings;
            if (match_pattern(name, m, r.pattern, call, bindings)) {
                std::unordered_map<std::string, std::string> rename;
                return instantiate(name, m, r.templ, bindings, rename);
            }
        }
        throw ::SchemeException::Expander_Error("宏 " + name + " 没有匹配的规则");
    }

    void Expander::Impl::collect_pattern_vars(const std::string& macro_name, const Macro& m,
                                              const ::Datum_Utility::Datum& pat,
                                              std::vector<std::string>& out) const
    {
        if (is_symbol(pat)) {
            const std::string n = symbol_name(pat);
            if (n == "_" || n == "..." || n == macro_name) return;
            for (const std::string& lit : m.literal)
                if (lit == n) return;
            if (std::find(out.begin(), out.end(), n) == out.end())
                out.push_back(n);
            return;
        }
        if (is_pair(pat)) {
            collect_pattern_vars(macro_name, m, car_of(pat), out);
            collect_pattern_vars(macro_name, m, cdr_of(pat), out);
        }
    }

    bool Expander::Impl::match_pattern(const std::string& macro_name, const Macro& m,
                                       const ::Datum_Utility::Datum& pat,
                                       const ::Datum_Utility::Datum& dat,
                                       std::unordered_map<std::string, SynVal>& b)
    {
        if (is_symbol(pat)) {
            const std::string pn = symbol_name(pat);
            if (pn == "_") return true;
            if (pn == macro_name)
                return is_symbol(dat) && symbol_name(dat) == macro_name;

            // literal 里的标识符：按名字匹配
            for (const std::string& lit : m.literal)
                if (lit == pn)
                    return is_symbol(dat) && symbol_name(dat) == pn;

            // 模式变量：第一次出现就绑定，之后出现必须一样
            auto it = b.find(pn);
            if (it == b.end()) {
                b.emplace(pn, SynVal(dat));
                return true;
            }
            if (it->second.repeated)
                throw ::SchemeException::Expander_Error("模式变量重复出现在不同深度");
            return datum_equal(it->second.atom, dat);
        }

        if (is_pair(pat)) {
            // 把 pattern 顶层的元素拆出来
            std::vector<::Datum_Utility::Datum> elems;
            ::Datum_Utility::Datum ptail = pat;
            while (is_pair(ptail)) {
                elems.push_back(car_of(ptail));
                ptail = cdr_of(ptail);
            }

            int ell = -1;
            for (size_t i = 0; i < elems.size(); ++i)
                if (is_symbol(elems[i]) && symbol_name(elems[i]) == "...") {
                    ell = static_cast<int>(i);
                    break;
                }

            if (ell < 0) {
                // 没有 ...：按 pair 递归匹配（支持点对）
                if (!is_pair(dat)) return false;
                if (!match_pattern(macro_name, m, car_of(pat), car_of(dat), b)) return false;
                return match_pattern(macro_name, m, cdr_of(pat), cdr_of(dat), b);
            }

            // 带 ... 的情况：只支持规范列表和“一个 ...”的分层写法
            if (ell < 1)
                throw ::SchemeException::Expander_Error("... 前面没有模式");
            for (size_t i = static_cast<size_t>(ell) + 1; i < elems.size(); ++i)
                if (is_symbol(elems[i]) && symbol_name(elems[i]) == "...")
                    throw ::SchemeException::Expander_Error("同一层只支持一个 ...");
            if (!is_nil(ptail))
                throw ::SchemeException::Expander_Error("带 ... 的模式必须是规范列表");

            std::vector<::Datum_Utility::Datum> de;
            ::Datum_Utility::Datum dcur = dat;
            while (is_pair(dcur)) {
                de.push_back(car_of(dcur));
                dcur = cdr_of(dcur);
            }
            if (!is_nil(dcur)) return false;

            const size_t prefix_len = static_cast<size_t>(ell) - 1;
            const size_t suffix_len = elems.size() - static_cast<size_t>(ell) - 1;
            if (de.size() < prefix_len + suffix_len) return false;
            const size_t repeat_count = de.size() - prefix_len - suffix_len;

            for (size_t i = 0; i < prefix_len; ++i)
                if (!match_pattern(macro_name, m, elems[i], de[i], b)) return false;

            // 先把重复模式里的变量名收集出来：即使零次重复也要绑成空列表
            std::vector<std::string> vars;
            collect_pattern_vars(macro_name, m, elems[static_cast<size_t>(ell) - 1], vars);
            std::unordered_map<std::string, std::vector<SynVal>> collected;
            for (const std::string& v : vars) collected.emplace(v, std::vector<SynVal>());

            for (size_t j = 0; j < repeat_count; ++j) {
                std::unordered_map<std::string, SynVal> sub;
                if (!match_pattern(macro_name, m, elems[static_cast<size_t>(ell) - 1],
                                   de[prefix_len + j], sub))
                    return false;
                for (auto& kv : sub) collected[kv.first].push_back(kv.second);
            }

            for (auto& kv : collected) {
                if (b.find(kv.first) == b.end())
                    b.emplace(kv.first, SynVal(std::move(kv.second)));
            }

            for (size_t i = 0; i < suffix_len; ++i)
                if (!match_pattern(macro_name, m, elems[static_cast<size_t>(ell) + 1 + i],
                                   de[de.size() - suffix_len + i], b))
                    return false;
            return true;
        }

        return datum_equal(pat, dat);
    }

    std::string Expander::Impl::rename_symbol(const std::string& name, const Macro& m,
                                              std::unordered_map<std::string, std::string>& rename)
    {
        // 语法关键字 / 派生形式 / 字面量 / 宏名本身 都保持原名
        static const std::vector<std::string> keywords = {
            "if", "quote", "begin", "define", "set!", "lambda", "let", "letrec",
            "cond", "and", "or", "define-syntax", "syntax-rules", "=>", "else",
            "_", "..."
        };
        if (std::find(keywords.begin(), keywords.end(), name) != keywords.end())
            return name;
        if (std::find(m.literal.begin(), m.literal.end(), name) != m.literal.end())
            return name;
        if (macros.find(name) != macros.end())
            return name;

        auto it = rename.find(name);
        if (it != rename.end()) return it->second;

        const std::string fresh = fresh_name();
        rename[name] = fresh;
        aliases[fresh] = name;
        return fresh;
    }

    std::vector<::Datum_Utility::Datum> Expander::Impl::instantiate_repeated(
        const std::string& macro_name, const Macro& m,
        const ::Datum_Utility::Datum& subtpl,
        const std::unordered_map<std::string, SynVal>& bindings,
        std::unordered_map<std::string, std::string>& rename)
    {
        // 找出 subtpl 里所有重复绑定着的模式变量
        std::vector<std::string> vars;
        std::vector<::Datum_Utility::Datum> stack;
        stack.push_back(subtpl);
        while (!stack.empty()) {
            ::Datum_Utility::Datum cur = stack.back();
            stack.pop_back();
            if (is_symbol(cur)) {
                const std::string n = symbol_name(cur);
                auto it = bindings.find(n);
                if (it != bindings.end() && it->second.repeated &&
                    std::find(vars.begin(), vars.end(), n) == vars.end())
                    vars.push_back(n);
            } else if (is_pair(cur)) {
                stack.push_back(cdr_of(cur));
                stack.push_back(car_of(cur));
            }
        }

        if (vars.empty())
            throw ::SchemeException::Expander_Error("... 前面没有可重复的模式变量");

        const size_t count = bindings.at(vars[0]).items.size();
        for (const std::string& v : vars)
            if (bindings.at(v).items.size() != count)
                throw ::SchemeException::Expander_Error("重复的模式变量长度不一致");

        std::vector<::Datum_Utility::Datum> result;
        for (size_t k = 0; k < count; ++k) {
            std::unordered_map<std::string, SynVal> sub = bindings;
            for (const std::string& v : vars)
                sub.insert_or_assign(v, bindings.at(v).items[k]);
            result.push_back(instantiate(macro_name, m, subtpl, sub, rename));
        }
        return result;
    }

    ::Datum_Utility::Datum Expander::Impl::instantiate(
        const std::string& macro_name, const Macro& m,
        const ::Datum_Utility::Datum& tpl,
        const std::unordered_map<std::string, SynVal>& bindings,
        std::unordered_map<std::string, std::string>& rename)
    {
        if (is_symbol(tpl)) {
            const std::string name = symbol_name(tpl);
            auto it = bindings.find(name);
            if (it != bindings.end()) {
                if (it->second.repeated)
                    throw ::SchemeException::Expander_Error("模式变量用在模板里缺少 ...");
                return it->second.atom;
            }
            return make_symbol(rename_symbol(name, m, rename));
        }

        if (is_pair(tpl)) {
            std::vector<::Datum_Utility::Datum> elems;
            ::Datum_Utility::Datum tail = tpl;
            while (is_pair(tail)) {
                elems.push_back(car_of(tail));
                tail = cdr_of(tail);
            }

            std::vector<::Datum_Utility::Datum> out;
            for (size_t i = 0; i < elems.size(); ++i) {
                if (i + 1 < elems.size() && is_symbol(elems[i + 1]) &&
                    symbol_name(elems[i + 1]) == "...") {
                    std::vector<::Datum_Utility::Datum> rep =
                        instantiate_repeated(macro_name, m, elems[i], bindings, rename);
                    for (auto& e : rep) out.push_back(e);
                    ++i; // 跳过 ...
                } else {
                    out.push_back(instantiate(macro_name, m, elems[i], bindings, rename));
                }
            }

            ::Datum_Utility::Datum result = instantiate(macro_name, m, tail, bindings, rename);
            for (size_t i = out.size(); i > 0; --i)
                result = ::Datum_Utility::Datum(new ::Datum_Utility::PairDatum(
                    std::make_pair(out[i-1], result)));
            return result;
        }

        return tpl;
    }

    // ==================== Expander 的公开方法 ====================

    Expander::Expander() : impl_(std::make_unique<Impl>()) {}//构造，建立内部状态
    Expander::~Expander() = default;//析构，释放内部状态
    Expander::Expander(Expander&&) noexcept = default;//移动构造
    Expander& Expander::operator=(Expander&&) noexcept = default;//移动赋值

    std::optional<Datum_Utility::Datum>
    Expander::expand_top_level(const Datum_Utility::Datum& datum)//展开一个顶层 datum；宏定义则返回 nullopt
    {
        if (is_pair(datum) && is_symbol(car_of(datum)) &&
            symbol_name(car_of(datum)) == "define-syntax") {
            // 只能在定义段里（第一个普通表达式之前）
            if (!impl_->if_front)
                throw ::SchemeException::Expander_Error("define-syntax 只能出现在定义段");

            const std::vector<::Datum_Utility::Datum> parts = to_vec(cdr_of(datum));
            if (parts.size() != 2 || !is_symbol(parts[0]))
                throw ::SchemeException::Expander_Error("define-syntax 形状不对");

            const std::string name = symbol_name(parts[0]);
            const ::Datum_Utility::Datum spec = parts[1];
            if (!is_pair(spec) || !is_symbol(car_of(spec)) ||
                symbol_name(car_of(spec)) != "syntax-rules")
                throw ::SchemeException::Expander_Error("只支持 syntax-rules");

            const std::vector<::Datum_Utility::Datum> srest = to_vec(cdr_of(spec));
            if (srest.size() < 2)
                throw ::SchemeException::Expander_Error("syntax-rules 缺少规则");

            Impl::Macro macro;
            for (const ::Datum_Utility::Datum& lit : to_vec(srest[0])) {
                if (!is_symbol(lit))
                    throw ::SchemeException::Expander_Error("literal 必须是符号");
                macro.literal.push_back(symbol_name(lit));
            }
            for (size_t i = 1; i < srest.size(); ++i) {
                const std::vector<::Datum_Utility::Datum> rule = to_vec(srest[i]);
                if (rule.size() != 2)
                    throw ::SchemeException::Expander_Error("规则必须是 (pattern template)");
                macro.rules.push_back(Impl::Rule{rule[0], rule[1]});
            }

            impl_->macros[name] = std::move(macro);
            return std::nullopt;
        }

        impl_->if_front = false;   // 出现普通顶层表达式，定义段结束
        return impl_->expand(datum);
    }

    void Expander::register_aliases(Frame::CompileEnv& ce) const//把定义侧别名交给编译期环境
    {
        for (const auto& kv : impl_->aliases)
            ce.add_alias(kv.first, kv.second);
    }
}
