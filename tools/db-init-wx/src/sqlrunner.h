#pragma once

#include <functional>
#include <memory>
#include <string>
#include <vector>

namespace pqxx
{
class connection;
}

namespace rgs {

// Initialization state of the target database.
enum class DbState
{
    DbMissing,             // target database does not exist
    Fresh,                 // database exists but has no business tables
    PartiallyInitialized,  // some tables exist but sys_menu has no rows
    Initialized            // sys_menu exists with data
};

// Receives human readable progress lines (UTF-8).
using LogFn = std::function<void(const std::string&)>;

class PgRunner
{
public:
    PgRunner(std::string host, int port, std::string user,
             std::string password, std::string database);
    ~PgRunner();

    PgRunner(const PgRunner&) = delete;
    PgRunner& operator=(const PgRunner&) = delete;

    bool connectTo(const std::string& databaseName, std::string* error);
    void close();

    bool ensureDatabase(const LogFn& log, std::string* error, bool allowCreate);
    bool executeFile(const std::wstring& path, const LogFn& log,
                     std::string* error, int* statementCount);
    bool verify(const LogFn& log, std::string* error);

    // Detects whether the target database has already been initialized.
    DbState checkState(std::string* detail, std::string* error);

    static std::string analyzeExtensionError(const std::string& extension,
                                             const std::string& raw);
    static std::vector<std::string> splitStatements(const std::string& sql);
    static bool isCommentOnly(const std::string& statement);

private:
    std::string buildConninfo(const std::string& databaseName) const;

    // Executes one statement in autocommit mode. Fills *error with the server
    // message when it fails.
    bool execStatement(const std::string& sql, std::string* error);

    std::string m_host;
    int m_port;
    std::string m_user;
    std::string m_password;
    std::string m_database;
    std::unique_ptr<pqxx::connection> m_conn;
};

} // namespace rgs
