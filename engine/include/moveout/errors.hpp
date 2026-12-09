#pragma once

#include <stdexcept>

namespace moveout {

// Base class of every error the engine raises on purpose. Messages must be safe to show
// to the user: they never contain request content (senders, subjects, identifiers).
class EngineError : public std::runtime_error {
public:
    using std::runtime_error::runtime_error;
};

// Bad request (invalid JSON, schema, enum, limit). CLI exit code 2.
class ValidationError : public EngineError {
public:
    using EngineError::EngineError;
};

// Bad or missing file in config/. CLI exit code 3.
class ConfigError : public EngineError {
public:
    using EngineError::EngineError;
};

}  // namespace moveout
