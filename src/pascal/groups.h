// MIT License, see LICENSE
#pragma once

#include "pascal/model.h"
#include "pascal/pascal.h"
#include "support/hash.h"

namespace Ftl::Pascal {

inline Module* module_of(const Routine* r) { return r->scope ? r->scope->module : nullptr; }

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
        // How to call its routines, as far as an implementation decides. Under
        // no name if a caller need not mention one, as with property accessors.
        UnorderedMap<const Lexeme*, Hash128> contracts;
        Vec<const Routine*> operators; // private ones, found without a name
        // Where each routine starts and how many tokens they take up to there.
        struct Gap { At at; usize before; };
        Vec<Gap> gaps;
        usize place(At begin, At at) const;
        Vec<const Lexeme*> words; // each identifier in the unit once
        usize tokens = 0;
    };

    Compiler& c;
    const bool whole;
    Vec<Vec<Routine*>> members;
    // Anything created past these belongs to a specialization that only a
    // routine body asked for. Several groups can contain identical copies.
    usize known_types, known_functions, known_generics;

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
    // What the lists of earlier builds name.
    StringMap<Routine*> by_name;
    StringMap<const Type*> classes;
    StringMap<Module*> unit_names;
    UnorderedMap<Module*, Hash128> visible_;
    Optional<Root> root_;

    bool local_prototype(const Routine* r) const;
    bool importable(const Routine* r) const;
    bool on_demand(Routine* r) const;
    void bind(Routine* r, Body& out);
    void examine(Routine* r);
    void check_unused_generics(usize group);

    const Root& root();
    String startup(usize group, Body& out);
    // Units whose private declarations a group refers to.
    UnorderedSet<Module*> sources(usize group, const Vec<Routine*>& uses) const;
    String declarations(usize group, const Vec<Routine*>& uses, const UnorderedSet<Module*>& from, Mentions& used);
    String instances(const Mentions& used) const;
    String imported(const Vec<Routine*>& uses);

    const Unit& hashes(Module* m) const { return units.at(m); }
    void hash_units();
    void hash_contracts();
    template<class F> static void add_contracts(Hasher& h, const Unit& unit, F&& relevant);
    Hash128 hash(Range range, Vec<Range> skip = {}) const;
    Hash128 hash(Routine* r) const;
    Hash128 visible(Module* m);
    Hash128 own(Module* m) const;
    void add_specializations(Hasher& h, usize group);
    bool reads_heap_status() const;
    String result(Routine* r) const;
    bool unchanged(const String& imports);
};

} // namespace Ftl::Pascal
