#include "moveout/date.hpp"
#include "moveout/errors.hpp"
#include "test_runner.hpp"

using moveout::Date;
using moveout::ValidationError;

TEST_CASE(date_valid_parse) {
    const Date d("2026-12-10");
    CHECK_EQ(d.year(), 2026);
    CHECK_EQ(d.month(), 12);
    CHECK_EQ(d.day(), 10);
    CHECK_EQ(d.iso(), std::string("2026-12-10"));
    CHECK_EQ(Date(2027, 1, 5).iso(), std::string("2027-01-05"));
}

TEST_CASE(date_leap_days) {
    CHECK_EQ(Date("2028-02-29").iso(), std::string("2028-02-29"));
    CHECK_THROWS(Date("2027-02-29"), ValidationError);
    CHECK_EQ(Date("2000-02-29").day(), 29);           // divisible by 400: leap
    CHECK_THROWS(Date("2100-02-29"), ValidationError);  // divisible by 100 only: not leap
    CHECK(Date::isLeapYear(2028));
    CHECK(!Date::isLeapYear(2027));
}

TEST_CASE(date_bad_formats_throw) {
    const char* bad[] = {"",           "2026-1-10",  "2026/12/10", "20261210",   "2026-12-10T00:00",
                         "abcd-ef-gh", "2026-13-01", "2026-00-10", "2026-12-32", " 2026-12-10",
                         "2026-04-31", "1899-12-31", "2026-12-1a", "+026-12-10"};
    for (const char* s : bad) CHECK_THROWS(Date(s), ValidationError);
    CHECK_THROWS(Date(2026, 4, 31), ValidationError);
    CHECK_THROWS(Date(2026, 0, 1), ValidationError);
}

TEST_CASE(date_days_until_across_year) {
    CHECK_EQ(Date("2026-12-25").daysUntil(Date("2027-01-05")), 11);
    CHECK_EQ(Date("2027-01-05").daysUntil(Date("2026-12-25")), -11);
    CHECK_EQ(Date("2027-01-01").daysUntil(Date("2028-01-01")), 365);
    CHECK_EQ(Date("2028-01-01").daysUntil(Date("2029-01-01")), 366);
    CHECK_EQ(Date("2026-12-10").daysUntil(Date("2026-12-10")), 0);
    CHECK_EQ(Date("2026-12-10").plusDays(-730).iso(), std::string("2024-12-10"));
    CHECK_EQ(Date("2028-02-28").plusDays(1).iso(), std::string("2028-02-29"));
}

TEST_CASE(date_comparison_operators) {
    const Date a("2026-12-10");
    const Date b("2027-01-01");
    const Date a2(2026, 12, 10);
    CHECK(a < b);
    CHECK(!(b < a));
    CHECK(a <= b);
    CHECK(a <= a2);
    CHECK(b > a);
    CHECK(b >= a);
    CHECK(a >= a2);
    CHECK(a == a2);
    CHECK(a != b);
    CHECK(!(a != a2));
}
