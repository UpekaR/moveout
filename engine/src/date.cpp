#include "moveout/date.hpp"

#include <cstdio>

#include "moveout/errors.hpp"

namespace moveout {

namespace {
constexpr int kMinYear = 1900;
constexpr int kMaxYear = 2199;

bool isDigit(char c) { return c >= '0' && c <= '9'; }

int parseDigits(const std::string& s, std::size_t pos, std::size_t len) {
    int v = 0;
    for (std::size_t i = pos; i < pos + len; ++i) v = v * 10 + (s[i] - '0');
    return v;
}
}  // namespace

Date::Date(const std::string& iso) : year_(0), month_(0), day_(0) {
    if (iso.size() != 10 || iso[4] != '-' || iso[7] != '-') {
        throw ValidationError("dates must use the format YYYY-MM-DD");
    }
    for (std::size_t i = 0; i < iso.size(); ++i) {
        if (i == 4 || i == 7) continue;
        if (!isDigit(iso[i])) throw ValidationError("dates must use the format YYYY-MM-DD");
    }
    year_ = parseDigits(iso, 0, 4);
    month_ = parseDigits(iso, 5, 2);
    day_ = parseDigits(iso, 8, 2);
    validate();
}

Date::Date(int year, int month, int day) : year_(year), month_(month), day_(day) { validate(); }

bool Date::isLeapYear(int year) { return (year % 4 == 0 && year % 100 != 0) || year % 400 == 0; }

int Date::daysInMonth(int year, int month) {
    static const int kDays[12] = {31, 28, 31, 30, 31, 30, 31, 31, 30, 31, 30, 31};
    if (month == 2 && isLeapYear(year)) return 29;
    return kDays[month - 1];
}

void Date::validate() const {
    if (year_ < kMinYear || year_ > kMaxYear) throw ValidationError("date year is out of range");
    if (month_ < 1 || month_ > 12) throw ValidationError("date month is out of range");
    if (day_ < 1 || day_ > daysInMonth(year_, month_)) throw ValidationError("date day is out of range");
}

// Howard Hinnant's days_from_civil algorithm (proleptic Gregorian calendar).
long long Date::dayNumber() const {
    const long long y = year_ - (month_ <= 2 ? 1 : 0);
    const long long era = (y >= 0 ? y : y - 399) / 400;
    const long long yoe = y - era * 400;
    const long long mp = (month_ + 9) % 12;
    const long long doy = (153 * mp + 2) / 5 + day_ - 1;
    const long long doe = yoe * 365 + yoe / 4 - yoe / 100 + doy;
    return era * 146097 + doe - 719468;
}

int Date::daysUntil(const Date& other) const {
    return static_cast<int>(other.dayNumber() - dayNumber());
}

Date Date::plusDays(int days) const {
    // civil_from_days
    long long z = dayNumber() + days + 719468;
    const long long era = (z >= 0 ? z : z - 146096) / 146097;
    const long long doe = z - era * 146097;
    const long long yoe = (doe - doe / 1460 + doe / 36524 - doe / 146096) / 365;
    const long long y = yoe + era * 400;
    const long long doy = doe - (365 * yoe + yoe / 4 - yoe / 100);
    const long long mp = (5 * doy + 2) / 153;
    const long long d = doy - (153 * mp + 2) / 5 + 1;
    const long long m = mp < 10 ? mp + 3 : mp - 9;
    return Date(static_cast<int>(y + (m <= 2 ? 1 : 0)), static_cast<int>(m), static_cast<int>(d));
}

std::string Date::iso() const {
    char buf[16];
    std::snprintf(buf, sizeof buf, "%04d-%02d-%02d", year_, month_, day_);
    return buf;
}

std::string Date::display() const {
    static const char* const kMonths[] = {"Jan", "Feb", "Mar", "Apr", "May", "Jun",
                                          "Jul", "Aug", "Sep", "Oct", "Nov", "Dec"};
    return std::to_string(day_) + " " + kMonths[month_ - 1] + " " + std::to_string(year_);
}

bool Date::operator<(const Date& o) const { return dayNumber() < o.dayNumber(); }
bool Date::operator==(const Date& o) const {
    return year_ == o.year_ && month_ == o.month_ && day_ == o.day_;
}
bool Date::operator!=(const Date& o) const { return !(*this == o); }
bool Date::operator<=(const Date& o) const { return !(o < *this); }
bool Date::operator>(const Date& o) const { return o < *this; }
bool Date::operator>=(const Date& o) const { return !(*this < o); }

}  // namespace moveout
