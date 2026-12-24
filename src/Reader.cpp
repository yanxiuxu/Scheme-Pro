#include "Reader.h"
#include "Exception.h"

#include <numeric>
#include <stdexcept>
#include <vector>

namespace Lexer {
    bool validSymbol(const std::string& s)//是否是合法的普通标识符或peculiar identifier
    {
        if(s.empty()) return false;
        if(s == "+" || s == "-" || s == "...") return true;//peculiar identifier：+、-、...
        if(!CharSets::is_initial(s[0])) return false;
        for(size_t i = 1;i < s.size();i++){
            if(CharSets::is_special_subsequent(s[i]))
                continue;
            return false;
        }
        return true;
    }

    bool CharSets::is_digit(char c)//是否是 ASCII 十进制数字
    {
        return c >= '0' && c <= '9';
    }

    bool CharSets::is_hex_digit(char c)//是否是十六进制数字
    {
        return (c >= '0' && c <= '9') || (c >= 'a' && c <= 'f') || (c >= 'A' && c <= 'F');
    }

    bool CharSets::is_initial(char c)//是否可以作为标识符的首字符
    {
        if((c >= 'A' && c <= 'Z') ||
        (c >= 'a' && c <= 'z') ||
        (c == '!' || c == '%' || c == '&' || c == '*' 
        || c == '/' || c == ':' || c == '<' || c == '=' 
        || c == '>' || c == '?' || c == '^' || c == '_' || c == '~' || c == '$'))
        return true;
        return false;
    }

    bool CharSets::is_special_subsequent(char c)//是否是被允许的标识符首字符之后出现的标点
    {
        if((c >= 'A' && c <= 'Z') ||
        (c >= 'a' && c <= 'z') ||
        (c >= '0' && c <= '9') ||
        (c == '!' || c == '%' || c == '&' || c == '*' 
        || c == '/' || c == ':' || c == '<' || c == '=' 
        || c == '>' || c == '?' || c == '^' || c == '_' || c == '$' 
        || c == '~' || c == '+' || c == '-' || c == '.' || c == '@'))
        return true;
        return false;
    }

    bool CharSets::is_peculiar_identifier(char c)//是否本身就算标识符（peculiar identifier）的单字符
    {
        return c == '+' || c == '-';
    }

    bool CharSets::is_delimiter(char c)//是否可以用作 token的空白字符和标点
    {
        // 空白 + ( ) " ; ' ，都用来把 token 切开
        if(c == ' ' || c == '\n' || c == '\t' || c == '\r' || c == '\f' || c == '\v' 
        || c == '(' || c == ')' || c == '"' || c == ';' || c == '\'')
        return true;
        return false;
    }

    bool digit_check(size_t t, char c)//Reader：按选定的进制判断一个字符是否为合法数字
    {
        if(t <= 10){
            if(c >= '0' && c <= '0' + t - 1) return true;
        }else{
            if((c >= '0' && c <= '9') 
            || (c >= 'a' && c <= 'a' + t - 11) || (c >= 'A' && c <='A' + t - 11))
            return true;
        }
        return false;
    }

    int calculate(int a,int b){//self_constructed:计算gcd(a,b)
        if(a == 0 || b == 0) return a + b;
        if(a > b) return calculate(a % b, b);
        return calculate(a,b % a);
    }

    int digit_value(char c){//self_constructed:把一个数字字符转成数值（0~15）
        if(c >= '0' && c <= '9') return c - '0';
        if(c >= 'a' && c <= 'f') return c - 'a' + 10;
        if(c >= 'A' && c <= 'F') return c - 'A' + 10;
        return -1;
    }

    std::optional<std::variant<int, std::pair<int, int>>> 
    validNumber(const std::string& S)//区分整数和精确有理数
    {   
        std::string s = S;
        if(s.empty()) return std::nullopt;

        size_t t = 10;
        if(s[0] == '#'){
            if(s.size() < 2) return std::nullopt;
            switch(s[1]){
                case 'b': t = 2;  break;
                case 'o': t = 8;  break;
                case 'd': t = 10; break;
                case 'x': t = 16; break;
                default:  return std::nullopt;//只接受小写前缀
            }
            s = s.substr(2);
        }
        if(s.empty()) return std::nullopt;

        int fuhao = 1;
        if(s[0] == '+') s = s.substr(1);
        else if(s[0] == '-'){ fuhao = -1; s = s.substr(1); }
        if(s.empty()) return std::nullopt;

        // 把一段无符号数字串按当前进制解析出来；超过 limit 就当错误
        auto parse_uint = [&](const std::string& part, long long limit, long long& out) -> bool {
            if(part.empty()) return false;
            long long v = 0;
            for(char ch : part){
                if(!digit_check(t, ch)) return false;
                int d = digit_value(ch);
                if(d < 0) return false;
                v = v * static_cast<long long>(t) + d;
                if(v > limit) return false;
            }
            out = v;
            return true;
        };

        size_t slash = s.find('/');
        if(slash == std::string::npos){
            long long limit = (fuhao < 0) ? 2147483648LL : 2147483647LL;
            long long v = 0;
            if(!parse_uint(s, limit, v)) return std::nullopt;
            return static_cast<int>(fuhao * v);
        }

        if(s.find('/', slash + 1) != std::string::npos) return std::nullopt;//只允许一个斜杠
        std::string fenzi = s.substr(0, slash);
        std::string fenmu = s.substr(slash + 1);

        long long limit = (fuhao < 0) ? 2147483648LL : 2147483647LL;
        long long num = 0, num2 = 0;
        if(!parse_uint(fenzi, limit, num)) return std::nullopt;
        if(!parse_uint(fenmu, 2147483647LL, num2)) return std::nullopt;
        if(num2 == 0) return std::nullopt;//分母不能为 0

        long long g = std::gcd(num, num2);//约分
        num /= g;
        num2 /= g;
        long long signednum = fuhao * num;
        if(num2 == 1) return static_cast<int>(signednum);//分母为 1 直接变整数
        return std::pair<int, int>(static_cast<int>(signednum), static_cast<int>(num2));
    }
}

namespace Reader {
    namespace {
        bool is_space_char(int c)//是不是空白字符
        {
            return c == ' ' || c == '\t' || c == '\n' || c == '\r' || c == '\f' || c == '\v';
        }

        // 跳过空白和 ; 行注释
        void skip_blank(CharStream& s)
        {
            while(true){
                int c = s.peek();
                if(c != -1 && is_space_char(c)){
                    s.get();//空白
                    continue;
                }
                if(c == ';'){
                    while(true){
                        int x = s.get();
                        if(x == -1 || x == '\n') break;
                    }
                    continue;
                }
                break;
            }
        }

        // 最大吞并：从当前位置一直吃到分隔符或 EOF
        std::string read_token(CharStream& s)
        {
            std::string tok;
            while(true){
                int c = s.peek();
                if(c == -1) break;
                if(Lexer::CharSets::is_delimiter(static_cast<char>(c))) break;
                tok.push_back(static_cast<char>(s.get()));
            }
            return tok;
        }

        // 用 token 造原子（数字或符号）；认不出来就返回 nullopt
        std::optional<Datum> atom_from_token(const std::string& tok)
        {
            if(auto n = Lexer::validNumber(tok)){
                if(auto* i = std::get_if<int>(&*n)) return Datum(new IntegerDatum(*i));
                return Datum(new RationalNumberDatum(std::get<std::pair<int,int>>(*n)));
            }
            if(Lexer::validSymbol(tok)) return Datum(new SymbolDatum(tok));
            return std::nullopt;
        }

        // 把 items 从右往左串成列表，尾巴接 tail
        Datum build_list(const std::vector<Datum>& items, Datum tail)
        {
            for(auto it = items.rbegin(); it != items.rend(); ++it){
                tail = Datum(new PairDatum(std::make_pair(*it, tail)));
            }
            return tail;
        }

        Datum build_list(const std::vector<Datum>& items)
        {
            return build_list(items, NilAccessor::nil_datum());
        }

        // 读字符串；进来时 peek() 是 '"'
        Datum read_string(CharStream& s)
        {
            s.get();//吃掉左引号
            std::string text;
            while(true){
                int c = s.get();
                if(c == -1) throw SchemeException::Reader_Error("字符串没有闭合");
                if(c == '"') break;
                if(c == '\\'){
                    int e = s.get();
                    if(e == -1) throw SchemeException::Reader_Error("转义符后没有字符");
                    switch(e){
                        case 'n':  text.push_back('\n'); break;
                        case 't':  text.push_back('\t'); break;
                        case '\\': text.push_back('\\'); break;
                        case '"':  text.push_back('"');  break;
                        default:   throw SchemeException::Reader_Error("非法的转义字符");
                    }
                }else{
                    text.push_back(static_cast<char>(c));
                }
            }
            return Datum(new StringDatum(text));
        }

        // 读 'x 这种缩写；进来时前缀已经被吃掉了
        Datum read_abbreviation(CharStream& s, const char* name)
        {
            Datum inner = read_datum(s);
            std::vector<Datum> v;
            v.push_back(Datum(new SymbolDatum(name)));
            v.push_back(inner);
            return build_list(v);
        }

        // 读以 # 开头的东西：#t、#f、#\c、#b/#o/#d/#x 进制数
        Datum read_hash(CharStream& s)
        {
            s.get();//吃掉 '#'
            int c = s.peek();
            if(c == -1) throw SchemeException::Reader_Error("'#' 后面缺少内容");

            if(c == '\\'){//字符：#\ 后面取一个字符，不管它本身是不是分隔符
                s.get();//吃掉 '\'
                int ch = s.get();
                if(ch == -1) throw SchemeException::Reader_Error("#\\ 后面没有字符");
                return Datum(new CharacterDatum(static_cast<char>(ch)));
            }

            std::string tok = "#";
            while(true){
                int x = s.peek();
                if(x == -1) break;
                if(Lexer::CharSets::is_delimiter(static_cast<char>(x))) break;
                tok.push_back(static_cast<char>(s.get()));
            }

            if(tok == "#t") return Datum(new BooleanDatum(true));
            if(tok == "#f") return Datum(new BooleanDatum(false));
            if(auto d = atom_from_token(tok)) return *d;
            throw SchemeException::Reader_Error("非法的 # token: " + tok);
        }

        // 读列表；进来时 '(' 已经被吃掉了
        Datum read_list(CharStream& s)
        {
            std::vector<Datum> items;
            while(true){
                skip_blank(s);
                int c = s.peek();
                if(c == -1) throw SchemeException::Reader_Error("列表没有闭合");
                if(c == ')'){
                    s.get();
                    return build_list(items);
                }
                if(c == '.'){
                    // 以 '.' 开头的整个 token：可能是单独的点（点对），也可能是 '...'
                    s.get();//吃掉开头的 '.'
                    std::string tok = ".";
                    while(true){
                        int n = s.peek();
                        if(n == -1) break;
                        if(Lexer::CharSets::is_delimiter(static_cast<char>(n))) break;
                        tok.push_back(static_cast<char>(s.get()));
                    }

                    if(tok == "."){
                        // 单独的点：点对分隔符
                        if(items.empty()) throw SchemeException::Reader_Error("点前面没有元素");
                        Datum tail = read_datum(s);
                        skip_blank(s);
                        if(s.peek() != ')') throw SchemeException::Reader_Error("点后面只能跟一个 datum");
                        s.get();
                        return build_list(items, tail);
                    }

                    // '...' 这种以点开头的 token，按普通符号读
                    if(auto d = atom_from_token(tok)){
                        items.push_back(*d);
                        continue;
                    }
                    throw SchemeException::Reader_Error("非法 token: " + tok);
                }
                items.push_back(read_datum(s));
            }
        }
    }//namespace

    CharStream::CharStream(std::istream& input) : in_(input) {}//绑定输入流

    int CharStream::peek() const//查看下一个字符，不消费
    {
        return in_.peek();
    }

    int CharStream::get()//取下一个字符；遇到换行时行号加一
    {
        const int character = in_.get();
        if (character == '\n') ++line_;
        return character;
    }

    Datum read_datum(CharStream& s)//读取原子、列表、注释和缩写形式
    {
        skip_blank(s);
        int c = s.peek();
        if(c == -1) throw SchemeException::Reader_Error("输入意外结束");

        switch(c){
            case '(': s.get(); return read_list(s);
            case ')': throw SchemeException::Reader_Error("多出来的右括号");
            case '\'': s.get(); return read_abbreviation(s, "quote");
            case '`':  s.get(); return read_abbreviation(s, "quasiquote");
            case ',':
                s.get();
                if(s.peek() == '@'){ s.get(); return read_abbreviation(s, "unquote-splicing"); }
                return read_abbreviation(s, "unquote");
            case '"': return read_string(s);
            case '#': return read_hash(s);
            default: break;
        }

        std::string tok = read_token(s);
        if(tok.empty()) throw SchemeException::Reader_Error("无法识别的 token");
        if(auto d = atom_from_token(tok)) return *d;
        throw SchemeException::Reader_Error("非法 token: " + tok);
    }
}
