#pragma once
// A multiply-add the compiler must not fuse. The tests call it with operands
// whose fused and unfused results differ, so a contraction in the simulation's
// build rules (plan, section 6.1) fails a test instead of passing unseen.

namespace kamata::tests {

float mul_add_probe(float a, float b, float c);

}  // namespace kamata::tests
