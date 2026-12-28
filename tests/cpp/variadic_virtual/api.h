struct Sink {
    virtual int receive(int, int, int, int, int, int, int, int, int, ...) = 0;
};
int run(Sink&);
