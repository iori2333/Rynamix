#include "dnx/decoration.h"

namespace dnx {
void to_json(nlohmann::json &data, const DecorationSelection &selection) {
  data = nlohmann::json::object();
  for (std::size_t i = 0; i < decorationKeys.size(); ++i) {
    data[decorationKeys[i]] = selection.paths[i];
  }
}

void from_json(const nlohmann::json &input, DecorationSelection &selection) {
  nlohmann::json data = DecorationSelection{};
  data.update(input);
  for (std::size_t i = 0; i < decorationKeys.size(); ++i) {
    data.at(decorationKeys[i]).get_to(selection.paths[i]);
  }
}
} // namespace dnx
