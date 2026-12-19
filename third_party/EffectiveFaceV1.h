#ifndef WMP_EFFECTIVE_FACE_V1_H
#define WMP_EFFECTIVE_FACE_V1_H
#include <stdint.h>
/* Optional Windows x64 ABI for WorldMakeover 421810. Caller supplies owned
   storage. Identity keys are opaque, never dereferenced across the boundary.
   Inputs are the exact values chosen for this evaluation, not saved settings. */
#define WMP_FACE_ABI_V1 1u
#define WMP_FACE_EXPORT_V1 "WorldMakeoverQueryEffectiveFaceV1"
#define WMP_FACE_NATIVE_V1 1u
#define WMP_FACE_DONOR_V1 2u
enum WmpFaceStatusV1 {
    WMP_FACE_OK=1, WMP_FACE_MISSING=0, WMP_FACE_UPDATING=-1,
    WMP_FACE_INCOMPATIBLE=-2, WMP_FACE_UNCERTAIN=-3
};
#pragma pack(push,8)
typedef struct WmpFaceRequestV1 {
    uint32_t bytes, abi;
    uint64_t owner, unit, model, skeleton, pose;
    uint32_t count, reserved;
} WmpFaceRequestV1;
typedef struct WmpEffectiveFaceV1 {
    uint32_t bytes, abi;
    WmpFaceRequestV1 target;
    uint64_t instance, source, revision, publication;
    uint64_t tracks, scaleTable, restTable;
    uint32_t mode, sex;
    uint8_t edit10c[2], edit112[2], edit118[8];
    uint32_t reserved;
    float finalY[4]; /* Verified local Y after completion, 321 325 334 338. */
} WmpEffectiveFaceV1;
#pragma pack(pop)
#ifdef __cplusplus
static_assert(sizeof(WmpFaceRequestV1)==56 && sizeof(WmpEffectiveFaceV1)==160);
extern "C" {
#endif
/* The input size and version are mandatory. No partial results on failure.
   No retained caller pointers, async callbacks or lock waits across modules. */
typedef int32_t (*WmpQueryEffectiveFaceV1)(const WmpFaceRequestV1* request,
                                         WmpEffectiveFaceV1* out, uint32_t capacity);
#ifdef __cplusplus
}
#endif
#endif