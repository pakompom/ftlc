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
