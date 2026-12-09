#ifndef MAINWINDOW_H
#define MAINWINDOW_H

#include <QWidget>

#include "sqlrunner.h"

class QCheckBox;
class QComboBox;
class QLabel;
class QLineEdit;
class QPlainTextEdit;
class QPushButton;
class QSpinBox;
class SqlRunner;

class MainWindow : public QWidget
{
    Q_OBJECT

public:
    explicit MainWindow(QWidget *parent = nullptr);
    ~MainWindow() override;

private slots:
    void onTestConnection();
    void onCheckState();
    void onInitialize();
    void onBrowseScriptDir();

private:
    void buildUi();
    void applyMaterialTheme();
    void setBadge(const QString &text, const char *bg, const char *fg);
    QString findScriptDir() const;
    void appendLog(const QString &text);
    void setBusy(bool busy);
    QString scriptPath(const QString &fileName) const;
    // Runs checkState() with current form values; updates the badge and the
    // primary button caption. Returns the detected state; *ok is false when
    // the connection itself failed.
    DbState detectAndShowState(bool verbose, bool *ok = nullptr);
    // Shows a self-contained success dialog with a ring countdown that auto-
    // closes after N seconds. Caller stays alive to keep the log visible.
    void showCountdownDialog(bool updated);

    QLineEdit *m_hostEdit;
    QSpinBox *m_portSpin;
    QLineEdit *m_userEdit;
    QLineEdit *m_passwordEdit;
    QLineEdit *m_databaseEdit;
    QLineEdit *m_scriptDirEdit;
    QComboBox *m_languageCombo;
    QCheckBox *m_showPasswordCheck;
    QPushButton *m_testButton;
    QPushButton *m_checkButton;
    QPushButton *m_initButton;
    QPlainTextEdit *m_logView;
    QLabel *m_statusLabel;
    QLabel *m_stateBadge;
};

#endif // MAINWINDOW_H
