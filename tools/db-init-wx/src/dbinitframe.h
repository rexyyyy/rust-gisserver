#pragma once

#include <wx/wx.h>

#include "sqlrunner.h"

class wxSpinCtrl;

class DbInitFrame : public wxFrame
{
public:
    DbInitFrame();

private:
    void BuildUi();

    void OnTestConnection(wxCommandEvent& event);
    void OnCheckState(wxCommandEvent& event);
    void OnInitialize(wxCommandEvent& event);
    void OnBrowseScriptDir(wxCommandEvent& event);
    void OnToggleShowPassword(wxCommandEvent& event);
    void OnQuit(wxCommandEvent& event);
    void OnClose(wxCloseEvent& event);

    void AppendLog(const wxString& text);
    void SetBusy(bool busy);
    void SetBadge(const wxString& text, const wxColour& background,
                  const wxColour& foreground);
    wxString FindScriptDir() const;
    wxString ScriptPath(const wxString& fileName) const;
    rgs::DbState DetectAndShowState(bool verbose, bool* ok = nullptr);
    void ShowCountdownDialog(bool updated);
    bool WriteDbConf();

    wxTextCtrl* m_host = nullptr;
    wxSpinCtrl* m_port = nullptr;
    wxTextCtrl* m_user = nullptr;
    wxTextCtrl* m_password = nullptr;
    wxTextCtrl* m_database = nullptr;
    wxTextCtrl* m_scriptDir = nullptr;
    wxChoice* m_language = nullptr;
    wxCheckBox* m_showPassword = nullptr;
    wxSizer* m_passwordRow = nullptr;
    wxButton* m_testBtn = nullptr;
    wxButton* m_checkBtn = nullptr;
    wxButton* m_initBtn = nullptr;
    wxButton* m_browseBtn = nullptr;
    wxPanel* m_badgePanel = nullptr;
    wxStaticText* m_badge = nullptr;
    wxStaticText* m_status = nullptr;
    wxTextCtrl* m_log = nullptr;
    bool m_busy = false;
};
