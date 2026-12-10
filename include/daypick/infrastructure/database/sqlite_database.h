#pragma once

#include <stdexcept>
#include <string>

struct sqlite3;

namespace daypick::infrastructure {

/**
 * @brief Reports an error raised by SQLite.
 */
class DatabaseError : public std::runtime_error {
public:
    using std::runtime_error::runtime_error;
};

/**
 * @brief Owns one SQLite connection and initializes the DayPick schema.
 *
 * The connection is opened in the constructor and closed in the destructor.
 * Copying is disabled because a SQLite connection must have one clear owner.
 */
class SqliteDatabase {
public:
    explicit SqliteDatabase(const std::string& databasePath);
    ~SqliteDatabase();

    SqliteDatabase(const SqliteDatabase&) = delete;
    SqliteDatabase& operator=(const SqliteDatabase&) = delete;

    SqliteDatabase(SqliteDatabase&& other) noexcept;
    SqliteDatabase& operator=(SqliteDatabase&& other) noexcept;

    /** @brief Returns the underlying SQLite connection for repository use. */
    [[nodiscard]] sqlite3* connection() const noexcept;

    /** @brief Returns the path used to open the database. */
    [[nodiscard]] const std::string& path() const noexcept;

private:
    void initializeSchema();

    sqlite3* connection_{nullptr};
    std::string path_;
};

} // namespace daypick::infrastructure
