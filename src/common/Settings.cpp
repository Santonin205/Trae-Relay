// Settings.cpp - 设置快照持有：互斥锁保护 shared_ptr 换份，读端无竞争
#include "common/Settings.h"
#include <algorithm>
#include <cctype>
#include <mutex>

namespace {
std::mutex g_mtx;
std::shared_ptr<const CoreSettings> g_snap = std::make_shared<const CoreSettings>();
} // namespace

namespace settings {

std::shared_ptr<const CoreSettings> get() {
    std::lock_guard<std::mutex> lk(g_mtx);
    return g_snap;
}

void set(std::shared_ptr<const CoreSettings> s) {
    if (!s) return;
    std::lock_guard<std::mutex> lk(g_mtx);
    g_snap = std::move(s);
}

} // namespace settings

namespace checkin {

int jitterMinutes(int range, const std::string& seed, long long day) {
    if (range <= 0) return 0;
    // FNV-1a：以账号标识与日期为种子，同一账号同一天得到固定偏移，
    // 重启后不变；不同账号在同一天分散到不同分钟。
    unsigned long long hash = 1469598103934665603ULL;
    auto mix = [&hash](const std::string& text) {
        for (unsigned char c : text) { hash ^= c; hash *= 1099511628211ULL; }
        hash ^= 0xFF; hash *= 1099511628211ULL;
    };
    mix(seed);
    mix(std::to_string(day));
    return (int)(hash % (unsigned long long)(range + 1));
}

int targetMinute(int hour, int minute, int range, const std::string& seed, long long day) {
    const int base = hour * 60 + minute;
    return std::min(base + jitterMinutes(range, seed, day), 23 * 60 + 59);
}

} // namespace checkin

// 查找逻辑与原 Config::modelConfig 一致：小写化后按 name → alias 匹配
const ModelConfig* CoreSettings::modelConfig(const std::string& name) const {
    std::string ln = name;
    for (auto& c : ln) c = (char)tolower((unsigned char)c);
    for (auto& m : models) {
        std::string mn = m.name;
        for (auto& c : mn) c = (char)tolower((unsigned char)c);
        if (mn == ln) return &m;
        for (auto& a : m.alias) {
            std::string la = a;
            for (auto& c : la) c = (char)tolower((unsigned char)c);
            if (la == ln) return &m;
        }
    }
    return nullptr;
}
