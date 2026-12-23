#pragma once

#include "daypick/infrastructure/database/sqlite_database.h"
#include "daypick/infrastructure/repositories/i_activity_profile_repository.h"

namespace daypick::infrastructure {

/** @brief SQLite storage for user-created activity profiles and their criteria. */
class SqliteActivityProfileRepository final : public IActivityProfileRepository {
public:
    explicit SqliteActivityProfileRepository(SqliteDatabase& database);

    [[nodiscard]] std::vector<domain::ActivityProfile> getAll() const override;
    [[nodiscard]] std::optional<domain::ActivityProfile> getById(
        const std::string& id) const override;
    domain::ActivityProfile add(const domain::ActivityProfile& profile) override;
    bool update(const domain::ActivityProfile& profile) override;
    bool remove(const std::string& id) override;

private:
    SqliteDatabase& database_;
};

} // namespace daypick::infrastructure
