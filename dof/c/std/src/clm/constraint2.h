#pragma once

#include <clm/constraint.h>
#include <clm/vec2.h>

struct clm_constraint2_body {
  //Velocity
  clm_vec2 v;
  //Inverse mass
  float m;
};

struct clm_constraint2_jacobian {
  clm_vec2 j;
};

struct clm_constraint2_pair {
  struct clm_constraint2_body a, b;
  struct clm_constraint2_jacobian ja, jb;
  struct clm_constraint_limits limits;
};

struct clm_constraint2_motorConfig {
  //Force will be applied to reach this relative velocity between the two bodies
  clm_vec2 velocityTarget;
  //Max force that can be applied to reach the target velocity
  float maxImpulse;
  //If this should slow bodies down if over the target velocity
  bool canPull;
};

void clm_constraint2_setBody(
  struct clm_constraint2_body* dst,
  const clm_vec2* v,
  float m
) {
  dst->v = *v;
  dst->m = m;
}

void clm_constraint2_applyBodyImpulse(
  struct clm_constraint2_body* body,
  struct clm_constraint2_jacobian* j,
  float lambda
) {
   const clm_vec2 impulse = clm_vec2_scale(&j->j, body->m * lambda);
   body->v = clm_vec2_add(&body->v, &impulse);
}

void clm_constraint2_applyPairImpulse(
  struct clm_constraint2_pair* pair,
  float lambda
) {
  clm_constraint2_applyBodyImpulse(&pair->a, &pair->ja, lambda);
  clm_constraint2_applyBodyImpulse(&pair->b, &pair->jb, lambda);
}

float clm_constraint2_solvePair(
  struct clm_constraint2_pair* pair
) {
  const float jva = clm_vec2_dot(&pair->ja.j, &pair->a.v);
  const float jvb = clm_vec2_dot(&pair->jb.j, &pair->b.v);
  const float lambda = clm_constraint_solve(&pair->limits, jva, jvb);
  clm_constraint2_applyPairImpulse(pair, lambda);
  return lambda;
}

void clm_constraint2_configureMotor(
  const struct clm_constraint2_motorConfig* config,
  struct clm_constraint2_jacobian* ja,
  struct clm_constraint2_jacobian* jb,
  struct clm_constraint_limits* limits
) {
  const float vl = clm_vec2_len(&config->velocityTarget);
  if(!vl) {
    clm_constraint_configureNoop(limits);
    return;
  }

  const float invVl = 1.f/vl;
  const clm_vec2 velDir = clm_vec2_scale(&config->velocityTarget, invVl);
  ja->j = velDir;
  jb->j = clm_vec2_neg(&velDir);

  limits->bias = vl;
  limits->lambdaMax = config->maxImpulse;
  limits->lambdaMin = config->canPull ? -limits->lambdaMax : 0.f;
}