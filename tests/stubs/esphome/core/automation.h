#pragma once
#include "helpers.h"
namespace esphome {
template<typename... Ts> class Trigger { public: void trigger(Ts...) {} };
template<typename... Ts> class Action { public: virtual void play(const Ts &...x) = 0; };
template<typename T> struct TV { T v; template<typename... A> T value(A...) const { return v; } };
}
#define TEMPLATABLE_VALUE(type, name) protected: TV<type> name##_; public: void set_##name(type v) { name##_.v = v; }
