#include "mainwindow.h"

#include <QApplication>
#include <QDir>
#include <QFile>
#include <QMessageBox>
#include <QSettings>
#include <QSqlDatabase>
#include <QTimer>

namespace {

// qsqlpsql.dll needs libpq.dll, which ships with the user's PostgreSQL
// installation. Prepend its bin directory to PATH before any SQL driver load.
void prependPostgresBinToPath()
{
    QSettings settings(
        QStringLiteral("HKEY_LOCAL_MACHINE\\SOFTWARE\\PostgreSQL\\Installations"),
        QSettings::NativeFormat);
    for (const QString &group : settings.childGroups()) {
        settings.beginGroup(group);
        const QString base = settings.value(QStringLiteral("Base Directory")).toString();
        settings.endGroup();
        if (base.isEmpty()) {
            continue;
        }
        const QString binDir = QDir(base).filePath(QStringLiteral("bin"));
        if (!QFile::exists(QDir(binDir).filePath(QStringLiteral("libpq.dll")))) {
            continue;
        }
        const QByteArray currentPath = qgetenv("PATH");
        const QString newPath = QDir::toNativeSeparators(binDir) + QStringLiteral(";") +
                                QString::fromLocal8Bit(currentPath);
        qputenv("PATH", newPath.toLocal8Bit());
        break;
    }
}

} // namespace

int main(int argc, char *argv[])
{
    QApplication app(argc, argv);
    app.setApplicationName(QStringLiteral("rust-gisserver Database Initializer"));
    app.setOrganizationName(QStringLiteral("rust-gisserver"));

    prependPostgresBinToPath();

    MainWindow window;
    window.show();

    // Defer driver check until after the window is visible so the QMessageBox
    // gets a proper parent. Use a single-shot timer for safety.
    QTimer::singleShot(0, &window, [&window]() {
        const QStringList drivers = QSqlDatabase::drivers();
        if (!drivers.contains(QStringLiteral("QPSQL"))) {
            QMessageBox::warning(
                &window,
                QStringLiteral("数据库驱动缺失"),
                QStringLiteral(
                    "无法加载 PostgreSQL 数据库驱动 (QPSQL)。\n\n"
                    "可能原因：\n"
                    "  1. 未安装 PostgreSQL 16 + PostGIS\n"
                    "  2. PostgreSQL 安装目录不在注册表中\n"
                    "  3. qsqlpsql.dll 找不到 libpq.dll\n\n"
                    "请先安装 PostgreSQL 16 x64，再运行本工具。"));
        }
    });

    return app.exec();
}
