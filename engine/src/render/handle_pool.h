#pragma once
// Maps small integer handles (1-based, 0 = invalid) to backend resources.
// add() and remove() are O(1): freed slots go on a free list and are reused (latest freed first).
// Not thread-safe (main thread, like the GL objects it holds).
#include <cstdint>
#include <optional>
#include <vector>

namespace dangine {

template <class T> class HandlePool {
public:
    std::uint32_t add(T value) {
        if (!free_.empty()) {
            const std::uint32_t handle = free_.back();
            free_.pop_back();
            slots_[handle - 1] = std::move(value);
            return handle;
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
        free_.push_back(handle);
        return out;
    }
    template <class F> void forEach(F&& fn) {
        for (auto& slot : slots_) {
            if (slot) fn(*slot);
        }
    }
    void clear() {
        slots_.clear();
        free_.clear();
    }

private:
    std::vector<std::optional<T>> slots_;
    std::vector<std::uint32_t> free_; // handles of empty slots
};

} // namespace dangine
