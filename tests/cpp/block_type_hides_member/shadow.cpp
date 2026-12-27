// With a second base, class lookup used to turn the cast into a call.
// Leaving the block must expose the actual members again.
struct Data { using Number = int; };
struct Base { int Key(int n) { return n+1; } int Other = 3; };
struct Extra {};
struct View : Base, Extra {
    int read() {
        int n;
        {
            using Key = int;
            using Other = Data;
            Key(x);
            x = Key(3);
            Other::Number y = 2;
            n = x+y;
        }
        return n + Key(1) + Other;
    }
};
int main() { return View().read() != 10; }
