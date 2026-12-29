// MIT License, see LICENSE
#pragma once

#include "pascal/model.h"

namespace Ftl::Pascal {

// The object partition and the declarations each part depends on. Binding
// records calls in the current group, or in a reusable inline body. Only
// after binding do we know the transitive imports of each group.
struct Groups {
    Compiler& c;
    Translation output;
    explicit Groups(Compiler& c, bool separate);
    void routine(Routine* r);
    void begin_unit(Module* m, const String& entry);
    void finish();

private:
    struct InlineBody {
        String text;
        Vec<Routine*> calls;
    };
    Vec<Vec<Routine*>> uses;
    UnorderedMap<Routine*, InlineBody> inlines;
    UnorderedMap<Module*, String> imports;
    String globals;
    bool local_prototype(const Routine* r) const;
    void import_bodies(usize group);
    void declarations();
};

} // namespace Ftl::Pascal
