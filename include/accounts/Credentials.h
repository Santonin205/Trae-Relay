#pragma once
#include "accounts/AccountPool.h"
#include <functional>

struct CredentialRow {
    std::string id, name, source, creditError;
    long long acquired = 0, creditTime = 0;
    double credits = -1;
    bool enabled = false;
    bool enterprise = false;
    bool autoCheckin = false;
    long long checkinDay = 0;
    int checkinResult = 2;
    int checkinTarget = -1;   // 该账号当日实际签到时刻（自 0 点起分钟数）
    std::string tenantName;
    Json enterpriseUsage = Json::object();
};

namespace credentials {
void initialize();
std::vector<CredentialRow> rows();
std::string source();
std::string message();
std::string displayName(const Account& account);
bool busy();
bool setSource(const std::string& source, std::string& error);
bool enable(const std::string& id, std::string& error);
bool remove(const std::string& id, std::string& error);
bool rename(const std::string& id, const std::string& name, std::string& error);
bool discover(std::string& error);
void refreshAll();
bool setAutoCheckin(const std::string& id, bool enabled, std::string& error);
long long checkinDay();
// 单个账号当日实际签到时刻（自 0 点起的分钟数）：按账号独立抖动，各账号不同。
int checkinTargetMinute(const std::string& id, long long day);
bool hasDueCheckin(long long day, long long now);
void runAutoCheckins(std::stop_token stop);
void saveCheckinResult(const Account& account, long long day, int result);
int savedCheckinResult(const std::string& id, long long day);
bool startLogin(std::string& error);
void stopLogin();
bool refreshWeb(AuthData& auth, std::string& error);
bool persist(const Account& account, std::string& error);
}
