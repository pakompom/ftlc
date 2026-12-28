namespace wire {
typedef struct { int value; } Packet;
typedef enum { Read = 7 } Mode;
int decode(Packet *);
int decode(Mode);
}

typedef struct { int value; } Packet;
int decode(Packet *);
