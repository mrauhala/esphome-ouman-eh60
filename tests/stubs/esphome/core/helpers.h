#pragma once
#include <functional>
#include <vector>
namespace esphome {
template<typename F> class CallbackManager;
template<typename... Ts> class CallbackManager<void(Ts...)> { std::vector<std::function<void(Ts...)>> cbs_; public:
  void add(std::function<void(Ts...)> &&f) { cbs_.push_back(std::move(f)); }
  void call(Ts... a) { for (auto &f : cbs_) f(a...); } };
template<typename T> class Parented { public: void set_parent(T *p) { parent_ = p; } protected: T *parent_{nullptr}; };
}
