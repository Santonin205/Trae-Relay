#include "ui/UiControls.h"
#include <algorithm>
#include <cstdlib>
#include <windowsx.h>
#include <shlwapi.h>
#include <uxtheme.h>

namespace ui::visual {
namespace {
// 组合框始终保留完整目录和已确认的选项，搜索结果只保存原始下标。
struct ModelPicker {
    static constexpr int headerHeight = 46;
    HWND combo, popup{}, search{}, list{};
    int wheelRemainder = 0;
    int rowHeight = 0, header = 0, rows = 0;
    bool above = false;

    int count() const { return ListBox_GetCount(list); }
    bool open() const { return popup && IsWindowVisible(popup); }

    void close(int row = -1) {
        if (!open()) return;
        int index = row >= 0 ? int(ListBox_GetItemData(list, row)) : -1;
        ShowWindow(popup, SW_HIDE);
        SetFocus(combo);
        if (index >= 0 && index != ComboBox_GetCurSel(combo)) {
            ComboBox_SetCurSel(combo, index);
            SendMessageW(GetParent(combo), WM_COMMAND, MAKEWPARAM(IDC_CB_MODEL, CBN_SELCHANGE),
                         reinterpret_cast<LPARAM>(combo));
        }
        InvalidateRect(combo, nullptr, FALSE);
    }

    void filter() {
        wheelRemainder = 0;
        std::wstring query(GetWindowTextLengthW(search) + 1, L'\0');
        GetWindowTextW(search, query.data(), int(query.size()));
        const int selected = ComboBox_GetCurSel(combo);
        int current = -1;
        SendMessageW(list, WM_SETREDRAW, FALSE, 0);
        ListBox_ResetContent(list);
        const int total = ComboBox_GetCount(combo);
        for (int i = 0; i < total; ++i) {
            std::wstring label(ComboBox_GetLBTextLen(combo, i) + 1, L'\0');
            ComboBox_GetLBText(combo, i, label.data());
            if (query[0] && !StrStrIW(label.c_str(), query.c_str())) continue;
            int row = ListBox_AddString(list, label.c_str());
            ListBox_SetItemData(list, row, i);
            if (i == selected) current = row;
        }

        RECT box{};
        GetWindowRect(combo, &box);
        int width = box.right - box.left;
        int height = std::clamp(count(), 1, rows) * rowHeight;
        int full = header + height + 2;
        SetWindowPos(popup, nullptr, box.left, above ? box.top - full : box.bottom,
                     width, full, SWP_NOACTIVATE | SWP_NOZORDER);
        MoveWindow(list, 1, header + 1, width - 2, height, FALSE);
        if (current >= 0) ListBox_SetTopIndex(list, std::max(0, current - rows / 2));
        if (query[0] && count()) ListBox_SetCurSel(list, current >= 0 ? current : 0);
        SendMessageW(list, WM_SETREDRAW, TRUE, 0);
        ShowWindow(list, count() ? SW_SHOWNA : SW_HIDE);
        RedrawWindow(popup, nullptr, nullptr, RDW_INVALIDATE | RDW_FRAME | RDW_ALLCHILDREN);
    }

    void show() {
        if (open() || ComboBox_GetCount(combo) <= 0) return;
        RECT box{};
        GetWindowRect(combo, &box);
        HWND owner = GetAncestor(combo, GA_ROOT);
        if (!popup) {
            popup = CreateWindowExW(WS_EX_TOOLWINDOW, L"STATIC", L"模型选择", WS_POPUP | WS_CLIPCHILDREN,
                                    box.left, box.bottom, 0, 0, owner, nullptr, nullptr, nullptr);
            SetWindowSubclass(popup, proc, 1, reinterpret_cast<DWORD_PTR>(this));
            search = CreateWindowExW(0, L"EDIT", L"", WS_CHILD | WS_VISIBLE | ES_AUTOHSCROLL,
                                     0, 0, 0, 0, popup, HMENU(1), nullptr, nullptr);
            SendMessageW(search, EM_SETCUEBANNER, TRUE, reinterpret_cast<LPARAM>(L"输入模型名称搜索"));
            list = CreateWindowExW(0, L"LISTBOX", L"", WS_CHILD | WS_VSCROLL | LBS_OWNERDRAWFIXED |
                                   LBS_HASSTRINGS | LBS_NOINTEGRALHEIGHT,
                                   0, 0, 0, 0, popup, HMENU(2), nullptr, nullptr);
            SetWindowTheme(list, L"Explorer", nullptr);
            for (HWND child : {search, list})
                SetWindowSubclass(child, proc, 1, reinterpret_cast<DWORD_PTR>(this));
        }
        rowHeight = s(combo, FieldMetrics::comboItemHeight);
        header = s(combo, headerHeight);
        MONITORINFO monitor{sizeof(monitor)};
        GetMonitorInfoW(MonitorFromWindow(combo, MONITOR_DEFAULTTONEAREST), &monitor);
        int below = monitor.rcWork.bottom - box.bottom, spaceAbove = box.top - monitor.rcWork.top;
        above = below < header + 8 * rowHeight + 2 && spaceAbove > below;
        rows = std::clamp(((above ? spaceAbove : below) - header - 2) / rowHeight, 1, 8);
        SendMessageW(list, LB_SETITEMHEIGHT, 0, rowHeight);
        SendMessageW(search, WM_SETFONT, reinterpret_cast<WPARAM>(ctrlFont(FValue)), FALSE);
        MoveWindow(search, s(combo, 40), s(combo, 14), box.right - box.left - s(combo, 58), s(combo, 20), FALSE);
        SetWindowTextW(search, L"");
        filter();
        ShowWindow(popup, SW_SHOW);
        SetFocus(search);
        InvalidateRect(combo, nullptr, FALSE);
    }

    void paint(HDC dc) {
        RECT rect{};
        GetClientRect(popup, &rect);
        Canvas canvas(popup, dc, rect, C_SURFACE);
        int width = logicalWidth(popup);
        canvas.roundRect({0, 0, width, logicalHeight(popup)}, 2, C_SURFACE, C_BORDER);
        canvas.fill({1, 1, width - 2, headerHeight - 1}, C_CANVAS);
        canvas.roundRect({8, 7, width - 16, headerHeight - 14}, 5, C_SURFACE, C_ACCENT);
        canvas.ellipse({18, 16, 12, 12}, C_ACCENT_INK);
        canvas.ellipse({20, 18, 8, 8}, C_SURFACE);
        canvas.line({28, 26}, {32, 30}, C_ACCENT_INK, 2);
        if (!count()) canvas.text(L"没有匹配的模型", {12, headerHeight, width - 24, FieldMetrics::comboItemHeight}, FValue, C_MUTED);
    }

    void drawRow(const DRAWITEMSTRUCT& item) {
        if (item.itemID == UINT(-1)) return;
        int index = int(item.itemData);
        bool selected = index == ComboBox_GetCurSel(combo);
        bool hot = (item.itemState & ODS_SELECTED) != 0;
        Canvas canvas(list, item.hDC, item.rcItem, selected ? C_ACCENT_SOFT : hot ? C_CANVAS : C_SURFACE);
        int width = logicalWidth(list);
        std::wstring text(ListBox_GetTextLen(list, item.itemID) + 1, L'\0');
        ListBox_GetText(list, item.itemID, text.data());
        text.pop_back();
        if (selected) canvas.roundRect({4, 4, 3, FieldMetrics::comboItemHeight - 8}, 1.5f, C_ACCENT);
        canvas.text(text, {14, 0, width - 22, FieldMetrics::comboItemHeight}, FValue, selected ? C_ACCENT_INK : C_TEXT);
    }

    LRESULT handle(HWND hwnd, UINT msg, WPARAM wp, LPARAM lp) {
        if (msg == WM_MOUSEWHEEL) {
            int delta = GET_WHEEL_DELTA_WPARAM(wp);
            if (delta && open() && count() > rows) {
                // 首次或换向立即滚一行，后续小增量补足已滚过的这一格。
                if (wheelRemainder * delta < 0) wheelRemainder = 0;
                int travel = std::abs(wheelRemainder) + std::abs(delta);
                int lines = (travel + WHEEL_DELTA - 1) / WHEEL_DELTA - (wheelRemainder != 0);
                int direction = delta > 0 ? 1 : -1;
                wheelRemainder = direction * (travel % WHEEL_DELTA);
                if (!lines) return 0;
                int top = ListBox_GetTopIndex(list);
                int next = std::clamp(top - direction * lines, 0, count() - rows);
                if (next == top) return 0;
                // 只更新首行，再合并绘制列表和滚动条，避开原生列表首次滚动的停顿。
                SendMessageW(list, WM_SETREDRAW, FALSE, 0);
                ListBox_SetTopIndex(list, next);
                SendMessageW(list, WM_SETREDRAW, TRUE, 0);
                RedrawWindow(list, nullptr, nullptr, RDW_INVALIDATE | RDW_FRAME);
            }
            return 0;
        }
        if (hwnd == combo) {
            if (msg == CB_GETDROPPEDSTATE) return open();
            if (msg == CB_SHOWDROPDOWN) {
                if (wp) show(); else close();
                return TRUE;
            }
            if (msg == WM_MOUSEACTIVATE && open()) {
                close();
                return MA_ACTIVATEANDEAT;
            }
            if (msg == WM_LBUTTONDOWN || msg == WM_LBUTTONDBLCLK ||
                (msg == WM_KEYDOWN && (wp == VK_F4 || wp == VK_SPACE)) ||
                (msg == WM_SYSKEYDOWN && wp == VK_DOWN)) {
                if (open()) close(); else show();
                return 0;
            }
            if (msg == WM_CHAR && wp >= 32) {
                show();
                if (open() && wp != VK_SPACE) SendMessageW(search, msg, wp, lp);
                return 0;
            }
            if (msg == CB_RESETCONTENT || msg == WM_SIZE || msg == WM_SHOWWINDOW) close();
        } else if (hwnd == popup) {
            switch (msg) {
            case WM_ACTIVATE:
                if (LOWORD(wp) == WA_INACTIVE) {
                    ShowWindow(popup, SW_HIDE);
                    InvalidateRect(combo, nullptr, FALSE);
                }
                return 0;
            case WM_CLOSE: close(); return 0;
            case WM_COMMAND:
                if (HIWORD(wp) == EN_CHANGE && open()) filter();
                return 0;
            case WM_MEASUREITEM:
                reinterpret_cast<MEASUREITEMSTRUCT*>(lp)->itemHeight = s(combo, FieldMetrics::comboItemHeight);
                return TRUE;
            case WM_DRAWITEM: drawRow(*reinterpret_cast<DRAWITEMSTRUCT*>(lp)); return TRUE;
            case WM_ERASEBKGND: return 1;
            case WM_PAINT: {
                PAINTSTRUCT ps{};
                paint(BeginPaint(popup, &ps));
                EndPaint(popup, &ps);
                return 0;
            }
            case WM_PRINTCLIENT: paint(reinterpret_cast<HDC>(wp)); return 0;
            case WM_CTLCOLOREDIT: case WM_CTLCOLORLISTBOX:
                SetTextColor(reinterpret_cast<HDC>(wp), C_TEXT);
                SetBkColor(reinterpret_cast<HDC>(wp), C_SURFACE);
                SetDCBrushColor(reinterpret_cast<HDC>(wp), C_SURFACE);
                return reinterpret_cast<LRESULT>(GetStockObject(DC_BRUSH));
            case WM_LBUTTONDOWN: SetFocus(search); return 0;
            }
        } else {
            if (msg == WM_KEYDOWN) {
                if (wp == VK_ESCAPE || wp == VK_F4 || wp == VK_TAB) { close(); return 0; }
                int row = ListBox_GetCurSel(list);
                if (wp == VK_RETURN) {
                    if (count()) close(row);
                    return 0;
                }
                if (count() && (wp == VK_DOWN || wp == VK_UP)) {
                    if (row < 0) row = ComboBox_GetCurSel(combo);
                    ListBox_SetCurSel(list, std::clamp(row + (wp == VK_UP ? -1 : 1), 0, count() - 1));
                    return 0;
                }
            }
            if (msg == WM_CHAR && (wp == VK_RETURN || wp == VK_ESCAPE || wp == VK_TAB)) return 0;
            if (hwnd == list) {
                if (msg == WM_MOUSEMOVE || msg == WM_LBUTTONDOWN) {
                    LRESULT hit = SendMessageW(list, LB_ITEMFROMPOINT, 0, lp);
                    if (!HIWORD(hit)) {
                        if (msg == WM_LBUTTONDOWN) { close(LOWORD(hit)); return 0; }
                        if (ListBox_GetCurSel(list) != LOWORD(hit)) ListBox_SetCurSel(list, LOWORD(hit));
                        TRACKMOUSEEVENT track{sizeof(track), TME_LEAVE, list};
                        TrackMouseEvent(&track);
                    }
                    return 0;
                }
                if (msg == WM_MOUSELEAVE) ListBox_SetCurSel(list, -1);
            }
        }
        return DefSubclassProc(hwnd, msg, wp, lp);
    }

    static LRESULT CALLBACK proc(HWND hwnd, UINT msg, WPARAM wp, LPARAM lp, UINT_PTR id, DWORD_PTR data) {
        auto* picker = reinterpret_cast<ModelPicker*>(data);
        if (msg == WM_NCDESTROY) {
            RemoveWindowSubclass(hwnd, proc, id);
            if (hwnd == picker->combo) {
                if (picker->popup) DestroyWindow(picker->popup);
                delete picker;
            } else if (hwnd == picker->popup) picker->popup = nullptr;
            return DefSubclassProc(hwnd, msg, wp, lp);
        }
        return picker->handle(hwnd, msg, wp, lp);
    }
};
} // namespace

void installModelPicker(HWND combo) {
    auto picker = std::make_unique<ModelPicker>();
    picker->combo = combo;
    if (SetWindowSubclass(combo, ModelPicker::proc, 1, reinterpret_cast<DWORD_PTR>(picker.get())))
        picker.release();
}
} // namespace ui::visual
