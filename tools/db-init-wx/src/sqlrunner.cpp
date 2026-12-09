#include "sqlrunner.h"

#include <windows.h>

#include <pqxx/pqxx>

#include <cctype>
#include <cstdlib>
#include <fstream>
#include <iterator>

#include "pgenv.h"

namespace rgs {

namespace {

std::string WideToUtf8(const std::wstring& text)
{
    if (text.empty()) {
        return std::string();
    }
    const int size = WideCharToMultiByte(CP_UTF8, 0, text.c_str(),
                                         static_cast<int>(text.size()),
                                         nullptr, 0, nullptr, nullptr);
    if (size <= 0) {
        return std::string();
    }
    std::string out(static_cast<size_t>(size), '\0');
    WideCharToMultiByte(CP_UTF8, 0, text.c_str(), static_cast<int>(text.size()),
                        &out[0], size, nullptr, nullptr);
    return out;
}

std::string FileNameUtf8(const std::wstring& path)
{
    const size_t pos = path.find_last_of(L"\\/");
    return WideToUtf8(pos == std::wstring::npos ? path : path.substr(pos + 1));
}

// Truncates at a UTF-8 character boundary so the log never shows broken glyphs.
std::string TruncateUtf8(const std::string& text, size_t limit)
{
    if (text.size() <= limit) {
        return text;
    }
    size_t length = limit;
    while (length > 0 &&
           (static_cast<unsigned char>(text[length]) & 0xC0) == 0x80) {
        --length;
    }
    return text.substr(0, length) + "\n...(已截断)";
}

std::string Trim(const std::string& text)
{
    const size_t begin = text.find_first_not_of(" \t\r\n");
    if (begin == std::string::npos) {
        return std::string();
    }
    const size_t end = text.find_last_not_of(" \t\r\n");
    return text.substr(begin, end - begin + 1);
}

// Escapes one libpq connection-string value: backslash-escapes quotes and
// backslashes, then wraps in single quotes.
std::string QuoteConninfoValue(const std::string& value)
{
    std::string out;
    out.reserve(value.size() + 2);
    out.push_back('\'');
    for (const char ch : value) {
        if (ch == '\\' || ch == '\'') {
            out.push_back('\\');
        }
        out.push_back(ch);
    }
    out.push_back('\'');
    return out;
}

// PostgreSQL identifier quoting: double any embedded double quote.
std::string QuoteIdentifier(const std::string& identifier)
{
    std::string out;
    out.reserve(identifier.size() + 2);
    out.push_back('"');
    for (const char ch : identifier) {
        if (ch == '"') {
            out.push_back('"');
        }
        out.push_back(ch);
    }
    out.push_back('"');
    return out;
}

} // namespace

PgRunner::PgRunner(std::string host, int port, std::string user,
                   std::string password, std::string database)
    : m_host(std::move(host)),
      m_port(port),
      m_user(std::move(user)),
      m_password(std::move(password)),
      m_database(std::move(database))
{
}

PgRunner::~PgRunner()
{
    close();
}

std::string PgRunner::buildConninfo(const std::string& databaseName) const
{
    std::string conninfo;
    conninfo += "host=" + QuoteConninfoValue(m_host);
    conninfo += " port=" + std::to_string(m_port);
    conninfo += " user=" + QuoteConninfoValue(m_user);
    conninfo += " password=" + QuoteConninfoValue(m_password);
    conninfo += " dbname=" + QuoteConninfoValue(databaseName);
    conninfo += " connect_timeout=10";
    conninfo += " application_name='rgs-db-init'";
    return conninfo;
}

bool PgRunner::connectTo(const std::string& databaseName, std::string* error)
{
    close();

    std::string libpqError;
    if (!PrepareLibpq(&libpqError)) {
        if (error != nullptr) {
            *error = libpqError;
        }
        return false;
    }

    try {
        m_conn = std::make_unique<pqxx::connection>(buildConninfo(databaseName));
        if (!m_conn->is_open()) {
            if (error != nullptr) {
                *error = "连接 PostgreSQL 失败：连接未打开。";
            }
            close();
            return false;
        }
        // SQL scripts are UTF-8; make the server interpret our bytes that way
        // regardless of the client machine's ANSI code page.
        m_conn->set_client_encoding("UTF8");
    } catch (const std::exception& ex) {
        if (error != nullptr) {
            *error = ex.what();
        }
        close();
        return false;
    }
    return true;
}

void PgRunner::close()
{
    m_conn.reset();
}

bool PgRunner::execStatement(const std::string& sql, std::string* error)
{
    try {
        pqxx::nontransaction tx(*m_conn);
        tx.exec(sql);
        return true;
    } catch (const pqxx::sql_error& ex) {
        if (error != nullptr) {
            *error = ex.what();
        }
    } catch (const std::exception& ex) {
        if (error != nullptr) {
            *error = ex.what();
        }
    }
    return false;
}

bool PgRunner::ensureDatabase(const LogFn& log, std::string* error,
                              bool allowCreate)
{
    if (!connectTo("postgres", error)) {
        return false;
    }
    if (log) {
        log("[1/4] 已连接维护库 postgres");
    }

    // ---- Does the target database exist? ----
    bool exists = false;
    try {
        pqxx::nontransaction tx(*m_conn);
        const pqxx::result rows = tx.exec(
            "SELECT 1 FROM pg_database WHERE datname = " +
            tx.quote(m_database));
        exists = !rows.empty();
    } catch (const std::exception& ex) {
        if (error != nullptr) {
            *error = ex.what();
        }
        return false;
    }

    if (!exists) {
        if (!allowCreate) {
            if (error != nullptr) {
                *error = "数据库 " + m_database + " 不存在，无法按更新模式执行。";
            }
            return false;
        }

        const std::string ddl = "CREATE DATABASE " + QuoteIdentifier(m_database) +
                                " ENCODING 'UTF8' TEMPLATE template0";
        if (!execStatement(ddl, error)) {
            return false;
        }
        if (log) {
            log("[2/4] 已创建数据库 " + m_database);
        }
    } else if (log) {
        log("[2/4] 数据库 " + m_database + " 已存在，跳过创建");
    }

    // ---- Reconnect to the target database and enable PostGIS. ----
    if (!connectTo(m_database, error)) {
        return false;
    }

    const char* extensions[] = {"postgis", "postgis_topology"};
    for (const char* extension : extensions) {
        const std::string sql =
            std::string("CREATE EXTENSION IF NOT EXISTS ") + extension;
        std::string rawError;
        if (!execStatement(sql, &rawError)) {
            if (error != nullptr) {
                *error = analyzeExtensionError(extension, rawError);
            }
            return false;
        }
        if (log) {
            log(std::string("[3/4] 扩展 ") + extension + " 就绪");
        }
    }
    return true;
}

std::string PgRunner::analyzeExtensionError(const std::string& extension,
                                            const std::string& raw)
{
    const std::string hint =
        "创建扩展 " + extension + " 失败。\nPostgreSQL 返回：" + raw;

    if (raw.find("could not open extension control file") != std::string::npos) {
        return hint +
               "\n\n【分析】数据库服务器上没有安装 " + extension +
               " 的控制文件（" + extension +
               ".control），说明 PostGIS 未安装或版本与 PostgreSQL 不匹配。"
               "请在数据库服务器上安装与 PostgreSQL 版本匹配的 PostGIS "
               "（Windows 可用 Stack Builder 或 EnterpriseDB PostGIS Binaries，"
               "安装时勾选 PostGIS、Topology 与 Raster 组件），装完重试。";
    }
    if (raw.find("permission denied") != std::string::npos ||
        raw.find("must be superuser") != std::string::npos) {
        return hint +
               "\n\n【分析】当前用户无权创建扩展。请改用超级用户（postgres）后重试。";
    }
    if (raw.find("out of shared memory") != std::string::npos ||
        raw.find("shared_preload_libraries") != std::string::npos) {
        return hint +
               "\n\n【分析】共享内存不足。请增大 postgresql.conf 的"
               " shared_preload_libraries / max_locks_per_transaction 并重启数据库。";
    }
    return hint +
           "\n\n【分析】未知错误，请将上方 PostgreSQL 返回信息与安装日志一并提供排查。";
}

std::vector<std::string> PgRunner::splitStatements(const std::string& sql)
{
    std::vector<std::string> statements;
    std::string buffer;

    bool inSingleQuote = false;
    bool inDoubleQuote = false;
    bool inLineComment = false;
    bool inBlockComment = false;
    std::string dollarTag;

    const size_t length = sql.size();
    size_t i = 0;
    while (i < length) {
        const char ch = sql[i];
        const char next = (i + 1 < length) ? sql[i + 1] : '\0';

        if (inLineComment) {
            buffer.push_back(ch);
            if (ch == '\n') {
                inLineComment = false;
            }
            ++i;
            continue;
        }

        if (inBlockComment) {
            buffer.push_back(ch);
            if (ch == '*' && next == '/') {
                buffer.push_back(next);
                inBlockComment = false;
                ++i;
            }
            ++i;
            continue;
        }

        if (!dollarTag.empty()) {
            buffer.push_back(ch);
            if (ch == '$' && sql.compare(i, dollarTag.size(), dollarTag) == 0) {
                if (dollarTag.size() > 1) {
                    buffer.append(sql, i + 1, dollarTag.size() - 1);
                }
                i += dollarTag.size();
                dollarTag.clear();
            } else {
                ++i;
            }
            continue;
        }

        if (inSingleQuote) {
            buffer.push_back(ch);
            if (ch == '\'' && next == '\'') {
                buffer.push_back(next);
                i += 2;
                continue;
            }
            if (ch == '\'') {
                inSingleQuote = false;
            }
            ++i;
            continue;
        }

        if (inDoubleQuote) {
            buffer.push_back(ch);
            if (ch == '"' && next == '"') {
                buffer.push_back(next);
                i += 2;
                continue;
            }
            if (ch == '"') {
                inDoubleQuote = false;
            }
            ++i;
            continue;
        }

        if (ch == '-' && next == '-') {
            buffer.push_back(ch);
            buffer.push_back(next);
            inLineComment = true;
            i += 2;
            continue;
        }
        if (ch == '/' && next == '*') {
            buffer.push_back(ch);
            buffer.push_back(next);
            inBlockComment = true;
            i += 2;
            continue;
        }
        if (ch == '\'') {
            inSingleQuote = true;
            buffer.push_back(ch);
            ++i;
            continue;
        }
        if (ch == '"') {
            inDoubleQuote = true;
            buffer.push_back(ch);
            ++i;
            continue;
        }
        if (ch == '$') {
            size_t j = i + 1;
            while (j < length &&
                   (std::isalnum(static_cast<unsigned char>(sql[j])) != 0 ||
                    sql[j] == '_')) {
                ++j;
            }
            if (j < length && sql[j] == '$') {
                dollarTag = sql.substr(i, j - i + 1);
                buffer += dollarTag;
                i += dollarTag.size();
                continue;
            }
        }
        if (ch == ';') {
            // Keep the semicolon: DO $$ ... $$ blocks depend on it.
            buffer.push_back(ch);
            statements.push_back(Trim(buffer));
            buffer.clear();
            ++i;
            continue;
        }

        buffer.push_back(ch);
        ++i;
    }

    if (!Trim(buffer).empty()) {
        statements.push_back(Trim(buffer));
    }
    return statements;
}

bool PgRunner::isCommentOnly(const std::string& statement)
{
    size_t start = 0;
    while (start <= statement.size()) {
        size_t end = statement.find('\n', start);
        if (end == std::string::npos) {
            end = statement.size();
        }
        const std::string line = Trim(statement.substr(start, end - start));
        if (!line.empty() && line.compare(0, 2, "--") != 0) {
            return false;
        }
        if (end == statement.size()) {
            break;
        }
        start = end + 1;
    }
    return true;
}

bool PgRunner::executeFile(const std::wstring& path, const LogFn& log,
                           std::string* error, int* statementCount)
{
    std::ifstream input(path, std::ios::binary);
    if (!input) {
        if (error != nullptr) {
            *error = "无法打开 SQL 文件: " + WideToUtf8(path);
        }
        return false;
    }
    std::string sql((std::istreambuf_iterator<char>(input)),
                    std::istreambuf_iterator<char>());
    input.close();

    if (sql.size() >= 3 &&
        static_cast<unsigned char>(sql[0]) == 0xEF &&
        static_cast<unsigned char>(sql[1]) == 0xBB &&
        static_cast<unsigned char>(sql[2]) == 0xBF) {
        sql.erase(0, 3);
    }

    const std::vector<std::string> statements = splitStatements(sql);

    int total = 0;
    for (const std::string& statement : statements) {
        if (!statement.empty() && !isCommentOnly(statement)) {
            ++total;
        }
    }

    int executed = 0;
    for (const std::string& statement : statements) {
        if (statement.empty() || isCommentOnly(statement)) {
            continue;
        }
        std::string statementError;
        if (!execStatement(statement, &statementError)) {
            if (error != nullptr) {
                *error = "第 " + std::to_string(executed + 1) +
                         " 条语句执行失败:\n" + statementError +
                         "\n\nSQL 片段:\n" + TruncateUtf8(statement, 600);
            }
            return false;
        }
        ++executed;

        if (log && executed % 50 == 0 && executed < total) {
            log("  … 已执行 " + std::to_string(executed) + " / " +
                std::to_string(total) + " 条");
        }
    }

    if (statementCount != nullptr) {
        *statementCount = executed;
    }
    if (log) {
        log(FileNameUtf8(path) + ": 执行 " + std::to_string(executed) + " 条语句");
    }
    return true;
}

bool PgRunner::verify(const LogFn& log, std::string* error)
{
    std::string postgisVersion;
    std::string topologyVersion;
    int tableCount = 0;

    try {
        pqxx::nontransaction tx(*m_conn);

        const pqxx::result extensions = tx.exec(
            "SELECT extname, extversion FROM pg_extension WHERE extname IN "
            "('postgis', 'postgis_topology')");
        for (const auto& row : extensions) {
            const std::string name = row["extname"].as<std::string>();
            const std::string version = row["extversion"].as<std::string>();
            if (name == "postgis") {
                postgisVersion = version;
            } else {
                topologyVersion = version;
            }
        }

        const pqxx::result tables = tx.exec(
            "SELECT count(*) FROM information_schema.tables "
            "WHERE table_schema = 'public' AND table_type = 'BASE TABLE'");
        if (!tables.empty()) {
            tableCount = tables[0][0].as<int>();
        }
    } catch (const std::exception& ex) {
        if (error != nullptr) {
            *error = ex.what();
        }
        return false;
    }

    if (log) {
        log("[验证] PostGIS " +
            std::string(postgisVersion.empty() ? "未找到" : postgisVersion) +
            " / topology " +
            std::string(topologyVersion.empty() ? "未找到" : topologyVersion) +
            "，业务表 " + std::to_string(tableCount) + " 张");
    }

    if (postgisVersion.empty() || topologyVersion.empty() || tableCount == 0) {
        std::string missing;
        auto append = [&missing](const std::string& item) {
            if (!missing.empty()) {
                missing += "、";
            }
            missing += item;
        };
        if (postgisVersion.empty()) {
            append("postgis");
        }
        if (topologyVersion.empty()) {
            append("postgis_topology");
        }
        if (tableCount == 0) {
            append("业务表");
        }
        if (error != nullptr) {
            *error = "验证未通过：" + missing + " 缺失。";
        }
        return false;
    }
    return true;
}

DbState PgRunner::checkState(std::string* detail, std::string* error)
{
    // Step 1: does the target database exist?
    if (!connectTo("postgres", error)) {
        return DbState::DbMissing;
    }

    bool exists = false;
    try {
        pqxx::nontransaction tx(*m_conn);
        const pqxx::result rows = tx.exec(
            "SELECT 1 FROM pg_database WHERE datname = " +
            tx.quote(m_database));
        exists = !rows.empty();
    } catch (const std::exception& ex) {
        if (error != nullptr) {
            *error = ex.what();
        }
        close();
        return DbState::DbMissing;
    }
    close();

    if (!exists) {
        if (detail != nullptr) {
            *detail = "目标数据库 " + m_database + " 不存在";
        }
        return DbState::DbMissing;
    }

    // Step 2: inspect the target database.
    if (!connectTo(m_database, error)) {
        return DbState::DbMissing;
    }

    int tableCount = 0;
    int menuRows = -1;
    std::string postgisVersion;
    std::string topologyVersion;

    try {
        pqxx::nontransaction tx(*m_conn);

        try {
            const pqxx::result tables = tx.exec(
                "SELECT count(*) FROM information_schema.tables "
                "WHERE table_schema = 'public' AND table_type = 'BASE TABLE'");
            if (!tables.empty()) {
                tableCount = tables[0][0].as<int>();
            }
        } catch (const std::exception&) {
            tableCount = 0;
        }

        // sys_menu is created and seeded by system.sql; rows > 0 means the
        // full initialization has already run at least once.
        try {
            const pqxx::result menus = tx.exec("SELECT count(*) FROM sys_menu");
            if (!menus.empty()) {
                menuRows = menus[0][0].as<int>();
            }
        } catch (const std::exception&) {
            menuRows = -1;
        }

        try {
            const pqxx::result extensions = tx.exec(
                "SELECT extname, extversion FROM pg_extension WHERE extname IN "
                "('postgis', 'postgis_topology')");
            for (const auto& row : extensions) {
                const std::string name = row["extname"].as<std::string>();
                const std::string version = row["extversion"].as<std::string>();
                if (name == "postgis") {
                    postgisVersion = version;
                } else {
                    topologyVersion = version;
                }
            }
        } catch (const std::exception&) {
            // Extension lookup is informational only.
        }
    } catch (const std::exception& ex) {
        if (error != nullptr) {
            *error = ex.what();
        }
        close();
        return DbState::DbMissing;
    }
    close();

    DbState state;
    if (menuRows > 0) {
        state = DbState::Initialized;
    } else if (tableCount == 0) {
        state = DbState::Fresh;
    } else {
        state = DbState::PartiallyInitialized;
    }

    if (detail != nullptr) {
        *detail = "数据库 " + m_database + "：业务表 " +
                  std::to_string(tableCount) + " 张，sys_menu " +
                  (menuRows < 0 ? std::string("不存在")
                                : std::to_string(menuRows) + " 行") +
                  "，PostGIS " +
                  (postgisVersion.empty() ? std::string("未启用")
                                          : postgisVersion) +
                  " / topology " +
                  (topologyVersion.empty() ? std::string("未启用")
                                           : topologyVersion);
    }
    return state;
}

} // namespace rgs
