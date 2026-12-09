#pragma once

// Shared helpers for the unit tests. Tests (not the engine) may create temporary files.

#include <atomic>
#include <chrono>
#include <cstdlib>
#include <filesystem>
#include <fstream>
#include <memory>
#include <sstream>
#include <string>

#include <nlohmann/json.hpp>

#include "moveout/date.hpp"
#include "moveout/engine.hpp"
#include "moveout/risk_config.hpp"
#include "moveout/service_catalog.hpp"

namespace th {

using nlohmann::json;
namespace fs = std::filesystem;

constexpr const char* kToday = "2026-12-10";

// Finds the project root (the folder with config/services.json): $MOVEOUT_ROOT, the working
// directory, or up to three parents. Lets the tests run from the root, build/ or build/cmake.
inline std::string projectRoot() {
    static const std::string root = [] {
        if (const char* env = std::getenv("MOVEOUT_ROOT")) return std::string(env);
        fs::path p = fs::current_path();
        for (int i = 0; i < 4; ++i) {
            if (fs::exists(p / "config" / "services.json") && fs::exists(p / "engine")) return p.string();
            if (!p.has_parent_path() || p.parent_path() == p) break;
            p = p.parent_path();
        }
        return std::string(".");
    }();
    return root;
}

inline std::string configDir() { return (fs::path(projectRoot()) / "config").string(); }
inline std::string configFile(const std::string& name) { return (fs::path(configDir()) / name).string(); }
inline std::string fixture(const std::string& name) {
    return (fs::path(projectRoot()) / "engine" / "tests" / "fixtures" / name).string();
}

inline std::string readFile(const std::string& path) {
    std::ifstream in(path, std::ios::binary);
    std::stringstream ss;
    ss << in.rdbuf();
    return ss.str();
}

inline void writeFile(const std::string& path, const std::string& content) {
    std::ofstream out(path, std::ios::binary);
    out << content;
}

// A unique temporary directory, removed when the object goes out of scope.
class TempDir {
public:
    explicit TempDir(const std::string& tag) {
        static std::atomic<int> counter{0};
        path_ = fs::temp_directory_path() /
                ("moveout_test_" + tag + "_" + std::to_string(counter++) + "_" +
                 std::to_string(std::chrono::steady_clock::now().time_since_epoch().count()));
        fs::create_directories(path_);
    }
    ~TempDir() {
        std::error_code ec;
        fs::remove_all(path_, ec);
    }
    TempDir(const TempDir&) = delete;
    TempDir& operator=(const TempDir&) = delete;

    std::string path() const { return path_.string(); }
    std::string file(const std::string& name) const { return (path_ / name).string(); }

    // Copies config/ and lets the caller edit risk_weights.json.
    void copyConfig() const {
        fs::copy_file(configFile("services.json"), path_ / "services.json", fs::copy_options::overwrite_existing);
        fs::copy_file(configFile("risk_weights.json"), path_ / "risk_weights.json", fs::copy_options::overwrite_existing);
    }

private:
    fs::path path_;
};

inline json loadJson(const std::string& path) { return json::parse(readFile(path)); }

inline const moveout::Engine& engine() {
    static const moveout::Engine e(configDir());
    return e;
}

inline const moveout::ServiceCatalog& catalog() { return engine().catalog(); }
inline const moveout::RiskConfig& riskConfig() { return engine().riskConfig(); }

inline std::string daysBefore(int days, const std::string& today = kToday) {
    return moveout::Date(today).plusDays(-days).iso();
}

inline json baseRequest(const std::string& type = "email") {
    return json{{"schema_version", 1},
                {"today", kToday},
                {"identifier", {{"type", type}, {"provider", type == "email" ? "gmail" : "none"}}},
                {"scenario", type == "email" ? "graduation" : "phone_change"},
                {"deadline", nullptr},
                {"breach_check", "not_checked"},
                {"verification", "email_otp"},
                {"synthetic", false},
                {"evidence", json::array()},
                {"user_states", json::object()}};
}

inline json emailItem(const std::string& sender, const std::string& text, const json& date, bool hasCode = false) {
    return json{{"source", "email"}, {"sender", sender}, {"text", text}, {"date", date}, {"has_code", hasCode}};
}

inline json smsItem(const std::string& sender, const std::string& text, const json& date, bool hasCode = false) {
    return json{{"source", "sms"}, {"sender", sender}, {"text", text}, {"date", date}, {"has_code", hasCode}};
}

inline json breachItem(const std::string& hint, const json& date, const json& classes) {
    return json{{"source", "breach"}, {"service_hint", hint}, {"date", date}, {"classes", classes}};
}

// Golden fixtures (CLAUDE.md section 9 / PHASE1_PROMPT.md).
inline json goldenRevolut() {
    json r = baseRequest("email");
    r["evidence"].push_back(emailItem("Revolut <no-reply@revolut.com>", "Your verification code", daysBefore(7), true));
    return r;
}
inline json goldenNovaPay() {
    json r = baseRequest("phone");
    r["evidence"].push_back(smsItem("NovaPay", "Your login code is", daysBefore(3), true));
    return r;
}
inline json goldenSpotify() {
    json r = baseRequest("email");
    r["evidence"].push_back(emailItem("Spotify <no-reply@spotify.com>", "Welcome to Spotify", daysBefore(730)));
    return r;
}

inline const json* findAccount(const json& response, const std::string& id) {
    for (const auto& a : response.at("accounts")) {
        if (a.at("id") == id) return &a;
    }
    return nullptr;
}

inline int factorValue(const json& account, const std::string& name) {
    for (const auto& f : account.at("factors")) {
        if (f.at("name") == name) return f.at("value_hundredths").get<int>();
    }
    return -1;
}

}  // namespace th
