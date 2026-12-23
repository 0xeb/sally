// SPDX-FileCopyrightText: 2025-2026 Elias Bachaalany
// SPDX-License-Identifier: GPL-2.0-or-later

#pragma once

#include "SalWindowServices.h"
#include <memory>

namespace sally::posix
{
    class SubclassChain
    {
    public:
        using BaseProc = intptr_t (*)(HWND__*, uint32_t, uintptr_t, intptr_t);
        explicit SubclassChain(BaseProc base) : base_(base) {}
        BaseProc Base() const { return base_; }

        void Set(SalSubclassProc proc, uintptr_t id, uintptr_t data)
        {
            if (auto* link = Find(proc, id))
                (*link)->data = data;
            else
                first_ = std::make_shared<Layer>(Layer{proc, id, data, first_});
        }

        bool Get(SalSubclassProc proc, uintptr_t id, uintptr_t* data)
        {
            const auto* link = Find(proc, id);
            if (link && data)
                *data = (*link)->data;
            return link != nullptr;
        }

        bool Remove(SalSubclassProc proc, uintptr_t id)
        {
            auto* link = Find(proc, id);
            if (!link)
                return false;
            const auto removed = *link;
            removed->proc = nullptr;
            *link = removed->next;
            return true;
        }

        template <class Predicate>
        void RemoveIf(Predicate matches)
        {
            for (auto layer = first_; layer; layer = layer->next)
                if (matches(layer->proc))
                    Remove(layer->proc, layer->id);
        }

        void Invalidate()
        {
            for (auto layer = first_; layer; layer = layer->next)
                layer->proc = nullptr;
            first_.reset();
            base_ = nullptr;
        }

        intptr_t Dispatch(HWND__* window, uint32_t msg, uintptr_t wp, intptr_t lp)
        {
            return Run({this, window, first_}, msg, wp, lp);
        }

        static intptr_t Forward(void* window, uint32_t msg, uintptr_t wp, intptr_t lp)
        {
            return active_ && active_->window == window ? Run(*active_, msg, wp, lp) : 0;
        }

    private:
        struct Layer
        {
            SalSubclassProc proc;
            uintptr_t id, data;
            std::shared_ptr<Layer> next;
        };
        struct Call
        {
            SubclassChain* chain;
            HWND__* window;
            std::shared_ptr<Layer> next;
        };
        inline static thread_local Call* active_ = nullptr;

        static intptr_t Run(Call call, uint32_t msg, uintptr_t wp, intptr_t lp)
        {
            while (call.next)
            {
                const auto layer = call.next;
                call.next = layer->next;
                if (!layer->proc)
                    continue;
                struct Restore
                {
                    Call* outer;
                    ~Restore() { active_ = outer; }
                } restore{active_};
                active_ = &call;
                return layer->proc(call.window, msg, wp, lp, layer->id, layer->data);
            }
            return call.chain->base_ ? call.chain->base_(call.window, msg, wp, lp) : 0;
        }

        std::shared_ptr<Layer>* Find(SalSubclassProc proc, uintptr_t id)
        {
            for (auto* link = &first_; *link; link = &(*link)->next)
                if ((*link)->proc == proc && (*link)->id == id)
                    return link;
            return nullptr;
        }

        BaseProc base_;
        std::shared_ptr<Layer> first_;
    };
}
