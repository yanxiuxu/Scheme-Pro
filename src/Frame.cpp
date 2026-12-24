#include "Frame.h"

#include <algorithm>
#include <stdexcept>
#include <memory>
#include <utility>
#include <vector>

namespace Frame {
    namespace {
        int depth_to_root(const CompileEnv* environment)//计算这个编译环境到最外层有多深
        {
            int depth = 0;
            while (environment->parent) {
                environment = environment->parent;
                ++depth;
            }
            return depth;
        }
    }

    CompileEnv::CompileEnv() : parent(nullptr) {}//全局环境，没有父环境

    CompileEnv::CompileEnv(CompileEnv* parent, const std::vector<std::string>& local)//创建一个带初值的子环境
        : parent(parent), local_vars(local) {}

    std::pair<int, int> CompileEnv::resolve(const std::string& name) const//按名字查词法地址 {深度, 槽位}
    {
        int depth = 0;
        const CompileEnv* environment = this;
        while (environment) {
            const auto found = std::find(environment->local_vars.begin(),
                                         environment->local_vars.end(), name);
            if (found != environment->local_vars.end())
                return {depth, static_cast<int>(found - environment->local_vars.begin())};
            environment = environment->parent;
            ++depth;
        }

        const int root_depth = depth_to_root(this);
        const CompileEnv* root = this;
        while (root->parent) root = root->parent;
        const auto alias = root->introduced_aliases.find(name);
        if (alias != root->introduced_aliases.end()) {
            const auto found = std::find(root->local_vars.begin(), root->local_vars.end(),
                                         alias->second);
            if (found != root->local_vars.end())
                return {root_depth, static_cast<int>(found - root->local_vars.begin())};
        }
        return {-1, -1};
    }

    std::pair<int, int> CompileEnv::add(const std::string& name)//在当前层新增名字，返回 {0, 槽位}
    {
        const int index = static_cast<int>(local_vars.size());
        local_vars.push_back(name);
        return {0, index};
    }

    void CompileEnv::remove_last()//删掉当前层最后登记的名字
    {
        if (local_vars.empty())
            throw std::logic_error("Cannot remove an empty compile-time frame");
        local_vars.pop_back();
    }

    bool CompileEnv::is_global() const//是否是全局层
    {
        return parent == nullptr;
    }

    void CompileEnv::add_alias(const std::string& introduced, const std::string& original)//登记别名到最外层
    {
        CompileEnv* root = this;
        while (root->parent) root = root->parent;
        root->introduced_aliases.insert_or_assign(introduced, original);
    }

    Env::Env(std::shared_ptr<Env> e) : parent(std::move(e)){}//创建运行时环境帧

    Datum_Utility::Datum Env::get(int depth, int index) const//按词法地址取值
    {
        // 从当前帧开始，沿 parent 往上走 depth 层；此时 cur 就是目标帧
        const Env* cur = this;
        for(int i = 0;i < depth;i ++){
            if(!cur->parent) throw std::out_of_range("环境深度越界");
            cur = cur->parent.get();
        }
        if(index < 0 || index >= static_cast<int>(cur->values.size()))
            throw std::out_of_range("环境槽位越界");
        return cur->values[index];//copy 返回，Datum 里是 shared_ptr，很便宜
    }

    void Env::set(int depth, int index, Datum_Utility::Datum d)//按词法地址修改绑定
    {
        // 和 get 一样先定位到目标帧，再改那个槽位
        Env* cur = this;
        for(int i = 0;i < depth;i ++){
            if(!cur->parent) throw std::out_of_range("环境深度越界");
            cur = cur->parent.get();
        }
        if(index < 0 || index >= static_cast<int>(cur->values.size()))
            throw std::out_of_range("环境槽位越界");
        cur->values[index] = std::move(d);
    }

    void Env::add(Datum_Utility::Datum d)//在当前帧追加一个绑定
    {
        values.push_back(std::move(d));
    }
}
