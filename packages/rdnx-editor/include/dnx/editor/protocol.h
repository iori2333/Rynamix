#pragma once

#include <string>
#include <vector>

#include <nlohmann/json.hpp>

#include <dnx/editor/document.h>
#include <dnx/editor/validator.h>

namespace dnx::editor {

nlohmann::json toJson(const NoteKey &key);
nlohmann::json toJson(const LocatedNote &item);
nlohmann::json toJson(const ValidationDiagnostic &diag);
nlohmann::json toJson(const InspectReport &report);
nlohmann::json toJson(const ApplyResult &result);

QueryFilter parseQueryFilter(const nlohmann::json &data);
EditOp parseEditOp(const nlohmann::json &data);
std::vector<EditOp> parseEditOps(const nlohmann::json &data);

} // namespace dnx::editor
