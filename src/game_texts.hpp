#pragma once
// Тексты игр. Все люди, магазины и сообщения вымышлены.
#include <string>
#include <vector>

namespace nk::texts {

struct Part { std::string text, why; };  // why пустое: обычная фраза
struct Letter { std::string from; std::vector<Part> parts; };
struct Reply { std::string text; int points; std::string note; };
struct Step { std::string says; std::vector<Reply> replies; };
struct Talk { std::string who; std::vector<Step> steps; std::string ending; };
struct Shop { std::string title, name; };
struct WeakWord { std::string text, why; };

const std::vector<Letter>& letters();
const std::vector<Talk>& talks();
const std::vector<Shop>& shops();
const std::vector<std::string>& strongWords();
const std::vector<WeakWord>& weakWords();

}  // namespace nk::texts
