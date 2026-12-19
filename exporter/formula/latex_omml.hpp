#pragma once

#include <string>

namespace ocrpro::exporter {

/// Converts a supported subset of LaTeX math (fractions, roots, scripts, Greek
/// letters, common operators/functions) into an OMML `<m:oMath>` fragment that can
/// be embedded inside a WordprocessingML paragraph. Returns an empty string when the
/// input is empty or uses unsupported constructs, so callers can fall back to plain
/// text instead of emitting malformed or invented math.
std::string latex_to_omml(const std::string& latex);

/// True when the input can be converted losslessly by `latex_to_omml`.
bool can_convert_latex_to_omml(const std::string& latex);

}  // namespace ocrpro::exporter
