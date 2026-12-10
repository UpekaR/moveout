#include <algorithm>
#include <sstream>
#include <string>
#include <vector>

#include "moveout/cli.hpp"
#include "test_helpers.hpp"
#include "test_runner.hpp"

namespace {
struct CliResult {
    int code;
    std::string out;
    std::string err;
};

CliResult runCli(const std::vector<std::string>& args, const std::string& input) {
    std::vector<std::string> storage = {"moveout_engine"};
    storage.insert(storage.end(), args.begin(), args.end());
    std::vector<char*> argv;
    for (auto& s : storage) argv.push_back(&s[0]);
    argv.push_back(nullptr);
    std::istringstream in(input);
    std::ostringstream out;
    std::ostringstream err;
    const int code = moveout::runCli(static_cast<int>(storage.size()), argv.data(), in, out, err);
    return {code, out.str(), err.str()};
}

CliResult runWithConfig(const std::string& input) { return runCli({"--config-dir", th::configDir()}, input); }

// stdout must hold exactly one object {"error": "...", "code": n} and nothing else.
bool isOnlyErrorObject(const CliResult& r) {
    try {
        const th::json j = th::json::parse(r.out);
        return j.is_object() && j.size() == 2 && j.contains("error") && j["error"].is_string() &&
               j.contains("code") && j["code"] == r.code;
    } catch (...) {
        return false;
    }
}
}  // namespace

TEST_CASE(cli_sample_request_exit_0_valid_json) {
    const CliResult r = runWithConfig(th::readFile(th::fixture("sample_request.json")));
    CHECK_EQ(r.code, 0);
    th::json j;
    bool parsed = true;
    try {
        j = th::json::parse(r.out);
    } catch (...) {
        parsed = false;
    }
    CHECK(parsed);
    if (parsed) {
        CHECK_EQ(j["schema_version"].get<int>(), 1);
        CHECK(j["accounts"].size() >= 3);
    }
    // EngineSession: exactly one stderr line, nothing personal.
    CHECK(r.err.rfind("moveout_engine: ", 0) == 0);
    CHECK(r.err.find(" accounts in ") != std::string::npos);
    CHECK_EQ(std::count(r.err.begin(), r.err.end(), '\n'), 1);
}

TEST_CASE(cli_invalid_json_exit_2) {
    const CliResult r = runWithConfig(th::readFile(th::fixture("invalid_json.txt")));
    CHECK_EQ(r.code, 2);
    CHECK(isOnlyErrorObject(r));
    for (const char* bad : {"", "null", "[]", "42", "{\"schema_version\": 1"}) {
        const CliResult b = runWithConfig(bad);
        CHECK_EQ(b.code, 2);
        CHECK(isOnlyErrorObject(b));
    }
}

TEST_CASE(cli_schema_version_2_exit_2) {
    const CliResult r = runWithConfig(th::readFile(th::fixture("bad_schema.json")));
    CHECK_EQ(r.code, 2);
    CHECK(isOnlyErrorObject(r));
    th::json req = th::goldenRevolut();
    req["schema_version"] = 2;
    CHECK_EQ(runWithConfig(req.dump()).code, 2);
    req["schema_version"] = "1";
    CHECK_EQ(runWithConfig(req.dump()).code, 2);
}

TEST_CASE(cli_identifier_value_rejected) {
    th::json req = th::goldenRevolut();
    req["identifier"]["value"] = "someone@example.org";
    const CliResult r = runWithConfig(req.dump());
    CHECK_EQ(r.code, 2);
    CHECK(isOnlyErrorObject(r));
    CHECK(r.out.find("identifier values must not be sent to the engine") != std::string::npos);
    CHECK(r.out.find("someone") == std::string::npos);  // the error never echoes input
}

TEST_CASE(cli_string_of_301_chars_exit_2) {
    th::json req = th::goldenRevolut();
    req["evidence"][0]["text"] = std::string(301, 'a');
    CHECK_EQ(runWithConfig(req.dump()).code, 2);
    req["evidence"][0]["text"] = std::string(300, 'a');
    CHECK_EQ(runWithConfig(req.dump()).code, 0);
    req["evidence"][0]["text"] = "ok";
    req["user_states"][std::string(101, 'k')] = {{"status", "pending"}};
    CHECK_EQ(runWithConfig(req.dump()).code, 2);
}

TEST_CASE(cli_broken_config_dir_exit_3) {
    const std::string sample = th::readFile(th::fixture("sample_request.json"));
    CliResult r = runCli({"--config-dir", th::projectRoot() + "/no/such/dir"}, sample);
    CHECK_EQ(r.code, 3);
    CHECK(isOnlyErrorObject(r));
    r = runCli({"--config-dir", th::fixture("bad_weights")}, sample);
    CHECK_EQ(r.code, 3);
    CHECK(isOnlyErrorObject(r));
}

TEST_CASE(cli_version_and_arguments) {
    CliResult r = runCli({"--version"}, "");
    CHECK_EQ(r.code, 0);
    CHECK_EQ(r.out, std::string("moveout_engine 0.2.0\n"));
    r = runCli({"--verbose"}, "{}");
    CHECK_EQ(r.code, 2);
    CHECK(isOnlyErrorObject(r));
    r = runCli({"--config-dir"}, "{}");
    CHECK_EQ(r.code, 2);
    CHECK(isOnlyErrorObject(r));
    r = runCli({"someone@example.org"}, "{}");  // data is never accepted through argv
    CHECK_EQ(r.code, 2);
}

TEST_CASE(cli_rejects_unsanitized_evidence) {
    th::json req = th::goldenRevolut();
    req["evidence"][0]["text"] = "Your code is 123456";  // unmasked digits
    CHECK_EQ(runWithConfig(req.dump()).code, 2);
    req["evidence"][0]["text"] = "Sent to someone@example.org";  // an address in free text
    CHECK_EQ(runWithConfig(req.dump()).code, 2);
    req = th::goldenRevolut();
    req["evidence"][0]["sender"] = "+371 2000 0000";
    CHECK_EQ(runWithConfig(req.dump()).code, 2);
    req = th::goldenRevolut();
    req["password"] = "hunter";  // unknown top-level field
    CHECK_EQ(runWithConfig(req.dump()).code, 2);
    req = th::goldenRevolut();
    req["evidence"][0]["raw_headers"] = "x";  // unknown evidence field
    CHECK_EQ(runWithConfig(req.dump()).code, 2);
    req = th::goldenRevolut();
    req["evidence"].push_back(th::breachItem("LinkedIn", "2016-05-01", th::json::array({"Passwords"})));
    CHECK_EQ(runWithConfig(req.dump()).code, 2);  // breach evidence needs breach_check "checked"
    req["breach_check"] = "checked";
    CHECK_EQ(runWithConfig(req.dump()).code, 0);
    // Masked text is accepted: digits replaced with a bullet (U+2022).
    req["evidence"][0]["text"] = "Your code is \xE2\x80\xA2\xE2\x80\xA2\xE2\x80\xA2\xE2\x80\xA2\xE2\x80\xA2\xE2\x80\xA2";
    CHECK_EQ(runWithConfig(req.dump()).code, 0);
}

TEST_CASE(cli_validation_errors_map_to_exit_2) {
    struct Mutation {
        const char* key;
        th::json value;
    };
    const Mutation mutations[] = {{"today", 5},         {"today", "10/12/2026"}, {"scenario", "vacation"},
                                  {"breach_check", "maybe"}, {"verification", "sms"}, {"synthetic", "no"},
                                  {"evidence", "none"}, {"deadline", "2026-02-30"}, {"user_states", th::json::array()}};
    for (const auto& m : mutations) {
        th::json req = th::goldenRevolut();
        req[m.key] = m.value;
        const CliResult r = runWithConfig(req.dump());
        CHECK_EQ(r.code, 2);
        CHECK(isOnlyErrorObject(r));
    }
    th::json req = th::goldenRevolut();
    req.erase("today");
    CHECK_EQ(runWithConfig(req.dump()).code, 2);
    req = th::goldenRevolut();
    req["identifier"]["type"] = "fax";
    CHECK_EQ(runWithConfig(req.dump()).code, 2);
    req = th::goldenRevolut();
    req["evidence"][0]["source"] = "fax";
    CHECK_EQ(runWithConfig(req.dump()).code, 2);
    req = th::goldenRevolut();
    req["user_states"]["revolut"] = {{"status", "done"}};
    CHECK_EQ(runWithConfig(req.dump()).code, 2);
    req = th::goldenRevolut();
    req["evidence"][0]["has_code"] = "yes";
    CHECK_EQ(runWithConfig(req.dump()).code, 2);
}

TEST_CASE(cli_size_limits) {
    // > 5 MB of input is refused before parsing.
    const std::string huge = "[" + std::string(5u * 1024u * 1024u + 10u, ' ') + "]";
    const CliResult r = runWithConfig(huge);
    CHECK_EQ(r.code, 2);
    CHECK(isOnlyErrorObject(r));
    // > 20,000 evidence items.
    th::json req = th::baseRequest("email");
    const th::json item = th::emailItem("a@b.example", "x", nullptr);
    req["evidence"] = th::json::array();
    for (int i = 0; i < 20001; ++i) req["evidence"].push_back(item);
    CHECK_EQ(runWithConfig(req.dump()).code, 2);
}

TEST_CASE(cli_no_exception_escapes) {
    // Random and hostile inputs: runCli must always return a code in {0,1,2,3} and never throw.
    const std::vector<std::string> inputs = {
        "\xff\xfe\x00garbage", "{\"a\":", "[[[[[[[[[[[[[[[[[[[[[[[[[[[[[[[[[[[[[[[[]]]]]]]]]]]]]]]]]]]]]]]]]]]]]]]]]]]]]]]]",
        "{\"schema_version\":1e400}", "{\"schema_version\":1,\"today\":\"2026-12-10\",\"evidence\":[{}]}",
        std::string("{\"x\":\"") + std::string(1000, '\\') + "\"}", "\"\\ud800\""};
    for (const auto& in : inputs) {
        bool threw = false;
        int code = -1;
        try {
            code = runWithConfig(in).code;
        } catch (...) {
            threw = true;
        }
        CHECK(!threw);
        CHECK(code >= 0 && code <= 3);
        CHECK(code != 0);
    }
}

TEST_CASE(cli_format_markdown_and_html_print_only_the_report) {
    const std::string sample = th::readFile(th::fixture("sample_request.json"));
    CliResult r = runCli({"--config-dir", th::configDir(), "--format", "markdown"}, sample);
    CHECK_EQ(r.code, 0);
    CHECK(r.out.rfind("# MoveOut migration report", 0) == 0);
    CHECK(r.out.find("\"schema_version\"") == std::string::npos);
    r = runCli({"--format", "html", "--config-dir", th::configDir()}, sample);
    CHECK_EQ(r.code, 0);
    CHECK(r.out.rfind("<!DOCTYPE html>", 0) == 0);
    CHECK(r.out.find("</html>") != std::string::npos);
    CHECK(r.out.find("\"schema_version\"") == std::string::npos);
    r = runCli({"--config-dir", th::configDir(), "--format", "json"}, sample);
    CHECK_EQ(r.code, 0);
    CHECK(th::json::parse(r.out)["schema_version"] == 1);
}

TEST_CASE(cli_format_unknown_or_missing_exit_2) {
    const std::string sample = th::readFile(th::fixture("sample_request.json"));
    CliResult r = runCli({"--config-dir", th::configDir(), "--format", "pdf"}, sample);
    CHECK_EQ(r.code, 2);
    CHECK(isOnlyErrorObject(r));
    CHECK(r.out.find("pdf") == std::string::npos);  // the error never echoes the value
    r = runCli({"--config-dir", th::configDir(), "--format"}, sample);
    CHECK_EQ(r.code, 2);
    CHECK(isOnlyErrorObject(r));
}

TEST_CASE(cli_reports_field_validation) {
    th::json req = th::goldenRevolut();
    CliResult r = runWithConfig(req.dump());  // default: Markdown only
    th::json j = th::json::parse(r.out);
    CHECK(j.contains("report_markdown"));
    CHECK(!j.contains("report_html"));
    CHECK_EQ(j["report_files"]["markdown"]["extension"].get<std::string>(), std::string(".md"));
    req["reports"] = th::json::array({"html"});
    j = th::json::parse(runWithConfig(req.dump()).out);
    CHECK(j.contains("report_html"));
    CHECK(!j.contains("report_markdown"));
    CHECK_EQ(j["report_files"]["html"]["mime_type"].get<std::string>(), std::string("text/html; charset=utf-8"));
    CHECK(!j["report_files"].contains("markdown"));
    req["reports"] = th::json::array({"markdown", "html"});
    j = th::json::parse(runWithConfig(req.dump()).out);
    CHECK(j.contains("report_html") && j.contains("report_markdown"));
    for (const th::json& bad : {th::json::array({"pdf"}), th::json::array({"html", "html"}), th::json("html"),
                                th::json::array({"json"}), th::json::array({1})}) {
        req["reports"] = bad;
        r = runWithConfig(req.dump());
        CHECK_EQ(r.code, 2);
        CHECK(isOnlyErrorObject(r));
    }
}

TEST_CASE(cli_source_field_validation) {
    th::json req = th::goldenRevolut();
    th::json j = th::json::parse(runWithConfig(req.dump()).out);
    CHECK_EQ(j["source"].get<std::string>(), std::string("live"));  // derived: email_otp -> live
    req["source"] = "import";
    CHECK_EQ(th::json::parse(runWithConfig(req.dump()).out)["source"].get<std::string>(), std::string("import"));
    req["source"] = "demo";  // synthetic is false
    CliResult r = runWithConfig(req.dump());
    CHECK_EQ(r.code, 2);
    req["source"] = "live";
    req["synthetic"] = true;
    CHECK_EQ(runWithConfig(req.dump()).code, 2);
    req["source"] = "elsewhere";
    req["synthetic"] = false;
    CHECK_EQ(runWithConfig(req.dump()).code, 2);
}
