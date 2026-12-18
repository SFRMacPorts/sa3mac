#ifndef INC_STAGE_ENTRY_H
#define INC_STAGE_ENTRY_H

bool32 SaveGame_WriteIfChanged(void);
void StageEntry_InitSessionState(void);
void StageEntry_WarpToLevel(s16 level, s16 warpId);

#endif // INC_STAGE_ENTRY_H
