#include "core/types.hpp"

#include <stdexcept>

namespace ocrpro {

const char* to_string(ConfidenceLevel level) {
  switch (level) {
    case ConfidenceLevel::High: return "high";
    case ConfidenceLevel::Medium: return "medium";
    case ConfidenceLevel::Low: return "low";
    case ConfidenceLevel::VeryLow: return "very_low";
  }
  return "very_low";
}

ConfidenceLevel confidence_level_from_string(std::string_view s) {
  if (s == "high") return ConfidenceLevel::High;
  if (s == "medium") return ConfidenceLevel::Medium;
  if (s == "low") return ConfidenceLevel::Low;
  if (s == "very_low") return ConfidenceLevel::VeryLow;
  throw std::invalid_argument("unknown confidence level: " + std::string(s));
}

const char* to_string(TextKind kind) {
  switch (kind) {
    case TextKind::Chinese: return "zh";
    case TextKind::English: return "en";
    case TextKind::Mixed: return "mixed";
    case TextKind::Formula: return "formula";
    case TextKind::Number: return "number";
    case TextKind::Other: return "other";
  }
  return "other";
}

TextKind text_kind_from_string(std::string_view s) {
  if (s == "zh" || s == "chinese") return TextKind::Chinese;
  if (s == "en" || s == "english") return TextKind::English;
  if (s == "mixed") return TextKind::Mixed;
  if (s == "formula") return TextKind::Formula;
  if (s == "number") return TextKind::Number;
  if (s == "other") return TextKind::Other;
  throw std::invalid_argument("unknown text kind: " + std::string(s));
}

const char* to_string(ErrorCode code) {
  switch (code) {
    case ErrorCode::Ok: return "ok";
    case ErrorCode::InvalidArgument: return "invalid_argument";
    case ErrorCode::NotFound: return "not_found";
    case ErrorCode::IoError: return "io_error";
    case ErrorCode::ParseError: return "parse_error";
    case ErrorCode::UnsupportedVersion: return "unsupported_version";
    case ErrorCode::NotAvailable: return "not_available";
    case ErrorCode::Cancelled: return "cancelled";
    case ErrorCode::Internal: return "internal";
  }
  return "internal";
}

}  // namespace ocrpro
