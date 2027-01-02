void forward(bool go) {
    { int value = 2; if (go) goto next; }
    { int value = 1; next:; }
}

void backward() {
    { int value = 2; again:; }
    { int value = 1; goto again; }
}

void later(bool go) {
    if (go) goto end;
    int first = 2;
    int second = 3;
end:;
}

void cases(int x) {
    switch (x) {
    case 0: int item = x;
    case 1: break;
    }
}
