#include "daypick/domain/horoscope.h"

namespace daypick::domain {
namespace {

constexpr std::array<ZodiacSignInfo, 12> ZODIAC_SIGNS{{
    {"aries", "Овен"},
    {"taurus", "Телец"},
    {"gemini", "Близнецы"},
    {"cancer", "Рак"},
    {"leo", "Лев"},
    {"virgo", "Дева"},
    {"libra", "Весы"},
    {"scorpio", "Скорпион"},
    {"sagittarius", "Стрелец"},
    {"capricorn", "Козерог"},
    {"aquarius", "Водолей"},
    {"pisces", "Рыбы"}
}};

} // namespace

const std::array<ZodiacSignInfo, 12>& zodiacSigns() noexcept {
    return ZODIAC_SIGNS;
}

} // namespace daypick::domain
