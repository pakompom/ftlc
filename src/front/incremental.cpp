// MIT License, see LICENSE
// Copyright (c) 2026 Rysana, Inc.

// A unity build has one set of C++ identities. Keep the parser after
// semantic analysis and re-enter it through the lazy method path, which
// already restores class scope, template bindings and hidden arguments.
namespace Edit {
enum Phase { Off, Record, First, Base, Update };
constexpr int stale = 75;
static Phase phase;
static void (*ready)(Program&);
static StringView path;
[[noreturn]] static void refresh(const char* why) {
    std::fprintf(stderr, "triac: refreshing program (%s)\n", why);
    std::fflush(stderr);
    _exit(stale);
}
static String source, updated;
static Vec<usize> lines;
struct Body {
    Func* f;
    SrcLoc loc;
    usize begin, end;
    bool changed = false;
    Vec<u32> callers;
};
static Vec<Body> bodies;

static void remember(Func* f, const Token& open, const Token& close) {
    if (open.kind != Tok::LBrace || close.kind != Tok::RBrace || f->runtime || f->is_ctor || f->tmpl_inst
        || f->implicit || f->va || f->ret_by_auto || f->constexpr_kind >= 2 || f->in_class || f->always_inline
        || f->friend_of() || (f->cls && f->cls->sd && f->cls->sd->is_closure)) return;
    const char* path = nullptr;
    u32 from, to;
    if (!diag_line_file(open.line, &path, &from) || !path || path != Edit::path
        || !diag_line_file(close.line, &path, &to) || !path || path != Edit::path) return;
    if (lines.empty()) {
        lines = {0, 0};
        for (usize k = 0; k < source.size(); ++k)
            if (source[k] == '\n') lines.push_back(k + 1);
    }
    if (from > to || to >= lines.size()) return;
    usize a = lines[from] + open.col - 1, b = lines[to] + close.col;
    if (a < b && b <= source.size() && source[a] == '{' && source[b - 1] == '}')
        bodies.push_back({f, open.loc(), a, b});
}
}

void Parser::prepare_edits() {
    // The process entry can import main like any other function. Leave
    // a synthesized initialization wrapper with the base, since reparsing
    // the source alone would lose the inserted constructor calls.
    bool wrapped = global_init_ && !global_init_->body->list().empty();
    erase_if(Edit::bodies, [&](const Edit::Body& b) {
        return b.loc.line <= lx_.edit_after || (wrapped && b.f == prog_.main) || !b.f->body || b.f->link;
    });
    bool supported = lx_.lib_load && lx_.plugins_used.empty() && lx_.collect_uses.empty() && !lx_.plugin_attr_lists
        && !parse_setup.unit_langs
        && lx_.asm_regs.empty() && lx_.asm_labels.empty() && lx_.weak_vars.empty()
        && lx_.pragma_targets.empty() && !lx_.sections;
    if (!Edit::bodies.empty() && !has_coro_ && supported) {
        std::ranges::sort(Edit::bodies, {}, &Edit::Body::begin);
        Edit::ready(prog_);
        if (Edit::phase == Edit::Update) edit_bodies();
    } else {
        std::fprintf(stderr, "triac: no eligible body in '%s', rebuilding normally\n", String(Edit::path).c_str());
        Edit::phase = Edit::Off;
        serialize_frontend(false);
    }
}

// Compare the declaration slices between bodies, including the entire
// directive prologue. This lets successive edits touch different functions
// without ever modifying the checkpoint or lexing the surrounding program.
void Parser::edit_bodies() {
    using namespace Edit;
    StringView old = source, now = updated;
    usize funcs = prog_.funcs.size(), vars = prog_.globals.size(), ids = func_by_id_.size();
    usize previous = 0;
    if (lx_.edit_macros) lx_.lazy_tables.push_back(lx_.edit_macros);
    install_diag_context();
    for (Body& b : bodies) {
        StringView between = old.substr(previous, b.begin - previous);
        if (!now.starts_with(between)) refresh("declaration changed");
        now.remove_prefix(between.size());
        previous = b.end;
        StringView original = old.substr(b.begin, b.end - b.begin);
        if (now.starts_with(original)) {
            now.remove_prefix(original.size());
            continue;
        }
        if (!now.starts_with('{')) refresh("missing opening brace");
        // Use the runtime's brace scanner, including its handling of quoted
        // braces and comments. The real lexer only sees the replacement.
        RawLexer scanner(now, lx_, toks_);
        Token marker;
        scanner.lazy_body(marker);
        auto& sp = lx_.lazy.back();
        sp.line = b.loc.line, sp.col = b.loc.col;
        sp.table = lx_.edit_macros ? u32(lx_.lazy_tables.size()) : 0;
        if (sp.len > now.size() || now.substr(0, sp.len).find('#') != StringView::npos)
            refresh("body directive");
        // Keep diagnostics on the new text even for incomplete edits.
        StringView block = now.substr(0, sp.len);
        u32 line = b.loc.line;
        usize start = usize(now.data() - updated.data());
        while (start && updated[start - 1] != '\n') --start;
        StringView text(updated.data() + start, usize(block.end() - updated.data()) - start);
        for (StringView part : split(text, '\n')) diag_set_line_text(line++, String(part));
        now.remove_prefix(sp.len);
        usize at = toks_.size(), capacity = toks_.capacity();
        Token eof = toks_.back();
        lex_lazy_body(lx_, u32(marker.ival), toks_);
        // The temporary span shares its index space with library-image
        // bodies. Remove it before parsing can demand one of those bodies.
        lx_.lazy.pop_back();
        // The lexer appends directly to the vector. A move would invalidate
        // the cursor and token references retained by the checkpoint.
        if (toks_.size() >= capacity) refresh("replacement exceeds token space");
        // The initial parse builds the catch tables and coroutine state
        // for the entire program, before any one body can be replaced.
        if (cxx())
            for (usize k = at; k < toks_.size(); ++k) {
                const Token& t = toks_[k];
                if (t.kind == Tok::Ident && (t.sym == S_try || t.sym == S_throw || t.sym == sym_co_await_
                        || t.sym == sym_co_yield_ || t.sym == sym_co_return_))
                    refresh("exception or coroutine syntax");
            }
        link_brackets(toks_.data() + at, toks_.size() - at);
        toks_.push_back(eof);
        b.changed = true;
        Func* f = b.f;
        LazyBody body(at, f->params);
        if (f->lazy) body.bindings = f->lazy->bindings;
        f->body = nullptr;
        f->lazy = &body;
        parse_lazy(f);
        f->lazy = nullptr;
        if (diag_errors()) diag_finish();
        if (!f->body || funcs != prog_.funcs.size() || vars != prog_.globals.size() || ids != func_by_id_.size()
            || !lazy_queue_.empty()) refresh("new declarations");
        if (new_exception_edge(f)) refresh("new throwing call");
    }
    if (now != old.substr(previous)) refresh("declaration changed");

    // A caller may contain an inlined copy or a constant folded result.
    // Use the graph from before optimization, including recursive cycles.
    Vec<u32> work;
    for (u32 i = 0; i < bodies.size(); ++i)
        if (bodies[i].changed) work.push_back(i);
    while (!work.empty())
        for (u32 i : bodies[take_back(work)].callers)
            if (!bodies[i].changed) bodies[i].changed = true, work.push_back(i);
    prog_.roots.clear();
    for (const Body& b : bodies) {
        if (b.changed) prog_.roots.push_back(b.f);
        else b.f->imported = true;
    }
}
