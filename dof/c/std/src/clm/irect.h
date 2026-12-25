#pragma once

#include <std/Compare.h>
#include <stdint.h>
#include <stdbool.h>

struct clm_irect {
  int32_t minX, minY, maxX, maxY;
};
typedef struct clm_irect clm_irect;

inline clm_irect clm_irect_fromMinMax(int minX, int minY, int maxX, int maxY) {
  clm_irect result;
  result.minX = minX;
  result.minY = minY;
  result.maxX = maxX;
  result.maxY = maxY;
  return result;
}

inline clm_irect clm_irect_fromMinSize(int minX, int minY, int sizeX, int sizeY) {
  clm_irect result;
  result.minX = minX;
  result.minY = minY;
  result.maxX = minX + sizeX;
  result.maxY = minY + sizeY;
  return result;
}

inline clm_irect clm_irect_fromPoint(int minX, int minY) {
  return clm_irect_fromMinSize(minX, minY, 1, 1);
}

inline int32_t clm_irect_width(const clm_irect* rect) {
  return rect->maxX - rect->minX;
}

inline int32_t clm_irect_height(const clm_irect* rect) {
  return rect->maxY - rect->minY;
}

inline clm_irect clm_irect_limits() {
  return clm_irect_fromMinMax(INT32_MIN, INT32_MIN, INT32_MAX, INT32_MAX);
}

inline clm_irect clm_irect_zero() {
  return clm_irect_fromMinMax(0, 0, 0, 0);
}

inline int32_t clm_irect_area(const clm_irect* rect) {
  return clm_irect_width(rect) * clm_irect_height(rect);
}

inline bool clm_irect_eq(const clm_irect* a, const clm_irect* b) {
  return memcmp(a, b, sizeof(clm_irect)) == 0;
}

inline bool clm_irect_containsXY(const clm_irect* rect, int32_t x, int32_t y) {
  return rect->minX >= x
    && rect->maxX <= x
    && rect->minY >= y
    && rect->maxY <= y;
}

//Returns a rect containing the common area between the two (intersect)
//If they do not intersect it will return an unspecified rect of zero area.
inline clm_irect clm_irect_intersect(const clm_irect* a, const clm_irect* b) {
  return clm_irect_fromMinMax(
    std_max(a->minX, b->minX),
    std_max(a->minY, b->minY),
    std_min(a->maxX, b->maxX),
    std_min(a->maxY, b->maxY)
  );
}

inline clm_irect clm_irect_grow(const clm_irect* r, int32_t x, int32_t y) {
  return clm_irect_fromMinMax(r->minX - x, r->minY - y, r->maxX + x, r->maxY + y);
}