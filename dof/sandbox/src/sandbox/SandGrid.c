#include <sandbox/SandGrid.h>

#include <std/Diagnostics.h>
#include <clm/vec2.h>
#include <sandbox/SandGridImpulseIterator.h>
#include <sandbox/GrainStack.h>
#include <sandbox/SandGridDiagnostics.h>
#include <float.h>
#include <clm/quadrant.h>
#include <clm/vec4.h>
#include <std/Hash.h>
#include <clm/constraint2.h>

#include <stdio.h>

const float GRAIN_DAMPING = 0.99f;
const float GRAIN_MOVE_EPSILON = 1.f;
const float ISLAND_SOLVE_THRESHOLD = 0.1f;

struct sbx_CollisionNeighbors {
  //Up to 3 neighbors as indicated by sbx_CollisionRegion with 0 indicating the end of the sequence.
  int32_t indices[3];
  //Axis into the vec2, so 0 or 1, of the normal pointing from the neighbor to the original
  uint8_t normalAxis[3];
  //1 or -1 for direction of normal, normal is `n[normalAxis] = normalDirection`
  int8_t normalDirection[3];
};
typedef struct sbx_CollisionNeighbors sbx_CollisionNeighbors;

struct sbx_AllCollisionNeighbors {
  uint32_t indices[CLM_QUADRANT_COUNT];
  uint8_t normalAxis[CLM_QUADRANT_COUNT];
  int8_t normalDirection[CLM_QUADRANT_COUNT];
};

void sbx_setAllNeighbor(struct sbx_AllCollisionNeighbors* result, enum clm_quadrant_region region, uint32_t index, uint8_t normalAxis, int8_t normalDirection) {
  result->indices[region] = index;
  result->normalAxis[region] = normalAxis;
  result->normalDirection[region] = normalDirection;
}

void sbx_buildAllCollisionNeighbors(struct sbx_AllCollisionNeighbors* result, int32_t stride) {
  const int32_t n = -stride;
  const int32_t s = stride;
  const int32_t e = 1;
  const int32_t w = -1;
  const uint8_t x = 0;
  const uint8_t y = 1;
  const int8_t pos = 1;
  const int8_t neg = -1;
  // Diagonals favor Y
  sbx_setAllNeighbor(result, CLM_QUADRANT_INSIDE, 0, 0, 0);
  sbx_setAllNeighbor(result, CLM_QUADRANT_NW, n + w, y, neg);
  sbx_setAllNeighbor(result, CLM_QUADRANT_N, n, y, neg);
  sbx_setAllNeighbor(result, CLM_QUADRANT_NE, n + e, y, neg);
  sbx_setAllNeighbor(result, CLM_QUADRANT_E, e, x, neg);
  sbx_setAllNeighbor(result, CLM_QUADRANT_SE, s + e, y, pos);
  sbx_setAllNeighbor(result, CLM_QUADRANT_S, s, y, pos);
  sbx_setAllNeighbor(result, CLM_QUADRANT_SW, s + w, y, pos);
  sbx_setAllNeighbor(result, CLM_QUADRANT_W, w, x, pos);
}

void sbx_copyNeighbors(
  const struct sbx_AllCollisionNeighbors* src,
  sbx_CollisionNeighbors* dst,
  enum clm_quadrant_region ra,
  enum clm_quadrant_region rb,
  enum clm_quadrant_region rc
) {
  enum clm_quadrant_region regions[3] = { ra, rb, rc };
  for(int i = 0; i < 3; ++i) {
    enum clm_quadrant_region region = regions[i];
    dst->indices[i] = src->indices[region];
    dst->normalAxis[i] = src->normalAxis[region];
    dst->normalDirection[i] = src->normalDirection[region];
  }
}

void sbx_buildCollisionNeighbors(const struct sbx_AllCollisionNeighbors* src, sbx_CollisionNeighbors result[CLM_QUADRANT_COUNT]) {
  const enum clm_quadrant_region _ = CLM_QUADRANT_INSIDE;
  sbx_copyNeighbors(src, &result[CLM_QUADRANT_INSIDE], _, _, _);
  sbx_copyNeighbors(src, &result[CLM_QUADRANT_NW], CLM_QUADRANT_NW, CLM_QUADRANT_N, CLM_QUADRANT_W);
  sbx_copyNeighbors(src, &result[CLM_QUADRANT_N], CLM_QUADRANT_N, _, _);
  sbx_copyNeighbors(src, &result[CLM_QUADRANT_NE], CLM_QUADRANT_N, CLM_QUADRANT_NE, CLM_QUADRANT_E);
  sbx_copyNeighbors(src, &result[CLM_QUADRANT_E], CLM_QUADRANT_E, _, _);
  sbx_copyNeighbors(src, &result[CLM_QUADRANT_SE], CLM_QUADRANT_E, CLM_QUADRANT_S, CLM_QUADRANT_SE);
  sbx_copyNeighbors(src, &result[CLM_QUADRANT_S], CLM_QUADRANT_S, _, _);
  sbx_copyNeighbors(src, &result[CLM_QUADRANT_SW], CLM_QUADRANT_W, CLM_QUADRANT_SW, CLM_QUADRANT_S);
  sbx_copyNeighbors(src, &result[CLM_QUADRANT_W], CLM_QUADRANT_W, _, _);
}

struct sbx_SandGrid {
  size_t sizeBytes;
  struct sbx_GrainStack stack;
  sbx_CollisionNeighbors collisionNeighbors[CLM_QUADRANT_COUNT];
  struct sbx_AllCollisionNeighbors allCollisionNeighbors;
  clm_irect rect;
  struct sbx_SandGridConfig config;
  uint8_t age;
};

struct sbx_GrainCoords {
  //Index into grid->grains. grid-bitmap requires sbx_grainToBitmap
  int32_t e;
  //XY coordinates corresponding to `e`
  int32_t x;
  int32_t y;
};

struct sbx_GrainIt {
  struct sbx_SandGrid* grid;
  void* data;
  struct sbx_GrainCoords a, b;
};

typedef void(*sbx_GrainIterator)(const struct sbx_GrainIt*);

struct sbx_GrainIterateOps {
  struct sbx_SandGrid* grid;
  const clm_irect* a;
  const clm_irect* b;
  sbx_GrainIterator callback;
  void* userdata;
};

typedef void(*sbx_GrainIteratorFN)(struct sbx_GrainIterateOps*);

void sbx_iterate_grains_pair(
  struct sbx_GrainIterateOps* ops
) {
  //Intersect to ensure rect is within grid
  const clm_irect itA = clm_irect_intersect(&ops->grid->rect, ops->a);
  const clm_irect itB = clm_irect_intersect(&ops->grid->rect, ops->b);
  //Ensure they are the same size as iteration won't check
  STD_ASSERT(clm_irect_width(ops->a) == clm_irect_width(ops->a));
  STD_ASSERT(clm_irect_height(ops->b) == clm_irect_height(ops->b));

  struct sbx_GrainIt data;
  data.grid = ops->grid;
  data.data = ops->userdata;
  for(data.a.y = itA.minY, data.b.y = itB.minY; data.a.y < itA.maxY; ++data.a.y, ++data.b.y) {
    data.a.e = sbx_GrainStack_uxytoi(&ops->grid->stack, itA.minX, data.a.y);
    data.b.e = sbx_GrainStack_uxytoi(&ops->grid->stack, itB.minX, data.b.y);
    for(data.a.x = itA.minX, data.b.x = itB.minX; data.a.x < itA.maxX; ++data.a.x, ++data.b.x, ++data.a.e, ++data.b.e) {
      ops->callback(&data);
    }
  }
}

void sbx_iterate_grains(
  const struct sbx_GrainIterateOps* ops
) {
  //Intersect to ensure rect is within grid
  const clm_irect it = clm_irect_intersect(&ops->grid->rect, ops->a);
  struct sbx_GrainIt data;
  data.grid = ops->grid;
  data.data = ops->userdata;
  for(data.a.y = it.minY; data.a.y < it.maxY; ++data.a.y) {
    //Shift the x and y over one to account for the sentry row and column
    //The x and y coordinates are in user space ignoring the sentry elements.
    //e is the direct index which needs to account for sentry elements.
    data.a.e = sbx_GrainStack_uxytoi(&ops->grid->stack, it.minX, data.a.y);
    for(data.a.x = it.minX; data.a.x < it.maxX; ++data.a.x, ++data.a.e) {
      ops->callback(&data);
    }
  }
}

//Link internal pointers within GrainStack to the buffer off the end of SandGrid
void sbx_initGrainStack(
  struct sbx_SandGrid* grid,
  int32_t width,
  int32_t height,
  size_t dstSize,
  bool initDefaults
) {
  //Start of extra data packed onto the end of the grid struct
  uint8_t* extra = (uint8_t*)(void*)(grid + 1);
  dstSize -= sizeof(struct sbx_SandGrid);
  const size_t prevSize = dstSize;
  sbx_GrainStack_ctor(&grid->stack, extra, width, height, initDefaults, &dstSize);
  STD_ASSERT(prevSize >= dstSize && "Should always have enough size");
}

struct sbx_SandGrid* sbx_SandGrid_ctor(std_Allocator* alloc, struct sbx_SandGridConfig config) {
  const int32_t gridBytes = sizeof(struct sbx_SandGrid);
  size_t stackBytes = 0;
  sbx_GrainStack_ctor(NULL, NULL, config.width, config.height, false, &stackBytes);
  const size_t sizeBytes = gridBytes + stackBytes;

  struct sbx_SandGrid* result = std_Allocator_zalloc(alloc, sizeBytes);
  const bool initDefaults = true;
  sbx_initGrainStack(result, config.width, config.height, initDefaults, sizeBytes);

  result->sizeBytes = sizeBytes;
  result->config = config;
  result->rect = clm_irect_fromMinMax(0, 0, config.width, config.height);
  sbx_buildAllCollisionNeighbors(&result->allCollisionNeighbors, result->stack.internalWidth);
  sbx_buildCollisionNeighbors(&result->allCollisionNeighbors, result->collisionNeighbors);

  //Create sentry rows/columns
  const struct sbx_SandGrain sentry = {
    .type = SBX_GT_STATIC
  };
  //Sentry on each column going row by row and setting first and last of the row
  for(uint32_t r = 0; r < (uint32_t)config.height + sbx_GrainStack_getSentryPadding(); ++r) {
    const uint32_t rowBegin = r * result->stack.internalWidth;
    *sbx_GrainStack_getGrainI(&result->stack, rowBegin) = sentry;
    *sbx_GrainStack_getGrainI(&result->stack, rowBegin + result->stack.internalWidth - 1) = sentry;
  }
  //Sentry on first and last row
  const int32_t lastRow = result->stack.internalWidth * (config.height + 1);
  for(uint32_t c = 0; c < result->stack.internalWidth; ++c) {
    *sbx_GrainStack_getGrainI(&result->stack, c) = sentry;
    *sbx_GrainStack_getGrainI(&result->stack, lastRow + c) = sentry;
  }

  //Set to clear color
  for(uint32_t i = 0; i < result->stack.userCount; ++i) {
    *sbx_GrainStack_getColorU(&result->stack, i) = config.clearColor;
  }

  return result;
}

void sbx_SandGrid_copy(
  const struct sbx_SandGrid* src,
  struct sbx_SandGrid* dst,
  size_t* sizeInOut
) {
  STD_ASSERT(sizeInOut);
  const size_t dstSize = *sizeInOut;
  *sizeInOut = src->sizeBytes;

  if(dstSize < src->sizeBytes || !dst) {
    return;
  }

  memcpy(dst, src, src->sizeBytes);
  const bool initDefaults = false;
  sbx_initGrainStack(dst, dst->config.width, dst->config.height, initDefaults, dstSize);
}

size_t sbx_SandGrid_sizeBytes(const struct sbx_SandGrid* grid) {
  return grid->sizeBytes;
}

struct sbx_InsertData {
  bool result;
  bool generateID;
  //Never null
  const struct sbx_SandGridGrain* toInsert;
  //Number of elements in `toInsert`
  const int32_t insertCount;
  //Current index into `toInsert` within iteration callback
  int32_t insertIndex;
};

const struct sbx_SandGridGrain* sbx_InsertData_getAndAdvanceInput(struct sbx_InsertData* data) {
  const struct sbx_SandGridGrain* result = &data->toInsert[data->insertIndex];
  if(data->insertIndex + 1 < data->insertCount) {
    ++data->insertIndex;
  }
  return result;
}

void sbx_addMovedToPhases(struct sbx_GrainStack* stack, uint32_t moved) {
  sbx_PhaseIndexList_pushBack(sbx_GrainStack_getPhase(stack, SBX_GLI_INTEGRATION_PHASE), moved);
  sbx_PhaseIndexList_pushBack(sbx_GrainStack_getPhase(stack, SBX_GLI_SOLVE_PHASE), moved);
  sbx_GrainStack_setNeedsWarmStart(stack, moved);
}

void sbx_removeMovedToPhases(struct sbx_GrainStack* stack, uint32_t moved) {
  sbx_PhaseIndexList_eraseValue(sbx_GrainStack_getPhase(stack, SBX_GLI_INTEGRATION_PHASE), moved);
  sbx_PhaseIndexList_eraseValue(sbx_GrainStack_getPhase(stack, SBX_GLI_SOLVE_PHASE), moved);
}

void sbx_reevaluateIslandPhase(struct sbx_GrainStack* stack, uint32_t re) {
  //Insert into solve phase, which will remove this if the island root is already in the list
  struct sbx_PhaseIndexList* list = sbx_GrainStack_getPhase(stack, SBX_GLI_SOLVE_PHASE);
  if(!sbx_PhaseIndexList_contains(list, re)) {
    sbx_PhaseIndexList_pushBack(list, re);
  }
}

bool sbx_belongsInMovePhases(struct sbx_GrainStack* stack, uint32_t i) {
  return sbx_GrainStack_shouldIntegrateI(stack, i) &&
    sbx_GrainStack_isActive(stack, i);
}

void sbx_SandGrid_setGridGrain(struct sbx_SandGrid* grid, int32_t i, const struct sbx_SandGridGrain* value, bool assignID) {
  const bool wasInMove = sbx_belongsInMovePhases(&grid->stack, i);

  struct sbx_SandGrain grain = {
    .type = value->shape.type,
    .inverseMass = value->mass ? 1.f/((float)value->mass) : 0.f
  };
  sbx_GrainStack_setGrainI(&grid->stack, i, &grain, &grid->config.clearColor, &value->color);

  const bool isInMove = sbx_belongsInMovePhases(&grid->stack, i);
  if(wasInMove != isInMove) {
    if(isInMove) {
      sbx_addMovedToPhases(&grid->stack, i);
    }
    else {
      sbx_removeMovedToPhases(&grid->stack, i);
    }
  }
  if(assignID) {
    sbx_GrainStack_getOrCreateID(&grid->stack, i);
  }
}

void sbx_SandGrid_tryInsert(const struct sbx_GrainIt* it) {
  struct sbx_InsertData* data = it->data;
  const struct sbx_SandGridGrain* input = sbx_InsertData_getAndAdvanceInput(data);

  //Insert if empty
  if(sbx_GrainStack_isVacant(&it->grid->stack, it->a.e)) {
    //Any insert counts as success
    data->result = true;
    sbx_SandGrid_setGridGrain(it->grid, it->a.e, input, data->generateID);
  }
}

void sbx_SandGrid_replace(const struct sbx_GrainIt* it) {
  struct sbx_InsertData* data = it->data;
  sbx_SandGrid_setGridGrain(it->grid, it->a.e, sbx_InsertData_getAndAdvanceInput(it->data), data->generateID);
}

bool sbx_SandGrid_isValidID(uint32_t id) {
  return sbx_GrainStack_isValidID(id);
}

bool sbx_SandGrid_isValidIIndex(const struct sbx_SandGrid* grid, uint32_t ii) {
  return ii < grid->stack.internalCount;
}

bool sbx_SandGrid_isValidRect(const struct sbx_SandGrid* grid, const clm_irect* rect) {
  return grid->config.width >= rect->maxX && grid->config.height >= rect->maxY;
}

void sbx_SandGrid_assertRect(const struct sbx_SandGrid* grid, const clm_irect* rect) {
  STD_ASSERT(sbx_SandGrid_isValidRect(grid, rect));
}

void sbx_SandGrid_assertIIndex(const struct sbx_SandGrid* grid, uint32_t ii) {
  STD_ASSERT(sbx_SandGrid_isValidIIndex(grid, ii));
}

bool sbx_iterateMode(
  enum sbx_SandGridInsertMode mode,
  struct sbx_GrainIterateOps* ops,
  sbx_GrainIteratorFN iterate,
  sbx_GrainIterator tryIt,
  sbx_GrainIterator replaceIt
) {
  switch(mode) {
    case SBX_SGI_TRY:
      ops->callback = tryIt;
      iterate(ops);
      break;
    case SBX_SGI_REPLACE:
      ops->callback = replaceIt;
      iterate(ops);
      return true;
  }
  return false;
}

bool sbx_SandGrid_insert(const struct sbx_SandGridInsertOps* ops) {
  sbx_SandGrid_assertRect(ops->grid, ops->rect);
  struct sbx_SandGridGrain empty = { 0 };
  struct sbx_InsertData data = {
    .toInsert = ops->grainCount && ops->grains ? ops->grains : &empty,
    .insertCount = ops->grainCount && ops->grains ? ops->grainCount : 1,
    .generateID = ops->generateID
  };
  struct sbx_GrainIterateOps o = {
    .grid = ops->grid,
    .a = ops->rect,
    .userdata = &data
  };

  const bool iterated = sbx_iterateMode(
    ops->mode,
    &o,
    &sbx_iterate_grains,
    &sbx_SandGrid_tryInsert,
    &sbx_SandGrid_replace
  );

  return data.result || iterated;
}

struct sbx_MoveData {
  const clm_irect* srcRect;
  bool moved;
};

void sbx_SandGrid_moveIt(const struct sbx_GrainIt* it) {
  //If the src is empty there's nothing to move
  if(sbx_GrainStack_isVacant(&it->grid->stack, it->a.e)) {
    return;
  }

  struct sbx_GrainStack* stack = &it->grid->stack;
  struct sbx_MoveData* data = it->data;
  //Remove this from lists as it's about to move
  sbx_removeMovedToPhases(stack, it->a.e);
  //Add neighbors to integration list as this move might split an island.
  //The next solve phase will end up pruning this back out of the list if it was redundant.
  for(int q = 0; q < CLM_QUADRANT_COUNT; ++q) {
    //Same condition as island iteration
    if(!clm_quadrant_isNESW(q)) {
      continue;
    }
    //Get neighbor, then make sure it's not one of the sources that is already about to be moved, as reevaluating that would be redundant.
    const uint32_t n = it->grid->allCollisionNeighbors.indices[q] + it->a.e;
    uint32_t nx, ny;
    sbx_GrainStack_itoxyi(stack, n, &nx, &ny);
    if(clm_irect_containsXY(data->srcRect, (int32_t)nx, (int32_t)ny) || sbx_GrainStack_isVacant(stack, n)) {
      continue;
    }

    sbx_reevaluateIslandPhase(stack, n);
  }

  //TODO: replace mode might need to do extra work if the destination is populated

  //Move from a to b
  sbx_GrainStack_moveI(stack, it->a.e, it->b.e, &it->grid->config.clearColor);

  //Insert b into phases now that it moved
  sbx_addMovedToPhases(stack, it->b.e);

  data->moved = true;
}

void sbx_SandGrid_tryMoveIt(const struct sbx_GrainIt* it) {
  //"try" checks destination to avoid overwrite. Source is checked by moveIt.
  if(sbx_GrainStack_isVacant(&it->grid->stack, it->b.e)) {
    sbx_SandGrid_moveIt(it);
  }
}

bool sbx_SandGrid_move(const struct sbx_SandGridMoveOps* ops) {
  sbx_SandGrid_assertRect(ops->grid, &ops->src);
  sbx_SandGrid_assertRect(ops->grid, &ops->dst);
  struct sbx_MoveData data = {
    .srcRect = &ops->src
  };
  struct sbx_GrainIterateOps o = {
    .grid = ops->grid,
    .a = &ops->src,
    .b = &ops->dst,
    .userdata = &data
  };

  sbx_iterateMode(
    ops->mode,
    &o,
    &sbx_iterate_grains_pair,
    &sbx_SandGrid_tryMoveIt,
    &sbx_SandGrid_moveIt
  );
  return data.moved;
}

const clm_byte4* sbx_SandGrid_getTexture(const struct sbx_SandGrid* grid) {
  return sbx_GrainStack_getColorUC(&grid->stack, 0);
}

void sbx_SandGrid_integration_phase(struct sbx_SandGrid* grid, struct sbx_PhaseIndexList* list, float dt) {
  const clm_vec2 gravity = clm_vec2_scale(&grid->config.gravity, dt);

  for(uint32_t i = 0; i < list->size; ++i) {
    struct sbx_SandGrain* grain =  sbx_GrainStack_getGrainI(&grid->stack, list->array[i]);
    STD_ASSERT(sbx_GrainStack_shouldIntegrateI(&grid->stack, list->array[i]));

    //Integrate velocity. Gravity already contains dt
    grain->velocity = clm_vec2_add(&grain->velocity, &gravity);

    //Apply damping
    grain->velocity = clm_vec2_scale(&grain->velocity, GRAIN_DAMPING);
  }
  list->size = 0;
}

struct IslandData {
  float islandError;
  struct sbx_GrainStack* stack;
  struct sbx_SandGridDiagnostics* diag;
  uint8_t age;
};

struct ConstraintPair {
  float* va;
  float* vb;
  float ma;
  float mb;
  float ja;
  float jb;

  struct clm_constraint_limits limits;
};

void sbx_ConstraintPair_setPair(
  struct sbx_GrainStack* stack,
  struct ConstraintPair* pair,
  uint32_t a,
  uint32_t b,
  uint8_t axis
) {
  struct sbx_SandGrain* ga = sbx_GrainStack_getGrainI(stack, a);
  struct sbx_SandGrain* gb = sbx_GrainStack_getGrainI(stack, b);

  pair->va = &ga->velocity.xy[axis];
  pair->ma = ga->inverseMass;

  pair->vb = &gb->velocity.xy[axis];
  pair->mb = gb->inverseMass;
}

//Called after setPair
void sbx_ConstraintPair_setContact(
  struct sbx_ConstraintSlot* constraint,
  struct ConstraintPair* pair,
  int8_t normalDir
) {
  pair->ja = normalDir > 0 ? 1.f : -1.f;
  pair->jb = -pair->ja;
  STD_ASSERT(pair->ma || pair->mb);
  //Normally 1 / (ja*jma + jb+jmb)
  //But the jacobian is the normal axis 1 or -1, meaning only the mass is relevant.
  //This can't be division by zero because a static pair should have been skipped by the caller.
  //TODO: this could be a lookup table if allowed mass range were limited
  pair->limits.constraintMass = 1.f / (pair->ma + pair->mb);

  pair->limits.bias = 0;
  pair->limits.lambdaMin = 0;
  pair->limits.lambdaMax = FLT_MAX;
  pair->limits.lambdaSum = constraint->lambdaSum;
}

float sbx_ConstraintPair_computeLambda(struct ConstraintPair* pair) {
  const float jva = pair->ja * *pair->va;
  const float jvb = pair->jb * *pair->vb;
  return clm_constraint_solve(&pair->limits, jva, jvb);
}

void sbx_ConstraintPair_applyImpulse(struct ConstraintPair* pair, float lambda) {
  *pair->va += pair->ja * pair->ma * lambda;
  *pair->vb += pair->jb * pair->mb * lambda;
}

#define SBX_LOG_CONSTRAINT(isWarm) STD_DEBUG_CALL(sbx_SandGridDiagnostics_logConstraint,\
        data->diag,\
        (struct sbx_ConstraintLog) {\
          .a = a,\
          .b = b,\
          .normalAxis = normalAxis,\
          .normalDir = normalDir,\
          .age = constraint->age,\
          .isWarmStart = isWarm,\
          .prevVA = prevA,\
          .prevVB = prevB,\
          .postVA = *pair.va,\
          .postVB = *pair.vb,\
          .lambda = lambda,\
          .lambdaSum = pair.limits.lambdaSum\
      })

//Solve contact constraint
//TODO: friction
//TODO: other constraint types
void sbx_SandGrid_solveIslandPair(void* userdata, uint32_t a, uint32_t b, int8_t normalAxis, int8_t normalDir) {
  struct IslandData* data = userdata;
  struct sbx_ConstraintSlot* constraint = sbx_GrainStack_getConstraintSlot(data->stack, a, b);

  struct ConstraintPair pair;
  sbx_ConstraintPair_setPair(data->stack, &pair, a, b, normalAxis);
  sbx_ConstraintPair_setContact(constraint, &pair, normalDir);

  const float prevA = *pair.va;
  const float prevB = *pair.vb;
  STD_UNUSED(prevA, prevB);

  //On first iteration, warm start using the sum from the last iteration.
  //This assumes the constraint is similar, even though right now it only guarantees the same neighbor direction.
  //The sum is then accurate as this amount has been applied, and future iterations can add or subtract from it.
  if(constraint->needsWarmStart) {
    constraint->needsWarmStart = false;
    const bool DO_WARM_START = true;
    if(DO_WARM_START) {
      //TODO: this isn't determining if there is a meaningful warm start vs first solve
      sbx_ConstraintPair_applyImpulse(&pair, pair.limits.lambdaSum);

      //Compute error without applying another impulse, as warm start must apply to the entire island before real solve iterations.
      //Error calculation must clamp to lambda bounds for full correctness, although if it takes enough time perhaps just the pre-clamped lambda could be used.
      //In that case, the constraint mass also wouldn't be relevant.
      const float lambda = sbx_ConstraintPair_computeLambda(&pair);

      data->islandError += fabsf(lambda);

      SBX_LOG_CONSTRAINT(true);
      return;
    }

    pair.limits.lambdaSum = 0.f;
  }

  const float lambda = sbx_ConstraintPair_computeLambda(&pair);
  constraint->lambdaSum = pair.limits.lambdaSum;

  sbx_ConstraintPair_applyImpulse(&pair, lambda);

  data->islandError += fabsf(lambda);

  SBX_LOG_CONSTRAINT(false);
}

//Return value indicates if it was newly visited, not that it was added to the list
bool sbx_tryVisitIslandNode(
  struct sbx_SandGrid* grid,
  struct sbx_PhaseIndexList* temp,
  uint32_t node,
  uint8_t age,
  uint32_t* islandHeadOut) {
  //Visit if it hasn't been visited, and if it is non-static.
  //Adding to the list sets the visited flag (age), meaning it can't be added twice, and that the loop processing indices doesn't need to double-check.
  if(sbx_GrainStack_trySetAge(&grid->stack, node, age)) {
    if(sbx_GrainStack_isActive(&grid->stack, node)) {
      sbx_PhaseIndexList_pushBack(temp, node);
      //If root hasn't already been found, see if this is it
      if(*islandHeadOut == UINT32_MAX && sbx_GrainStack_isIslandRoot(&grid->stack, node)) {
        *islandHeadOut = node;
      }
    }
    return true;
  }
  return false;
}

uint32_t sbx_SandGrid_visitIsland(
  void* data,
  struct sbx_SandGrid* grid,
  uint32_t islandRoot,
  uint8_t age,
  void (*visitConstraint)(void*, uint32_t, uint32_t, int8_t, int8_t)
) {
  struct sbx_PhaseIndexList* temp = sbx_GrainStack_getPhase(&grid->stack, SBX_GLI_TEMP_PHASE);
  sbx_PhaseIndexList_clear(temp);
  //`islandRoot` is the first index in the list but it can change between frames if new grains start touching the island.
  //Find the single grain that has been designated as the persistent island root while visiting nodes.
  //If none is found, a new one will be designated below.
  uint32_t persistentRoot = UINT32_MAX;
  sbx_tryVisitIslandNode(grid, temp, islandRoot, age, &persistentRoot);

  for(uint32_t i = 0; i < temp->size; ++i) {
    //We know this is not visited yet and active otherwise it wouldn't have been in the list.
    const uint32_t e = temp->array[i];

    //Solve all active constraints.
    //Required even when velocity is pointing a different direction to ensure overshooting can be corrected.
    //An easy way to run into this is with a warm start from a previous frame.
    //TODO: so inefficient
    for(int q = 0; q < CLM_QUADRANT_COUNT; ++q) {
      if(!clm_quadrant_isNESW(q)) {
        continue;
      }
      const uint32_t n = grid->allCollisionNeighbors.indices[q] + e;
      struct sbx_ConstraintSlot* slot = sbx_GrainStack_getConstraintSlot(&grid->stack, e, n);
      if(sbx_tryVisitIslandNode(grid, temp, n, age, &persistentRoot)) {
        if(!sbx_GrainStack_isVacant(&grid->stack, n)) {
          slot->isActive = true;
        }
      }
      if(slot->isActive && slot->age != age) {
        slot->age = age;
        visitConstraint(
          data,
          e,
          n,
          grid->allCollisionNeighbors.normalAxis[q],
          grid->allCollisionNeighbors.normalDirection[q]
        );
      }
    }
  }

  return persistentRoot;
}

uint32_t sbx_SandGrid_solveIsland(struct IslandData* data, struct sbx_SandGrid* grid, uint32_t islandRoot, uint8_t age) {
  return sbx_SandGrid_visitIsland(data, grid, islandRoot, age, &sbx_SandGrid_solveIslandPair);
}

void sbx_SandGrid_solve_phase(struct sbx_SandGrid* grid, struct sbx_PhaseIndexList* list, struct sbx_SandGridDiagnostics* diag) {
  struct sbx_PhaseIndexList* temp = sbx_GrainStack_getPhase(&grid->stack, SBX_GLI_TEMP_PHASE);

  const uint8_t age = ++grid->age;
  bool isIslandSolved = false;
  uint32_t hole;
  sbx_PhaseIndexList_sweepBegin(&hole);
  int islandIndex = 0;
  STD_UNUSED(islandIndex);

  for(uint32_t i = 0; i < list->size; ++i) {
    const uint32_t islandRoot = list->array[i];
    //Age is set during a previous solveIsland call within this loop.
    //That means only the island root needs to be in this loop, so any others can be removed.
    //They need to be removed anyway if solved, and before then it avoids wasted iterations on future loops here.
    if(!sbx_GrainStack_isOldAge(&grid->stack, islandRoot, age)) {
      sbx_PhaseIndexList_sweepRemove(list, i, &hole);
      continue;
    }

    //Traverse and solve the island
    struct IslandData data = {
      .age = age,
      .stack = &grid->stack,
      .diag = diag
    };
    const uint32_t persistentRoot = sbx_SandGrid_solveIsland(&data, grid, islandRoot, age);
    isIslandSolved = data.islandError < ISLAND_SOLVE_THRESHOLD;

    //printf("Island %d, size %d, error %f\n", islandIndex, (int)temp->size, data.islandError);

    const uint8_t maxIterations = 60;
    //Island is solved, add them all to the moved list. The solving put the island in temp.
    if(
        isIslandSolved ||
        (persistentRoot < grid->stack.internalCount && !sbx_GrainStack_addIslandIteration(&grid->stack, persistentRoot, maxIterations))
      ) {
      struct sbx_PhaseIndexList* toMove = sbx_GrainStack_getPhase(&grid->stack, SBX_GLI_MOVE_PHASE);
      //Go back over the island and put them all in the move list
      for(uint32_t t = 0; t < temp->size; ++t) {
        sbx_PhaseIndexList_pushBack(toMove, temp->array[t]);
      }

      //Remove this since it was solved
      sbx_PhaseIndexList_sweepRemove(list, i, &hole);
    }
    else {
      //If no root was found, designate the first traversed element, assuming there was one
      if(persistentRoot == UINT32_MAX && temp->size) {
        sbx_GrainStack_assignIslandRoot(&grid->stack, temp->array[0]);
      }

      //Not solved, keep this in the phase and continue
      sbx_PhaseIndexList_sweepAdvance(list, i, &hole);
    }
  }

  sbx_PhaseIndexList_sweepEnd(list, &hole);
}

void sbx_SandGrid_island_move_phase(struct sbx_SandGrid* grid, struct sbx_PhaseIndexList* list, float dt) {
  const float cellHalfSize = 0.5f;

  for(uint32_t i = 0; i < list->size; ++i) {
    const uint32_t e = list->array[i];
    struct sbx_SandGrain* grain =  sbx_GrainStack_getGrainI(&grid->stack, list->array[i]);
    //This approach will attempt to move into a space and fail if the destination is taken.
    //It means motion will be skipped unnecessarily when grains are swapping places, like a stack falling down.
    //In that case, each node is falling down into the one below it, which is fine, because they too will move out of the way,
    //but attempting to move top to bottom would seem them all as skipped except the top one.

    //Itegrate position, don't write it until after vacancy check
    const clm_vec2 vt = clm_vec2_scale(&grain->velocity, dt);
    clm_vec2 newPos = clm_vec2_add(&grain->position, &vt);

    //Compute the region of their position within the cell.
    //Any value other than INSIDE means the grain needs to move in that direction.
    enum clm_quadrant_region moveDir = clm_quadrant_getRegion4(&grain->position, cellHalfSize);
    uint32_t destination = e + clm_quadrant_index2D(moveDir, (int32_t)grid->stack.internalWidth);

    //Spot is taken, move is not allowed
    if(!sbx_GrainStack_isVacant(&grid->stack, destination)) {
      if(destination == e) {
        grain->position = newPos;
      }
      //Even if it didn't move, proceed to the next phases
      sbx_addMovedToPhases(&grid->stack, e);
      continue;
    }

    //Subtract the direction moved, making the position cell-relative
    const clm_vec2 translation = clm_quadrant_vec2FromRegion(moveDir, cellHalfSize);
    newPos = clm_vec2_sub(&newPos, &translation);
    grain->position = newPos;

    sbx_GrainStack_moveI(&grid->stack, e, destination, &grid->config.clearColor);

    struct sbx_SandGrain* newGrain = sbx_GrainStack_getGrainI(&grid->stack, destination);
    STD_UNUSED(newGrain);

    //Since it moved, add the destination index to the next phases
    sbx_addMovedToPhases(&grid->stack, destination);
  }

  //Everything moved or tried to, clear the list
  sbx_PhaseIndexList_clear(list);
}

void sbx_SandGrid_integrate(struct sbx_SandGrid* grid, float dt, struct sbx_SandGridDiagnostics* diag) {
  struct sbx_GrainStack* stack = &grid->stack;
  sbx_SandGrid_integration_phase(grid, sbx_GrainStack_getPhase(stack, SBX_GLI_INTEGRATION_PHASE), dt);
  sbx_SandGrid_solve_phase(grid, sbx_GrainStack_getPhase(stack, SBX_GLI_SOLVE_PHASE), diag);
  sbx_SandGrid_island_move_phase(grid, sbx_GrainStack_getPhase(stack, SBX_GLI_MOVE_PHASE), dt);
}

void sbx_applyImpulseIterator(const struct sbx_GrainIt* it) {
  sbx_SandGridImpulseIterator* impulse = it->data;
  const clm_vec2 pos = clm_vec2_ctor((float)it->a.x, (float)it->a.y);
  struct sbx_SandGrain* grain = sbx_GrainStack_getGrainI(&it->grid->stack, it->a.e);
  if(grain->inverseMass) {
    clm_vec2 i = impulse->computeImpulse(&pos, impulse->data);
    if(!clm_vec2_isZero(&i)) {
      i = clm_vec2_scale(&i, grain->inverseMass);

      grain->velocity = clm_vec2_add(&grain->velocity, &i);
    }
  }
}

void sbx_SandGrid_applyImpulse(struct sbx_SandGrid* grid, const clm_irect* rect, sbx_SandGridImpulseIterator it) {
  clm_irect query = sbx_SandGrid_clipToGrid(grid, rect);
  struct sbx_GrainIterateOps o = {
    .grid = grid,
    .a = &query,
    .userdata = &it,
    .callback = &sbx_applyImpulseIterator
  };
  sbx_iterate_grains(&o);
}

void sbx_doQuery(const struct sbx_GrainIt* it) {
  struct sbx_SandQueryResult** result = it->data;
  struct sbx_SandGrain* grain = sbx_GrainStack_getGrainI(&it->grid->stack, it->a.e);
  **result = (struct sbx_SandQueryResult){
    .velocity = grain->velocity,
    .position = grain->position,
    .shape = grain->type,
    .color = *sbx_GrainStack_getColorIC(&it->grid->stack, it->a.e),
    .index = it->a.e,
    .mass = grain->inverseMass ? (uint8_t)(1.0f/grain->inverseMass) : 0,
    .id = sbx_GrainStack_tryGetID(&it->grid->stack, it->a.e)
  };
  (*result)++;
}

void sbx_SandGrid_query(struct sbx_SandGrid* grid, const clm_irect* rect, struct sbx_SandQueryResult* result) {
  sbx_SandGrid_assertRect(grid, rect);
  sbx_iterate_grains(&(struct sbx_GrainIterateOps) {
    .grid = grid,
    .a = rect,
    .userdata = &result,
    .callback = &sbx_doQuery
  });
}

void sbx_SandGrid_queryConstraints(struct sbx_SandGrid* grid, uint32_t ii, struct sbx_ConstraintSlot* dst, size_t dstCount) {
  sbx_SandGrid_assertIIndex(grid, ii);
  sbx_GrainStack_copyConstraintSlots(&grid->stack, ii, dst, dstCount);
}

clm_irect sbx_SandGrid_findID(struct sbx_SandGrid* grid, uint32_t id) {
  return sbx_SandGrid_iiToRect(grid, sbx_GrainStack_iIndexFromID(&grid->stack, id));
}

clm_irect sbx_SandGrid_iiToRect(const struct sbx_SandGrid* grid, uint32_t ii) {
  uint32_t x, y;
  sbx_GrainStack_itoxyi(&grid->stack, ii, &x, &y);
  return clm_irect_fromMinSize((int)x, (int)y, 1, 1);
}

clm_irect sbx_SandGrid_clipToGrid(const struct sbx_SandGrid* grid, const clm_irect* toClip) {
  return clm_irect_intersect(&grid->rect, toClip);
}

struct sbx_DrawData {
  struct sbx_SandGrid* grid;
  struct sbx_SandGridDiagnostics* diag;
  clm_byte4 islandColor;
  uint32_t islandCount;
};

void sbx_noopVisitConstraint(void* userdata, uint32_t a, uint32_t b, int8_t normalAxis, int8_t normalDir) {
  STD_UNUSED(userdata, a, b, normalAxis, normalDir);
}

void sbx_drawConstraint(void* userdata, uint32_t a, uint32_t b, int8_t normalAxis, int8_t normalDir) {
  struct sbx_DrawData* draw = userdata;
  struct sbx_GrainStack* stack = &draw->grid->stack;
  const clm_vec2 posA = sbx_GrainStack_itoxyf(stack, a);
  const clm_vec2 posB = sbx_GrainStack_itoxyf(stack, b);
  const clm_byte4 color = clm_byte4_ctor(0, 255, 0, 255);
  clm_vec2 normal = clm_vec2_splat(0);
  normal.xy[normalAxis] = (float)normalDir;

  if(draw->diag->drawContactGraph) {
    sbx_SandGridDiagnostics_setColor(draw->diag, color);
    sbx_SandGridDiagnostics_addLine(draw->diag, posA, posB);
  }
  if(draw->diag->drawConstraintError) {
    struct sbx_ConstraintSlot* constraint = sbx_GrainStack_getConstraintSlot(stack, a, b);

    struct ConstraintPair pair;
    sbx_ConstraintPair_setPair(stack, &pair, a, b, normalAxis);
    sbx_ConstraintPair_setContact(constraint, &pair, normalDir);
    const float lambda = sbx_ConstraintPair_computeLambda(&pair);
    if(!lambda) {
      return;
    }

    sbx_SandGridDiagnostics_setColor(draw->diag, color);
    clm_vec2 mid = clm_vec2_add(&posA, &posB);
    mid = clm_vec2_scale(&mid, 0.5f);

    clm_vec2 error = clm_vec2_scale(&normal, lambda * draw->diag->drawConstraintError);
    sbx_SandGridDiagnostics_addVector(draw->diag, mid, error);
  }
}

void sbx_drawNode(struct sbx_DrawData* draw, uint32_t node) {
  if(!draw->diag->drawIslandGraph) {
    return;
  }
  clm_vec2 pos = sbx_GrainStack_itoxyf(&draw->grid->stack, node);
  if(draw->islandCount++) {
    sbx_SandGridDiagnostics_addLineStrip(draw->diag, pos);
  }
  else {
    sbx_SandGridDiagnostics_setColor(draw->diag, draw->islandColor);
    sbx_SandGridDiagnostics_startLineStrip(draw->diag, pos);
  }
};

void sbx_SandGrid_diagnosticUpdate(struct sbx_SandGrid* grid, struct sbx_SandGridDiagnostics* diag) {
  struct sbx_PhaseIndexList* temp = sbx_GrainStack_getPhase(&grid->stack, SBX_GLI_TEMP_PHASE);
  struct sbx_PhaseIndexList* list = sbx_GrainStack_getPhase(&grid->stack, SBX_GLI_SOLVE_PHASE);

  const uint8_t age = ++grid->age;
  int islandIndex = 0;
  STD_UNUSED(islandIndex);
  struct sbx_DrawData data = {
    .grid = grid,
    .diag = diag,
    .islandColor = clm_byte4_ctor(0, 255, 0, 255)
  };

  for(uint32_t i = 0; i < list->size; ++i) {
    const uint32_t islandRoot = list->array[i];
    //Age is set during a previous solveIsland call within this loop.
    //That means only the island root needs to be in this loop, so any others can be removed.
    //They need to be removed anyway if solved, and before then it avoids wasted iterations on future loops here.
    if(!sbx_GrainStack_isOldAge(&grid->stack, islandRoot, age)) {
      continue;
    }

    data.islandCount = 0;
    //Hash color to produce a new color with high entropy
    void* colorBytes = &data.islandColor;
    uint32_t* uintBytes = colorBytes;
    *uintBytes = std_hash32Append(*uintBytes, colorBytes, 4);
    data.islandColor.a = 255;

    sbx_SandGrid_visitIsland(&data, grid, islandRoot, age, &sbx_drawConstraint);

    //After visitation, the temp list has all nodes in the island
    for(uint32_t t = 0; t < temp->size; ++t) {
      sbx_drawNode(&data, temp->array[t]);
    }
  }
}

struct sbx_IslandQueryResult sbx_SandGrid_queryIsland(struct sbx_SandGrid* grid, uint32_t ii) {
  struct sbx_IslandQueryResult result = { 0 };
  if(ii >= grid->stack.internalCount) {
    return result;
  }

  const uint8_t age = ++grid->age;
  const uint32_t persistentRoot = sbx_SandGrid_visitIsland(NULL, grid, ii, age, &sbx_noopVisitConstraint);
  if(persistentRoot < grid->stack.internalCount) {
    result.isValid = true;
    result.islandIterations = sbx_GrainStack_getIslandIterations(&grid->stack, persistentRoot);
    result.persistentRoot = persistentRoot;
  }
  return result;
}