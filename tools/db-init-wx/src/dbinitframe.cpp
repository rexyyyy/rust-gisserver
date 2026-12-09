#include "dbinitframe.h"

#include <wx/dcbuffer.h>
#include <wx/dirdlg.h>
#include <wx/filename.h>
#include <wx/spinctrl.h>
#include <wx/stdpaths.h>
#include <wx/timer.h>

#include <algorithm>
#include <cmath>
#include <cstdio>
#include <string>

namespace {

const wxColour kPrimaryDark(0x00, 0x97, 0xA7);
const wxColour kText(0x21, 0x21, 0x21);
const wxColour kText2(0x75, 0x75, 0x75);
const wxColour kError(0xC6, 0x28, 0x28);
const wxColour kErrorBg(0xFF, 0xCD, 0xD2);
const wxColour kWarn(0xE6, 0x51, 0x00);
const wxColour kWarnBg(0xFF, 0xE0, 0xB2);
const wxColour kPartWarn(0xF5, 0x7F, 0x17);
const wxColour kPartBg(0xFF, 0xF9, 0xC4);
const wxColour kOk(0x2E, 0x7D, 0x32);
const wxColour kOkBg(0xC8, 0xE6, 0xC9);
const wxColour kIdle(0x61, 0x61, 0x61);
const wxColour kIdleBg(0xEC, 0xEF, 0xF1);
const wxColour kLogBg(0xF4, 0xF6, 0xF8);

inline wxString U8(const std::string& text)
{
    return wxString::FromUTF8(text.c_str());
}

inline wxString U8(const char* text)
{
    return wxString::FromUTF8(text);
}

// Circular countdown indicator: a grey track plus a shrinking teal arc with
// the remaining seconds in the middle.
class CountdownRingPanel : public wxPanel
{
public:
    explicit CountdownRingPanel(wxWindow* parent)
        : wxPanel(parent, wxID_ANY, wxDefaultPosition, wxSize(76, 76))
    {
        SetBackgroundColour(*wxWHITE);
        SetBackgroundStyle(wxBG_STYLE_PAINT);
        Bind(wxEVT_PAINT, &CountdownRingPanel::OnPaint, this);
    }

    void SetProgress(int total, int remaining)
    {
        m_total = total > 0 ? total : 1;
        m_remaining = remaining;
        Refresh();
    }

private:
    void OnPaint(wxPaintEvent&)
    {
        wxAutoBufferedPaintDC dc(this);
        dc.SetBackground(wxBrush(GetBackgroundColour()));
        dc.Clear();

        int width = 0;
        int height = 0;
        GetClientSize(&width, &height);
        const int size = std::min(width, height);
        const int radius = (size - 14) / 2;
        const int cx = width / 2;
        const int cy = height / 2;

        dc.SetBrush(*wxTRANSPARENT_BRUSH);
        dc.SetPen(wxPen(wxColour(0xE0, 0xE0, 0xE0), 7));
        dc.DrawCircle(cx, cy, radius);

        const double fraction =
            static_cast<double>(m_remaining) / static_cast<double>(m_total);
        if (fraction >= 0.999) {
            dc.SetPen(wxPen(kPrimaryDark, 7));
            dc.DrawCircle(cx, cy, radius);
        } else if (fraction > 0.001) {
            constexpr double kPi = 3.14159265358979323846;
            const double start = -kPi / 2.0;
            const double end = start + 2.0 * kPi * fraction;
            const int sx = cx + static_cast<int>(radius * std::cos(start));
            const int sy = cy + static_cast<int>(radius * std::sin(start));
            const int ex = cx + static_cast<int>(radius * std::cos(end));
            const int ey = cy + static_cast<int>(radius * std::sin(end));
            dc.SetPen(wxPen(kPrimaryDark, 7));
            dc.DrawArc(sx, sy, ex, ey, cx, cy);
        }

        const wxString number = wxString::Format("%d", m_remaining);
        dc.SetFont(wxFont(wxFontInfo(18).Bold()));
        dc.SetTextForeground(kPrimaryDark);
        const wxSize extent = dc.GetTextExtent(number);
        dc.DrawText(number, cx - extent.x / 2, cy - extent.y / 2);
    }

    int m_total = 3;
    int m_remaining = 3;
};

// Success dialog with a ring countdown that closes itself after three seconds.
class CountdownDialog : public wxDialog
{
public:
    CountdownDialog(wxWindow* parent, bool updated)
        : wxDialog(parent, wxID_ANY, U8("操作完成"), wxDefaultPosition,
                   wxSize(500, 290), wxDEFAULT_DIALOG_STYLE),
          m_timer(this)
    {
        SetBackgroundColour(*wxWHITE);

        auto* root = new wxBoxSizer(wxVERTICAL);

        auto* titleRow = new wxBoxSizer(wxHORIZONTAL);
        m_ring = new CountdownRingPanel(this);
        titleRow->Add(m_ring, 0, wxALIGN_CENTER_VERTICAL | wxRIGHT, 16);

        auto* titleCol = new wxBoxSizer(wxVERTICAL);
        auto* title = new wxStaticText(
            this, wxID_ANY,
            updated ? U8("✔ 数据库更新成功") : U8("✔ 数据库初始化成功"));
        title->SetFont(wxFont(wxFontInfo(15).Bold()));
        title->SetForegroundColour(kOk);
        titleCol->Add(title, 0, wxBOTTOM, 4);

        m_subtitle = new wxStaticText(
            this, wxID_ANY,
            wxString::Format(U8("%d 秒后自动关闭，可随时点“立即关闭”。"),
                             m_total));
        m_subtitle->SetForegroundColour(kText2);
        titleCol->Add(m_subtitle, 0);

        titleRow->Add(titleCol, 1, wxALIGN_CENTER_VERTICAL);
        root->Add(titleRow, 0, wxEXPAND | wxLEFT | wxRIGHT | wxTOP, 24);

        auto* hintPanel = new wxPanel(this);
        hintPanel->SetBackgroundColour(wxColour(0xE8, 0xF5, 0xE9));
        auto* hint = new wxStaticText(
            hintPanel, wxID_ANY,
            U8("下一步：\n"
               "① 关闭本工具，双击 rust-gisserver_Setup.exe 安装服务\n"
               "② 安装完成后，核对 run-env\\.env 中的 "
               "MANAGER_DB_HOST / PORT / USER / PASSWORD 是否正确\n"
               "③ 启动服务：访问 http://127.0.0.1:8080 测试"));
        hint->SetForegroundColour(kOk);
        auto* hintSizer = new wxBoxSizer(wxVERTICAL);
        hintSizer->Add(hint, 1, wxEXPAND | wxALL, 12);
        hintPanel->SetSizer(hintSizer);
        root->Add(hintPanel, 1, wxEXPAND | wxLEFT | wxRIGHT | wxTOP, 24);

        auto* buttonRow = new wxBoxSizer(wxHORIZONTAL);
        buttonRow->AddStretchSpacer(1);
        auto* closeButton = new wxButton(this, wxID_OK, U8("立即关闭"));
        buttonRow->Add(closeButton, 0);
        root->Add(buttonRow, 0, wxEXPAND | wxALL, 16);

        SetSizer(root);
        CentreOnParent();

        m_ring->SetProgress(m_total, m_remaining);
        m_timer.Bind(wxEVT_TIMER, &CountdownDialog::OnTick, this);
        m_timer.Start(1000);
    }

private:
    void OnTick(wxTimerEvent&)
    {
        if (--m_remaining <= 0) {
            m_timer.Stop();
            EndModal(wxID_OK);
            return;
        }
        m_ring->SetProgress(m_total, m_remaining);
        m_subtitle->SetLabel(
            wxString::Format(U8("%d 秒后自动关闭，可随时点“立即关闭”。"),
                             m_remaining));
        Layout();
    }

    CountdownRingPanel* m_ring = nullptr;
    wxTimer m_timer;
    wxStaticText* m_subtitle = nullptr;
    int m_total = 3;
    int m_remaining = 3;
};

} // namespace

DbInitFrame::DbInitFrame()
    : wxFrame(nullptr, wxID_ANY, U8("rust-gisserver 数据库初始化工具"),
              wxDefaultPosition, wxSize(800, 840))
{
    SetMinSize(wxSize(760, 720));
    SetBackgroundColour(*wxWHITE);
    BuildUi();
    Centre();

    const wxString defaultDir = FindScriptDir();
    if (!defaultDir.IsEmpty()) {
        m_scriptDir->SetValue(defaultDir);
    }
}

void DbInitFrame::BuildUi()
{
    auto* panel = new wxPanel(this);
    panel->SetBackgroundColour(*wxWHITE);

    auto* root = new wxBoxSizer(wxVERTICAL);

    // ---- Header banner ----
    auto* header = new wxPanel(panel);
    header->SetBackgroundColour(kPrimaryDark);
    auto* headerSizer = new wxBoxSizer(wxVERTICAL);
    auto* title = new wxStaticText(header, wxID_ANY,
                                   U8("rust-gisserver 数据库初始化"));
    title->SetFont(wxFont(wxFontInfo(16).Bold()));
    title->SetForegroundColour(*wxWHITE);
    headerSizer->Add(title, 0, wxBOTTOM, 6);
    auto* subtitle = new wxStaticText(
        header, wxID_ANY,
        U8("运行安装程序之前，先用本工具建库并导入初始数据。"
           "请先安装 PostgreSQL 16 + PostGIS。工具通过 libpqxx 直连数据库执行 SQL，"
           "不依赖 PowerShell 或 psql.exe。"));
    subtitle->SetForegroundColour(wxColour(0xE0, 0xF7, 0xFA));
    subtitle->Wrap(720);
    headerSizer->Add(subtitle, 0, wxEXPAND);
    auto* headerPadding = new wxBoxSizer(wxVERTICAL);
    headerPadding->Add(headerSizer, 1, wxEXPAND | wxALL, 16);
    header->SetSizer(headerPadding);
    root->Add(header, 0, wxEXPAND | wxLEFT | wxRIGHT | wxTOP, 16);

    // ---- Connection form ----
    auto* formBox = new wxStaticBoxSizer(wxVERTICAL, panel, U8("数据库连接"));
    auto* grid = new wxFlexGridSizer(2, 10, 12);
    grid->AddGrowableCol(1, 1);

    auto addRow = [&](const wxString& label, wxWindow* control) {
        auto* text = new wxStaticText(panel, wxID_ANY, label);
        grid->Add(text, 0, wxALIGN_RIGHT | wxALIGN_CENTER_VERTICAL);
        grid->Add(control, 1, wxEXPAND);
    };

    m_host = new wxTextCtrl(panel, wxID_ANY, "127.0.0.1");
    m_port = new wxSpinCtrl(panel, wxID_ANY, wxEmptyString, wxDefaultPosition,
                            wxDefaultSize, wxSP_ARROW_KEYS, 1, 65535, 5432);
    m_user = new wxTextCtrl(panel, wxID_ANY, "postgres");
    m_password = new wxTextCtrl(panel, wxID_ANY, "123456", wxDefaultPosition,
                                wxDefaultSize, wxTE_PASSWORD);
    m_database = new wxTextCtrl(panel, wxID_ANY, "mapserver-manager");

    m_showPassword = new wxCheckBox(panel, wxID_ANY, U8("显示密码"));
    m_passwordRow = new wxBoxSizer(wxHORIZONTAL);
    m_passwordRow->Add(m_password, 1, wxEXPAND | wxRIGHT, 8);
    m_passwordRow->Add(m_showPassword, 0, wxALIGN_CENTER_VERTICAL);

    addRow(U8("主机 IP / 地址:"), m_host);
    addRow(U8("端口:"), m_port);
    addRow(U8("用户名:"), m_user);
    {
        auto* text = new wxStaticText(panel, wxID_ANY, U8("密码:"));
        grid->Add(text, 0, wxALIGN_RIGHT | wxALIGN_CENTER_VERTICAL);
        grid->Add(m_passwordRow, 1, wxEXPAND);
    }
    addRow(U8("数据库名:"), m_database);

    formBox->Add(grid, 0, wxEXPAND | wxALL, 12);
    root->Add(formBox, 0, wxEXPAND | wxLEFT | wxRIGHT | wxTOP, 16);

    // ---- Initialization state ----
    auto* stateBox = new wxStaticBoxSizer(wxHORIZONTAL, panel, U8("初始化状态"));
    m_badgePanel = new wxPanel(panel);
    m_badge = new wxStaticText(m_badgePanel, wxID_ANY, U8("未检测"));
    m_badge->SetFont(wxFont(wxFontInfo(10).Bold()));
    auto* badgeSizer = new wxBoxSizer(wxHORIZONTAL);
    badgeSizer->Add(m_badge, 1, wxALIGN_CENTER_VERTICAL | wxALL, 6);
    m_badgePanel->SetSizer(badgeSizer);
    stateBox->Add(m_badgePanel, 0, wxALIGN_CENTER_VERTICAL | wxLEFT | wxTOP | wxBOTTOM, 8);

    m_checkBtn = new wxButton(panel, wxID_ANY, U8("检测状态"));
    stateBox->Add(m_checkBtn, 0, wxALIGN_CENTER_VERTICAL | wxLEFT | wxRIGHT, 10);

    auto* stateHint = new wxStaticText(
        panel, wxID_ANY,
        U8("已初始化的数据库不会重复初始化，只能进入更新模式。"));
    stateHint->SetForegroundColour(kText2);
    stateBox->Add(stateHint, 1, wxALIGN_CENTER_VERTICAL | wxRIGHT, 10);

    root->Add(stateBox, 0, wxEXPAND | wxLEFT | wxRIGHT | wxTOP, 16);

    // ---- Scripts ----
    auto* scriptBox = new wxStaticBoxSizer(wxVERTICAL, panel, U8("初始数据脚本"));
    auto* dirRow = new wxBoxSizer(wxHORIZONTAL);
    m_scriptDir = new wxTextCtrl(panel, wxID_ANY, wxEmptyString);
    m_browseBtn = new wxButton(panel, wxID_ANY, U8("浏览..."));
    dirRow->Add(m_scriptDir, 1, wxEXPAND | wxRIGHT, 8);
    dirRow->Add(m_browseBtn, 0, wxALIGN_CENTER_VERTICAL);
    scriptBox->Add(dirRow, 0, wxEXPAND | wxALL, 10);

    auto* langRow = new wxBoxSizer(wxHORIZONTAL);
    auto* langLabel = new wxStaticText(panel, wxID_ANY, U8("初始数据语言:"));
    langLabel->SetForegroundColour(kText);
    m_language = new wxChoice(panel, wxID_ANY);
    m_language->Append(U8("中文 (zh_CN)"));
    m_language->Append(U8("英文 (en_US)"));
    m_language->SetSelection(0);
    langRow->Add(langLabel, 0, wxALIGN_CENTER_VERTICAL | wxRIGHT, 8);
    langRow->Add(m_language, 0, wxALIGN_CENTER_VERTICAL);
    scriptBox->Add(langRow, 0, wxLEFT | wxRIGHT | wxBOTTOM, 10);

    root->Add(scriptBox, 0, wxEXPAND | wxLEFT | wxRIGHT | wxTOP, 16);

    // ---- Actions ----
    auto* buttonRow = new wxBoxSizer(wxHORIZONTAL);
    m_testBtn = new wxButton(panel, wxID_ANY, U8("测试连接"));
    m_initBtn = new wxButton(panel, wxID_ANY, U8("初始化数据库"));
    m_initBtn->SetFont(wxFont(wxFontInfo(10).Bold()));
    auto* quitBtn = new wxButton(panel, wxID_ANY, U8("退出"));

    m_status = new wxStaticText(panel, wxID_ANY, U8("就绪"));
    m_status->SetForegroundColour(kText2);

    buttonRow->Add(m_testBtn, 0, wxRIGHT, 8);
    buttonRow->Add(m_initBtn, 0, wxRIGHT, 14);
    buttonRow->Add(m_status, 1, wxALIGN_CENTER_VERTICAL | wxRIGHT, 12);
    buttonRow->Add(quitBtn, 0);
    root->Add(buttonRow, 0, wxEXPAND | wxLEFT | wxRIGHT | wxTOP, 16);

    // ---- Log ----
    auto* logBox = new wxStaticBoxSizer(wxVERTICAL, panel, U8("执行日志"));
    m_log = new wxTextCtrl(panel, wxID_ANY, wxEmptyString, wxDefaultPosition,
                           wxDefaultSize, wxTE_MULTILINE | wxTE_READONLY |
                                             wxTE_DONTWRAP);
    m_log->SetBackgroundColour(kLogBg);
    m_log->SetFont(wxFont(wxFontInfo(9).FaceName("Consolas")));
    logBox->Add(m_log, 1, wxEXPAND | wxALL, 10);
    root->Add(logBox, 1, wxEXPAND | wxALL, 16);

    panel->SetSizer(root);
    auto* frameSizer = new wxBoxSizer(wxVERTICAL);
    frameSizer->Add(panel, 1, wxEXPAND);
    SetSizer(frameSizer);

    m_testBtn->Bind(wxEVT_BUTTON, &DbInitFrame::OnTestConnection, this);
    m_checkBtn->Bind(wxEVT_BUTTON, &DbInitFrame::OnCheckState, this);
    m_initBtn->Bind(wxEVT_BUTTON, &DbInitFrame::OnInitialize, this);
    m_browseBtn->Bind(wxEVT_BUTTON, &DbInitFrame::OnBrowseScriptDir, this);
    quitBtn->Bind(wxEVT_BUTTON, &DbInitFrame::OnQuit, this);
    m_showPassword->Bind(wxEVT_CHECKBOX, &DbInitFrame::OnToggleShowPassword,
                         this);
    Bind(wxEVT_CLOSE_WINDOW, &DbInitFrame::OnClose, this);

    SetBadge(U8("未检测"), kIdleBg, kIdle);
    m_host->SetFocus();
}

void DbInitFrame::AppendLog(const wxString& text)
{
    if (text.IsEmpty()) {
        return;
    }
    const wxDateTime now = wxDateTime::Now();
    m_log->AppendText(wxString::Format("[%02d:%02d:%02d] %s\n", now.GetHour(),
                                       now.GetMinute(), now.GetSecond(), text));
    m_log->ShowPosition(m_log->GetLastPosition());
    // Keep the window painting while a long script runs.
    wxYield();
}

void DbInitFrame::SetBusy(bool busy)
{
    m_busy = busy;

    m_testBtn->Enable(!busy);
    m_checkBtn->Enable(!busy);
    m_initBtn->Enable(!busy);
    m_browseBtn->Enable(!busy);
    m_showPassword->Enable(!busy);
    m_host->Enable(!busy);
    m_port->Enable(!busy);
    m_user->Enable(!busy);
    m_password->Enable(!busy);
    m_database->Enable(!busy);
    m_scriptDir->Enable(!busy);
    m_language->Enable(!busy);

    if (busy) {
        wxBeginBusyCursor();
    } else {
        wxEndBusyCursor();
    }
}

void DbInitFrame::SetBadge(const wxString& text, const wxColour& background,
                           const wxColour& foreground)
{
    m_badge->SetLabel(text);
    m_badge->SetForegroundColour(foreground);
    m_badge->SetBackgroundColour(background);
    m_badgePanel->SetBackgroundColour(background);
    m_badgePanel->Refresh();
    m_badge->Refresh();
    Layout();
}

wxString DbInitFrame::FindScriptDir() const
{
    // Delivery layout: rgs-db-init.exe sits next to Setup.exe with the SQL
    // scripts in a "sql" subdirectory. Also accept "sqls" (legacy) and loose
    // scripts directly in the exe directory.
    wxFileName executable(wxStandardPaths::Get().GetExecutablePath());
    const wxString dir = executable.GetPath();
    const wxString separator = wxFILE_SEP_PATH;
    const wxString candidates[] = {
        dir + separator + "sql",
        dir + separator + "sqls",
        dir,
        dir + separator + ".." + separator + "sql",
        dir + separator + ".." + separator + "sqls"};

    for (const wxString& candidate : candidates) {
        if (wxFileName(candidate, "system.sql").FileExists()) {
            return candidate;
        }
    }
    return wxString();
}

wxString DbInitFrame::ScriptPath(const wxString& fileName) const
{
    return wxFileName(m_scriptDir->GetValue().Trim(), fileName).GetFullPath();
}

rgs::DbState DbInitFrame::DetectAndShowState(bool verbose, bool* ok)
{
    rgs::PgRunner runner(std::string(m_host->GetValue().Trim().utf8_string()),
                         m_port->GetValue(),
                         std::string(m_user->GetValue().Trim().utf8_string()),
                         std::string(m_password->GetValue().utf8_string()),
                         std::string(m_database->GetValue().Trim().utf8_string()));

    std::string error;
    std::string detail;
    const rgs::DbState state = runner.checkState(&detail, &error);
    runner.close();

    if (!error.empty()) {
        if (ok != nullptr) {
            *ok = false;
        }
        SetBadge(U8("连接失败"), kErrorBg, kError);
        m_initBtn->SetLabel(U8("初始化数据库"));
        AppendLog(U8("[状态检测失败] ") + U8(error));
        m_status->SetLabel(U8("状态检测失败，请检查连接参数。"));
        return state;
    }
    if (ok != nullptr) {
        *ok = true;
    }

    switch (state) {
    case rgs::DbState::DbMissing:
        SetBadge(U8("库不存在 · 可初始化"), kWarnBg, kWarn);
        m_initBtn->SetLabel(U8("初始化数据库"));
        break;
    case rgs::DbState::Fresh:
        SetBadge(U8("未初始化"), kWarnBg, kWarn);
        m_initBtn->SetLabel(U8("初始化数据库"));
        break;
    case rgs::DbState::PartiallyInitialized:
        SetBadge(U8("部分初始化"), kPartBg, kPartWarn);
        m_initBtn->SetLabel(U8("继续初始化"));
        break;
    case rgs::DbState::Initialized:
        SetBadge(U8("已初始化 · 仅可更新"), kOkBg, kOk);
        m_initBtn->SetLabel(U8("更新数据库"));
        break;
    }

    if (verbose) {
        AppendLog(U8("[状态] ") + U8(detail));
    }
    return state;
}

void DbInitFrame::OnTestConnection(wxCommandEvent&)
{
    SetBusy(true);
    m_status->SetLabel(U8("连接中..."));
    AppendLog(U8("=== 测试连接 ==="));
    AppendLog(wxString::Format(U8("目标: %s:%d / %s"),
                               m_host->GetValue().Trim(), m_port->GetValue(),
                               m_user->GetValue().Trim()));

    rgs::PgRunner runner(std::string(m_host->GetValue().Trim().utf8_string()),
                         m_port->GetValue(),
                         std::string(m_user->GetValue().Trim().utf8_string()),
                         std::string(m_password->GetValue().utf8_string()),
                         std::string(m_database->GetValue().Trim().utf8_string()));

    std::string error;
    const bool connected = runner.connectTo("postgres", &error);
    runner.close();

    if (!connected) {
        SetBusy(false);
        SetBadge(U8("连接失败"), kErrorBg, kError);
        m_status->SetLabel(U8("连接失败。"));
        AppendLog(U8("[失败] ") + U8(error));
        wxMessageBox(U8("无法连接数据库：\n") + U8(error), U8("连接失败"),
                     wxOK | wxICON_ERROR, this);
        return;
    }

    AppendLog(U8("[完成] 连接成功。"));
    DetectAndShowState(true);
    m_status->SetLabel(U8("连接成功，已刷新初始化状态。"));
    SetBusy(false);

    wxMessageBox(wxString::Format(
                     U8("成功连接 PostgreSQL (%s:%d)。\n\n"
                        "初始化状态徽章已刷新，请检查状态后点击“初始化数据库”。"),
                     m_host->GetValue().Trim(), m_port->GetValue()),
                 U8("连接成功"), wxOK | wxICON_INFORMATION, this);
}

void DbInitFrame::OnCheckState(wxCommandEvent&)
{
    SetBusy(true);
    m_status->SetLabel(U8("正在检测初始化状态..."));
    AppendLog(U8("=== 检测初始化状态 ==="));

    bool ok = false;
    DetectAndShowState(true, &ok);

    m_status->SetLabel(U8("状态检测完成。"));
    SetBusy(false);

    if (!ok) {
        wxMessageBox(
            U8("无法连接数据库以检测初始化状态。\n\n"
               "请检查主机 IP、端口、用户名、密码，然后点击“测试连接”。"),
            U8("状态检测失败"), wxOK | wxICON_WARNING, this);
    }
}

void DbInitFrame::OnInitialize(wxCommandEvent&)
{
    const wxString scriptDir = m_scriptDir->GetValue().Trim();
    const bool useEnglish = (m_language->GetSelection() == 1);
    const wxString systemFile =
        useEnglish ? "system.en_US.sql" : "system.sql";
    const wxString mapFile = useEnglish ? "map.en_US.sql" : "map.sql";

    if (!wxFileExists(ScriptPath(systemFile)) ||
        !wxFileExists(ScriptPath(mapFile))) {
        wxMessageBox(wxString::Format(
                         U8("在 %s 下找不到 %s 或 %s。\n"
                            "请点击“浏览...”指定 SQL 脚本目录。"),
                         scriptDir, systemFile, mapFile),
                     U8("脚本缺失"), wxOK | wxICON_WARNING, this);
        return;
    }

    SetBusy(true);
    m_status->SetLabel(U8("正在检测初始化状态..."));
    bool stateOk = false;
    const rgs::DbState state = DetectAndShowState(true, &stateOk);
    if (!stateOk) {
        SetBusy(false);
        wxMessageBox(
            U8("无法连接数据库，初始化已中止。\n\n"
               "请检查主机 IP、端口、用户名、密码，然后点击“测试连接”确认。"),
            U8("连接失败"), wxOK | wxICON_ERROR, this);
        return;
    }

    const bool initialized = (state == rgs::DbState::Initialized);
    bool proceed = false;
    if (initialized) {
        const int answer = wxMessageBox(
            wxString::Format(
                U8("目标数据库已初始化，将进入【更新模式】：\n\n"
                   "· 不建库、不清空任何已有数据\n"
                   "· 幂等重跑 %s 与 %s（用于结构/字典升级）\n"
                   "· 已有业务数据不受影响\n\n"
                   "是否继续？"),
                systemFile, mapFile),
            U8("更新模式确认"), wxYES_NO | wxNO_DEFAULT | wxICON_QUESTION, this);
        proceed = (answer == wxYES);
    } else {
        const int answer = wxMessageBox(
            wxString::Format(
                U8("将对 %s:%d 上的数据库“%s”建库并导入初始数据。\n"
                   "脚本幂等，已有数据不会被清空。是否继续？"),
                m_host->GetValue().Trim(), m_port->GetValue(),
                m_database->GetValue().Trim()),
            U8("确认初始化"), wxYES_NO | wxNO_DEFAULT | wxICON_QUESTION, this);
        proceed = (answer == wxYES);
    }
    if (!proceed) {
        SetBusy(false);
        return;
    }

    AppendLog(wxString::Format(U8("=== %s ==="),
                               initialized ? U8("更新数据库")
                                           : U8("初始化数据库")));
    AppendLog(U8("SQL 目录: ") + scriptDir);

    rgs::PgRunner runner(std::string(m_host->GetValue().Trim().utf8_string()),
                         m_port->GetValue(),
                         std::string(m_user->GetValue().Trim().utf8_string()),
                         std::string(m_password->GetValue().utf8_string()),
                         std::string(m_database->GetValue().Trim().utf8_string()));

    m_status->SetLabel(initialized ? U8("更新中...") : U8("初始化中..."));

    const rgs::LogFn logFn = [this](const std::string& line) {
        AppendLog(U8(line));
    };

    std::string error;
    bool ok = runner.ensureDatabase(logFn, &error, !initialized);
    if (ok) {
        int count = 0;
        ok = runner.executeFile(std::wstring(ScriptPath(systemFile).wc_str()),
                                logFn, &error, &count);
    }
    if (ok) {
        int count = 0;
        ok = runner.executeFile(std::wstring(ScriptPath(mapFile).wc_str()),
                                logFn, &error, &count);
    }
    if (ok) {
        ok = runner.verify(logFn, &error);
    }
    runner.close();
    SetBusy(false);

    if (!ok) {
        SetBadge(U8("执行失败"), kErrorBg, kError);
        m_status->SetLabel(initialized ? U8("更新失败。") : U8("初始化失败。"));
        AppendLog(U8("[失败] ") + U8(error));
        wxMessageBox(U8(error) + U8("\n\n详细原因见执行日志。"
                                    "脚本幂等，修完可直接重跑。"),
                     U8("执行失败"), wxOK | wxICON_ERROR, this);
        return;
    }

    // Refresh the badge after a successful run.
    DetectAndShowState(false);
    WriteDbConf();

    m_status->SetLabel(initialized ? U8("更新完成。") : U8("初始化完成。"));
    AppendLog(U8("[完成] ") +
              (initialized ? U8("数据库更新成功。") : U8("数据库初始化成功。")));

    ShowCountdownDialog(initialized);
}

void DbInitFrame::OnBrowseScriptDir(wxCommandEvent&)
{
    const wxString current = m_scriptDir->GetValue().Trim();
    wxDirDialog dialog(this, U8("选择 SQL 脚本目录"),
                       current.IsEmpty() ? wxGetCwd() : current,
                       wxDD_DEFAULT_STYLE | wxDD_DIR_MUST_EXIST);
    if (dialog.ShowModal() == wxID_OK) {
        m_scriptDir->SetValue(dialog.GetPath());
    }
}

void DbInitFrame::OnToggleShowPassword(wxCommandEvent&)
{
    const bool show = m_showPassword->GetValue();
    const wxString value = m_password->GetValue();

    m_passwordRow->Detach(m_password);
    m_password->Destroy();

    const long style = show ? 0 : wxTE_PASSWORD;
    m_password = new wxTextCtrl(m_passwordRow->GetContainingWindow(), wxID_ANY,
                                value, wxDefaultPosition, wxDefaultSize, style);
    m_passwordRow->Insert(0, m_password, 1, wxEXPAND | wxRIGHT, 8);
    Layout();
    m_password->SetFocus();
    m_password->SetInsertionPointEnd();
}

void DbInitFrame::OnQuit(wxCommandEvent&)
{
    Close();
}

void DbInitFrame::OnClose(wxCloseEvent& event)
{
    if (m_busy) {
        wxMessageBox(U8("正在执行数据库操作，请稍候再关闭。"),
                     U8("请稍候"), wxOK | wxICON_INFORMATION, this);
        event.Veto();
        return;
    }
    event.Skip();
}

bool DbInitFrame::WriteDbConf()
{
    wxFileName executable(wxStandardPaths::Get().GetExecutablePath());
    const wxString path =
        executable.GetPath() + wxFILE_SEP_PATH + "db.conf";

    wxString content;
    content << "DB_HOST=" << m_host->GetValue().Trim() << "\n"
            << "DB_PORT=" << m_port->GetValue() << "\n"
            << "DB_USER=" << m_user->GetValue().Trim() << "\n"
            << "DB_NAME=" << m_database->GetValue().Trim() << "\n"
            << "DB_PASSWORD=" << m_password->GetValue() << "\n";

    const std::string utf8 = content.utf8_string();
    FILE* file = _wfopen(path.wc_str(), L"wb");
    if (file == nullptr) {
        AppendLog(U8("[警告] 无法写出 db.conf，安装时请手工修改 .env。"));
        return false;
    }
    std::fwrite(utf8.data(), 1, utf8.size(), file);
    std::fclose(file);

    AppendLog(U8("[完成] 已写出 db.conf：") + path);
    return true;
}

void DbInitFrame::ShowCountdownDialog(bool updated)
{
    CountdownDialog dialog(this, updated);
    dialog.ShowModal();
}
