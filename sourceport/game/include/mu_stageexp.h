/* Stage Expansion in Squad Strike matches (shim/mu_stageexp.c; based on Squad Strike by Chris (x9x9x9x9x9),
 * https://github.com/x9x9x9x9x9/squad-strike, used with the author's permission (11-03-2026)). */
#ifndef MU_STAGEEXP_H
#define MU_STAGEEXP_H

#include <stdbool.h>
#include <melee/gr/forward.h>
#include <melee/gr/types.h>

bool grStageExp_On(void);
/// Take the setting for the stage about to load (gmvs.c, before Stage_802251E8).
void grStageExp_Latch(void);
/// grStageExp_On() for Rainbow Cruise: also needs MELEE_STAGE_EXPANSION_RCRUISE=1.
bool grStageExp_RCruiseOn(void);
/// Patch the loaded stage file for this stage (gmvs.c, right after Stage_802251E8 loads it).
void grStageExp_PatchStageFile(StKind stkind);

#endif
