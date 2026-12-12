// A thin RAII wrapper over SQLite prepared statements. Values are always bound, never spliced into SQL.
#pragma once
#include <sqlite3.h>
#include <stdexcept>
#include <string>

namespace fraud
{
inline void execute(sqlite3 *db, const char *sql)
{
    if (sqlite3_exec(db, sql, nullptr, nullptr, nullptr) != SQLITE_OK)
        throw std::runtime_error(sqlite3_errmsg(db));
}

class Statement
{
public:
    Statement(sqlite3 *db, const std::string &sql) : db_(db)
    {
        if (sqlite3_prepare_v2(db, sql.c_str(), -1, &statement_, nullptr) != SQLITE_OK)
            throw std::runtime_error(sqlite3_errmsg(db));
    }
    ~Statement() { sqlite3_finalize(statement_); }
    Statement(const Statement &) = delete;
    Statement &operator=(const Statement &) = delete;

    Statement &bind(long long value)
    {
        sqlite3_bind_int64(statement_, ++index_, value);
        return *this;
    }
    Statement &bind(double value)
    {
        sqlite3_bind_double(statement_, ++index_, value);
        return *this;
    }
    Statement &bind(const std::string &value)
    {
        sqlite3_bind_text(statement_, ++index_, value.c_str(), static_cast<int>(value.size()), SQLITE_TRANSIENT);
        return *this;
    }
    bool step()
    {
        const int result = sqlite3_step(statement_);
        if (result == SQLITE_ROW)
            return true;
        if (result == SQLITE_DONE)
            return false;
        throw std::runtime_error(sqlite3_errmsg(db_));
    }
    long long integer(int column) const { return sqlite3_column_int64(statement_, column); }
    double real(int column) const { return sqlite3_column_double(statement_, column); }
    std::string text(int column) const
    {
        const unsigned char *value = sqlite3_column_text(statement_, column);
        return value ? reinterpret_cast<const char *>(value) : "";
    }

private:
    sqlite3 *db_;
    sqlite3_stmt *statement_ = nullptr;
    int index_ = 0;
};
} // namespace fraud
