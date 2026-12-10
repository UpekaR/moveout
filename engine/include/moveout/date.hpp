#pragma once

#include <string>

namespace moveout {

// Calendar date (no time, no time zone). Strict ISO format YYYY-MM-DD.
class Date {
public:
    explicit Date(const std::string& iso);   // throws ValidationError on bad format or value
    Date(int year, int month, int day);      // throws ValidationError

    int year() const { return year_; }
    int month() const { return month_; }
    int day() const { return day_; }

    // Number of days from this date to `other` (other - this). Negative if `other` is earlier.
    int daysUntil(const Date& other) const;
    Date plusDays(int days) const;
    std::string iso() const;
    std::string display() const;  // "2 Nov 2026" (English month abbreviations)

    bool operator<(const Date& o) const;
    bool operator==(const Date& o) const;
    bool operator!=(const Date& o) const;
    bool operator<=(const Date& o) const;
    bool operator>(const Date& o) const;
    bool operator>=(const Date& o) const;

    static bool isLeapYear(int year);
    static int daysInMonth(int year, int month);

private:
    void validate() const;
    long long dayNumber() const;  // days since 1970-01-01

    int year_;
    int month_;
    int day_;
};

}  // namespace moveout
