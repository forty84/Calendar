#pragma once

#include "daypick/infrastructure/database/sqlite_database.h"
#include "daypick/infrastructure/repositories/i_user_settings_repository.h"

namespace daypick::infrastructure {

/** @brief Stores the single user's settings in the application's SQLite database. */
class SqliteUserSettingsRepository final : public IUserSettingsRepository {
public:
    explicit SqliteUserSettingsRepository(SqliteDatabase& database);

    [[nodiscard]] domain::UserSettings get() const override;
    void save(const domain::UserSettings& settings) override;

private:
    SqliteDatabase& database_;
};

} // namespace daypick::infrastructure
