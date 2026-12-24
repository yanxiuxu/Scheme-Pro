#ifndef SCHEME_PRO_FRAME_H
#define SCHEME_PRO_FRAME_H

#include "Datum.h"

#include <memory>
#include <string>
#include <unordered_map>
#include <vector>

namespace Frame {
    struct CompileEnv {
        CompileEnv* parent;
        std::vector<std::string> local_vars;
        std::unordered_map<std::string, std::string> introduced_aliases;

        CompileEnv();//创建空的全局编译环境
        CompileEnv(CompileEnv*, const std::vector<std::string>&);//创建一个子编译环境
        std::pair<int, int> resolve(const std::string&) const;//按名字查词法地址 {深度, 槽位}，找不到返回 {-1, -1}
        std::pair<int, int> add(const std::string&);//在当前层新增一个名字，返回 {0, 槽位}
        void remove_last();//删掉当前层最后登记的名字
        bool is_global() const;//是否是全局层
        void add_alias(const std::string&, const std::string&);//登记一个名字别名到最外层
    };

    struct Env : std::enable_shared_from_this<Env> {
        // TODO 求值：设计运行时环境的存储方式。

        explicit Env(std::shared_ptr<Env> = {});//创建运行时环境帧，参数是外层环境
        Datum_Utility::Datum get(int depth, int index) const;//按词法地址取值
        void set(int depth, int index, Datum_Utility::Datum);//按词法地址修改绑定
        void add(Datum_Utility::Datum);//在当前帧追加一个绑定

        std::vector<Datum_Utility::Datum> values;
        std::shared_ptr<Env> parent;
    };
}

#endif
