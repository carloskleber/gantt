#include "history.hpp"

namespace gantt {

void History::push(const Project& before) {
    undo_.push_back(Entry{ before, version_ });
    if (undo_.size() > limit_) undo_.pop_front();
    redo_.clear();
    version_ = ++counter_;
}

bool History::undo(Project& current) {
    if (undo_.empty()) return false;
    Entry e = std::move(undo_.back());
    undo_.pop_back();
    redo_.push_back(Entry{ std::move(current), version_ });
    current = std::move(e.p);
    version_ = e.version;
    return true;
}

bool History::redo(Project& current) {
    if (redo_.empty()) return false;
    Entry e = std::move(redo_.back());
    redo_.pop_back();
    undo_.push_back(Entry{ std::move(current), version_ });
    current = std::move(e.p);
    version_ = e.version;
    return true;
}

void History::clear() {
    undo_.clear(); redo_.clear();
    version_ = savedVersion_ = counter_ = 0;
}

} // namespace gantt
