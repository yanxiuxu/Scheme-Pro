//
// 由 Albus 创建于 2026/11/29。
//

#ifndef SCHEME_PRO_DATUM_H
#define SCHEME_PRO_DATUM_H
#include <iostream>
#include <memory>
#include <string>
#include <vector>
namespace Datum_Utility
{
    enum class Datum_Type
    {
        D_Boolean,
        D_Integer,
        D_Rational,
        D_Character,
        D_String,
        D_Symbol,
        D_Pair,
        D_NIL,
        // D_vector,
        D_Primitive,
        D_Closure,
        D_Void,
    };
    class DatumBase{
    public:
        Datum_Type type;
        virtual ~DatumBase() = default;//虚析构，保证经基类指针销毁时能调到子类析构
        virtual void write(std::ostream& out) const ;//按本类型的格式把自己写出去
        [[nodiscard]]Datum_Type getType() const {return type;}//返回类型标签
    protected:
        DatumBase(Datum_Type type): type(type) {}//受保护的构造函数，只给子类用
    };
    class Datum{
    public:
        std::shared_ptr<DatumBase> base;
        Datum(DatumBase *);//接管一个新创建的值的裸指针
        explicit Datum(std::shared_ptr<DatumBase>);//用已有的共享指针包一层
        DatumBase* operator->();//像指针一样访问底层的值
        DatumBase& operator*();//解引用得到底层的值对象
        DatumBase* get();//取出底层的裸指针
        [[nodiscard]]Datum_Type getType() const;//取底层值的类型标签
    };
    template<typename T,Datum_Type D>
    struct DatumTemplate:DatumBase{
        T value;
        DatumTemplate(T val):DatumBase(D),value(val){};//把值存进 value，并把标签设为 D
        void write(std::ostream&) const override;//按具体类型的格式输出
    };
    using BooleanDatum = DatumTemplate<bool,Datum_Type::D_Boolean>;
    using CharacterDatum = DatumTemplate<char,Datum_Type::D_Character>;
    using StringDatum = DatumTemplate<std::string,Datum_Type::D_String>;
    using SymbolDatum = DatumTemplate<std::string,Datum_Type::D_Symbol>;
    using IntegerDatum = DatumTemplate<int,Datum_Type::D_Integer>;
    // using InexactNumberDatum = DatumTemplate<double,Datum_Type::D_Number>;
    using RationalNumberDatum = DatumTemplate<std::pair<int,int>,Datum_Type::D_Rational>;
    using PairDatum = DatumTemplate<std::pair<Datum,Datum>,Datum_Type::D_Pair>;

    struct VoidDatum:DatumBase
    {
        VoidDatum():DatumBase(Datum_Type::D_Void){};//构造一个 Void 值
        void write(std::ostream&) const override;//输出 #<void>
    };
    // using VectorDatum = DatumTemplate<std::vector<Datum>,Datum_Type::D_vector>;

    struct NilDatum : DatumBase {
        NilDatum(const NilDatum&) = delete;//禁止复制：空表只能有一个
        NilDatum& operator=(const NilDatum&) = delete;//禁止赋值

        void write(std::ostream& out) const override;//输出 ()

    private:
        NilDatum() : DatumBase(Datum_Type::D_NIL) {}//私有的，只能由 NilAccessor 创建
        friend struct NilAccessor;
    };

    struct NilAccessor {
        static const Datum& nil_datum() {//返回全程序唯一的空表 Datum
            static const Datum the_nil = [] {
                static const NilDatum the_obj;
                return Datum(std::shared_ptr<DatumBase>(
                    const_cast<DatumBase*>(static_cast<const DatumBase*>(&the_obj)),
                    [](DatumBase*) {}
                ));
            }();
            return the_nil;
        }
    };
}
#endif //SCHEME_PRO_DATUM_H
