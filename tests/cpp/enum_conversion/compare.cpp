#include <algorithm>
#include <compare>

enum Move : int { none, pawn };
enum class Side { white, black };

struct Scored {
    Move move;
    operator Move() const { return move; }
    operator float() const = delete;
};
struct Counted {
    operator Move() const { return pawn; }
    operator int() const { return 0; }
};
struct Sided {
    operator Side() const { return Side::black; }
    operator float() const { return 0; }
};
struct Ambiguous {
    operator Move() const;
    operator Move&() const;
};

template <class A, class B> concept comparable = requires(A a, B b) { a == b; };
static_assert(comparable<Scored, Move> && comparable<Move, Scored>);
static_assert(!comparable<Ambiguous, Move> && !comparable<Scored, Scored>);
static_assert(!comparable<Scored, int>);

int main() {
    Scored moves[] = {{none}, {pawn}};
    Counted c;
    Sided s;
    const Move p = pawn;
    if (moves[0] != none || none != moves[0] || moves[1] == none) return 1;
    if (std::find(moves, moves + 2, pawn) != moves + 1) return 2;
    if (c != p || !(pawn == c) || c < pawn || (c <=> pawn) != 0) return 3;
    if (s != Side::black || Side::white == s || (Side::black <=> s) != 0) return 4;
}
