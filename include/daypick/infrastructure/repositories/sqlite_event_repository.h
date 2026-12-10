#pragma once

#include "daypick/infrastructure/repositories/i_event_repository.h"
#include "daypick/infrastructure/database/sqlite_database.h"

namespace daypick::infrastructure {

/**
 * @brief SQLite implementation of IEventRepository.
 */
class SqliteEventRepository final : public IEventRepository {
public:
    explicit SqliteEventRepository(SqliteDatabase& database);

    domain::Event add(const domain::Event& event) override;
    [[nodiscard]] std::optional<domain::Event> getById(std::int64_t id) const override;
    [[nodiscard]] std::vector<domain::Event> getAll() const override;
    [[nodiscard]] std::vector<domain::Event> getBetween(
        const std::string& start, const std::string& end) const override;
    bool update(const domain::Event& event) override;
    bool remove(std::int64_t id) override;

private:
    SqliteDatabase& database_;
};

} // namespace daypick::infrastructure
