// Обработка списка дел: отбор, поиск по тексту, подсчёт и ближайший срок.
#pragma once
#include <optional>
#include <string>
#include <vector>

#include "store.hpp"

namespace nk {

enum class Show { All, Open, Late, Done };
struct TaskCounts { int total = 0, open = 0, late = 0, done = 0; };

// Дата today записана как 2026-12-24, поэтому строки сравниваются как даты.
bool isLate(const Task& task, const std::string& today);
bool matches(const Task& task, Show show, const std::string& today);
std::vector<Task> selectTasks(const std::vector<Task>& tasks, Show show, const std::string& today);
std::vector<Task> findTasks(const std::vector<Task>& tasks, const std::string& text);  // без учёта регистра
TaskCounts countTasks(const std::vector<Task>& tasks, const std::string& today);
std::optional<Task> nearestTask(const std::vector<Task>& tasks, const std::string& today);  // невыполненное, ещё не просроченное

}  // namespace nk
