// Milara — enregistrement des images de chaque étape (ai_demo <n>).
#pragma once
#include <string>
namespace mai {
using DemoFn = int (*)(const std::string&, const std::string&);
DemoFn& demoSlot(int step);
struct DemoRegistrar {
    DemoRegistrar(int step, DemoFn f) { demoSlot(step) = f; }
};
} // namespace mai
#define MAI_DEMO(n, fn) static mai::DemoRegistrar demo_reg_##n(n, &fn)
