// ConfigSchema.h - 配置字段名、默认值、枚举取值（单一事实来源）
#pragma once
#include <string>

namespace cfg {

inline const int kDefaultPort = 8317;

// 当前 Trae 模型目录出现的原生档位。
inline const char* kEfforts[] = { "light", "low", "high", "extra_high" };
inline bool isValidEffort(const std::string& v) {
    for (auto e : kEfforts)
        if (v == e) return true;
    return false;
}

} // namespace cfg
