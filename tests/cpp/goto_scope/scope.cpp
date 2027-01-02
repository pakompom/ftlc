struct Trace {
    int& value;
    int digit;
    ~Trace() { value = value * 10 + digit; }
};

template <class T> int run(T n) {
    int trace = 0;
    int saved = n;
again:
    Trace outer{trace, 1};
    {
        int saved = n - 1;
        Trace inner{trace, 2};
        if (saved > 0) {
            --n;
            goto again;
        }
        if (saved == 0) goto out;
    }
    {
        int saved = 3;
        Trace inner{trace, saved};
        goto out;
    }
    int result;
out:
    result = trace * 10 + saved;
    return result;
}

int main() {
    int _ = 1;
    goto check;
    int _;
check:
    return run(0) != 230 || run(1) != 21 || run(2) != 2122;
}
