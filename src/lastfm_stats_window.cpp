//
//  lastfm_stats_window.cpp
//  foo_scrobbler_win
//
//  (c) 2025-2026 by Konstantinos Kyriakopoulos
//

#include "stdafx.h"

#include "util.h"
#include "lastfm_stats.h"

#include <foobar2000/SDK/coreDarkMode.h>
#include <helpers/win32_misc.h>
#include <libPPUI/CListControl-Cells.h>
#include <libPPUI/CListControlOwnerData.h>
#include <libPPUI/DarkMode-CHyperLink.h>

#include <vector>

namespace
{
enum ControlId
{
    IdTabs = 1000,
    IdPeriod,
    IdRefresh,
    IdList,
    IdCredit
};

constexpr DWORD kStyle = WS_OVERLAPPED | WS_CAPTION | WS_SYSMENU | WS_THICKFRAME | WS_CLIPCHILDREN;
constexpr DWORD kExStyle = WS_EX_DLGMODALFRAME | WS_EX_CONTROLPARENT;

class LastfmStatsWindow : public CWindowImpl<LastfmStatsWindow>,
                          private IListControlOwnerDataSource,
                          private IListControlOwnerDataCells
{
  public:
    static inline LastfmStatsWindow* instance = nullptr;

    DECLARE_WND_CLASS_EX(L"{D7126552-2EE5-4562-AAD6-488AF1F21B6F}", CS_HREDRAW | CS_VREDRAW, COLOR_BTNFACE)

    LastfmStatsWindow() : list_(this, this)
    {
    }

    void create(HWND owner)
    {
        RECT rc{0, 0, scale(600), scale(460)};
        ::AdjustWindowRectEx(&rc, kStyle, FALSE, kExStyle);
        minSize_ = {rc.right - rc.left, rc.bottom - rc.top};
        if (Create(owner, rc, L"Last.fm Statistics", kStyle, kExStyle))
            CenterWindow();
    }

    void reload()
    {
        if (!IsWindowVisible() && !::IsIconic(core_api::get_main_window()))
            return;
        const int tab = TabCtrl_GetCurSel(tabs_);
        const int period = static_cast<int>(::SendMessageW(period_, CB_GETCURSEL, 0, 0));
        ::EnableWindow(period_, tab > 0);
        const int rankWidth = tab ? scale(32) : 0;
        if (static_cast<int>(list_.GetSubItemWidth(0)) != rankWidth)
        {
            list_.ResizeColumn(0, rankWidth, false);
            list_.ResizeColumn(1, CListControlHeaderImpl::columnWidthAuto);
        }
        for (std::size_t i = 0; i < 3; ++i)
            list_.SetColumn(i, LASTFM_STATS_TABS[tab][i + 1], UINT32_MAX, false);
        rows_ = lastfmStatsRows(tab, period,
                                []
                                {
                                    if (instance)
                                        instance->reload();
                                });
        list_.ReloadData();
    }

    BEGIN_MSG_MAP(LastfmStatsWindow)
    MESSAGE_HANDLER(WM_CREATE, OnCreate)
    MESSAGE_HANDLER(WM_DESTROY, OnDestroy)
    MESSAGE_HANDLER(WM_ERASEBKGND, OnEraseBkgnd)
    MESSAGE_HANDLER(WM_SIZE, OnSize)
    MESSAGE_HANDLER(WM_GETMINMAXINFO, OnGetMinMaxInfo)
    MESSAGE_HANDLER(WM_ACTIVATE, OnActivate)
    MESSAGE_HANDLER(WM_SETFOCUS, OnSetFocus)
    MESSAGE_HANDLER(WM_CLOSE, OnClose)
    MESSAGE_HANDLER(WM_NOTIFY, OnNotify)
    MESSAGE_HANDLER(WM_COMMAND, OnCommand)
    END_MSG_MAP()

  private:
    LRESULT OnCreate(UINT, WPARAM, LPARAM, BOOL&)
    {
        instance = this;

        tabs_ = addControl(WC_TABCONTROLW, L"", WS_CLIPSIBLINGS, IdTabs);
        for (const auto& tab : LASTFM_STATS_TABS)
        {
            pfc::stringcvt::string_wide_from_utf8 label(tab[0]);
            TCITEMW item{};
            item.mask = TCIF_TEXT;
            item.pszText = const_cast<wchar_t*>(label.get_ptr());
            TabCtrl_InsertItem(tabs_, TabCtrl_GetItemCount(tabs_), &item);
        }
        TabCtrl_SetCurSel(tabs_, 0);

        period_ = addControl(WC_COMBOBOXW, L"", CBS_DROPDOWNLIST | WS_VSCROLL, IdPeriod);
        for (const auto& period : LASTFM_STATS_PERIODS)
            ::SendMessageW(period_, CB_ADDSTRING, 0,
                           reinterpret_cast<LPARAM>(pfc::stringcvt::string_wide_from_utf8(period[1]).get_ptr()));
        ::SendMessageW(period_, CB_SETCURSEL, 0, 0);

        refresh_ = addControl(L"BUTTON", L"Refresh", 0, IdRefresh);

        list_.Create(m_hWnd, nullptr, nullptr, 0, WS_EX_STATICEDGE, IdList);
        list_.SetFont(font_);
        list_.AddColumnEx("", 32, HDF_RIGHT | HDF_FIXEDWIDTH);
        list_.AddColumn("", CListControlHeaderImpl::columnWidthAuto);
        list_.AddColumnEx("", 120, HDF_RIGHT);

        credit_.Create(m_hWnd, nullptr, pfc::stringcvt::string_wide_from_utf8(LASTFM_STATS_CREDIT[0]).get_ptr(),
                       WS_CHILD | WS_VISIBLE | WS_TABSTOP | SS_RIGHT, 0, IdCredit);
        credit_.SetHyperLink(pfc::stringcvt::string_wide_from_utf8(LASTFM_STATS_CREDIT[1]).get_ptr());

        ::EnumChildWindows(m_hWnd, setChildFont, reinterpret_cast<LPARAM>(font_.m_hFont));
        ::SetWindowPos(tabs_, HWND_BOTTOM, 0, 0, 0, 0, SWP_NOMOVE | SWP_NOSIZE | SWP_NOACTIVATE);
        dark_.AddDialogWithControls(m_hWnd);
        modeless_.Set(m_hWnd);

        RECT rc{};
        GetClientRect(&rc);
        layout(rc.right - rc.left, rc.bottom - rc.top);
        return 0;
    }

    LRESULT OnDestroy(UINT, WPARAM, LPARAM, BOOL&)
    {
        modeless_.Set(nullptr);
        return 0;
    }

    void OnFinalMessage(HWND) override
    {
        instance = nullptr;
        delete this;
    }

    LRESULT OnEraseBkgnd(UINT, WPARAM wp, LPARAM, BOOL&)
    {
        RECT rc{};
        GetClientRect(&rc);
        ::FillRect(reinterpret_cast<HDC>(wp), &rc,
                   reinterpret_cast<HBRUSH>(SendMessage(WM_CTLCOLORDLG, wp, reinterpret_cast<LPARAM>(m_hWnd))));
        return TRUE;
    }

    LRESULT OnSize(UINT, WPARAM, LPARAM lp, BOOL&)
    {
        layout(LOWORD(lp), HIWORD(lp));
        return 0;
    }

    LRESULT OnGetMinMaxInfo(UINT, WPARAM, LPARAM lp, BOOL&)
    {
        reinterpret_cast<MINMAXINFO*>(lp)->ptMinTrackSize = minSize_;
        return 0;
    }

    LRESULT OnActivate(UINT, WPARAM wp, LPARAM, BOOL& handled)
    {
        if (LOWORD(wp) != WA_INACTIVE)
            reload();
        handled = FALSE;
        return 0;
    }

    LRESULT OnSetFocus(UINT, WPARAM, LPARAM, BOOL&)
    {
        list_.SetFocus();
        return 0;
    }

    LRESULT OnClose(UINT, WPARAM, LPARAM, BOOL&)
    {
        lastfmStatsClear();
        ShowWindow(SW_HIDE);
        return 0;
    }

    LRESULT OnNotify(UINT, WPARAM, LPARAM lp, BOOL&)
    {
        const auto* nm = reinterpret_cast<NMHDR*>(lp);
        if (nm->idFrom == IdTabs && nm->code == TCN_SELCHANGE)
            reload();
        return 0;
    }

    LRESULT OnCommand(UINT, WPARAM wp, LPARAM, BOOL&)
    {
        switch (LOWORD(wp))
        {
        case IdPeriod:
            if (HIWORD(wp) == CBN_SELCHANGE)
                reload();
            break;
        case IdRefresh:
            lastfmStatsClear();
            reload();
            break;
        case IDCANCEL:
            PostMessage(WM_CLOSE);
            break;
        }
        return 0;
    }

    static BOOL CALLBACK setChildFont(HWND wnd, LPARAM fontData)
    {
        ::SendMessageW(wnd, WM_SETFONT, static_cast<WPARAM>(fontData), TRUE);
        return TRUE;
    }

    HWND addControl(const wchar_t* className, const wchar_t* text, DWORD style, int id)
    {
        return ::CreateWindowExW(0, className, text, WS_CHILD | WS_VISIBLE | WS_TABSTOP | style, 0, 0, 0, 0, m_hWnd,
                                 reinterpret_cast<HMENU>(static_cast<INT_PTR>(id)), core_api::get_my_instance(),
                                 nullptr);
    }

    int scale(int value) const
    {
        return MulDiv(value, list_.GetDPI().cx, 96);
    }

    void layout(int width, int height)
    {
        const int margin = scale(12);
        const int gap = scale(8);
        SIZE credit{};
        credit_.GetIdealSize(credit);
        const int creditTop = height - margin - credit.cy;
        credit_.MoveWindow(margin, creditTop, width - 2 * margin, credit.cy);

        RECT rc{margin, margin, width - margin, creditTop - gap};
        ::MoveWindow(tabs_, rc.left, rc.top, rc.right - rc.left, rc.bottom - rc.top, TRUE);
        TabCtrl_AdjustRect(tabs_, FALSE, &rc);
        ::InflateRect(&rc, -gap, -gap);

        ::MoveWindow(period_, rc.left, rc.top, scale(140), scale(200), TRUE);
        RECT field{};
        ::GetWindowRect(period_, &field);
        const int rowHeight = field.bottom - field.top;
        ::MoveWindow(refresh_, rc.left + scale(140) + gap, rc.top, scale(80), rowHeight, TRUE);
        list_.MoveWindow(rc.left, rc.top + rowHeight + gap, rc.right - rc.left, rc.bottom - rc.top - rowHeight - gap);
    }

    size_t listGetItemCount(ctx_t) override
    {
        return rows_.size();
    }

    pfc::string8 listGetSubItemText(ctx_t, size_t item, size_t subItem) override
    {
        const LastfmStatsRow& row = rows_[item];
        return (subItem == 0 ? row.rank : subItem == 1 ? row.text : row.value).c_str();
    }

    bool listCanSelectItem(ctx_t, size_t) override
    {
        return false;
    }

    void listSubItemClicked(ctx_t, size_t item, size_t) override
    {
        if (item < rows_.size() && rows_[item].url.starts_with("https://"))
            foo_scrobbler::util::openBrowserUrl(rows_[item].url);
    }

    CListControl::cellType_t listCellType(cellsCtx_t, size_t item, size_t subItem) override
    {
        if (subItem == 1 && !rows_[item].url.empty())
            return &PFC_SINGLETON(CListCell_Hyperlink);
        return &PFC_SINGLETON(CListCell_Text);
    }

    std::vector<LastfmStatsRow> rows_;
    CListControlOwnerDataCells list_;
    DarkMode::CHyperLink credit_;
    CFont font_{AtlCreateControlFont()};
    HWND tabs_ = nullptr;
    HWND period_ = nullptr;
    HWND refresh_ = nullptr;
    POINT minSize_{};
    CModelessDialogEntry modeless_;
    fb2k::CCoreDarkModeHooks dark_;
};
} // namespace

void lastfmShowStatsWindow()
{
    if (!LastfmStatsWindow::instance)
        (new LastfmStatsWindow())->create(core_api::get_main_window());
    if (LastfmStatsWindow* window = LastfmStatsWindow::instance)
    {
        lastfmStatsClear();
        window->ShowWindow(SW_SHOW);
        ::SetForegroundWindow(*window);
        window->reload();
    }
}
