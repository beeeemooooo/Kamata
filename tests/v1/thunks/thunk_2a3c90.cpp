#include "core/atan_polynomial.h"
#include "thunk.h"

namespace kamata::v1 {

// core::polynomialArctangent2 (atan_polynomial.h): f12 the y and f13 the x of the point; the angle in f0.
void thunk_2a3c90(Call& call) { call.setFloatRegister(0, core::polynomialArctangent2(call.floatRegister(12), call.floatRegister(13))); }

}  // namespace kamata::v1
