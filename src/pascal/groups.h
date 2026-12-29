// MIT License, see LICENSE
#pragma once

#include "pascal/model.h"
#include "pascal/pascal.h"
#include "support/hash.h"

namespace Ftl::Pascal {

// Partitions a program into native objects. Each group is translated on its
// own from the bound declarations, with copies of the small inline bodies it
// takes from other groups.
struct Groups {
    explicit Groups(Compiler& c, bool separate);
    ~Groups() { c.groups = nullptr; }
    void prepare(Routine* r); // bind a routine whose analysis a caller needs
    usize count() const { return members.size(); }
    usize weight(usize group) const;
    Program::Group translate(usize group);
    String key(usize group, const String& imports);

private:
    struct Body {
        String text;
        Vec<Routine*> calls;
    };
    // Class tables and global variables of the whole program.
    struct Root {
        String metadata, storage;
        Vec<Routine*> calls; // methods named by interface tables
    };
    struct Unit {
        Hash128 interface; // without the headers of its own routines
        Hash128 declarations, implementation;
        Vec<Hash128> exported;
        Vec<const Lexeme*> words; // each identifier in the unit once
        usize tokens = 0;
    };

    Compiler& c;
    const bool whole;
    Vec<Vec<Routine*>> members;
    // Anything created past these belongs to a specialization that only a
    // routine body asked for. Several groups can contain identical copies.
    usize known_types, known_functions;

    // Units with generics, whose specializations can register late class
    // constructors. Specializations that the declarations ask for have their
    // storage in group zero and their code with the generic.
    UnorderedSet<const Module*> generic_units;
    UnorderedSet<String> known_instances;

    usize current = 0;
    Body* output = nullptr;
    UnorderedMap<Routine*, Body> inlines;
    UnorderedSet<Routine*> bound, quiet;
    UnorderedMap<Module*, Unit> units;
    u32 query = 0;
    StringMap<Routine*> by_name;
    Optional<Root> root_;

    bool local_prototype(const Routine* r) const;
    bool importable(const Routine* r) const;
    bool on_demand(Routine* r) const;
    void bind(Routine* r, Body& out);
    void examine(Routine* r);

    const Root& root();
    String startup(usize group, Body& out);
    // Units whose private declarations a group refers to.
    UnorderedSet<Module*> sources(usize group, const Vec<Routine*>& uses) const;
    String declarations(usize group, const Vec<Routine*>& uses, const UnorderedSet<Module*>& from, Mentions& used);
    String instances(const Mentions& used) const;
    String imported(const Vec<Routine*>& uses);

    const Unit& hashes(Module* m) const { return units.at(m); }
    void hash_units();
    Hash128 hash(Range range, Vec<Range> skip = {}) const;
    Hash128 hash(Routine* r) const;
    Hash128 visible(Module* m);
    Hash128 own(Module* m) const;
    bool reads_heap_status() const;
    String result(Routine* r) const;
    bool unchanged(const String& imports);
};

} // namespace Ftl::Pascal
