// src/compute/Kernels.hpp — GLSL sources for the compute ops (private).
#pragma once

namespace volcano::compute::kernels {

extern const char* median5F32;
extern const char* rangeF32;
extern const char* reduceBlocksF32;
extern const char* reduceFinalF32;
extern const char* reduceBlocksF64;
extern const char* reduceFinalF64;
extern const char* scanBlocksU32;
extern const char* scanBlocksMaskU32;
extern const char* scanOffsetsU32;
extern const char* scanApplyU32;
extern const char* scanBlocksF64;
extern const char* scanOffsetsF64;
extern const char* scanApplyF64;
extern const char* compactOffsets;
extern const char* compactApplyF32;
extern const char* compactApplyF64;
extern const char* searchSortedF64;
extern const char* nearestF64;
extern const char* radixHistU64;
extern const char* radixScatterU64;
extern const char* f64ToOrderU64;
extern const char* orderU64ToF64;
extern const char* dedupRunFlags;
extern const char* dedupClear;
extern const char* dedupArgmax;
extern const char* dedupKeep;
extern const char* lmModel;
extern const char* lmFitKernel;
extern const char* bucketStatsInit;
extern const char* bucketStatsAccum;

} // namespace volcano::compute::kernels
