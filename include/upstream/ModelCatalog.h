// ModelCatalog.h - 模型配置表缓存（get_detail_param 主目录，stale-while-revalidate）
#pragma once
#include <atomic>
#include <condition_variable>
#include <memory>
#include <mutex>
#include <string>
#include <vector>
#include <thread>
#include "common/Json.h"
#include "upstream/Upstream.h"

class Account;

class ModelCatalog {
public:
    // 刷新时整体替换，读者持有的只读目录在本轮请求期间始终有效。
    using Snapshot = std::shared_ptr<const std::vector<ModelCaps>>;
    Snapshot all(Account& acc, std::string& err);
    // 单模型解析（all 的薄封装）
    bool get(Account& acc, const std::string& configName, ModelCaps& out, std::string& err);

    // ---- 纯内存访问（UI 线程用，永不发网络请求）----
    int version() const { return m_version.load(); }
    Snapshot cached() const;
    // 启动唯一刷新线程：立即拉取，成功后 1 小时、失败后 5 分钟重试。
    void start();
    void stop();
    void requestRefresh();

    static ModelCatalog& instance();

private:
    // 一次完整拉取 + 合并 + 提交；成功更新缓存并自增 version
    bool refreshOnce(Account& acc, std::string& err);

    mutable std::mutex m_mtx;
    Snapshot m_cache;
    std::string m_cacheErr;
    std::atomic<int> m_version{0};
    bool m_attempted = false;
    std::string m_accountKey;
    unsigned long long m_generation = 0;
    std::atomic<bool> m_refreshRequested{false};
    std::condition_variable_any m_wake;
    std::jthread m_worker;
};
