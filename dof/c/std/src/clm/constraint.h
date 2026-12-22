#pragma once

#include <std/Compare.h>

struct clm_constraint_limits {
  float constraintMass;
  float bias;
  float lambdaMin;
  float lambdaMax;
  float lambdaSum;
};

inline void clm_constraint_configureNoop(
  struct clm_constraint_limits* limits
) {
  struct clm_constraint_limits result = { 0 };
  *limits = result;
}

inline float clm_constraint_computeLambda(
  const struct clm_constraint_limits* limits,
  //Velocity dot jacobian for both bodies
  float jva,
  float jvb
) {
  return (limits->bias - (jva + jvb)) * limits->constraintMass;
}

//Compute clamped lambda and accumulate it into the lambda sum.
inline float clm_constraint_clampLambda(
  float lambda,
  struct clm_constraint_limits* limits
) {
  const float prevLambda = limits->lambdaSum;
  const float newSum = std_max(limits->lambdaMin, std_min(prevLambda + lambda, limits->lambdaMax));

  limits->lambdaSum = newSum;
  return newSum - prevLambda;
}

//Compute and clamp lambda, caller should apply the impulse with the lambda
inline float clm_constraint_solve(
  struct clm_constraint_limits* limits,
  float jva,
  float jvb
) {
  return clm_constraint_clampLambda(clm_constraint_computeLambda(limits, jva, jvb), limits);
}