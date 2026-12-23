#include "window/WindowController.h"
#include "app/Config.h"
#include <algorithm>
#include <windowsx.h>

namespace ui {
using namespace visual;

const char* WindowController::effortValue(Effort e) {
    return e == EffortLow ? "low" : e == EffortHigh ? "high" : "extra_high";
}

WindowController::Effort WindowController::effortFromId(int id) {
    return id == IDC_BTN_EFF0 ? EffortLow : id == IDC_BTN_EFF2 ? EffortXHigh : EffortHigh;
}

void WindowController::paintModelSettings(Canvas& dc, int width) {
    R card = modelSettingsCard(width);
    paintPanel(dc, card.x, card.y, card.w, card.h);
    paintGroupLabel(dc, 60, 418, L"模型设置");
    paintField(dc, pageStatus_, IDC_CB_MODEL);
    paintGroupLabel(dc, 60, 490, L"思考强度");
}

void WindowController::layoutModelSettings() {
    int width = logicalWidth(pageStatus_);
    placeField(pageStatus_, IDC_CB_MODEL);
    place(pageStatus_, GetDlgItem(pageStatus_, IDC_BTN_COPYMODEL), { width - 92, 446, 32, 32 });
    place(pageStatus_, GetDlgItem(pageStatus_, IDC_BTN_EFF0), { 60, 514, 84, 34 });
    place(pageStatus_, GetDlgItem(pageStatus_, IDC_BTN_EFF1), { 152, 514, 84, 34 });
    place(pageStatus_, GetDlgItem(pageStatus_, IDC_BTN_EFF2), { 244, 514, 84, 34 });
    place(pageStatus_, GetDlgItem(pageStatus_, IDC_CHK_MAX), { 360, 516, 320, 30 });
    place(pageStatus_, GetDlgItem(pageStatus_, IDC_ST_MODELHINT), { width - 360, 418, 300, 22 });
}

void WindowController::createModelControls() {
    HWND combo = makeControl(pageStatus_, L"",
                             WS_VISIBLE | CBS_DROPDOWNLIST | CBS_OWNERDRAWFIXED | CBS_HASSTRINGS | WS_VSCROLL,
                             IDC_CB_MODEL);
    // Windows 默认会把下拉列表撑到 30 行，改为 8 行后由原生滚动条浏览其余模型。
    SendMessageW(combo, CB_SETMINVISIBLE, 8, 0);
    makeControl(pageStatus_, L"复制模型 ID", WS_VISIBLE | WS_DISABLED | BS_OWNERDRAW | BS_NOTIFY, IDC_BTN_COPYMODEL);
    makeControl(pageStatus_, L"轻", WS_VISIBLE | BS_OWNERDRAW | BS_NOTIFY, IDC_BTN_EFF0);
    makeControl(pageStatus_, L"高", WS_VISIBLE | BS_OWNERDRAW | BS_NOTIFY, IDC_BTN_EFF1);
    makeControl(pageStatus_, L"极高", WS_VISIBLE | BS_OWNERDRAW | BS_NOTIFY, IDC_BTN_EFF2);
    makeControl(pageStatus_, L"启用 Max（上下文扩展至 1M）",
                WS_VISIBLE | BS_OWNERDRAW | BS_NOTIFY, IDC_CHK_MAX);
    makeControl(pageStatus_, L"", WS_VISIBLE | SS_RIGHT, IDC_ST_MODELHINT);
}

std::wstring WindowController::modelRateLabel(const RateView& v) {
    if (v.effective <= 0) return {};
    wchar_t buf[32]{};
    swprintf(buf, 32, L"%.2g", v.effective);
    std::wstring s = std::wstring(L"   ·   ") + buf + L"x";
    if (v.activityTag)
        s += std::wstring(L"（") + toWide(std::string(v.activityTag)) + L"）";
    else if (v.member && v.effective < v.original)
        s += L"（会员）";
    return s;
}

std::string WindowController::selectedModelName() {
    HWND combo = GetDlgItem(pageStatus_, IDC_CB_MODEL);
    int sel = ComboBox_GetCurSel(combo);
    if (!modelCatalogCaps_ || sel < 0 || sel >= (int)modelCatalogCaps_->size()) return {};
    return (*modelCatalogCaps_)[sel].configName;
}

void WindowController::showModelCopied(bool copied) {
    if (copied) SetTimer(hwnd_, kTimerModelCopied, 1500, nullptr);
    else KillTimer(hwnd_, kTimerModelCopied);
    setChecked(IDC_BTN_COPYMODEL, copied);
    InvalidateRect(GetDlgItem(pageStatus_, IDC_BTN_COPYMODEL), nullptr, FALSE);
}

bool WindowController::refreshModelSettings(HWND) {
    HWND combo = GetDlgItem(pageStatus_, IDC_CB_MODEL);
    if (!combo) return false;
    auto& catalog = ModelCatalog::instance();
    auto snapshot = catalog.cached();
    if (!snapshot) {
        ComboBox_ResetContent(combo);
        modelCatalogCaps_.reset();
        enableControl(GetDlgItem(pageStatus_, IDC_BTN_COPYMODEL), false);
        // 目录从未拉取成功：下拉给占位提示，后台异步拉取（绝不阻塞 UI 线程）
        if (ComboBox_GetCount(combo) == 0) {
            setControlText(GetDlgItem(pageStatus_, IDC_ST_MODELHINT), L"模型目录加载中…");
            enableControl(GetDlgItem(pageStatus_, IDC_CHK_MAX), false);
        }
        return false;
    }
    std::string current = selectedModelName();
    modelCatalogCaps_ = std::move(snapshot);
    const auto& models = *modelCatalogCaps_;
    // 实时拼好全部标签（会员身份/闲时窗口/目录任一变化都要翻新），与现有下拉逐项
    // 比对，完全一致就不动控件——不打扰展开中的下拉，也让倍率跨过时间窗后自动刷新。
    int identity = AccountPool::instance().payIdentityForDisplay();
    auto accounts = AccountPool::instance().accounts();
    bool enterprise = !accounts.empty() && accounts.front()->auth.isSaas();
    std::vector<std::wstring> labels;
    labels.reserve(models.size());
    for (auto& model : models)
        labels.push_back(toWide(model.configName) + (enterprise ? L"" : modelRateLabel(modelRateView(model, identity))));
    bool same = ComboBox_GetCount(combo) == (int)labels.size();
    if (same) {
        wchar_t buf[512]{};
        for (int i = 0; i < (int)labels.size(); ++i) {
            ComboBox_GetLBText(combo, i, buf);
            if (labels[i] != buf) { same = false; break; }
        }
    }
    if (same) return false;
    // 替换条目时抑制 Reset/Add/Select 的中间空列表绘制；保持隐藏页的可见位。
    bool redrawCombo = (GetWindowLongPtrW(combo, GWL_STYLE) & WS_VISIBLE) != 0;
    if (redrawCombo) SendMessageW(combo, WM_SETREDRAW, FALSE, 0);
    ComboBox_ResetContent(combo);
    for (size_t i = 0; i < models.size(); ++i) {
        ComboBox_AddString(combo, labels[i].c_str());
    }
    int restore = -1;
    for (size_t i = 0; i < models.size(); ++i) {
        if (_stricmp(models[i].configName.c_str(), current.c_str()) == 0) { restore = (int)i; break; }
    }
    if (restore < 0 && !models.empty()) restore = 0;
    if (restore >= 0) ComboBox_SetCurSel(combo, restore);
    if (redrawCombo) {
        SendMessageW(combo, WM_SETREDRAW, TRUE, 0);
        RedrawWindow(combo, nullptr, nullptr, RDW_INVALIDATE | RDW_FRAME | RDW_ALLCHILDREN);
    }
    return true;
}

void WindowController::applyModelSettings(int changedId) {
    std::string modelName = selectedModelName();
    if (modelName.empty()) return;
    auto& cfg = Config::instance();
    ModelConfig model;
    const ModelConfig* old = cfg.modelConfig(modelName);
    if (old) model = *old;
    model.present = true;
    model.name = modelName;
    // 单独切换 Max 时保留原有思考设置，包括跟随默认值。
    if (changedId != IDC_CHK_MAX) {
        int sel = ComboBox_GetCurSel(GetDlgItem(pageStatus_, IDC_CB_MODEL));
        model.reasoningEffort = clampEffort((*modelCatalogCaps_)[sel], effortValue(effort_));
    }
    model.isMaxMode = isChecked(IDC_CHK_MAX) ? 1 : 0;
    cfg.upsertModel(model);
    std::string error;
    if (!cfg.save(error)) {
        setControlText(GetDlgItem(pageStatus_, IDC_ST_MODELHINT), toWide(error).c_str());
    } else {
        setControlText(GetDlgItem(pageStatus_, IDC_ST_MODELHINT), L"");
    }
    // 模型覆盖表已变：重推 core 设置快照
    settings::set(makeCoreSettings(cfg));
    // 不再 invalidate 强制同步重拉：倍率/能力由后台 SWR 每 5 分钟自动刷新
}

void WindowController::loadModelSelection(HWND) {
    int sel = ComboBox_GetCurSel(GetDlgItem(pageStatus_, IDC_CB_MODEL));
    const ModelCaps* caps = modelCatalogCaps_ && sel >= 0 && sel < (int)modelCatalogCaps_->size()
        ? &(*modelCatalogCaps_)[sel] : nullptr;
    if (isChecked(IDC_BTN_COPYMODEL)) showModelCopied(false);
    enableControl(GetDlgItem(pageStatus_, IDC_BTN_COPYMODEL), caps && !caps->configName.empty());
    auto& cfg = Config::instance();
    const ModelConfig* model = caps ? cfg.modelConfig(caps->configName) : nullptr;
    const auto& want = model && !model->reasoningEffort.empty()
        ? model->reasoningEffort : cfg.defaultReasoningEffort;
    const std::string effective = caps ? clampEffort(*caps, want) : "";
    effort_ = (effective == "light" || effective == "low") ? EffortLow
            : effective == "high" ? EffortHigh
            : effective == "extra_high" ? EffortXHigh : EffortNone;
    for (int id : { IDC_BTN_EFF0, IDC_BTN_EFF1, IDC_BTN_EFF2 }) {
        HWND button = GetDlgItem(pageStatus_, id);
        enableControl(button, caps && !clampEffort(*caps, effortValue(effortFromId(id))).empty());
        InvalidateRect(button, nullptr, FALSE);
    }
    setControlText(GetDlgItem(pageStatus_, IDC_ST_MODELHINT), !caps ? L"模型目录加载中…"
        : !caps->supportThinking ? L"不支持调整思考强度"
        : !want.empty() && effective.empty() ? L"当前模型不支持已配置的档位" : L"");
    setChecked(IDC_CHK_MAX, caps && caps->maxMode && (model ? model->isMaxMode : cfg.defaultIsMaxMode));
    enableControl(GetDlgItem(pageStatus_, IDC_CHK_MAX), caps && caps->maxMode);
    InvalidateRect(GetDlgItem(pageStatus_, IDC_CHK_MAX), nullptr, FALSE);
}

} // namespace ui
