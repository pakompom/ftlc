using Unary = int (^)(int);
int apply(Unary);
int apply(int (^)(double));
int apply(int (*)(int));
