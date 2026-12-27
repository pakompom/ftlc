from separate_support import check_native_calls


header = r"""
#ifdef __cplusplus
extern "C" {
#endif
typedef long Mixed(int,int,int,int,int,int,int,int,signed char,unsigned short,
                   int,float,float,float,float,float,float,float,float,float,float,long);
typedef int Log(int,int,int,int,int,int,int,int,int,...);
Mixed mixed;
Log log_args;
int callbacks(Mixed*, Log*);
int empty(int,...);
#ifdef __cplusplus
}
#endif
"""

library = r"""
#include "calls.h"
#include <stdarg.h>
long mixed(int a,int b,int c,int d,int e,int f,int g,int h,signed char i,unsigned short j,
           int k,float s,float t,float u,float v,float w,float x,float y,float z,float q,float r,long n) {
    return i == -30 && j == 65000 && k == 17 && q == 9.5f && r == -4.5f && n == 9000000000L;
}
int log_args(int a,int b,int c,int d,int e,int f,int g,int h,int i,...) {
    va_list ap;
    va_start(ap,i);
    int ok = a == 1 && i == -9 && va_arg(ap,int) == -12 && va_arg(ap,double) == 1.5 &&
             *va_arg(ap,const char*) == 'a' && va_arg(ap,long) == 7000000000L;
    va_end(ap);
    return ok;
}
int callbacks(Mixed* m, Log* l) {
    return m(1,2,3,4,5,6,7,8,-30,65000,17,1,2,3,4,5,6,7,8,9.5,-4.5,9000000000L)
        && l(1,2,3,4,5,6,7,8,-9,-12,1.5,"apple",7000000000L);
}
int empty(int x,...) { return x; }
"""

client = r"""
#include "calls.h"
#include <stdarg.h>
static long recv(int a,int b,int c,int d,int e,int f,int g,int h,signed char i,unsigned short j,
                 int k,float s,float t,float u,float v,float w,float x,float y,float z,float q,float r,long n) {
    return i == -30 && j == 65000 && k == 17 && q == 9.5f && r == -4.5f && n == 9000000000L;
}
static int capture(int a,int b,int c,int d,int e,int f,int g,int h,int i,...) {
    va_list ap;
    va_start(ap,i);
    int ok = a == 1 && i == -9 && va_arg(ap,int) == -12 && va_arg(ap,double) == 1.5 &&
             *va_arg(ap,const char*) == 'a' && va_arg(ap,long) == 7000000000L;
    va_end(ap);
    return ok;
}
int main(void) {
    if (!mixed(1,2,3,4,5,6,7,8,-30,65000,17,1,2,3,4,5,6,7,8,9.5,-4.5,9000000000L)) return 1;
    if (!log_args(1,2,3,4,5,6,7,8,-9,(signed char)-12,1.5f,"apple",7000000000L)) return 2;
    if (!callbacks(recv,capture)) return 3;
    if (empty(42) != 42) return 4;
    return 0;
}
"""


def test_calls(compiler, work):
    check_native_calls(compiler, work, header, library, client)
