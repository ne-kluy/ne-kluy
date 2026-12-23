#include "tasks.hpp"

#include "app.hpp"

namespace nk {

bool isLate(const Task& task, const std::string& today) {
    return !task.done && !task.due.empty() && task.due < today;
}

bool matches(const Task& task, Show show, const std::string& today) {
    switch (show) {
        case Show::Open: return !task.done;
        case Show::Late: return isLate(task, today);
        case Show::Done: return task.done;
        case Show::All: break;
    }
    return true;
}

std::vector<Task> selectTasks(const std::vector<Task>& tasks, Show show, const std::string& today) {
    std::vector<Task> out;
    for (const Task& task : tasks) {
        if (matches(task, show, today)) out.push_back(task);
    }
    return out;
}

std::vector<Task> findTasks(const std::vector<Task>& tasks, const std::string& text) {
    const std::string wanted = foldCase(text);
    std::vector<Task> out;
    for (const Task& task : tasks) {
        if (foldCase(task.title).find(wanted) != std::string::npos) out.push_back(task);
    }
    return out;
}

TaskCounts countTasks(const std::vector<Task>& tasks, const std::string& today) {
    TaskCounts counts;
    for (const Task& task : tasks) {
        ++counts.total;
        if (task.done) ++counts.done;
        else ++counts.open;
        if (isLate(task, today)) ++counts.late;
    }
    return counts;
}

std::optional<Task> nearestTask(const std::vector<Task>& tasks, const std::string& today) {
    std::optional<Task> best;
    for (const Task& task : tasks) {
        if (task.done || task.due.empty() || task.due < today) continue;
        if (!best || task.due < best->due) best = task;
    }
    return best;
}

}  // namespace nk
