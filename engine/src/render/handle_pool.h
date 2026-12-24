#pragma once
// Maps small integer handles (1-based, 0 = invalid) to backend resources.
#include <cstdint>
#include <optional>
#include <vector>

namespace dangine {

template <class T> class HandlePool {
public:
    std::uint32_t add(T value) {
        for (std::size_t i = 0; i < slots_.size(); ++i) {
            if (!slots_[i]) {
                slots_[i] = std::move(value);
                return static_cast<std::uint32_t>(i + 1);
            }
        }
        slots_.push_back(std::move(value));
        return static_cast<std::uint32_t>(slots_.size());
    }
    T* get(std::uint32_t handle) {
        if (handle == 0 || handle > slots_.size() || !slots_[handle - 1]) return nullptr;
        return &*slots_[handle - 1];
    }
    const T* get(std::uint32_t handle) const { return const_cast<HandlePool*>(this)->get(handle); }
    std::optional<T> remove(std::uint32_t handle) {
        if (!get(handle)) return std::nullopt;
        std::optional<T> out = std::move(slots_[handle - 1]);
        slots_[handle - 1].reset();
        return out;
    }
    template <class F> void forEach(F&& fn) {
        for (auto& slot : slots_) {
            if (slot) fn(*slot);
        }
    }
    void clear() { slots_.clear(); }

private:
    std::vector<std::optional<T>> slots_;
};

} // namespace dangine
