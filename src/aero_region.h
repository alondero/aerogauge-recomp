#ifndef AERO_REGION_H
#define AERO_REGION_H

#ifdef AERO_JAPAN_SUPPORT
#ifdef __cplusplus
extern "C" {
#endif
extern int aero_japan;
#ifdef __cplusplus
}
#endif
#define AERO_IS_JP (aero_japan != 0)
#define AERO_BRANCH(us, jp) (AERO_IS_JP ? (jp) : (us))
#else
#define aero_japan 0
#define AERO_IS_JP (0)
#define AERO_BRANCH(us, jp) (us)
#endif
#define AERO_ADDR(us, jp) AERO_BRANCH(us, jp)

#endif
