#include "mainwindow.h"

#include "sqlrunner.h"

#include <QApplication>
#include <QCheckBox>
#include <QComboBox>
#include <QCoreApplication>
#include <QDateTime>
#include <QDir>
#include <QFile>
#include <QFileDialog>
#include <QFormLayout>
#include <QFrame>
#include <QGroupBox>
#include <QHBoxLayout>
#include <QLabel>
#include <QLineEdit>
#include <QMessageBox>
#include <QPainter>
#include <QPlainTextEdit>
#include <QPushButton>
#include <QScrollBar>
#include <QSpinBox>
#include <QTextStream>
#include <QTimer>
#include <QVBoxLayout>

// Material palette (qt-material-widgets): primary cyan500/cyan700,
// canvas grey50, border grey300, text 87% black.
namespace Material {
static const char *kPrimary1 = "#00bcd4";  // cyan500
static const char *kPrimary2 = "#0097a7";  // cyan700
static const char *kCanvas   = "#fafafa";  // grey50
static const char *kBorder   = "#e0e0e0";  // grey300
static const char *kText     = "#212121";  // 87% black
static const char *kText2    = "#757575";  // 54% black
static const char *kError    = "#c62828";  // red800
static const char *kErrorBg  = "#ffcdd2";  // red100
static const char *kWarn     = "#e65100";  // orange900
static const char *kWarnBg   = "#ffe0b2";  // orange100
static const char *kPartWarn = "#f57f17";  // yellow900
static const char *kPartBg   = "#fff9c4";  // yellow100
static const char *kOk       = "#2e7d32";  // green800
static const char *kOkBg     = "#c8e6c9";  // green100
static const char *kIdle     = "#616161";  // grey700
static const char *kIdleBg   = "#eceff1";  // blueGrey50
}  // namespace Material

MainWindow::MainWindow(QWidget *parent)
    : QWidget(parent),
      m_hostEdit(nullptr),
      m_portSpin(nullptr),
      m_userEdit(nullptr),
      m_passwordEdit(nullptr),
      m_databaseEdit(nullptr),
      m_scriptDirEdit(nullptr),
      m_languageCombo(nullptr),
      m_showPasswordCheck(nullptr),
      m_testButton(nullptr),
      m_checkButton(nullptr),
      m_initButton(nullptr),
      m_logView(nullptr),
      m_statusLabel(nullptr),
      m_stateBadge(nullptr)
{
    setWindowTitle(QStringLiteral("rust-gisserver 数据库初始化工具"));
    resize(720, 720);

    buildUi();
    applyMaterialTheme();

    const QString defaultDir = findScriptDir();
    if (!defaultDir.isEmpty()) {
        m_scriptDirEdit->setText(defaultDir);
    }
}

MainWindow::~MainWindow() = default;

void MainWindow::buildUi()
{
    auto *root = new QVBoxLayout(this);
    root->setContentsMargins(24, 20, 24, 20);
    root->setSpacing(12);

    // ---- Header banner ----
    auto *banner = new QFrame();
    banner->setObjectName(QStringLiteral("headerBanner"));
    auto *bannerLayout = new QVBoxLayout(banner);
    bannerLayout->setContentsMargins(20, 18, 20, 18);
    bannerLayout->setSpacing(6);

    auto *title = new QLabel(QStringLiteral("🛠️  rust-gisserver 数据库初始化"));
    title->setObjectName(QStringLiteral("titleLabel"));
    bannerLayout->addWidget(title);

    auto *hint = new QLabel(
        QStringLiteral("运行安装程序之前，先用本工具建库并导入初始数据。"
                       "请先安装 PostgreSQL 16 + PostGIS。工具直接连接数据库执行 SQL，"
                       "不依赖 PowerShell 或 psql.exe。"));
    hint->setObjectName(QStringLiteral("subtitleLabel"));
    hint->setWordWrap(true);
    bannerLayout->addWidget(hint);
    root->addWidget(banner);

    // ---- Connection card ----
    auto *formBox = new QGroupBox(QStringLiteral("数据库连接"));
    auto *form = new QFormLayout(formBox);
    form->setContentsMargins(14, 16, 14, 10);
    form->setSpacing(10);
    form->setLabelAlignment(Qt::AlignRight | Qt::AlignVCenter);

    m_hostEdit = new QLineEdit(QStringLiteral("127.0.0.1"));
    m_portSpin = new QSpinBox();
    m_portSpin->setRange(1, 65535);
    m_portSpin->setValue(5432);
    m_userEdit = new QLineEdit(QStringLiteral("postgres"));
    m_passwordEdit = new QLineEdit();
    m_passwordEdit->setEchoMode(QLineEdit::Password);
    m_passwordEdit->setText(QStringLiteral("123456"));
    m_databaseEdit = new QLineEdit(QStringLiteral("mapserver-manager"));

    m_showPasswordCheck = new QCheckBox(QStringLiteral("显示密码"));
    connect(m_showPasswordCheck, &QCheckBox::toggled, this, [this](bool checked) {
        m_passwordEdit->setEchoMode(checked ? QLineEdit::Normal
                                            : QLineEdit::Password);
    });

    form->addRow(QStringLiteral("主机 IP / 地址:"), m_hostEdit);
    form->addRow(QStringLiteral("端口:"), m_portSpin);
    form->addRow(QStringLiteral("用户名:"), m_userEdit);
    form->addRow(QStringLiteral("密码:"), m_passwordEdit);
    form->addRow(QStringLiteral(""), m_showPasswordCheck);
    form->addRow(QStringLiteral("数据库名:"), m_databaseEdit);
    root->addWidget(formBox);

    // ---- State card ----
    auto *stateBox = new QGroupBox(QStringLiteral("初始化状态"));
    auto *stateLayout = new QHBoxLayout(stateBox);
    stateLayout->setContentsMargins(14, 16, 14, 10);
    stateLayout->setSpacing(12);

    m_stateBadge = new QLabel(QStringLiteral("未检测"));
    m_stateBadge->setObjectName(QStringLiteral("stateBadge"));
    m_stateBadge->setAlignment(Qt::AlignCenter);
    stateLayout->addWidget(m_stateBadge);

    m_checkButton = new QPushButton(QStringLiteral("检测状态"));
    connect(m_checkButton, &QPushButton::clicked, this, &MainWindow::onCheckState);
    stateLayout->addWidget(m_checkButton);
    stateLayout->addStretch(1);

    auto *stateDetail = new QLabel(
        QStringLiteral("已初始化的数据库不会重复初始化，只能进入更新模式。"));
    stateDetail->setObjectName(QStringLiteral("subtitleLabel"));
    stateDetail->setWordWrap(true);
    stateLayout->addWidget(stateDetail, 1);
    root->addWidget(stateBox);

    // ---- Script card ----
    auto *scriptBox = new QGroupBox(QStringLiteral("初始数据脚本"));
    auto *scriptLayout = new QVBoxLayout(scriptBox);
    scriptLayout->setContentsMargins(14, 16, 14, 10);
    scriptLayout->setSpacing(10);

    auto *scriptRow = new QHBoxLayout();
    m_scriptDirEdit = new QLineEdit();
    auto *browseButton = new QPushButton(QStringLiteral("浏览..."));
    connect(browseButton, &QPushButton::clicked, this, &MainWindow::onBrowseScriptDir);
    scriptRow->addWidget(m_scriptDirEdit, 1);
    scriptRow->addWidget(browseButton);
    scriptLayout->addLayout(scriptRow);

    auto *langRow = new QHBoxLayout();
    langRow->addWidget(new QLabel(QStringLiteral("初始数据语言:")));
    m_languageCombo = new QComboBox();
    m_languageCombo->addItem(QStringLiteral("中文 (zh_CN)"), QStringLiteral("zh"));
    m_languageCombo->addItem(QStringLiteral("英文 (en_US)"), QStringLiteral("en"));
    langRow->addWidget(m_languageCombo);
    langRow->addStretch(1);
    scriptLayout->addLayout(langRow);
    root->addWidget(scriptBox);

    // ---- Action row ----
    auto *buttonRow = new QHBoxLayout();
    buttonRow->setSpacing(10);
    m_testButton = new QPushButton(QStringLiteral("测试连接"));
    m_initButton = new QPushButton(QStringLiteral("初始化数据库"));
    m_initButton->setObjectName(QStringLiteral("primaryButton"));
    auto *quitButton = new QPushButton(QStringLiteral("退出"));

    connect(m_testButton, &QPushButton::clicked, this, &MainWindow::onTestConnection);
    connect(m_initButton, &QPushButton::clicked, this, &MainWindow::onInitialize);
    connect(quitButton, &QPushButton::clicked, this, &QWidget::close);

    buttonRow->addWidget(m_testButton);
    buttonRow->addWidget(m_initButton);
    buttonRow->addStretch(1);
    buttonRow->addWidget(quitButton);
    root->addLayout(buttonRow);

    // ---- Log card ----
    auto *logBox = new QGroupBox(QStringLiteral("执行日志"));
    auto *logLayout = new QVBoxLayout(logBox);
    logLayout->setContentsMargins(14, 16, 14, 10);
    m_logView = new QPlainTextEdit();
    m_logView->setObjectName(QStringLiteral("logView"));
    m_logView->setReadOnly(true);
    m_logView->setMaximumBlockCount(2000);
    logLayout->addWidget(m_logView);
    root->addWidget(logBox, 1);

    m_statusLabel = new QLabel(QStringLiteral("就绪"));
    m_statusLabel->setObjectName(QStringLiteral("subtitleLabel"));
    root->addWidget(m_statusLabel);
}

void MainWindow::applyMaterialTheme()
{
    setObjectName(QStringLiteral("mainWindow"));
    setStyleSheet(QStringLiteral(R"(
#mainWindow {
    background: %1;
}
QWidget {
    font-family: "Microsoft YaHei UI", "Segoe UI";
    font-size: 13px;
    color: %2;
}
QFrame#headerBanner {
    background: qlineargradient(x1:0, y1:0, x2:1, y2:0,
        stop:0 #00bcd4, stop:1 #006064);
    border-radius: 10px;
}
QFrame#headerBanner QLabel#titleLabel {
    font-size: 20px;
    font-weight: 700;
    color: #ffffff;
}
QFrame#headerBanner QLabel#subtitleLabel {
    color: rgba(255,255,255,0.85);
    font-size: 12px;
}
QLabel#titleLabel {
    font-size: 19px;
    font-weight: 600;
    color: %3;
}
QLabel#subtitleLabel {
    color: %4;
    font-size: 12px;
}
QGroupBox {
    background: #ffffff;
    border: 1px solid %5;
    border-left: 4px solid %6;
    border-radius: 8px;
    margin-top: 14px;
    font-weight: 600;
}
QGroupBox::title {
    subcontrol-origin: margin;
    subcontrol-position: top left;
    left: 14px;
    padding: 0 6px;
    color: %3;
}
QLineEdit, QSpinBox, QComboBox {
    background: #ffffff;
    border: 1px solid %5;
    border-radius: 5px;
    padding: 6px 8px;
    selection-background-color: %6;
    min-height: 18px;
}
QLineEdit:focus, QSpinBox:focus, QComboBox:focus {
    border: 1px solid %6;
    border-bottom: 2px solid %6;
}
QComboBox::drop-down { border: none; width: 18px; }
QCheckBox { spacing: 6px; }
QPushButton {
    background: transparent;
    border: 1px solid %3;
    color: %3;
    border-radius: 5px;
    padding: 7px 18px;
}
QPushButton:hover { background: rgba(0, 188, 212, 0.08); }
QPushButton:pressed { background: rgba(0, 188, 212, 0.18); }
QPushButton:disabled { color: #9e9e9e; border-color: %5; background: transparent; }
QPushButton#primaryButton {
    background: %6;
    color: #ffffff;
    border: none;
    border-radius: 6px;
    padding: 9px 24px;
    font-weight: 600;
}
QPushButton#primaryButton:hover { background: %7; }
QPushButton#primaryButton:pressed { background: #00838f; }
QPushButton#primaryButton:disabled { background: #b2ebf2; color: #ffffff; border: none; }
QLabel#stateBadge {
    border-radius: 14px;
    padding: 6px 18px;
    font-weight: 700;
    font-size: 13px;
    background: %8;
    color: %9;
}
QPlainTextEdit#logView {
    background: #f4f6f8;
    border: 1px solid %5;
    border-radius: 6px;
    color: #263238;
    font-family: "Consolas", "Microsoft YaHei UI";
    font-size: 12px;
}
QSpinBox::up-button, QSpinBox::down-button { width: 0px; border: none; }

/* ---- QMessageBox dialog theme override ---- */
QMessageBox {
    background: #ffffff;
    border: 1px solid %5;
}
QMessageBox QLabel {
    color: %2;
    font-size: 13px;
}
QMessageBox QLabel#qt_msgbox_title {
    color: %3;
    font-size: 14px;
    font-weight: 600;
}
QMessageBox QPushButton {
    background: transparent;
    border: 1px solid %6;
    color: %6;
    border-radius: 5px;
    padding: 7px 22px;
    min-width: 72px;
    font-weight: 500;
}
QMessageBox QPushButton:hover {
    background: rgba(0, 188, 212, 0.08);
}
QMessageBox QPushButton:pressed {
    background: rgba(0, 188, 212, 0.18);
}
QMessageBox QPushButton:first-child,
QMessageBox QPushButton#qt_msgbox_ok_button {
    background: %6;
    color: #ffffff;
    border: none;
    font-weight: 600;
}
QMessageBox QPushButton:first-child:hover,
QMessageBox QPushButton#qt_msgbox_ok_button:hover {
    background: %7;
}
QMessageBox QPushButton:first-child:pressed,
QMessageBox QPushButton#qt_msgbox_ok_button:pressed {
    background: #00838f;
}
)")
                         .arg(QString::fromLatin1(Material::kCanvas),
                              QString::fromLatin1(Material::kText),
                              QString::fromLatin1(Material::kPrimary2),
                              QString::fromLatin1(Material::kText2),
                              QString::fromLatin1(Material::kBorder),
                              QString::fromLatin1(Material::kPrimary1),
                              QString::fromLatin1(Material::kPrimary2),
                              QString::fromLatin1(Material::kIdleBg),
                              QString::fromLatin1(Material::kIdle)));
}

QString MainWindow::findScriptDir() const
{
    // Delivery layout: rgs-db-init.exe sits next to Setup.exe with the SQL
    // scripts in a "sqls" subdirectory. Also accept "sql" (legacy) and loose
    // scripts directly in the exe directory.
    const QDir appDir(QCoreApplication::applicationDirPath());
    const QStringList candidates = {
        appDir.filePath(QStringLiteral("sqls")),
        appDir.filePath(QStringLiteral("sql")),
        appDir.path(),
        QDir(appDir.absoluteFilePath(QStringLiteral(".."))).filePath(QStringLiteral("sqls")),
        QDir(appDir.absoluteFilePath(QStringLiteral(".."))).filePath(QStringLiteral("sql"))};
    for (const QString &candidate : candidates) {
        if (QFile::exists(QDir(candidate).filePath(QStringLiteral("system.sql")))) {
            return QDir::cleanPath(candidate);
        }
    }
    return QString();
}

QString MainWindow::scriptPath(const QString &fileName) const
{
    return QDir(m_scriptDirEdit->text().trimmed()).filePath(fileName);
}

void MainWindow::appendLog(const QString &text)
{
    if (text.isEmpty()) {
        return;
    }
    // Prefix with HH:mm:ss timestamp so operators can correlate events.
    const QString ts = QDateTime::currentDateTime().toString(QStringLiteral("hh:mm:ss"));
    m_logView->appendPlainText(QStringLiteral("[%1] %2").arg(ts, text));
    // Auto-scroll to the newly appended line.
    QScrollBar *bar = m_logView->verticalScrollBar();
    bar->setValue(bar->maximum());
}

void MainWindow::setBusy(bool busy)
{
    m_testButton->setEnabled(!busy);
    m_checkButton->setEnabled(!busy);
    m_initButton->setEnabled(!busy);
    m_hostEdit->setEnabled(!busy);
    m_portSpin->setEnabled(!busy);
    m_userEdit->setEnabled(!busy);
    m_passwordEdit->setEnabled(!busy);
    m_databaseEdit->setEnabled(!busy);
}

void MainWindow::setBadge(const QString &text, const char *bg, const char *fg)
{
    m_stateBadge->setText(text);
    m_stateBadge->setStyleSheet(QStringLiteral(
        "QLabel#stateBadge { border-radius: 13px; padding: 4px 16px; "
        "font-weight: 600; background: %1; color: %2; }")
        .arg(QString::fromLatin1(bg), QString::fromLatin1(fg)));
}

DbState MainWindow::detectAndShowState(bool verbose, bool *ok)
{
    SqlRunner runner(m_hostEdit->text().trimmed(), m_portSpin->value(),
                     m_userEdit->text().trimmed(), m_passwordEdit->text(),
                     m_databaseEdit->text().trimmed());

    QString error;
    QString detail;
    const DbState state = runner.checkState(&detail, &error);
    runner.close();

    if (!error.isEmpty()) {
        if (ok) {
            *ok = false;
        }
        setBadge(QStringLiteral("连接失败"), Material::kErrorBg, Material::kError);
        m_initButton->setText(QStringLiteral("初始化数据库"));
        appendLog(QStringLiteral("[状态检测失败] ") + error);
        m_statusLabel->setText(QStringLiteral("状态检测失败，请检查连接参数。"));
        return state;
    }
    if (ok) {
        *ok = true;
    }

    switch (state) {
    case DbState::DbMissing:
        setBadge(QStringLiteral("库不存在 · 可初始化"), Material::kWarnBg, Material::kWarn);
        m_initButton->setText(QStringLiteral("初始化数据库"));
        break;
    case DbState::Fresh:
        setBadge(QStringLiteral("未初始化"), Material::kWarnBg, Material::kWarn);
        m_initButton->setText(QStringLiteral("初始化数据库"));
        break;
    case DbState::PartiallyInitialized:
        setBadge(QStringLiteral("部分初始化"), Material::kPartBg, Material::kPartWarn);
        m_initButton->setText(QStringLiteral("继续初始化"));
        break;
    case DbState::Initialized:
        setBadge(QStringLiteral("已初始化 · 仅可更新"), Material::kOkBg, Material::kOk);
        m_initButton->setText(QStringLiteral("更新数据库"));
        break;
    }

    if (verbose) {
        appendLog(QStringLiteral("[状态] ") + detail);
    }
    return state;
}

void MainWindow::onCheckState()
{
    setBusy(true);
    m_statusLabel->setText(QStringLiteral("正在检测初始化状态..."));
    appendLog(QStringLiteral("=== 检测初始化状态 ==="));
    bool ok = false;
    const DbState state = detectAndShowState(true, &ok);
    m_statusLabel->setText(QStringLiteral("状态检测完成。"));
    setBusy(false);
    Q_UNUSED(state);
    if (!ok) {
        QMessageBox::warning(
            this, QStringLiteral("状态检测失败"),
            QStringLiteral("无法连接数据库以检测初始化状态。\n\n"
                           "请检查主机 IP、端口、用户名、密码，然后点击“测试连接”。"));
    }
}
void MainWindow::onTestConnection()
{
    SqlRunner runner(m_hostEdit->text().trimmed(), m_portSpin->value(),
                     m_userEdit->text().trimmed(), m_passwordEdit->text(),
                     m_databaseEdit->text().trimmed());

    setBusy(true);
    m_statusLabel->setText(QStringLiteral("连接中..."));
    appendLog(QStringLiteral("=== 测试连接 ==="));
    appendLog(QStringLiteral("目标: %1:%2 / %3")
                  .arg(m_hostEdit->text().trimmed())
                  .arg(m_portSpin->value())
                  .arg(m_userEdit->text().trimmed()));

    QString error;
    const bool ok = runner.connectTo(QStringLiteral("postgres"), &error);
    runner.close();

    if (!ok) {
        setBusy(false);
        setBadge(QStringLiteral("连接失败"), Material::kErrorBg, Material::kError);
        m_statusLabel->setText(QStringLiteral("连接失败。"));
        appendLog(QStringLiteral("[失败] ") + error);
        QMessageBox::critical(this, QStringLiteral("连接失败"),
                              QStringLiteral("无法连接数据库：\n%1").arg(error));
        return;
    }

    appendLog(QStringLiteral("[完成] 连接成功。"));
    // Connection is fine — refresh the initialization state right away.
    detectAndShowState(true);
    m_statusLabel->setText(QStringLiteral("连接成功，已刷新初始化状态。"));
    setBusy(false);

    QMessageBox::information(
        this, QStringLiteral("连接成功"),
        QStringLiteral("成功连接 PostgreSQL (%1:%2)。\n\n"
                       "初始化状态徽章已刷新，请检查状态后点击“初始化数据库”。")
            .arg(m_hostEdit->text().trimmed())
            .arg(m_portSpin->value()));
}

void MainWindow::onInitialize()
{
    const QString scriptDir = m_scriptDirEdit->text().trimmed();
    const bool useEnglish = (m_languageCombo->currentData().toString() == QStringLiteral("en"));
    const QString systemFile = useEnglish ? QStringLiteral("system.en_US.sql")
                                          : QStringLiteral("system.sql");
    const QString mapFile = useEnglish ? QStringLiteral("map.en_US.sql")
                                       : QStringLiteral("map.sql");

    if (!QFile::exists(scriptPath(systemFile)) || !QFile::exists(scriptPath(mapFile))) {
        QMessageBox::warning(this, QStringLiteral("脚本缺失"),
                             QStringLiteral("在 %1 下找不到 %2 或 %3。\n"
                                            "请点击“浏览...”指定 SQL 脚本目录。")
                                 .arg(scriptDir, systemFile, mapFile));
        return;
    }

    setBusy(true);
    m_statusLabel->setText(QStringLiteral("正在检测初始化状态..."));
    bool stateOk = false;
    const DbState state = detectAndShowState(true, &stateOk);
    if (!stateOk) {
        // Connection failed — badge/log already updated, abort.
        setBusy(false);
        QMessageBox::critical(
            this, QStringLiteral("连接失败"),
            QStringLiteral("无法连接数据库，初始化已中止。\n\n"
                           "请检查主机 IP、端口、用户名、密码，然后点击“测试连接”确认。"));
        return;
    }

    const bool initialized = (state == DbState::Initialized);
    bool proceed = false;
    if (initialized) {
        const QMessageBox::StandardButton answer = QMessageBox::question(
            this, QStringLiteral("更新模式确认"),
            QStringLiteral("目标数据库已初始化，将进入【更新模式】：\n\n"
                           "· 不建库、不清空任何已有数据\n"
                           "· 幂等重跑 %1 与 %2（用于结构/字典升级）\n"
                           "· 已有业务数据不受影响\n\n"
                           "是否继续？")
                .arg(systemFile, mapFile),
            QMessageBox::Yes | QMessageBox::No, QMessageBox::No);
        proceed = (answer == QMessageBox::Yes);
    } else {
        const QMessageBox::StandardButton answer = QMessageBox::question(
            this, QStringLiteral("确认初始化"),
            QStringLiteral("将对 %1:%2 上的数据库“%3”建库并导入初始数据。\n"
                           "脚本幂等，已有数据不会被清空。是否继续？")
                .arg(m_hostEdit->text().trimmed())
                .arg(m_portSpin->value())
                .arg(m_databaseEdit->text().trimmed()));
        proceed = (answer == QMessageBox::Yes);
    }
    if (!proceed) {
        setBusy(false);
        return;
    }

    appendLog(QStringLiteral("=== %1 ===")
                  .arg(initialized ? QStringLiteral("更新数据库")
                                   : QStringLiteral("初始化数据库")));
    appendLog(QStringLiteral("SQL 目录: ") + scriptDir);

    SqlRunner runner(m_hostEdit->text().trimmed(), m_portSpin->value(),
                     m_userEdit->text().trimmed(), m_passwordEdit->text(),
                     m_databaseEdit->text().trimmed());

    m_statusLabel->setText(initialized ? QStringLiteral("更新中...")
                                       : QStringLiteral("初始化中..."));
    QString error;
    QString log;
    bool ok = runner.ensureDatabase(&error, &log, /*allowCreate=*/!initialized);
    if (ok) {
        appendLog(log);
        log.clear();
        int count = 0;
        ok = runner.executeFile(scriptPath(systemFile), &error, &log, &count);
        if (ok) {
            appendLog(log);
            log.clear();
            ok = runner.executeFile(scriptPath(mapFile), &error, &log, &count);
            if (ok) {
                appendLog(log);
                log.clear();
                ok = runner.verify(&error, &log);
                appendLog(log);
            }
        }
    }
    runner.close();
    setBusy(false);

    if (!ok) {
        setBadge(QStringLiteral("执行失败"), Material::kErrorBg, Material::kError);
        m_statusLabel->setText(QStringLiteral("%1失败。")
                                   .arg(initialized ? QStringLiteral("更新")
                                                    : QStringLiteral("初始化")));
        appendLog(QStringLiteral("[失败] ") + error);
        QMessageBox::critical(this, QStringLiteral("执行失败"),
                              QStringLiteral("%1\n\n详细原因见执行日志。"
                                             "脚本幂等，修完可直接重跑。")
                                  .arg(error));
        return;
    }

    // Refresh the badge after a successful run.
    detectAndShowState(false);

    const QString confPath = QDir(QCoreApplication::applicationDirPath())
                                 .filePath(QStringLiteral("db.conf"));
    QFile confFile(confPath);
    if (confFile.open(QIODevice::WriteOnly | QIODevice::Truncate)) {
        QTextStream out(&confFile);
        out << QStringLiteral("DB_HOST=") << m_hostEdit->text().trimmed() << '\n';
        out << QStringLiteral("DB_PORT=") << m_portSpin->value() << '\n';
        out << QStringLiteral("DB_USER=") << m_userEdit->text().trimmed() << '\n';
        out << QStringLiteral("DB_NAME=") << m_databaseEdit->text().trimmed() << '\n';
        out << QStringLiteral("DB_PASSWORD=") << m_passwordEdit->text() << '\n';
        confFile.close();
        appendLog(QStringLiteral("[完成] 已写出 db.conf：") + confPath);
    } else {
        appendLog(QStringLiteral("[警告] 无法写出 db.conf，安装时请手工修改 .env。"));
    }

    m_statusLabel->setText(initialized ? QStringLiteral("更新完成。")
                                       : QStringLiteral("初始化完成。"));
    appendLog(QStringLiteral("[完成] %1成功。")
                  .arg(initialized ? QStringLiteral("数据库更新")
                                   : QStringLiteral("数据库初始化")));

    showCountdownDialog(initialized);
}

void MainWindow::onBrowseScriptDir()
{
    const QString dir = QFileDialog::getExistingDirectory(
        this, QStringLiteral("选择 SQL 脚本目录"),
        m_scriptDirEdit->text().trimmed().isEmpty()
            ? QDir::currentPath()
            : m_scriptDirEdit->text().trimmed());
    if (!dir.isEmpty()) {
        m_scriptDirEdit->setText(dir);
    }
}

// ---------------------------------------------------------------------------
// CountdownDialog – self-painted ring progress with a visible seconds counter.
// Closes itself after m_totalSec seconds, or when the user clicks the close
// button. Designed to match the Material theme palette used elsewhere.

class CountdownRing : public QWidget
{
public:
    explicit CountdownRing(QWidget *parent = nullptr)
        : QWidget(parent), m_remainingSec(3), m_totalSec(3)
    {
        setMinimumSize(96, 96);
    }

    void setRemaining(int sec)
    {
        m_remainingSec = sec;
        update();
    }

protected:
    void paintEvent(QPaintEvent *) override
    {
        QPainter p(this);
        p.setRenderHint(QPainter::Antialiasing);

        const int W = width();
        const int H = height();
        const int side = qMin(W, H);
        const int ring = 8;           // ring thickness
        const int radius = side / 2 - ring / 2 - 2;
        const QRectF rect((W - side) / 2 + ring / 2 + 2,
                          (H - side) / 2 + ring / 2 + 2,
                          radius * 2, radius * 2);

        // 1. Track ring (light grey, full circle).
        QPen track(QColor("#eceff1"));
        track.setWidth(ring);
        track.setCapStyle(Qt::RoundCap);
        p.setPen(track);
        p.drawArc(rect, 0, 5760);  // 5760 = 360° × 16

        // 2. Progress ring (primary cyan, sweeps from full to empty).
        const double progress = m_totalSec > 0
            ? static_cast<double>(m_remainingSec) / m_totalSec
            : 0.0;
        const int angleSpan = static_cast<int>(5760 * progress);
        QPen fg(QColor("#00bcd4"));
        fg.setWidth(ring);
        fg.setCapStyle(Qt::RoundCap);
        p.setPen(fg);
        // Top-declining arc: start at 12 o'clock, sweep clockwise.
        p.drawArc(rect, 90 * 16, -angleSpan);

        // 3. Center text (remaining seconds, large).
        QFont font = p.font();
        font.setPointSize(20);
        font.setBold(true);
        p.setFont(font);
        p.setPen(QColor("#212121"));
        p.drawText(rect, Qt::AlignCenter,
                   QString::number(m_remainingSec));
    }

private:
    int m_remainingSec;
    int m_totalSec;
};

class CountdownDialog : public QDialog
{
public:
    CountdownDialog(bool updated, QWidget *parent = nullptr)
        : QDialog(parent), m_totalSec(3)
    {
        setWindowTitle(QStringLiteral("操作完成"));
        setModal(true);
        setWindowFlag(Qt::WindowContextHelpButtonHint, false);
        setWindowFlag(Qt::WindowCloseButtonHint, true);
        resize(440, 240);

        // Material-style palette constants (duplicated locally so this class
        // stays self-contained – the real ones live in the anonymous namespace
        // above).
        const char *kPrimary1 = "#00bcd4";
        const char *kPrimary2 = "#0097a7";
        const char *kOk       = "#2e7d32";
        const char *kOkBg     = "#e8f5e9";
        const char *kText     = "#212121";
        const char *kText2    = "#757575";
        const char *kBorder   = "#e0e0e0";

        // Self-paint the whole dialog for a coherent Material look.
        setStyleSheet(QStringLiteral(R"(
QDialog {
    background: #ffffff;
    border: 1px solid %1;
}
QLabel#cd_title {
    font-size: 18px;
    font-weight: 700;
    color: %2;
}
QLabel#cd_msg {
    color: %3;
    font-size: 13px;
}
QLabel#cd_hint {
    background: %4;
    color: %5;
    border: 1px solid rgba(46, 125, 50, 0.2);
    border-radius: 6px;
    padding: 8px 12px;
    font-size: 12px;
}
QPushButton {
    background: transparent;
    border: 1px solid %2;
    color: %2;
    border-radius: 5px;
    padding: 7px 22px;
    min-width: 88px;
}
QPushButton:hover { background: rgba(0, 188, 212, 0.08); }
QPushButton:pressed { background: rgba(0, 188, 212, 0.18); }
)")
                          .arg(QString::fromLatin1(kBorder),
                               QString::fromLatin1(kPrimary2),
                               QString::fromLatin1(kText),
                               QString::fromLatin1(kOkBg),
                               QString::fromLatin1(kOk)));

        auto *root = new QVBoxLayout(this);
        root->setContentsMargins(28, 24, 28, 20);
        root->setSpacing(14);

        // ---- Title row: green check + heading ----
        auto *titleRow = new QHBoxLayout();
        titleRow->setSpacing(12);

        auto *ring = new CountdownRing(this);
        ring->setFixedSize(72, 72);
        m_ring = ring;
        titleRow->addWidget(ring, 0, Qt::AlignLeft | Qt::AlignVCenter);

        auto *titleCol = new QVBoxLayout();
        titleCol->setSpacing(2);

        auto *title = new QLabel(
            updated ? QStringLiteral("✅ 数据库更新成功")
                    : QStringLiteral("✅ 数据库初始化成功"));
        title->setObjectName(QStringLiteral("cd_title"));
        titleCol->addWidget(title);

        auto *subtitle = new QLabel(
            QStringLiteral("%1 秒后自动关闭，可随时点“立即关闭”。")
                .arg(m_totalSec));
        subtitle->setObjectName(QStringLiteral("cd_msg"));
        m_subtitle = subtitle;
        titleCol->addWidget(subtitle);

        titleRow->addLayout(titleCol, 1);
        root->addLayout(titleRow);

        // ---- Hint box: what the user should do next ----
        auto *hint = new QLabel(
            QStringLiteral(
                "下一步：\n"
                "① 关闭本工具，双击 rust-gisserver_Setup.exe 安装服务\n"
                "② 安装完成后，核对 run-env\\.env 中的 "
                "MANAGER_DB_HOST / PORT / USER / PASSWORD 是否正确\n"
                "③ 启动服务：访问 http://127.0.0.1:8080 测试"));
        hint->setObjectName(QStringLiteral("cd_hint"));
        hint->setWordWrap(true);
        root->addWidget(hint);

        // ---- Button row ----
        auto *btnRow = new QHBoxLayout();
        btnRow->addStretch(1);
        auto *closeBtn = new QPushButton(QStringLiteral("立即关闭"));
        connect(closeBtn, &QPushButton::clicked, this, &QDialog::accept);
        btnRow->addWidget(closeBtn);
        root->addLayout(btnRow);

        // Start the countdown.
        auto *timer = new QTimer(this);
        m_timer = timer;
        connect(timer, &QTimer::timeout, this, [this, subtitle]() {
            --m_remaining;
            m_ring->setRemaining(qMax(m_remaining, 0));
            if (m_remaining > 0) {
                subtitle->setText(QStringLiteral(
                    "%1 秒后自动关闭，可随时点“立即关闭”。").arg(m_remaining));
            } else {
                m_timer->stop();
                accept();
            }
        });
        m_remaining = m_totalSec;
        timer->start(1000);
    }

private:
    CountdownRing *m_ring;
    QTimer *m_timer;
    QLabel *m_subtitle;
    int m_totalSec;
    int m_remaining;
};

void MainWindow::showCountdownDialog(bool updated)
{
    auto *dlg = new CountdownDialog(updated, this);
    dlg->setAttribute(Qt::WA_DeleteOnClose);
    dlg->exec();
}
