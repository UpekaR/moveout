#include "moveout/cli.hpp"

#include <istream>
#include <new>
#include <ostream>
#include <string>

#include <nlohmann/json.hpp>

#include "moveout/engine.hpp"
#include "moveout/engine_session.hpp"
#include "moveout/errors.hpp"
#include "moveout/request.hpp"

namespace moveout {

namespace {
int writeError(std::ostream& out, const std::string& message, int code) {
    try {
        out << nlohmann::json{{"error", message}, {"code", code}}.dump(-1, ' ', true) << "\n";
        out.flush();
    } catch (...) {
    }
    return code;
}

std::string readAll(std::istream& in) {
    std::string data;
    char buf[65536];
    while (in.read(buf, sizeof buf) || in.gcount() > 0) {
        data.append(buf, static_cast<std::size_t>(in.gcount()));
        if (data.size() > RequestParser::kMaxRequestBytes) throw ValidationError("request is larger than 5 MB");
    }
    return data;
}
}  // namespace

int runCli(int argc, char** argv, std::istream& in, std::ostream& out, std::ostream& err) {
    try {
        std::string configDir = "config";
        for (int i = 1; i < argc; ++i) {
            const std::string arg = argv[i] ? argv[i] : "";
            if (arg == "--version") {
                out << "moveout_engine " << kEngineVersion << "\n";
                return 0;
            }
            if (arg == "--config-dir") {
                if (i + 1 >= argc || !argv[i + 1]) return writeError(out, "--config-dir needs a path", 2);
                configDir = argv[++i];
                continue;
            }
            return writeError(out, "unknown argument", 2);
        }

        EngineSession session(err);
        try {
            const Engine engine(configDir);
            const std::string input = readAll(in);
            nlohmann::json request;
            try {
                request = nlohmann::json::parse(input);
            } catch (const nlohmann::json::exception&) {  // parse_error, number overflow, ...
                throw ValidationError("request is not valid JSON");
            }
            const nlohmann::json response = engine.run(request);
            session.setAccountCount(static_cast<int>(response.at("accounts").size()));
            out << response.dump(-1, ' ', true) << "\n";
            out.flush();
            return 0;
        } catch (const ValidationError& e) {
            return writeError(out, e.what(), 2);
        } catch (const ConfigError& e) {
            return writeError(out, e.what(), 3);
        }
    } catch (const std::bad_alloc&) {
        return writeError(out, "Analysis failed.", 1);
    } catch (...) {
        return writeError(out, "Analysis failed.", 1);
    }
}

}  // namespace moveout
