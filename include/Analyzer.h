#ifndef SCHEME_PRO_ANALYZER_H
#define SCHEME_PRO_ANALYZER_H

#include "Datum.h"
#include "Evaluator.h"
#include "Frame.h"

#include <memory>

namespace AST {
    
    class ASTNodeBase {
    public:
        virtual ~ASTNodeBase() = default;//虚析构
        virtual Evaluator::EvalResult eval(Frame::Env&, bool tail_position) const = 0;//对当前节点求值，tail_position 表示是否位于尾位置
    };

    class ASTNode {
    public:
        std::shared_ptr<ASTNodeBase> root;
        ASTNode(ASTNodeBase*);//接管一棵新建的 AST
        explicit ASTNode(std::shared_ptr<ASTNodeBase>);//用已有的共享指针包一层
        ASTNodeBase* operator->() const;//像指针一样访问 AST 节点
        ASTNodeBase& operator*() const;//解引用得到 AST 节点对象
        [[nodiscard]] ASTNodeBase* get() const;//取底层的裸指针
    };
}

namespace Analyzer {
    AST::ASTNode analyze(const Datum_Utility::Datum&, Frame::CompileEnv&);//把 Datum 分析成 AST，同时解析其中的名字
}

#endif
