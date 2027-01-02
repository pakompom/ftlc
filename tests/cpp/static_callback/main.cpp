struct Job {
    int (*fn)();
    Job(int (*f)()) : fn(f) {}
};

struct Callback {
    static int call() { return 7; }
};

int run(const Job& job) { return job.fn(); }

int main() {
    return run({Callback::call}) != 7;
}
