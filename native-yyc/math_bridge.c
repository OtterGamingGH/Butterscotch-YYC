#include "scalar.h"
#include "real_type.h"
#include <string.h>
extern void unexpected_call(void);
double bridge_epsilon=1.0e-5;
SOFT double soft_sin(double v) { return sin(v); }
SOFT float soft_cosf(float v) { return cosf(v); }
SOFT double soft_tan(double v) { return tan(v); }
SOFT double soft_floor(double v) { return floor(v); }
SOFT double soft_ceil(double v) { return ceil(v); }
SOFT double reference_get(Slot *arg,int index) {
    if (index || arg->kind!=0) unexpected_call();
    return arg->real;
}
typedef void OriginalMath(Slot *,void *,void *,int,Slot *);
extern OriginalMath stock_sin,stock_cos,stock_tan,stock_abs,stock_floor,stock_ceil;
int test_math(void) {
    OriginalMath *reference[]={stock_sin,stock_cos,stock_tan,stock_abs,stock_floor,stock_ceil};
    const double edges[]={-0.0,0.0,-0.5,0.5,1.5,-1.5,1.e-6,-1.e-6,
                          1.e-5,-1.e-5,0x1p35,INFINITY,-INFINITY,NAN};
    unsigned tests=0;
    double epsilons[]={0.0,1.e-5,0.125};
    for (unsigned e=0;e<3;e++) {
        bridge_epsilon=epsilons[e];
        for (int op=0;op<6;op++) {
            for (int i=0;i<270;i++) {
                Slot arg={.real=i<14 ? edges[i] : (i-144)*0.163};
                Slot out={.kind=5,.flags=0x4512};
                reference[op](&out,NULL,NULL,1,&arg);
                double result=sonic_unary(op,arg.real,bridge_epsilon);
                if (out.kind!=0 || out.flags!=0x4512 || memcmp(&out.real,&result,8)) return 0;
                tests++;
            }
        }
    }
    bridge_epsilon=1.e-5;
    return tests;
}
