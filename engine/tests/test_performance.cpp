#include <chrono>
#include <iostream>
#include <string>

#include "test_helpers.hpp"
#include "test_runner.hpp"

namespace {
// Letters only: free text must not contain digit runs.
std::string letters(int n) {
    std::string s;
    do {
        s += static_cast<char>('a' + n % 26);
        n /= 26;
    } while (n > 0);
    return s;
}
}  // namespace

TEST_CASE(performance_5000_items_under_2000_ms) {
    th::json req = th::baseRequest("email");
    req["breach_check"] = "checked";
    req["deadline"] = "2027-03-01";
    const char* catalogSenders[] = {"Revolut <no-reply@revolut.com>", "PayPal <service@paypal.com>",
                                    "Spotify <no-reply@spotify.com>", "GitHub <noreply@github.com>",
                                    "Amazon <shipment@amazon.de>"};
    const char* subjects[] = {"Your verification code", "Welcome aboard", "Your order", "Weekly digest", "Hello",
                              "Reset your password"};
    for (int i = 0; i < 5000; ++i) {
        const std::string date = th::daysBefore(i % 900);
        if (i % 10 < 4) {
            req["evidence"].push_back(th::emailItem(catalogSenders[i % 5], subjects[i % 6], date, i % 6 == 0));
        } else if (i % 10 < 7) {
            const std::string dom = "shop" + letters(i % 400) + ".com";  // distinct registrable domains
            req["evidence"].push_back(th::emailItem("Shop <no-reply@" + dom + ">", subjects[i % 6], date));
        } else if (i % 10 < 9) {
            req["evidence"].push_back(th::smsItem("SENDER" + letters(i % 300), "Your login code", date, i % 2 == 0));
        } else {
            req["evidence"].push_back(th::emailItem("Friend <friend" + letters(i) + "@gmail.com>", "Dinner?", date));
        }
    }
    req["evidence"].push_back(th::breachItem("LinkedIn", "2016-05-01", th::json::array({"Passwords"})));

    const auto start = std::chrono::steady_clock::now();
    const th::json res = th::engine().run(req);
    const auto ms =
        std::chrono::duration_cast<std::chrono::milliseconds>(std::chrono::steady_clock::now() - start).count();
    std::cout << "    performance: " << req["evidence"].size() << " evidence items -> " << res["accounts"].size()
              << " accounts in " << ms << " ms\n";
    CHECK(ms < 2000);
    CHECK(res["accounts"].size() > 100);
}
