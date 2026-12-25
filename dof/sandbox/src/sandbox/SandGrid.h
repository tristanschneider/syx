#pragma once

#include <std/Allocator.h>
#include <clm/byte4.h>
#include <clm/irect.h>
#include <clm/vec2.h>

#include <stdint.h>
#include <stdbool.h>

struct sbx_ConstraintSlot;
struct sbx_SandGrid;
struct sbx_SandGridDiagnostics;
struct sbx_SandGridImpulseIterator;
struct sbx_ModelVertices;

struct sbx_SandGridConfig {
  int32_t width, height;

  clm_byte4 clearColor;
  clm_vec2 gravity;
};

enum sbx_GrainType {
  SBX_GT_EMPTY = 0,
  SBX_GT_GRAIN,
  SBX_GT_STATIC
};

struct sbx_SandGridShape {
  enum sbx_GrainType type;
};

struct sbx_SandGridGrain {
  uint8_t mass;
  struct sbx_SandGridShape shape;
  clm_byte4 color;
};

struct sbx_SandQueryResult {
  clm_vec2 velocity;
  clm_vec2 position;
  struct sbx_SandGridShape shape;
  clm_byte4 color;
  uint32_t index;
  uint32_t id;
  uint8_t mass;
};

struct sbx_IslandQueryResult {
  uint32_t persistentRoot;
  bool isValid;
  uint8_t islandIterations;
};

enum sbx_SandGridInsertMode {
  //Try to insert at the given coordinates and fail if they are occupied
  SBX_SGI_TRY,
  SBX_SGI_REPLACE
};

struct sbx_SandGridInsertOps {
  struct sbx_SandGrid* grid;
  //Grains will be iterated in rect order from min to max
  //If count is exhausted the last one will be repeated for all remaining entries.
  //If grains are null or count is zero, empty grains will be inserted
  const struct sbx_SandGridGrain* grains;
  int32_t grainCount;
  const clm_irect* rect;
  enum sbx_SandGridInsertMode mode;
  bool generateID;
};

struct sbx_SandGridMoveOps {
  struct sbx_SandGrid* grid;
  enum sbx_SandGridInsertMode mode;
  clm_irect src, dst;
};

//Allocates a block of memory that can be freed with the provided allocator
struct sbx_SandGrid* sbx_SandGrid_ctor(std_Allocator* alloc, struct sbx_SandGridConfig config);
//Writes the required size to `sizeInOut` and copies src to dst if input size was big enough and dst is provided
void sbx_SandGrid_copy(const struct sbx_SandGrid* src, struct sbx_SandGrid* dst, size_t* sizeInOut);
size_t sbx_SandGrid_sizeBytes(const struct sbx_SandGrid* grid);

bool sbx_SandGrid_insert(const struct sbx_SandGridInsertOps* ops);
bool sbx_SandGrid_move(const struct sbx_SandGridMoveOps* ops);

//Integrate the area of the grid specified by rect. Use clm_irect_limits to integrate the entire grid.
void sbx_SandGrid_integrate(struct sbx_SandGrid* grid, float dt, struct sbx_SandGridDiagnostics* diag);
void sbx_SandGrid_applyImpulse(struct sbx_SandGrid* grid, const clm_irect* rect, struct sbx_SandGridImpulseIterator it);

//Get an rgba bitmap of the size specified by sbx_SandGridConfig
const clm_byte4* sbx_SandGrid_getTexture(const struct sbx_SandGrid* grid);

bool sbx_SandGrid_isValidID(uint32_t id);
bool sbx_SandGrid_isValidIIndex(const struct sbx_SandGrid* grid, uint32_t ii);
bool sbx_SandGrid_isValidRect(const struct sbx_SandGrid* grid, const clm_irect* rect);
clm_irect sbx_SandGrid_clipToGrid(const struct sbx_SandGrid* grid, const clm_irect* toClip);
clm_irect sbx_SandGrid_iiToRect(const struct sbx_SandGrid* grid, uint32_t ii);
//Query the region of `rect` and put the results in `result`. Area must be within grid.
void sbx_SandGrid_query(struct sbx_SandGrid* grid, const clm_irect* rect, struct sbx_SandQueryResult* result);
void sbx_SandGrid_queryConstraints(struct sbx_SandGrid* grid, uint32_t ii, struct sbx_ConstraintSlot* dst, size_t dstCount);
//Find by ID previously returned by query. Returns an empty rect if not found.
clm_irect sbx_SandGrid_findID(struct sbx_SandGrid* grid, uint32_t id);

void sbx_SandGrid_diagnosticUpdate(struct sbx_SandGrid* grid, struct sbx_SandGridDiagnostics* diag);
struct sbx_IslandQueryResult sbx_SandGrid_queryIsland(struct sbx_SandGrid* grid, uint32_t ii);