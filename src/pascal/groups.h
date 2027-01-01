// MIT License, see LICENSE
#pragma once

#include "pascal/model.h"
#include "pascal/pascal.h"
#include "support/hash.h"

namespace Ftl::Pascal {

inline Module* module_of(const Routine* r) { return r->scope ? r->scope->module : nullptr; }

// Each group compiles to one object and may inline routines from other groups.
struct Groups {
    explicit Groups(Compiler& c, bool separate);
    ~Groups() { c.groups = nullptr; }
    void prepare(Routine* r); // bind a callee for analysis
    usize count() const { return members.size(); }
    usize weight(usize group) const;
    Program::Group translate(usize group);
    void write_program(const Program::Sink& sink, bool trees);
    String key(usize group, const String& imports);

private:
    struct Body {
        String text;
        Lines lines; // position at its end
        Vec<Routine*> calls;
    };
    struct Pieces;
    // Class tables and global variables of the whole program.
    struct Root {
        String metadata, storage;
        Vec<Routine*> calls; // methods named by interface tables
    };
    struct Unit {
        Hash128 interface; // excludes routine headers
        Hash128 declarations, implementation;
        Vec<Hash128> exported;
        // Implementation details that affect callers, keyed by routine name.
        // Use nullptr for implicit calls such as property accessors.
        UnorderedMap<const Lexeme*, Hash128> contracts;
        Vec<const Routine*> operators; // private and exported
        // Routine start and cumulative token count of preceding routines.
        struct Gap { At at; usize before; };
        Vec<Gap> gaps;
        usize place(At begin, At at) const;
        Vec<const Lexeme*> words; // distinct identifiers
        bool delphi_order = false;
    };

    Compiler& c;
    const bool whole;
    Vec<Vec<Routine*>> members;
    // Entries beyond these counts are specializations created during body
    // binding. Multiple groups may emit the same specialization.
    usize known_types, known_functions, known_generics;

    // Units that may register class constructors during specialization.
    UnorderedSet<const Module*> generic_units;
    UnorderedSet<String> known_instances;

    usize current = 0;
    Body* output = nullptr;
    UnorderedMap<Routine*, Body> inlines;
    Vec<Routine*> analyzed; // foreign bodies used to decide argument order
    UnorderedSet<Routine*> bound, quiet;
    UnorderedMap<Module*, Unit> units;
    u32 query = 0;
    // Resolve dependencies recorded in the previous build.
    StringMap<Routine*> by_name;
    StringMap<const Type*> classes;
    StringMap<Module*> unit_names;
    UnorderedMap<Module*, Hash128> visible_;
    Optional<Root> root_;

    bool local_prototype(const Routine* r) const;
    bool importable(const Routine* r) const;
    bool on_demand(Routine* r) const;
    static void append(Body& out, const Routine* r, const Body& routine);
    void bind(Routine* r, Body& out);
    void emit_body(Routine* r, Body& out);
    void examine(Routine* r);
    void check_unused_generics(usize group);

    const Root& root();
    String startup(usize group, Body& out);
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
    bool needs_value_ops() const;
    void emit_runtime(String& out) const;
    String result(Routine* r) const;
    bool unchanged(const String& imports);
};

} // namespace Ftl::Pascal
