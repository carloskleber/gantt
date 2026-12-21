// Desfazer/refazer por instantâneos do projeto inteiro (SDD §5.4).
#pragma once
#include "model.hpp"
#include <deque>

namespace gantt {

class History {
public:
    explicit History(size_t limit = 200) : limit_(limit) {}
    // Chamar ANTES de alterar o projeto: guarda o estado atual.
    void push(const Project& before);
    bool canUndo() const { return !undo_.empty(); }
    bool canRedo() const { return !redo_.empty(); }
    // Troca 'current' pelo estado anterior/seguinte. false se não houver.
    bool undo(Project& current);
    bool redo(Project& current);
    void clear();
    // Controle de "alterado desde o último salvamento".
    void markSaved() { savedVersion_ = version_; }
    void markDirty() { savedVersion_ = -1; }      // documento sem arquivo correspondente (importado)
    bool isDirty() const { return version_ != savedVersion_; }
private:
    struct Entry { Project p; long long version; };
    std::deque<Entry> undo_, redo_;
    size_t limit_;
    long long version_ = 0, counter_ = 0, savedVersion_ = 0;
};

} // namespace gantt
