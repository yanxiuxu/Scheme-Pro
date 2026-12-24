#include "Expander.h"
#include "Exception.h"

namespace Expander {
    struct Expander::Impl {
        // TODO Expander：设计需要持久保存的宏表、定义段状态和卫生性状态。
    };

    Expander::Expander() : impl_(std::make_unique<Impl>()) {}//构造，建立内部状态
    Expander::~Expander() = default;//析构，释放内部状态
    Expander::Expander(Expander&&) noexcept = default;//移动构造
    Expander& Expander::operator=(Expander&&) noexcept = default;//移动赋值

    std::optional<Datum_Utility::Datum>
    Expander::expand_top_level(const Datum_Utility::Datum& datum)//展开一个顶层 datum；宏定义则返回 nullopt
    {
        // TODO Expander：借助 impl_ 展开一个 datum，或者记录一条宏定义。
        // 默认透传：完成子任务 5 之前，只含核心语法的 INTEGRATION 测试也能先跑起来。
        return datum;
    }

    void Expander::register_aliases(Frame::CompileEnv&) const//把定义侧别名交给编译期环境
    {
        // TODO Expander：把 impl_ 里保存的定义侧别名注册到编译期环境中。
    }
}
