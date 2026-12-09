#include "sqlrunner.h"

#include <QDir>
#include <QFile>
#include <QFileInfo>
#include <QRegularExpression>
#include <QSqlError>
#include <QSqlQuery>
#include <QStringConverter>
#include <QTextStream>
#include <QUuid>

SqlRunner::SqlRunner(QString host, int port, QString user, QString password,
                     QString database)
    : m_host(std::move(host)),
      m_port(port),
      m_user(std::move(user)),
      m_password(std::move(password)),
      m_database(std::move(database))
{
}

bool SqlRunner::connectTo(const QString &databaseName, QString *error)
{
    close();
    m_connectionName = QStringLiteral("rgs_db_init_") +
                       QUuid::createUuid().toString(QUuid::WithoutBraces);
    m_db = QSqlDatabase::addDatabase(QStringLiteral("QPSQL"), m_connectionName);
    m_db.setHostName(m_host);
    m_db.setPort(m_port);
    m_db.setUserName(m_user);
    m_db.setPassword(m_password);
    m_db.setDatabaseName(databaseName);
    m_db.setConnectOptions(QStringLiteral("connect_timeout=10"));

    if (!m_db.open()) {
        if (error) {
            *error = m_db.lastError().text();
        }
        return false;
    }
    return true;
}

void SqlRunner::close()
{
    if (!m_connectionName.isEmpty()) {
        const QString name = m_connectionName;
        m_connectionName.clear();
        m_db = QSqlDatabase();
        QSqlDatabase::removeDatabase(name);
    }
}

bool SqlRunner::ensureDatabase(QString *error, QString *log, bool allowCreate)
{
    // Step 1: connect to the maintenance database.
    if (!connectTo(QStringLiteral("postgres"), error)) {
        return false;
    }
    if (log) {
        log->append(QStringLiteral("[1/4] 已连接维护库 postgres"));
    }

    // Step 2: check whether target database exists.
    QSqlQuery query(m_db);
    if (!query.prepare(QStringLiteral("SELECT 1 FROM pg_database WHERE datname = ?"))) {
        if (error) {
            *error = query.lastError().text();
        }
        return false;
    }
    query.addBindValue(m_database);
    if (!query.exec()) {
        if (error) {
            *error = query.lastError().text();
        }
        return false;
    }
    const bool exists = query.next();
    query.clear();

    if (!exists) {
        if (!allowCreate) {
            if (error) {
                *error = QStringLiteral("数据库 %1 不存在，无法按更新模式执行。")
                             .arg(m_database);
            }
            return false;
        }
        // CREATE DATABASE cannot run inside a transaction; Qt uses autocommit
        // by default, so a direct exec is correct here.
        const QString escapedName = QString(m_database).replace(
            QChar('"'), QStringLiteral("\"\""));
        const QString ddl = QStringLiteral("CREATE DATABASE \"%1\" ENCODING 'UTF8' TEMPLATE template0")
                                .arg(escapedName);
        if (!query.exec(ddl)) {
            if (error) {
                *error = query.lastError().text();
            }
            return false;
        }
        if (log) {
            log->append(QStringLiteral("[2/4] 已创建数据库 %1").arg(m_database));
        }
    } else if (log) {
        log->append(QStringLiteral("[2/4] 数据库 %1 已存在，跳过创建").arg(m_database));
    }

    // Step 3: reconnect to the target database and enable PostGIS
    // (core + topology + raster).
    if (!connectTo(m_database, error)) {
        return false;
    }

    static const QStringList kExtensions = {
        QStringLiteral("postgis"),
        QStringLiteral("postgis_topology")};

    for (const QString &ext : kExtensions) {
        QSqlQuery extQuery(m_db);
        if (!extQuery.exec(QStringLiteral("CREATE EXTENSION IF NOT EXISTS %1").arg(ext))) {
            if (error) {
                *error = analyzeExtensionError(ext, extQuery.lastError().text());
            }
            return false;
        }
        if (log) {
            log->append(QStringLiteral("[3/4] 扩展 %1 就绪").arg(ext));
        }
    }
    return true;
}

QString SqlRunner::analyzeExtensionError(const QString &ext, const QString &raw)
{
    const QString hint = QStringLiteral("创建扩展 %1 失败。\nPostgreSQL 返回：%2").arg(ext, raw);

    if (raw.contains(QStringLiteral("could not open extension control file"), Qt::CaseInsensitive)) {
        return hint +
            QStringLiteral("\n\n【分析】数据库服务器上没有安装 %1 的控制文件（%1.control），"
                           "说明 PostGIS 未安装或版本与 PostgreSQL 不匹配。"
                           "请在数据库服务器上安装与 PostgreSQL 版本匹配的 PostGIS "
                           "（Windows 可用 Stack Builder 或 EnterpriseDB PostGIS Binaries，"
                           "安装时勾选 PostGIS、Topology 与 Raster 组件），装完重试。")
                .arg(ext);
    }
    if (raw.contains(QStringLiteral("permission denied"), Qt::CaseInsensitive) ||
        raw.contains(QStringLiteral("must be superuser"), Qt::CaseInsensitive)) {
        return hint +
            QStringLiteral("\n\n【分析】当前用户无权创建扩展。请改用超级用户（postgres）后重试。");
    }
    if (raw.contains(QStringLiteral("out of shared memory"), Qt::CaseInsensitive) ||
        raw.contains(QStringLiteral("shared_preload_libraries"), Qt::CaseInsensitive)) {
        return hint +
            QStringLiteral("\n\n【分析】共享内存不足。请增大 postgresql.conf 的"
                           " shared_preload_libraries / max_locks_per_transaction 并重启数据库。");
    }
    return hint + QStringLiteral("\n\n【分析】未知错误，请将上方 PostgreSQL 返回信息"
                                 "与安装日志一并提供排查。");
}

QStringList SqlRunner::splitStatements(const QString &sql)
{
    QStringList statements;
    QString buffer;

    bool inSingleQuote = false;
    bool inDoubleQuote = false;
    bool inLineComment = false;
    bool inBlockComment = false;
    QString dollarTag;

    const int length = sql.length();
    int i = 0;
    while (i < length) {
        const QChar ch = sql.at(i);
        const QChar next = (i + 1 < length) ? sql.at(i + 1) : QChar();

        if (inLineComment) {
            buffer.append(ch);
            if (ch == QChar('\n')) {
                inLineComment = false;
            }
            ++i;
            continue;
        }

        if (inBlockComment) {
            buffer.append(ch);
            if (ch == QChar('*') && next == QChar('/')) {
                buffer.append(next);
                inBlockComment = false;
                ++i;
            }
            ++i;
            continue;
        }

        if (!dollarTag.isEmpty()) {
            buffer.append(ch);
            if (ch == QChar('$') && sql.mid(i, dollarTag.length()) == dollarTag) {
                if (dollarTag.length() > 1) {
                    buffer.append(sql.mid(i + 1, dollarTag.length() - 1));
                }
                i += dollarTag.length();
                dollarTag.clear();
            } else {
                ++i;
            }
            continue;
        }

        if (inSingleQuote) {
            buffer.append(ch);
            if (ch == QChar('\'') && next == QChar('\'')) {
                buffer.append(next);
                i += 2;
                continue;
            }
            if (ch == QChar('\'')) {
                inSingleQuote = false;
            }
            ++i;
            continue;
        }

        if (inDoubleQuote) {
            buffer.append(ch);
            if (ch == QChar('"') && next == QChar('"')) {
                buffer.append(next);
                i += 2;
                continue;
            }
            if (ch == QChar('"')) {
                inDoubleQuote = false;
            }
            ++i;
            continue;
        }

        if (ch == QChar('-') && next == QChar('-')) {
            buffer.append(ch);
            buffer.append(next);
            inLineComment = true;
            i += 2;
            continue;
        }
        if (ch == QChar('/') && next == QChar('*')) {
            buffer.append(ch);
            buffer.append(next);
            inBlockComment = true;
            i += 2;
            continue;
        }
        if (ch == QChar('\'')) {
            inSingleQuote = true;
            buffer.append(ch);
            ++i;
            continue;
        }
        if (ch == QChar('"')) {
            inDoubleQuote = true;
            buffer.append(ch);
            ++i;
            continue;
        }
        if (ch == QChar('$')) {
            int j = i + 1;
            while (j < length && (sql.at(j).isLetterOrNumber() || sql.at(j) == QChar('_'))) {
                ++j;
            }
            if (j < length && sql.at(j) == QChar('$')) {
                dollarTag = sql.mid(i, j - i + 1);
                buffer.append(dollarTag);
                i += dollarTag.length();
                continue;
            }
        }
        if (ch == QChar(';')) {
            // Keep the semicolon: DO $$ ... $$ blocks require the trailing
            // semicolon as part of the statement text.
            buffer.append(ch);
            statements.append(buffer.trimmed());
            buffer.clear();
            ++i;
            continue;
        }

        buffer.append(ch);
        ++i;
    }

    if (!buffer.trimmed().isEmpty()) {
        statements.append(buffer.trimmed());
    }
    return statements;
}

bool SqlRunner::isCommentOnly(const QString &statement)
{
    const QStringList lines = statement.split(QChar('\n'), Qt::SkipEmptyParts);
    for (const QString &line : lines) {
        const QString trimmed = line.trimmed();
        if (trimmed.isEmpty() || trimmed.startsWith(QStringLiteral("--"))) {
            continue;
        }
        return false;
    }
    return true;
}

bool SqlRunner::executeFile(const QString &path, QString *error, QString *log,
                            int *statementCount)
{
    QFile file(path);
    if (!file.open(QIODevice::ReadOnly | QIODevice::Text)) {
        if (error) {
            *error = QStringLiteral("无法打开 SQL 文件: %1").arg(path);
        }
        return false;
    }
    QTextStream stream(&file);
    stream.setEncoding(QStringConverter::Utf8);
    QString sql = stream.readAll();
    file.close();

    if (sql.startsWith(QChar(0xFEFF))) {
        sql.remove(0, 1);
    }

    const QStringList statements = splitStatements(sql);
    int executed = 0;
    for (const QString &statement : statements) {
        if (statement.isEmpty() || isCommentOnly(statement)) {
            continue;
        }
        QSqlQuery query(m_db);
        if (!query.exec(statement)) {
            if (error) {
                *error = QStringLiteral("第 %1 条语句执行失败:\n%2\n\nSQL 片段:\n%3")
                             .arg(executed + 1)
                             .arg(query.lastError().text())
                             .arg(statement.left(600));
            }
            return false;
        }
        ++executed;
    }

    if (statementCount) {
        *statementCount = executed;
    }
    if (log) {
        log->append(QStringLiteral("[4/4] %1: 执行 %2 条语句")
                        .arg(QFileInfo(path).fileName())
                        .arg(executed));
    }
    return true;
}

bool SqlRunner::verify(QString *error, QString *log)
{
    QSqlQuery query(m_db);
    if (!query.exec(QStringLiteral(
            "SELECT extname, extversion FROM pg_extension WHERE extname IN "
            "('postgis', 'postgis_topology')"))) {
        if (error) {
            *error = query.lastError().text();
        }
        return false;
    }
    QString postgisVersion;
    QString topologyVersion;
    while (query.next()) {
        if (query.value(0).toString() == QStringLiteral("postgis")) {
            postgisVersion = query.value(1).toString();
        } else {
            topologyVersion = query.value(1).toString();
        }
    }
    query.clear();

    if (!query.exec(QStringLiteral(
            "SELECT count(*) FROM information_schema.tables "
            "WHERE table_schema = 'public' AND table_type = 'BASE TABLE'"))) {
        if (error) {
            *error = query.lastError().text();
        }
        return false;
    }
    int tableCount = 0;
    if (query.next()) {
        tableCount = query.value(0).toInt();
    }
    query.clear();

    if (log) {
        log->append(QStringLiteral("[验证] PostGIS %1 / topology %2，业务表 %3 张")
                        .arg(postgisVersion.isEmpty() ? QStringLiteral("未找到") : postgisVersion)
                        .arg(topologyVersion.isEmpty() ? QStringLiteral("未找到") : topologyVersion)
                        .arg(tableCount));
    }
    if (postgisVersion.isEmpty() || topologyVersion.isEmpty() || tableCount == 0) {
        QStringList missing;
        if (postgisVersion.isEmpty()) {
            missing << QStringLiteral("postgis");
        }
        if (topologyVersion.isEmpty()) {
            missing << QStringLiteral("postgis_topology");
        }
        if (tableCount == 0) {
            missing << QStringLiteral("业务表");
        }
        if (error) {
            *error = QStringLiteral("验证未通过：%1 缺失。")
                         .arg(missing.join(QStringLiteral("、")));
        }
        return false;
    }
    return true;
}

DbState SqlRunner::checkState(QString *detail, QString *error)
{
    // Step 1: does the target database exist? (needs the maintenance db)
    if (!connectTo(QStringLiteral("postgres"), error)) {
        return DbState::DbMissing;
    }
    QSqlQuery query(m_db);
    if (!query.prepare(QStringLiteral("SELECT 1 FROM pg_database WHERE datname = ?"))) {
        if (error) {
            *error = query.lastError().text();
        }
        close();
        return DbState::DbMissing;
    }
    query.addBindValue(m_database);
    if (!query.exec()) {
        if (error) {
            *error = query.lastError().text();
        }
        close();
        return DbState::DbMissing;
    }
    const bool exists = query.next();
    query.clear();
    close();

    if (!exists) {
        if (detail) {
            *detail = QStringLiteral("目标数据库 %1 不存在").arg(m_database);
        }
        return DbState::DbMissing;
    }

    // Step 2: inspect the target database.
    if (!connectTo(m_database, error)) {
        return DbState::DbMissing;
    }

    int tableCount = 0;
    if (query.exec(QStringLiteral(
            "SELECT count(*) FROM information_schema.tables "
            "WHERE table_schema = 'public' AND table_type = 'BASE TABLE'"))) {
        if (query.next()) {
            tableCount = query.value(0).toInt();
        }
    }
    query.clear();

    // sys_menu is created by system.sql and seeded there; rows > 0 means the
    // full initialization has been run at least once.
    int menuRows = -1;
    if (query.exec(QStringLiteral("SELECT count(*) FROM sys_menu"))) {
        if (query.next()) {
            menuRows = query.value(0).toInt();
        }
    }
    query.clear();

    QString postgisVersion;
    QString topologyVersion;
    if (query.exec(QStringLiteral(
            "SELECT extname, extversion FROM pg_extension WHERE extname IN "
            "('postgis', 'postgis_topology')"))) {
        while (query.next()) {
            if (query.value(0).toString() == QStringLiteral("postgis")) {
                postgisVersion = query.value(1).toString();
            } else {
                topologyVersion = query.value(1).toString();
            }
        }
    }
    query.clear();
    close();

    DbState state;
    if (menuRows > 0) {
        state = DbState::Initialized;
    } else if (tableCount == 0) {
        state = DbState::Fresh;
    } else {
        state = DbState::PartiallyInitialized;
    }

    if (detail) {
        *detail = QStringLiteral("数据库 %1：业务表 %2 张，sys_menu %3，"
                                 "PostGIS %4 / topology %5")
                      .arg(m_database)
                      .arg(tableCount)
                      .arg(menuRows < 0 ? QStringLiteral("不存在")
                                        : QStringLiteral("%1 行").arg(menuRows))
                      .arg(postgisVersion.isEmpty() ? QStringLiteral("未启用")
                                                    : postgisVersion)
                      .arg(topologyVersion.isEmpty() ? QStringLiteral("未启用")
                                                     : topologyVersion);
    }
    return state;
}
