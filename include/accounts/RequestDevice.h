#pragma once
#include "accounts/AccountPool.h"

namespace requestDevice {
// 为网页登录账号注册固定的请求设备；返回是否更新了需保存的账号资料。
bool ensure(Account& account);
}
