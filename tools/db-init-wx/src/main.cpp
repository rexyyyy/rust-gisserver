#include <wx/wx.h>

#include "dbinitframe.h"

// Use the modern common controls (visual styles) through the linker-generated
// manifest. Embedding wx.rc's manifest as well would produce a duplicate
// resource at link time.
#pragma comment(linker, "/manifestdependency:\"type='win32' "                  \
                        "name='Microsoft.Windows.Common-Controls' "             \
                        "version='6.0.0.0' processorArchitecture='*' "          \
                        "publicKeyToken='6595b64144ccf1df' language='*'\"")

class DbInitApp : public wxApp
{
public:
    bool OnInit() override
    {
        if (!wxApp::OnInit()) {
            return false;
        }
        SetAppName(wxString::FromUTF8("rust-gisserver Database Initializer"));
        SetVendorName(wxString::FromUTF8("rust-gisserver"));

        auto* frame = new DbInitFrame();
        frame->Show();
        return true;
    }
};

wxIMPLEMENT_APP(DbInitApp);
