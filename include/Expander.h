#ifndef SCHEME_PRO_EXPANDER_H
#define SCHEME_PRO_EXPANDER_H

#include "Datum.h"
#include "Frame.h"

#include <memory>
#include <optional>

namespace Expander {
    class Expander {
        // 私有实现，以及在连续多个顶层形式之间共享的状态。
        // Impl 的定义写在 Expander.cpp 里；它的表示形式属于本次任务的一部分。
        struct Impl;
        std::unique_ptr<Impl> impl_;
    public:
        Expander();//构造一个空的展开器
        ~Expander();//析构，释放内部状态
        Expander(Expander&&) noexcept;//移动构造
        Expander& operator=(Expander&&) noexcept;//移动赋值
        Expander(const Expander&) = delete;//禁止复制
        Expander& operator=(const Expander&) = delete;//禁止赋值

        // 展开一个顶层 datum；若它是宏定义本身，则返回 nullopt。
        std::optional<Datum_Utility::Datum> expand_top_level(const Datum_Utility::Datum&);
        // 把展开过程中产生的定义侧别名交给 Analyzer 使用。
        void register_aliases(Frame::CompileEnv&) const;
    };
}

#endif
