#include <sandbox/GrainStack.h>

#include <sandbox/SandGrid.h>

#include <clm/byte4.h>
#include <std/Diagnostics.h>
#include <std/Swap.h>

struct sbx_ConstraintStorage {
  struct sbx_ConstraintSlot slots[8];
  uint8_t islandIterations;
  bool isIslandRoot;
};

typedef struct sbx_SandGrain sbx_GrainT;
typedef struct sbx_ConstraintStorage sbx_ConstraintStorageT;
typedef uint32_t sbx_IdToIndexT;
typedef uint32_t sbx_IndexToIdT;
typedef clm_byte4 sbx_BitmapT;
typedef uint32_t sbx_IntegrationPhaseT;
typedef uint32_t sbx_IslandAddPhaseT;
typedef uint32_t sbx_IslandSplitPhaseT;
typedef uint32_t sbx_SolvePhaseT;
typedef uint32_t sbx_MovePhaseT;
typedef uint32_t sbx_TempPhaseT;

typedef struct sbx_PhaseIndexList sbx_PhaseDataT;

const int32_t SENTRY_PADDING = 2;
//Offset to convert user space x,y coordinates to sentry space coordinates
const int32_t USER_TO_SENTRY = 1;

struct sbx_InitLayerData;

enum sbx_LayerIndexSpace {
  SBX_LAYER_INDEX_INTERNAL,
  SBX_LAYER_INDEX_USER,
  SBX_LAYER_INDEX_ID,
  SBX_LAYER_INDEX_CUSTOM
};

struct sbx_LayerTraits {
  size_t stride;
  //Initialize layer and layerData if non-null, and always return size required to do so
  size_t(*initLayer)(struct sbx_InitLayerData*);
  enum sbx_LayerIndexSpace indexSpace;
};

struct sbx_InitLayerData {
  //Traints of this layer from getLayerTraits
  struct sbx_LayerTraits traits;
  //Buffer to assign layer data to
  void* buffer;
  //The layer and data corresponding to the traits
  void** layer;
  union sbx_LayerData* layerData;
  //Sizes from the ctor
  size_t userCount;
  size_t internalCount;
  bool writeDefaults;
};

// Initialize a layer with internal storage size and no layer data
size_t sbx_initInternalLayer(struct sbx_InitLayerData* layer) {
  if(layer->layer) {
    *layer->layer = layer->buffer;
  }
  return layer->traits.stride * layer->internalCount;
}

size_t sbx_initUserLayer(struct sbx_InitLayerData* layer) {
  if(layer->layer) {
    *layer->layer = layer->buffer;
  }
  return layer->traits.stride * layer->userCount;
}

size_t sbx_initPhase(struct sbx_InitLayerData* layer) {
  const size_t result = sbx_initInternalLayer(layer);
  if(layer->layer && layer->layerData) {
    layer->layerData->phase.array = *layer->layer;
  }
  return result;
}

//Regular layer with default value max bits so uninitialized ids map to out of range indices
size_t sbx_initIDToIndex(struct sbx_InitLayerData* layer) {
  const size_t result = sbx_initInternalLayer(layer);
  if(layer->writeDefaults && layer->layer) {
    memset(*layer->layer, 255, result);
  }
  return result;
}

struct sbx_LayerTraits sbx_GrainStack_getLayerTraits(enum sbx_GrainLayer layer) {
  switch(layer) {
    case SBX_GLI_GRAIN:
      return (struct sbx_LayerTraits){ sizeof(sbx_GrainT), &sbx_initInternalLayer, SBX_LAYER_INDEX_INTERNAL };
    case SBX_GLI_ID_TO_INDEX:
      //Custom space due to special case handling in move
      return (struct sbx_LayerTraits){ sizeof(sbx_IdToIndexT), &sbx_initInternalLayer, SBX_LAYER_INDEX_CUSTOM };
    case SBX_GLI_INDEX_TO_ID:
      //Custom space due to special case handling in move
      return (struct sbx_LayerTraits){ sizeof(sbx_IndexToIdT), &sbx_initInternalLayer, SBX_LAYER_INDEX_CUSTOM };
    case SBX_GLI_CONSTRAINT_STORAGE:
      return (struct sbx_LayerTraits){ sizeof(sbx_ConstraintStorageT), &sbx_initInternalLayer, SBX_LAYER_INDEX_INTERNAL };
    case SBX_GLU_BITMAP:
      return (struct sbx_LayerTraits){ sizeof(sbx_BitmapT), &sbx_initUserLayer, SBX_LAYER_INDEX_USER };
    case SBX_GLI_INTEGRATION_PHASE:
      return (struct sbx_LayerTraits){ sizeof(sbx_IntegrationPhaseT), &sbx_initPhase, SBX_LAYER_INDEX_CUSTOM };
    case SBX_GLI_SOLVE_PHASE:
      return (struct sbx_LayerTraits){ sizeof(sbx_SolvePhaseT), &sbx_initPhase, SBX_LAYER_INDEX_CUSTOM };
    case SBX_GLI_MOVE_PHASE:
      return (struct sbx_LayerTraits){ sizeof(sbx_MovePhaseT), &sbx_initPhase, SBX_LAYER_INDEX_CUSTOM };
    case SBX_GLI_TEMP_PHASE:
      return (struct sbx_LayerTraits){ sizeof(sbx_TempPhaseT), &sbx_initPhase, SBX_LAYER_INDEX_CUSTOM };
    case SBX_GL_COUNT:
      break;
  }
  STD_ASSERT(false);
  struct sbx_LayerTraits none = { 0 };
  return none;
}

void sbx_GrainStack_ctor(
  struct sbx_GrainStack* dst,
  uint8_t* buffer,
  uint32_t userWidth,
  uint32_t userHeight,
  bool initDefaults,
  size_t* bufferSizeInOut
) {
  STD_ASSERT(bufferSizeInOut);

  size_t requiredBytes = 0;
  struct sbx_InitLayerData initData = {
    .userCount = userWidth * userHeight,
    .internalCount = (userWidth + SENTRY_PADDING) * (userHeight + SENTRY_PADDING),
    .writeDefaults = initDefaults
  };
  for(int i = 0; i < SBX_GL_COUNT; ++i) {
    initData.traits = sbx_GrainStack_getLayerTraits(i);
    requiredBytes += initData.traits.initLayer(&initData);
  }

  const size_t bufferSizeIn = *bufferSizeInOut;
  *bufferSizeInOut = requiredBytes;

  if(bufferSizeIn < requiredBytes) {
    return;
  }

  dst->internalWidth = userWidth + SENTRY_PADDING;
  dst->internalCount = initData.internalCount;
  dst->userCount = initData.userCount;

  for(int i = 0; i < SBX_GL_COUNT; ++i) {
    initData.traits = sbx_GrainStack_getLayerTraits(i);
    initData.buffer = buffer;
    initData.layer = &dst->layers[i];
    initData.layerData = &dst->layerData[i];

    buffer += initData.traits.initLayer(&initData);
  }
}

uint32_t sbx_GrainStack_itou(const struct sbx_GrainStack* stack, uint32_t ii) {
  const int32_t rows = ii / stack->internalWidth;
  //Sentry row count without counting the portions of the sentry columns that cut into it
  const int32_t sentryRow = stack->internalWidth - SENTRY_PADDING;
  //Every row passed means two sentry columns, and the current row has one more on the left
  const int32_t sentryColumns = rows * 2 + 1;
  return ii - sentryRow - sentryColumns;
}

clm_vec2 sbx_GrainStack_itoxyf(const struct sbx_GrainStack* stack, uint32_t ii) {
  // +0.5 to make it the center of the cell, -1 to ignore the sentry row/column
  return clm_vec2_ctor(
    -0.5f + (float)(ii % stack->internalWidth),
    -0.5f + (float)(ii / stack->internalWidth)
  );
}

void sbx_GrainStack_itoxyi(const struct sbx_GrainStack* stack, uint32_t ii, uint32_t* resultX, uint32_t* resultY) {
  //Compute internal xy then shift down one to make it user space
  *resultX = (ii % stack->internalWidth) - 1;
  *resultY = (ii / stack->internalWidth) - 1;
}

uint32_t sbx_GrainStack_uxytoi(const struct sbx_GrainStack* stack, uint32_t ux, uint32_t uy) {
  return ux + USER_TO_SENTRY + stack->internalWidth * (uy + USER_TO_SENTRY);
}

struct sbx_SandGrain* sbx_GrainStack_getGrainI(struct sbx_GrainStack* stack, uint32_t ii) {
  sbx_GrainT* grains = stack->layers[SBX_GLI_GRAIN];
  STD_ASSERT(ii < stack->internalCount);
  return &grains[ii];
}

clm_byte4* sbx_GrainStack_getColorU(struct sbx_GrainStack* stack, uint32_t ui) {
  sbx_BitmapT* bmp = stack->layers[SBX_GLU_BITMAP];
  STD_ASSERT(ui < stack->userCount);
  return &bmp[ui];
}

const clm_byte4* sbx_GrainStack_getColorUC(const struct sbx_GrainStack* stack, uint32_t ui) {
  return sbx_GrainStack_getColorU((struct sbx_GrainStack*)stack, ui);
}

const clm_byte4* sbx_GrainStack_getColorIC(const struct sbx_GrainStack* stack, uint32_t ii) {
  return sbx_GrainStack_getColorUC(stack, sbx_GrainStack_itou(stack, ii));
}

uint32_t sbx_GrainStack_getSentryPadding() {
  return SENTRY_PADDING;
}

const struct sbx_SandGrain* sbx_GrainStack_getGrainIC(const struct sbx_GrainStack* stack, uint32_t ii) {
  return sbx_GrainStack_getGrainI((struct sbx_GrainStack*)stack, ii);
}

bool sbx_GrainStack_isVacant(const struct sbx_GrainStack* stack, uint32_t ii) {
  return sbx_GrainStack_getGrainIC(stack, ii)->type == SBX_GT_EMPTY;
}

bool sbx_GrainStack_isActive(const struct sbx_GrainStack* stack, uint32_t ii) {
  return sbx_GrainStack_getGrainIC(stack, ii)->type == SBX_GT_GRAIN;
}

bool sbx_GrainStack_isIslandRoot(const struct sbx_GrainStack* stack, uint32_t ii) {
  sbx_ConstraintStorageT* storage = stack->layers[SBX_GLI_CONSTRAINT_STORAGE];
  return storage[ii].isIslandRoot;
}

bool sbx_GrainStack_addIslandIteration(struct sbx_GrainStack* stack, uint32_t ii, uint8_t maxIterations) {
  sbx_ConstraintStorageT* storage = stack->layers[SBX_GLI_CONSTRAINT_STORAGE];
  return storage[ii].islandIterations++ < maxIterations;
}

void sbx_GrainStack_assignIslandRoot(struct sbx_GrainStack* stack, uint32_t ii) {
  sbx_ConstraintStorageT* storage = stack->layers[SBX_GLI_CONSTRAINT_STORAGE];
  //Assign and clear
  storage[ii].isIslandRoot = true;
  storage[ii].islandIterations = 0;
}

uint8_t sbx_GrainStack_getIslandIterations(const struct sbx_GrainStack* stack, uint32_t ii) {
  sbx_ConstraintStorageT* storage = stack->layers[SBX_GLI_CONSTRAINT_STORAGE];
  return storage[ii].islandIterations;
}

uint32_t sbx_GrainStack_tryGetID(const struct sbx_GrainStack* stack, uint32_t ii) {
  sbx_IndexToIdT* idmap = stack->layers[SBX_GLI_INDEX_TO_ID];
  return idmap[ii];
}

uint32_t sbx_generateID(struct sbx_GrainStack* grid) {
  //Increment to generate ids but never assign invalid
  uint32_t result = ++grid->idGen;
  return sbx_GrainStack_isValidID(result) ? result : ++grid->idGen;
}

uint32_t sbx_GrainStack_getOrCreateID(struct sbx_GrainStack* stack, uint32_t ii) {
  uint32_t result = sbx_GrainStack_tryGetID(stack, ii);
  if(sbx_GrainStack_isValidID(result)) {
    return result;
  }

  //Generate a new id, assign its mappings both ways and return it.
  //The mappings will be kept up to date by moveI
  result = sbx_generateID(stack);
  sbx_IndexToIdT* toID = stack->layers[SBX_GLI_INDEX_TO_ID];
  sbx_IdToIndexT* fromID = stack->layers[SBX_GLI_ID_TO_INDEX];
  toID[ii] = result;
  fromID[result] = ii;
  return result;
}

uint32_t sbx_GrainStack_iIndexFromID(struct sbx_GrainStack* stack, uint32_t id) {
  sbx_IdToIndexT* fromID = stack->layers[SBX_GLI_ID_TO_INDEX];
  //Returns the internal index mapped to this id. If it is unmapped, it is an out of range index as ensured by writeDefaults from the layer traits.
  return fromID[id];
}

bool sbx_GrainStack_isValidID(uint32_t id) {
  return id != 0;
}

bool sbx_GrainStack_shouldIntegrateI(const struct sbx_GrainStack* stack, uint32_t ii) {
  return sbx_GrainStack_getGrainIC(stack, ii)->inverseMass != 0.f;
}

bool sbx_GrainStack_trySetAge(struct sbx_GrainStack* stack, uint32_t ii, uint8_t age) {
  struct sbx_SandGrain* grain = sbx_GrainStack_getGrainI(stack, ii);
  bool result = grain->age != age;
  grain->age = age;
  return result;
}

bool sbx_GrainStack_isOldAge(const struct sbx_GrainStack* stack, uint32_t ii, uint8_t age) {
  return sbx_GrainStack_getGrainIC(stack, ii)->age != age;
}

void sbx_GrainStack_moveI(struct sbx_GrainStack* stack, uint32_t srcII, uint32_t dstII, const clm_byte4* clearColor) {
  const uint32_t srcUI = sbx_GrainStack_itou(stack, srcII);
  const uint32_t dstUI = sbx_GrainStack_itou(stack, dstII);

  //Special case to update id to index mapping.
  //Get id with src index as this is before anything has moved
  sbx_IndexToIdT* itoid = stack->layers[SBX_GLI_INDEX_TO_ID];
  const uint32_t srcID = itoid[srcII];
  //Do the move while we're already accessing the memory
  itoid[srcII] = 0;
  itoid[dstII] = srcID;
  //Use id to point at the destination index
  sbx_IdToIndexT* idtoi = stack->layers[SBX_GLI_ID_TO_INDEX];
  idtoi[srcID] = dstII;
  //The loop below will skip the layers due to a custom index space

  for(int i = 0; i < SBX_GL_COUNT; ++i) {
    struct sbx_LayerTraits traits = sbx_GrainStack_getLayerTraits(i);

    uint32_t src, dst;

    switch(traits.indexSpace) {
    case SBX_LAYER_INDEX_INTERNAL:
      src = srcII;
      dst = dstII;
      break;
    case SBX_LAYER_INDEX_USER:
      src = srcUI;
      dst = dstUI;
      break;
    default:
      continue;
    }

    uint8_t* layer = stack->layers[i];
    void* pSrc = &layer[src * traits.stride];
    void* pDst = &layer[dst * traits.stride];

    //Copy src to dst
    memcpy(pDst, pSrc, traits.stride);
    //Clear src. Hack for clear color as everything else is zero-initialized.
    //Zero bytes could be a layer trait if more nonzero cases arise.
    if(i == SBX_GLU_BITMAP) {
      *((clm_byte4*)pSrc) = *clearColor;
    }
    else {
      memset(pSrc, 0, traits.stride);
    }
  }
}

uint8_t sbx_getConstraintSlotIndex(uint32_t stride, uint32_t ia, uint32_t ib) {
  uint8_t slot = 0;
  const uint32_t cornerA = ia - 1 - stride;
  //Address slots around A like this where A is at 4:
  //0 1 2
  //3 4 5
  //6 7 8
  for(uint32_t y = 0; y < 3; ++y) {
    for(uint32_t x = 0; x < 3; ++x) {
      //Middle is wher A is, skip it, and don't count it as a slot
      if(y == 1 && x == 1) {
        continue;
      }
      if(ib == cornerA + x + stride * y) {
        return slot;
      }
      ++slot;
    }
  }
  STD_UNREACHABLE();
  return 0;
}

struct sbx_ConstraintSlot* sbx_GrainStack_getConstraintSlot(struct sbx_GrainStack* stack, uint32_t ia, uint32_t ib) {
  //Greater so this always produces the same result regardless of parameter order.
  //Inactive only because constraints are reset by movement and inactive doesn't move.
  if(ia > ib) {
    STD_SWAP_U32(ia, ib);
  }
  if(!sbx_GrainStack_isActive(stack, ia)) {
    STD_SWAP_U32(ia, ib);
  }

  //TODO: wasted space, can make each grain only store constraints in its lower half
  const uint8_t slotIndex = sbx_getConstraintSlotIndex(stack->internalWidth, ia, ib);
  sbx_ConstraintStorageT* storage = stack->layers[SBX_GLI_CONSTRAINT_STORAGE];
  return &storage[ia].slots[slotIndex];
}

void sbx_GrainStack_copyConstraintSlots(struct sbx_GrainStack* stack, uint32_t ii, struct sbx_ConstraintSlot* dst, size_t dstCount) {
  sbx_ConstraintStorageT* storage = stack->layers[SBX_GLI_CONSTRAINT_STORAGE];
  for(size_t i = 0; i < dstCount; ++i) {
    if(i < 8) {
      dst[i] = storage[ii].slots[i];
    }
    else {
      dst[i] = (struct sbx_ConstraintSlot){ 0 };
    }
  }
}

void sbx_GrainStack_setNeedsWarmStart(struct sbx_GrainStack* stack, uint32_t ii) {
  sbx_ConstraintStorageT* storage = stack->layers[SBX_GLI_CONSTRAINT_STORAGE];
  for(int i = 0; i < 8; ++i) {
    storage[ii].slots[i].needsWarmStart = true;
    //Reset this upon move, will be reactivated as part of solving as-needed
    storage[ii].slots[i].isActive = false;
  }
  //Clear island root upon move. This means newly moved elements may touch a new island and will not become the new root,
  //only the original root which hasn't moved within an unsolved island remains the root until the island moves.
  storage[ii].isIslandRoot = false;
}

struct sbx_PhaseIndexList* sbx_GrainStack_getPhase(struct sbx_GrainStack* stack, enum sbx_GrainLayer phase) {
  return &stack->layerData[phase].phase;
}

void sbx_GrainStack_setGrainI(
  struct sbx_GrainStack* stack,
  uint32_t ii,
  const struct sbx_SandGrain* value,
  const clm_byte4* clearColor,
  const clm_byte4* color
) {
  struct sbx_SandGrain* grain = sbx_GrainStack_getGrainI(stack, ii);

  *grain = *value;

  *sbx_GrainStack_getColorU(stack, sbx_GrainStack_itou(stack, ii)) = sbx_GrainStack_isVacant(stack, ii) ? *clearColor : *color;
}

void sbx_PhaseIndexList_pushBack(struct sbx_PhaseIndexList* list, uint32_t value) {
  list->array[list->size++] = value;
}

void sbx_PhaseIndexList_swapRemove(struct sbx_PhaseIndexList* list, uint32_t index) {
  STD_ASSERT(list->size);
  STD_ASSERT(index < list->size);
  list->array[index] = list->array[list->size - 1];
  --(list->size);
}

void sbx_PhaseIndexList_clear(struct sbx_PhaseIndexList* list) {
  list->size = 0;
}

void sbx_PhaseIndexList_eraseValue(struct sbx_PhaseIndexList* list, uint32_t value) {
  for(uint32_t i = 0; i < list->size; ++i) {
    if(list->array[i] == value) {
      sbx_PhaseIndexList_swapRemove(list, i);
      return;
    }
  }
}

bool sbx_PhaseIndexList_contains(struct sbx_PhaseIndexList* list, uint32_t value) {
  for(uint32_t i = 0; i < list->size; ++i) {
    if(list->array[i] == value) {
      return true;
    }
  }
  return false;
}

void sbx_PhaseIndexList_sweepBegin(uint32_t* hole) {
  *hole = UINT32_MAX;
}

void sbx_PhaseIndexList_sweepAdvance(struct sbx_PhaseIndexList* list, uint32_t i, uint32_t* hole) {
  //If there is a hole, fill it while advancing
  if((*hole) < list->size) {
    list->array[(*hole)++] = list->array[i];
  }
}

void sbx_PhaseIndexList_sweepRemove(struct sbx_PhaseIndexList* list, uint32_t i, uint32_t* hole) {
  //If the hole hasn't been set, set it here, otherwise do nothing.
  //Nothing will keep the hole where it is and mean one less element was copied to the new location.
  if(*hole > list->size) {
    *hole = i;
  }
}

void sbx_PhaseIndexList_sweepEnd(struct sbx_PhaseIndexList* list, uint32_t* hole) {
  if(*hole < list->size) {
    list->size = *hole;
  }
}
