#ifndef SQLRUNNER_H
#define SQLRUNNER_H

#include <QSqlDatabase>
#include <QString>
#include <QStringList>

// Initialization state of the target database.
enum class DbState
{
    DbMissing,              // target database does not exist
    Fresh,                  // database exists but has no business tables
    PartiallyInitialized,   // some tables exist but sys_menu has no rows
    Initialized             // sys_menu exists with data (core tables seeded)
};

class SqlRunner
{
public:
    SqlRunner(QString host, int port, QString user, QString password,
              QString database);

    bool connectTo(const QString &databaseName, QString *error);
    bool ensureDatabase(QString *error, QString *log, bool allowCreate = true);
    bool executeFile(const QString &path, QString *error, QString *log,
                     int *statementCount);
    bool verify(QString *error, QString *log);
    void close();

    // Detects whether the target database has already been initialized.
    // On connection failure, *error is set and the return value is meaningless.
    DbState checkState(QString *detail, QString *error);

    // Builds a user-facing error message (with root-cause analysis) for a
    // failed CREATE EXTENSION.
    static QString analyzeExtensionError(const QString &ext, const QString &raw);

    static QStringList splitStatements(const QString &sql);
    static bool isCommentOnly(const QString &statement);

private:
    QString m_host;
    int m_port;
    QString m_user;
    QString m_password;
    QString m_database;
    QString m_connectionName;
    QSqlDatabase m_db;
};

#endif // SQLRUNNER_H
