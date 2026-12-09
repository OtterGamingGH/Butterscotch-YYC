#ifndef STT_UNARY_H
#define STT_UNARY_H
#include <math.h>
enum UnaryOp { OP_SINE, OP_COSINE, OP_TANGENT, OP_ABSOLUTE, OP_FLOOR_VALUE, OP_CEIL_VALUE };
static inline double sonic_unary(enum UnaryOp op,double value,double epsilon) {
    double result;
    switch (op) {
        case OP_SINE: result=sin(value); break;
        case OP_COSINE: result=cosf((float)value); break;
        case OP_TANGENT: result=tan(value); break;
        case OP_ABSOLUTE: return fabs(value);
        case OP_FLOOR_VALUE: return floor(value);
        case OP_CEIL_VALUE: return ceil(value);
        default: return NAN;
    }
    return fabs(result)<epsilon ? 0.0 : result;
}

#endif
