//
// 由 Albus 创建于 2026/11/29。
//
#include "Datum.h"
namespace Datum_Utility
{
    void DatumBase::write(std::ostream&) const//默认实现：不支持打印的类型直接抛错
    {
        throw std::logic_error("Writing is not supported for this datum type");
    }

    Datum::Datum(DatumBase* datum):base(datum){}//接管一个裸指针
    Datum::Datum(std::shared_ptr<DatumBase> datum):base(std::move(datum)){}//从共享指针构造
    DatumBase* Datum::operator->(){return base.get();}//交给底层的值
    DatumBase& Datum::operator*(){return *base;}//解引用到底层的值
    DatumBase* Datum::get(){return base.get();}//取底层的裸指针
    Datum_Type Datum::getType() const {return base->getType();}//取底层值的类型标签
    template <>
   void BooleanDatum::write(std::ostream& out) const//输出 #t 或 #f
    {
        out << (value ? "#t" : "#f");
    }

    template<>
    void CharacterDatum::write(std::ostream& out) const//输出 #\字符
    {
        out << "#\\" << value;
    }

    template<>
    void StringDatum::write(std::ostream& out) const//输出带双引号的字符串
    {
        out << "\"" << value << "\"";
    }

    template<>
    void SymbolDatum::write(std::ostream& out) const//直接输出符号名
    {
        out << value;
    }

    template<>
    void IntegerDatum::write(std::ostream& out) const//输出十进制整数
    {
        out << value;
    }

    template<>
    void RationalNumberDatum::write(std::ostream& out) const//输出 分子/分母
    {
        out << value.first << "/" << value.second;
    }

    template<>
    void PairDatum::write(std::ostream& out) const//按链遍历，输出列表或点对
    {
        out << "(";
        Datum current = Datum(new PairDatum(value));
        while (current.base->getType() == Datum_Type::D_Pair)
        {
            auto listDatum = std::static_pointer_cast<PairDatum>(current.base);
            listDatum->value.first.base->write(out);
            current = listDatum->value.second;
            if (current.base->getType() == Datum_Type::D_Pair)
            {
                out << " ";
            }
        }
        if (current.base->getType() != Datum_Type::D_NIL)
        {
            out << " . ";
            current.base->write(out);
        }
        out << ")";
    }

    void VoidDatum::write(std::ostream& out) const//输出 #<void>
    {
        out << "#<void>";
    }

    void NilDatum::write(std::ostream& out) const//输出 ()
    {
        out << "()";
    }
}
