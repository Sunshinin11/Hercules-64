#ifndef HERC_PSYQ_H
#define HERC_PSYQ_H

#include <stdint.h>

#ifdef __cplusplus
extern "C" {
#endif

struct CPUState;
typedef struct CPUState CPUState;

/* PsyQ Platform Stubs / Replacements (Phase 2 & Phase 3) */

/* Original signature: void AddPrim() (internal) */
/* Library: LIBGPU */
void herc_AddPrim(CPUState* cpu);

/* Original signature: void AddPrims() (internal) */
/* Library: LIBGPU */
void herc_AddPrims(CPUState* cpu);

/* Original signature: void CD_cw() (internal) */
/* Library: LIBCD */
void herc_CD_cw(CPUState* cpu);

/* Original signature: void CD_datasync() (internal) */
/* Library: LIBCD */
void herc_CD_datasync(CPUState* cpu);

/* Original signature: void CD_flush() (internal) */
/* Library: LIBCD */
void herc_CD_flush(CPUState* cpu);

/* Original signature: void CD_getsector() (internal) */
/* Library: LIBCD */
void herc_CD_getsector(CPUState* cpu);

/* Original signature: void CD_init() (internal) */
/* Library: LIBCD */
void herc_CD_init(CPUState* cpu);

/* Original signature: void CD_initintr() (internal) */
/* Library: LIBCD */
void herc_CD_initintr(CPUState* cpu);

/* Original signature: void CD_initvol() (internal) */
/* Library: LIBCD */
void herc_CD_initvol(CPUState* cpu);

/* Original signature: void CD_ready() (internal) */
/* Library: LIBCD */
void herc_CD_ready(CPUState* cpu);

/* Original signature: void CD_set_test_parmnum() (internal) */
/* Library: LIBCD */
void herc_CD_set_test_parmnum(CPUState* cpu);

/* Original signature: void CD_sync() (internal) */
/* Library: LIBCD */
void herc_CD_sync(CPUState* cpu);

/* Original signature: void CD_vol() (internal) */
/* Library: LIBCD */
void herc_CD_vol(CPUState* cpu);

/* Original signature: void CatPrim() (internal) */
/* Library: LIBGPU */
void herc_CatPrim(CPUState* cpu);

/* Original signature: void CdComstr() (internal) */
/* Library: LIBCD */
void herc_CdComstr(CPUState* cpu);

/* Original signature: void CdControl() (internal) */
/* Library: LIBCD */
void herc_CdControl(CPUState* cpu);
void herc_cd_poll(CPUState* cpu);

/* Original signature: void CdControlB() (internal) */
/* Library: LIBCD */
void herc_CdControlB(CPUState* cpu);

/* Original signature: void CdControlF() (internal) */
/* Library: LIBCD */
void herc_CdControlF(CPUState* cpu);

/* Original signature: void CdDataCallback() (internal) */
/* Library: LIBCD */
void herc_CdDataCallback(CPUState* cpu);

/* Original signature: void CdDataSync() (internal) */
/* Library: LIBCD */
void herc_CdDataSync(CPUState* cpu);

/* Original signature: void CdDiskReady() (internal) */
/* Library: LIBCD */
void herc_CdDiskReady(CPUState* cpu);

/* Original signature: void CdFlush() (internal) */
/* Library: LIBCD */
void herc_CdFlush(CPUState* cpu);

/* Original signature: void CdGetDiskType() (internal) */
/* Library: LIBCD */
void herc_CdGetDiskType(CPUState* cpu);

/* Original signature: void CdGetSector() (internal) */
/* Library: LIBCD */
void herc_CdGetSector(CPUState* cpu);

/* Original signature: int CdInit(void) */
/* Library: LIBCD */
void herc_CdInit(CPUState* cpu);

/* Original signature: struct CdrLoc *CdIntToPos(int i, struct CdrLoc *p) */
/* Library: LIBCD */
void herc_CdIntToPos(CPUState* cpu);

/* Original signature: void CdIntstr() (internal) */
/* Library: LIBCD */
void herc_CdIntstr(CPUState* cpu);

/* Original signature: void CdLastCom() (internal) */
/* Library: LIBCD */
void herc_CdLastCom(CPUState* cpu);

/* Original signature: void CdLastPos() (internal) */
/* Library: LIBCD */
void herc_CdLastPos(CPUState* cpu);

/* Original signature: void CdMix() (internal) */
/* Library: LIBCD */
void herc_CdMix(CPUState* cpu);

/* Original signature: void CdMode() (internal) */
/* Library: LIBCD */
void herc_CdMode(CPUState* cpu);

/* Original signature: int CdPosToInt(struct CdrLoc *p) */
/* Library: LIBCD */
void herc_CdPosToInt(CPUState* cpu);

/* Original signature: int CdRead(int sectors, unsigned long *buf, int mode) */
/* Library: LIBCD */
void herc_CdRead(CPUState* cpu);

/* Original signature: void CdRead2() (internal) */
/* Library: LIBCD */
void herc_CdRead2(CPUState* cpu);

/* Original signature: void CdReadBreak() (internal) */
/* Library: LIBCD */
void herc_CdReadBreak(CPUState* cpu);

/* Original signature: void (*CdReadCallback(void (*func)()))() */
/* Library: LIBCD */
void herc_CdReadCallback(CPUState* cpu);

/* Original signature: int CdReadSync(int mode, unsigned char *result) */
/* Library: LIBCD */
void herc_CdReadSync(CPUState* cpu);

/* Original signature: void CdReady() (internal) */
/* Library: LIBCD */
void herc_CdReady(CPUState* cpu);

/* Original signature: void CdReadyCallback() (internal) */
/* Library: LIBCD */
void herc_CdReadyCallback(CPUState* cpu);

/* Original signature: void CdReset() (internal) */
/* Library: LIBCD */
void herc_CdReset(CPUState* cpu);

/* Original signature: int CdSetDebug(int level) */
/* Library: LIBCD */
void herc_CdSetDebug(CPUState* cpu);

/* Original signature: int CdStatus(void) */
/* Library: LIBCD */
void herc_CdStatus(CPUState* cpu);

/* Original signature: int CdSync(int mode, unsigned char *result) */
/* Library: LIBCD */
void herc_CdSync(CPUState* cpu);

/* Original signature: void (*CdSyncCallback(void (*func)()))() */
/* Library: LIBCD */
void herc_CdSyncCallback(CPUState* cpu);

/* Original signature: void ChangeClearPAD() (internal) */
/* Library: LIBAPI */
void herc_ChangeClearPAD(CPUState* cpu);

/* Original signature: void ChangeClearRCnt() (internal) */
/* Library: LIBETC */
void herc_ChangeClearRCnt(CPUState* cpu);

/* Original signature: long CheckCallback(void) */
/* Library: LIBETC */
void herc_CheckCallback(CPUState* cpu);

/* Original signature: int ClearImage(struct RECT *rect, unsigned char r, unsigned char g, unsigned char b) */
/* Library: LIBGPU */
void herc_ClearImage(CPUState* cpu);

/* Original signature: void ClearImage2() (internal) */
/* Library: LIBGPU */
void herc_ClearImage2(CPUState* cpu);

/* Original signature: void ClearOTag() (internal) */
/* Library: LIBGPU */
void herc_ClearOTag(CPUState* cpu);

/* Original signature: void ClearOTagR() (internal) */
/* Library: LIBGPU */
void herc_ClearOTagR(CPUState* cpu);

/* Original signature: long CloseEvent(long event) */
/* Library: LIBAPI */
void herc_CloseEvent(CPUState* cpu);

/* Original signature: void DMACallback() (internal) */
/* Library: LIBETC */
void herc_DMACallback(CPUState* cpu);

/* Original signature: void DecDCTBufSize() (internal) */
/* Library: LIBPRESS */
void herc_DecDCTBufSize(CPUState* cpu);

/* Original signature: void DecDCTGetEnv() (internal) */
/* Library: LIBPRESS */
void herc_DecDCTGetEnv(CPUState* cpu);

/* Original signature: void DecDCTPutEnv() (internal) */
/* Library: LIBPRESS */
void herc_DecDCTPutEnv(CPUState* cpu);

/* Original signature: void DecDCTReset(int mode) */
/* Library: LIBPRESS */
void herc_DecDCTReset(CPUState* cpu);

/* Original signature: void DecDCTin(unsigned long *buf, int mode) */
/* Library: LIBPRESS */
void herc_DecDCTin(CPUState* cpu);

/* Original signature: void DecDCTinCallback() (internal) */
/* Library: LIBPRESS */
void herc_DecDCTinCallback(CPUState* cpu);

/* Original signature: void DecDCTinSync() (internal) */
/* Library: LIBPRESS */
void herc_DecDCTinSync(CPUState* cpu);

/* Original signature: void DecDCTout(unsigned long *buf, int size) */
/* Library: LIBPRESS */
void herc_DecDCTout(CPUState* cpu);

/* Original signature: void (*DecDCToutCallback(void (*func)()))() */
/* Library: LIBPRESS */
void herc_DecDCToutCallback(CPUState* cpu);

/* Original signature: void DecDCToutSync() (internal) */
/* Library: LIBPRESS */
void herc_DecDCToutSync(CPUState* cpu);

/* Original signature: void DecDCTvlc(unsigned long *bs, unsigned long *buf) */
/* Library: LIBPRESS */
void herc_DecDCTvlc(CPUState* cpu);

/* Original signature: void DecDCTvlcSize() (internal) */
/* Library: LIBPRESS */
void herc_DecDCTvlcSize(CPUState* cpu);

/* Original signature: void DeliverEvent() (internal) */
/* Library: LIBAPI */
void herc_DeliverEvent(CPUState* cpu);

/* Original signature: void DesablePAD() (internal) */
/* Library: LIBAPI */
void herc_DesablePAD(CPUState* cpu);

/* Original signature: void DisableEvent() (internal) */
/* Library: LIBAPI */
void herc_DisableEvent(CPUState* cpu);

/* Original signature: void DrawOTag(unsigned long *p) */
/* Library: LIBGPU */
void herc_DrawOTag(CPUState* cpu);

/* Original signature: void DrawOTagEnv(unsigned long *p, struct DRAWENV *env) */
/* Library: LIBGPU */
void herc_DrawOTagEnv(CPUState* cpu);

/* Original signature: void DrawPrim() (internal) */
/* Library: LIBGPU */
void herc_DrawPrim(CPUState* cpu);

/* Original signature: int DrawSync(int mode) */
/* Library: LIBGPU */
void herc_DrawSync(CPUState* cpu);

/* Original signature: void DrawSyncCallback() (internal) */
/* Library: LIBGPU */
void herc_DrawSyncCallback(CPUState* cpu);

/* Original signature: void DumpClut() (internal) */
/* Library: LIBGPU */
void herc_DumpClut(CPUState* cpu);

/* Original signature: void DumpDispEnv() (internal) */
/* Library: LIBGPU */
void herc_DumpDispEnv(CPUState* cpu);

/* Original signature: void DumpDrawEnv() (internal) */
/* Library: LIBGPU */
void herc_DumpDrawEnv(CPUState* cpu);

/* Original signature: void DumpTPage() (internal) */
/* Library: LIBGPU */
void herc_DumpTPage(CPUState* cpu);

/* Original signature: long EnableEvent(long event) */
/* Library: LIBAPI */
void herc_EnableEvent(CPUState* cpu);

/* Original signature: void EnablePAD() (internal) */
/* Library: LIBAPI */
void herc_EnablePAD(CPUState* cpu);

/* Original signature: void EnterCriticalSection(void) */
/* Library: LIBAPI */
void herc_EnterCriticalSection(CPUState* cpu);

/* Original signature: long Exec(struct EXEC *exec, long mode, char **argv) */
/* Library: LIBAPI */
void herc_Exec(CPUState* cpu);

/* Original signature: void ExitCriticalSection(void) */
/* Library: LIBAPI */
void herc_ExitCriticalSection(CPUState* cpu);

/* Original signature: void FlushCache(void) */
/* Library: LIBAPI */
void herc_FlushCache(CPUState* cpu);

/* Original signature: unsigned long *FntFlush(int id) */
/* Library: LIBGPU */
void herc_FntFlush(CPUState* cpu);

/* Original signature: unsigned long FntLoad(int tx, int ty) */
/* Library: LIBGPU */
void herc_FntLoad(CPUState* cpu);

/* Original signature: int FntOpen(int x, int y, int w, int h, int is_bg, int n) */
/* Library: LIBGPU */
void herc_FntOpen(CPUState* cpu);

/* Original signature: int FntPrint(int id, const char *fmt, ...) */
/* Library: LIBGPU */
void herc_FntPrint(CPUState* cpu);

/* Original signature: void GPU_cw() (internal) */
/* Library: LIBC */
void herc_GPU_cw(CPUState* cpu);

/* Original signature: void GetClut() (internal) */
/* Library: LIBGPU */
void herc_GetClut(CPUState* cpu);

/* Original signature: void GetDispEnv() (internal) */
/* Library: LIBGPU */
void herc_GetDispEnv(CPUState* cpu);

/* Original signature: void GetDrawEnv() (internal) */
/* Library: LIBGPU */
void herc_GetDrawEnv(CPUState* cpu);

/* Original signature: void GetGraphDebug() (internal) */
/* Library: LIBGPU */
void herc_GetGraphDebug(CPUState* cpu);

/* Original signature: int GetGraphType(void) */
/* Library: LIBGPU */
void herc_GetGraphType(CPUState* cpu);

/* Original signature: void GetIntrMask() (internal) */
/* Library: LIBETC */
void herc_GetIntrMask(CPUState* cpu);

/* Original signature: int GetODE(void) */
/* Library: LIBGPU */
void herc_GetODE(CPUState* cpu);

/* Original signature: void GetRCnt() (internal) */
/* Library: LIBSND */
void herc_GetRCnt(CPUState* cpu);

/* Original signature: unsigned long GetSp(void) */
/* Library: LIBAPI */
void herc_GetSp(CPUState* cpu);

/* Original signature: void GetTPage() (internal) */
/* Library: LIBGPU */
void herc_GetTPage(CPUState* cpu);

/* Original signature: void GetVideoMode() (internal) */
/* Library: LIBETC */
void herc_GetVideoMode(CPUState* cpu);

/* Original signature: void HookEntryInt() (internal) */
/* Library: LIBETC */
void herc_HookEntryInt(CPUState* cpu);

/* Original signature: void InitCARD(long val) */
/* Library: LIBCARD */
void herc_InitCARD(CPUState* cpu);

/* Original signature: void InitCARD2(long val) */
/* Library: LIBCARD */
void herc_InitCARD2(CPUState* cpu);

/* Original signature: void InitPAD(char *buf1, long len1, char *buf2, long len2) */
/* Library: LIBAPI */
void herc_InitPAD(CPUState* cpu);

/* Original signature: void InitPAD2() (internal) */
/* Library: LIBAPI */
void herc_InitPAD2(CPUState* cpu);

/* Original signature: void InterruptCallback() (internal) */
/* Library: LIBETC */
void herc_InterruptCallback(CPUState* cpu);

/* Original signature: void IsEndPrim() (internal) */
/* Library: LIBGPU */
void herc_IsEndPrim(CPUState* cpu);

/* Original signature: void KeyOnCheck() (internal) */
/* Library: LIBSND */
void herc_KeyOnCheck(CPUState* cpu);

/* Original signature: void LoadClut() (internal) */
/* Library: LIBGPU */
void herc_LoadClut(CPUState* cpu);

/* Original signature: void LoadClut2() (internal) */
/* Library: LIBGPU */
void herc_LoadClut2(CPUState* cpu);

/* Original signature: int LoadImage(struct RECT *rect, unsigned long *p) */
/* Library: LIBGPU */
void herc_LoadImage(CPUState* cpu);

/* Original signature: void LoadTPage() (internal) */
/* Library: LIBGPU */
void herc_LoadTPage(CPUState* cpu);

/* Original signature: void MDEC_in() (internal) */
/* Library: LIBPRESS */
void herc_MDEC_in(CPUState* cpu);

/* Original signature: void MDEC_in_sync() (internal) */
/* Library: LIBPRESS */
void herc_MDEC_in_sync(CPUState* cpu);

/* Original signature: void MDEC_out() (internal) */
/* Library: LIBPRESS */
void herc_MDEC_out(CPUState* cpu);

/* Original signature: void MDEC_out_sync() (internal) */
/* Library: LIBPRESS */
void herc_MDEC_out_sync(CPUState* cpu);

/* Original signature: void MDEC_reset() (internal) */
/* Library: LIBPRESS */
void herc_MDEC_reset(CPUState* cpu);

/* Original signature: void MDEC_status() (internal) */
/* Library: LIBPRESS */
void herc_MDEC_status(CPUState* cpu);

/* Original signature: void MargePrim() (internal) */
/* Library: LIBGPU */
void herc_MargePrim(CPUState* cpu);

/* Original signature: int MoveImage(struct RECT *rect, int x, int y) */
/* Library: LIBGPU */
void herc_MoveImage(CPUState* cpu);

/* Original signature: void NextPrim() (internal) */
/* Library: LIBGPU */
void herc_NextPrim(CPUState* cpu);

/* Original signature: long OpenEvent(unsigned long desc, long spec, long mode, long (*func)()) */
/* Library: LIBAPI */
void herc_OpenEvent(CPUState* cpu);

/* Original signature: void PAD_init() (internal) */
/* Library: LIBAPI */
void herc_PAD_init(CPUState* cpu);

/* Original signature: void PAD_init2() (internal) */
/* Library: LIBAPI */
void herc_PAD_init2(CPUState* cpu);

/* Original signature: struct DISPENV *PutDispEnv(struct DISPENV *env) */
/* Library: LIBGPU */
void herc_PutDispEnv(CPUState* cpu);

/* Original signature: struct DRAWENV *PutDrawEnv(struct DRAWENV *env) */
/* Library: LIBGPU */
void herc_PutDrawEnv(CPUState* cpu);

/* Original signature: void ReadInitPadFlag() (internal) */
/* Library: LIBAPI */
void herc_ReadInitPadFlag(CPUState* cpu);

/* Original signature: void RemovePatchPad() (internal) */
/* Library: LIBAPI */
void herc_RemovePatchPad(CPUState* cpu);

/* Original signature: long ResetCallback(void) */
/* Library: LIBETC */
void herc_ResetCallback(CPUState* cpu);

/* Original signature: void ResetEntryInt() (internal) */
/* Library: LIBETC */
void herc_ResetEntryInt(CPUState* cpu);

/* Original signature: int ResetGraph(int mode) */
/* Library: LIBGPU */
void herc_ResetGraph(CPUState* cpu);

/* Original signature: void ResetRCnt() (internal) */
/* Library: LIBSND */
void herc_ResetRCnt(CPUState* cpu);

/* Original signature: void RestartCallback() (internal) */
/* Library: LIBETC */
void herc_RestartCallback(CPUState* cpu);

/* Original signature: void ReturnFromException() (internal) */
/* Library: LIBETC */
void herc_ReturnFromException(CPUState* cpu);

/* Original signature: struct MATRIX *RotMatrix(struct SVECTOR *r, struct MATRIX *m) */
/* Library: LIBGTE */
void herc_RotMatrix(CPUState* cpu);

/* Original signature: void RotMatrixYXZ() (internal) */
/* Library: LIBGTE */
void herc_RotMatrixYXZ(CPUState* cpu);

/* Original signature: struct MATRIX *ScaleMatrix(struct MATRIX *m, struct VECTOR *v) */
/* Library: LIBGTE */
void herc_ScaleMatrix(CPUState* cpu);

/* Original signature: struct DISPENV *SetDefDispEnv(struct DISPENV *env, int x, int y, int w, int h) */
/* Library: LIBGPU */
void herc_SetDefDispEnv(CPUState* cpu);

/* Original signature: struct DRAWENV *SetDefDrawEnv(struct DRAWENV *env, int x, int y, int w, int h) */
/* Library: LIBGPU */
void herc_SetDefDrawEnv(CPUState* cpu);

/* Original signature: void SetDispMask(int mask) */
/* Library: LIBGPU */
void herc_SetDispMask(CPUState* cpu);

/* Original signature: void SetDrawArea(struct DR_AREA *packet, struct RECT *r) */
/* Library: LIBGPU */
void herc_SetDrawArea(CPUState* cpu);

/* Original signature: void SetDrawEnv(struct DR_ENV *dr_env, struct DRAWENV *env) */
/* Library: LIBGPU */
void herc_SetDrawEnv(CPUState* cpu);

/* Original signature: void SetDrawEnv2() (internal) */
/* Library: LIBGPU */
void herc_SetDrawEnv2(CPUState* cpu);

/* Original signature: void SetDrawLoad() (internal) */
/* Library: LIBGPU */
void herc_SetDrawLoad(CPUState* cpu);

/* Original signature: void SetDrawMode(struct DR_MODE *dr_mode, int dfe, int dtd, int tpage, struct RECT *tw) */
/* Library: LIBGPU */
void herc_SetDrawMode(CPUState* cpu);

/* Original signature: void SetDrawMove() (internal) */
/* Library: LIBGPU */
void herc_SetDrawMove(CPUState* cpu);

/* Original signature: struct DRAWENV *SetDrawOffset(struct DRAWENV *env, int x, int y) */
/* Library: LIBGPU */
void herc_SetDrawOffset(CPUState* cpu);

/* Original signature: void SetDrawTPage() (internal) */
/* Library: LIBGPU */
void herc_SetDrawTPage(CPUState* cpu);

/* Original signature: void SetDumpFnt() (internal) */
/* Library: LIBGPU */
void herc_SetDumpFnt(CPUState* cpu);

/* Original signature: void SetGeomOffset(int ofx, int ofy) */
/* Library: LIBGTE */
void herc_SetGeomOffset(CPUState* cpu);

/* Original signature: void SetGeomScreen(long h) */
/* Library: LIBGTE */
void herc_SetGeomScreen(CPUState* cpu);

/* Original signature: int SetGraphDebug(int level) */
/* Library: LIBGPU */
void herc_SetGraphDebug(CPUState* cpu);

/* Original signature: void SetGraphQueue() (internal) */
/* Library: LIBGPU */
void herc_SetGraphQueue(CPUState* cpu);

/* Original signature: void SetGraphReverse() (internal) */
/* Library: LIBGPU */
void herc_SetGraphReverse(CPUState* cpu);

/* Original signature: void SetInitPadFlag() (internal) */
/* Library: LIBAPI */
void herc_SetInitPadFlag(CPUState* cpu);

/* Original signature: void SetIntrMask() (internal) */
/* Library: LIBETC */
void herc_SetIntrMask(CPUState* cpu);

/* Original signature: void SetLineF2(struct LINE_F2 *p) */
/* Library: LIBGPU */
void herc_SetLineF2(CPUState* cpu);

/* Original signature: void SetLineF3() (internal) */
/* Library: LIBGPU */
void herc_SetLineF3(CPUState* cpu);

/* Original signature: void SetLineF4() (internal) */
/* Library: LIBGPU */
void herc_SetLineF4(CPUState* cpu);

/* Original signature: void SetLineG2() (internal) */
/* Library: LIBGPU */
void herc_SetLineG2(CPUState* cpu);

/* Original signature: void SetLineG3() (internal) */
/* Library: LIBGPU */
void herc_SetLineG3(CPUState* cpu);

/* Original signature: void SetLineG4() (internal) */
/* Library: LIBGPU */
void herc_SetLineG4(CPUState* cpu);

/* Original signature: void SetPatchPad() (internal) */
/* Library: LIBAPI */
void herc_SetPatchPad(CPUState* cpu);

/* Original signature: void SetPolyF3() (internal) */
/* Library: LIBGPU */
void herc_SetPolyF3(CPUState* cpu);

/* Original signature: void SetPolyF4(struct POLY_F4 *p) */
/* Library: LIBGPU */
void herc_SetPolyF4(CPUState* cpu);

/* Original signature: void SetPolyFT3() (internal) */
/* Library: LIBGPU */
void herc_SetPolyFT3(CPUState* cpu);

/* Original signature: void SetPolyFT4(struct POLY_FT4 *p) */
/* Library: LIBGPU */
void herc_SetPolyFT4(CPUState* cpu);

/* Original signature: void SetPolyG3() (internal) */
/* Library: LIBGPU */
void herc_SetPolyG3(CPUState* cpu);

/* Original signature: void SetPolyG4(struct POLY_G4 *p) */
/* Library: LIBGPU */
void herc_SetPolyG4(CPUState* cpu);

/* Original signature: void SetPolyGT3() (internal) */
/* Library: LIBGPU */
void herc_SetPolyGT3(CPUState* cpu);

/* Original signature: void SetPolyGT4(struct POLY_GT4 *p) */
/* Library: LIBGPU */
void herc_SetPolyGT4(CPUState* cpu);

/* Original signature: void SetPriority() (internal) */
/* Library: LIBGPU */
void herc_SetPriority(CPUState* cpu);

/* Original signature: void SetRCnt() (internal) */
/* Library: LIBSND */
void herc_SetRCnt(CPUState* cpu);

/* Original signature: void SetSemiTrans() (internal) */
/* Library: LIBGPU */
void herc_SetSemiTrans(CPUState* cpu);

/* Original signature: void SetShadeTex() (internal) */
/* Library: LIBGPU */
void herc_SetShadeTex(CPUState* cpu);

/* Original signature: void SetSp(unsigned long sp) */
/* Library: LIBAPI */
void herc_SetSp(CPUState* cpu);

/* Original signature: void SetSprt(struct SPRT *p) */
/* Library: LIBGPU */
void herc_SetSprt(CPUState* cpu);

/* Original signature: void SetSprt16() (internal) */
/* Library: LIBGPU */
void herc_SetSprt16(CPUState* cpu);

/* Original signature: void SetSprt8() (internal) */
/* Library: LIBGPU */
void herc_SetSprt8(CPUState* cpu);

/* Original signature: void SetTexWindow() (internal) */
/* Library: LIBGPU */
void herc_SetTexWindow(CPUState* cpu);

/* Original signature: void SetTile(struct TILE *p) */
/* Library: LIBGPU */
void herc_SetTile(CPUState* cpu);

/* Original signature: void SetTile1() (internal) */
/* Library: LIBGPU */
void herc_SetTile1(CPUState* cpu);

/* Original signature: void SetTile16() (internal) */
/* Library: LIBGPU */
void herc_SetTile16(CPUState* cpu);

/* Original signature: void SetTile8() (internal) */
/* Library: LIBGPU */
void herc_SetTile8(CPUState* cpu);

/* Original signature: void SetVideoMode() (internal) */
/* Library: LIBETC */
void herc_SetVideoMode(CPUState* cpu);

/* Original signature: void Snd_SetPlayMode() (internal) */
/* Library: LIBSND */
void herc_Snd_SetPlayMode(CPUState* cpu);

/* Original signature: long SpuClearReverbWorkArea(long mode) */
/* Library: LIBSND */
void herc_SpuClearReverbWorkArea(CPUState* cpu);

/* Original signature: void SpuFree() (internal) */
/* Library: LIBSND */
void herc_SpuFree(CPUState* cpu);

/* Original signature: void SpuGetAllKeysStatus() (internal) */
/* Library: LIBSPU */
void herc_SpuGetAllKeysStatus(CPUState* cpu);

/* Original signature: void SpuGetCommonAttr() (internal) */
/* Library: LIBSPU */
void herc_SpuGetCommonAttr(CPUState* cpu);

/* Original signature: void SpuGetVoiceStartAddr() (internal) */
/* Library: LIBSPU */
void herc_SpuGetVoiceStartAddr(CPUState* cpu);

/* Original signature: void SpuInitMalloc(long num, char *top) */
/* Library: LIBSND */
void herc_SpuInitMalloc(CPUState* cpu);

/* Original signature: long SpuIsTransferCompleted(long flag) */
/* Library: LIBSND */
void herc_SpuIsTransferCompleted(CPUState* cpu);

/* Original signature: long SpuMalloc(long size) */
/* Library: LIBSND */
void herc_SpuMalloc(CPUState* cpu);

/* Original signature: void SpuQuit(void) */
/* Library: LIBSPU */
void herc_SpuQuit(CPUState* cpu);

/* Original signature: void SpuRGetAllKeysStatus() (internal) */
/* Library: LIBSPU */
void herc_SpuRGetAllKeysStatus(CPUState* cpu);

/* Original signature: void SpuRead() (internal) */
/* Library: LIBSND */
void herc_SpuRead(CPUState* cpu);

/* Original signature: void SpuReadDecodedData() (internal) */
/* Library: LIBSPU */
void herc_SpuReadDecodedData(CPUState* cpu);

/* Original signature: void SpuReserveReverbWorkArea() (internal) */
/* Library: LIBSPU */
void herc_SpuReserveReverbWorkArea(CPUState* cpu);

/* Original signature: void SpuSetCommonAttr(struct SpuCommonAttr *attr) */
/* Library: LIBSPU */
void herc_SpuSetCommonAttr(CPUState* cpu);

/* Original signature: void SpuSetNoiseVoice() (internal) */
/* Library: LIBSND */
void herc_SpuSetNoiseVoice(CPUState* cpu);

/* Original signature: long SpuSetReverb(long on_off) */
/* Library: LIBSPU */
void herc_SpuSetReverb(CPUState* cpu);

/* Original signature: void SpuSetReverbModeParam(struct SpuReverbAttr *attr) */
/* Library: LIBSND */
void herc_SpuSetReverbModeParam(CPUState* cpu);

/* Original signature: void SpuSetTransferMode() (internal) */
/* Library: LIBSND */
void herc_SpuSetTransferMode(CPUState* cpu);

/* Original signature: void SpuSetTransferStartAddr() (internal) */
/* Library: LIBSND */
void herc_SpuSetTransferStartAddr(CPUState* cpu);

/* Original signature: void SpuStart() (internal) */
/* Library: LIBSPU */
void herc_SpuStart(CPUState* cpu);

/* Original signature: void SsEnd(void) */
/* Library: LIBSND */
void herc_SsEnd(CPUState* cpu);

/* Original signature: void SsInit(void) */
/* Library: LIBSND */
void herc_SsInit(CPUState* cpu);

/* Original signature: void SsSepClose() (internal) */
/* Library: LIBSND */
void herc_SsSepClose(CPUState* cpu);

/* Original signature: void SsSepPause() (internal) */
/* Library: LIBSND */
void herc_SsSepPause(CPUState* cpu);

/* Original signature: void SsSepPlay() (internal) */
/* Library: LIBSND */
void herc_SsSepPlay(CPUState* cpu);

/* Original signature: void SsSepReplay() (internal) */
/* Library: LIBSND */
void herc_SsSepReplay(CPUState* cpu);

/* Original signature: void SsSepSetVol() (internal) */
/* Library: LIBSND */
void herc_SsSepSetVol(CPUState* cpu);

/* Original signature: void SsSepStop() (internal) */
/* Library: LIBSND */
void herc_SsSepStop(CPUState* cpu);

/* Original signature: void SsSeqCalledTbyT(void) */
/* Library: LIBSND */
void herc_SsSeqCalledTbyT(CPUState* cpu);

/* Original signature: void SsSeqClose(short seq_sep_no) */
/* Library: LIBSND */
void herc_SsSeqClose(CPUState* cpu);

/* Original signature: void SsSeqGetVol(short seq_sep_no, short vab_id, short *mvol, short *rvol) */
/* Library: LIBSND */
void herc_SsSeqGetVol(CPUState* cpu);

/* Original signature: short SsSeqOpen(unsigned long *addr, short vab_id) */
/* Library: LIBSND */
void herc_SsSeqOpen(CPUState* cpu);

/* Original signature: void SsSeqPause(short seq_sep_no) */
/* Library: LIBSND */
void herc_SsSeqPause(CPUState* cpu);

/* Original signature: void SsSeqPlay(short seq_sep_no, char play_mode, short count) */
/* Library: LIBSND */
void herc_SsSeqPlay(CPUState* cpu);

/* Original signature: void SsSeqReplay(short seq_sep_no) */
/* Library: LIBSND */
void herc_SsSeqReplay(CPUState* cpu);

/* Original signature: void SsSeqSetVol(short seq_sep_no, short mvol, short rvol) */
/* Library: LIBSND */
void herc_SsSeqSetVol(CPUState* cpu);

/* Original signature: void SsSeqStop(short seq_sep_no) */
/* Library: LIBSND */
void herc_SsSeqStop(CPUState* cpu);

/* Original signature: void SsSetMVol(short mvol, short rvol) */
/* Library: LIBSND */
void herc_SsSetMVol(CPUState* cpu);

/* Original signature: void SsSetTableSize(char *table, short seq_sep_num, short vab_num) */
/* Library: LIBSND */
void herc_SsSetTableSize(CPUState* cpu);

/* Original signature: void SsSetTickCallback() (internal) */
/* Library: LIBSND */
void herc_SsSetTickCallback(CPUState* cpu);

/* Original signature: void SsSetTickMode(long tick_mode) */
/* Library: LIBSND */
void herc_SsSetTickMode(CPUState* cpu);

/* Original signature: void SsStart(void) */
/* Library: LIBSND */
void herc_SsStart(CPUState* cpu);

/* Original signature: void SsStart2() (internal) */
/* Library: LIBSND */
void herc_SsStart2(CPUState* cpu);

/* Original signature: void SsUtFlush(void) */
/* Library: LIBSND */
void herc_SsUtFlush(CPUState* cpu);

/* Original signature: void SsUtGetDetVVol() (internal) */
/* Library: LIBSND */
void herc_SsUtGetDetVVol(CPUState* cpu);

/* Original signature: void SsUtGetProgAtr() (internal) */
/* Library: LIBSND */
void herc_SsUtGetProgAtr(CPUState* cpu);

/* Original signature: void SsUtGetReverbType() (internal) */
/* Library: LIBSND */
void herc_SsUtGetReverbType(CPUState* cpu);

/* Original signature: void SsUtGetVBaddrInSB() (internal) */
/* Library: LIBSND */
void herc_SsUtGetVBaddrInSB(CPUState* cpu);

/* Original signature: void SsUtGetVVol() (internal) */
/* Library: LIBSND */
void herc_SsUtGetVVol(CPUState* cpu);

/* Original signature: void SsUtGetVagAtr() (internal) */
/* Library: LIBSND */
void herc_SsUtGetVagAtr(CPUState* cpu);

/* Original signature: short SsUtKeyOff(short voice, short vab_id, short prog, short tone, short note) */
/* Library: LIBSND */
void herc_SsUtKeyOff(CPUState* cpu);

/* Original signature: void SsUtKeyOffV() (internal) */
/* Library: LIBSND */
void herc_SsUtKeyOffV(CPUState* cpu);

/* Original signature: short SsUtKeyOn(short vab_id, short prog, short tone, short note, short fine, short voll, short volr) */
/* Library: LIBSND */
void herc_SsUtKeyOn(CPUState* cpu);

/* Original signature: void SsUtKeyOnV() (internal) */
/* Library: LIBSND */
void herc_SsUtKeyOnV(CPUState* cpu);

/* Original signature: void SsUtSetDetVVol() (internal) */
/* Library: LIBSND */
void herc_SsUtSetDetVVol(CPUState* cpu);

/* Original signature: void SsUtSetReverbDelay() (internal) */
/* Library: LIBSND */
void herc_SsUtSetReverbDelay(CPUState* cpu);

/* Original signature: void SsUtSetReverbDepth(short ldepth, short rdepth) */
/* Library: LIBSND */
void herc_SsUtSetReverbDepth(CPUState* cpu);

/* Original signature: void SsUtSetReverbFeedback(short feedback) */
/* Library: LIBSND */
void herc_SsUtSetReverbFeedback(CPUState* cpu);

/* Original signature: void SsQuit(void) */
/* Library: LIBSND */
void herc_SsQuit(CPUState* cpu);

/* Original signature: void SsUtReverbOff(void) */
/* Library: LIBSND */
void herc_SsUtReverbOff(CPUState* cpu);

/* Original signature: void SsUtReverbOn(void) */
/* Library: LIBSND */
void herc_SsUtReverbOn(CPUState* cpu);

/* Original signature: short SsUtSetReverbType(short type) */
/* Library: LIBSND */
void herc_SsUtSetReverbType(CPUState* cpu);

/* Original signature: void SsUtSetVVol() (internal) */
/* Library: LIBSND */
void herc_SsUtSetVVol(CPUState* cpu);

/* Original signature: void SsUtSetVagAtr() (internal) */
/* Library: LIBSND */
void herc_SsUtSetVagAtr(CPUState* cpu);

/* Original signature: void SsVabClose(short vab_id) */
/* Library: LIBSND */
void herc_SsVabClose(CPUState* cpu);

/* Original signature: void SsVabFakeHead() (internal) */
/* Library: LIBSND */
void herc_SsVabFakeHead(CPUState* cpu);

/* Original signature: void SsVabOpenHead() (internal) */
/* Library: LIBSND */
void herc_SsVabOpenHead(CPUState* cpu);

/* Original signature: short SsVabOpenHeadSticky(unsigned long *addr, unsigned long *opt, short vab_id) */
/* Library: LIBSND */
void herc_SsVabOpenHeadSticky(CPUState* cpu);

/* Original signature: void SsVabOpenHeadWithMode() (internal) */
/* Library: LIBSND */
void herc_SsVabOpenHeadWithMode(CPUState* cpu);

/* Original signature: short SsVabTransBody(unsigned char *addr, short vab_id) */
/* Library: LIBSND */
void herc_SsVabTransBody(CPUState* cpu);

/* Original signature: void SsVabTransCompleted() (internal) */
/* Library: LIBSND */
void herc_SsVabTransCompleted(CPUState* cpu);

/* Original signature: void StCdInterrupt() (internal) */
/* Library: LIBCD */
void herc_StCdInterrupt(CPUState* cpu);

/* Original signature: void StCdInterrupt2() (internal) */
/* Library: LIBCD */
void herc_StCdInterrupt2(CPUState* cpu);

/* Original signature: void StClearRing(void) */
/* Library: LIBCD */
void herc_StClearRing(CPUState* cpu);

/* Original signature: void StFreeRing(unsigned long *ringbuf) */
/* Library: LIBCD */
void herc_StFreeRing(CPUState* cpu);

/* Original signature: void StGetBackloc() (internal) */
/* Library: LIBCD */
void herc_StGetBackloc(CPUState* cpu);

/* Original signature: void StGetNext() (internal) */
/* Library: LIBCD */
void herc_StGetNext(CPUState* cpu);

/* Original signature: void StSetMask() (internal) */
/* Library: LIBCD */
void herc_StSetMask(CPUState* cpu);

/* Original signature: void StSetRing(unsigned long *ringbuf, unsigned long ring_size) */
/* Library: LIBCD */
void herc_StSetRing(CPUState* cpu);

/* Original signature: void StSetStream(unsigned long mode, unsigned long start_frame, unsigned long end_frame, void (*func1)(), void (*func2)()) */
/* Library: LIBCD */
void herc_StSetStream(CPUState* cpu);

/* Original signature: void StUnSetRing() (internal) */
/* Library: LIBCD */
void herc_StUnSetRing(CPUState* cpu);

/* Original signature: void StartCARD(void) */
/* Library: LIBCARD */
void herc_StartCARD(CPUState* cpu);

/* Original signature: void StartCARD2(void) */
/* Library: LIBCARD */
void herc_StartCARD2(CPUState* cpu);

/* Original signature: void StartPAD(void) */
/* Library: LIBAPI */
void herc_StartPAD(CPUState* cpu);

/* Original signature: void StartPAD2() (internal) */
/* Library: LIBAPI */
void herc_StartPAD2(CPUState* cpu);

/* Original signature: void StartRCnt() (internal) */
/* Library: LIBSND */
void herc_StartRCnt(CPUState* cpu);

/* Original signature: void StopCARD(void) */
/* Library: LIBCARD */
void herc_StopCARD(CPUState* cpu);

/* Original signature: void StopCARD2(void) */
/* Library: LIBCARD */
void herc_StopCARD2(CPUState* cpu);

/* Original signature: void StopCallback() (internal) */
/* Library: LIBETC */
void herc_StopCallback(CPUState* cpu);

/* Original signature: void StopPAD() (internal) */
/* Library: LIBAPI */
void herc_StopPAD(CPUState* cpu);

/* Original signature: void StopPAD2() (internal) */
/* Library: LIBAPI */
void herc_StopPAD2(CPUState* cpu);

/* Original signature: void StopRCnt() (internal) */
/* Library: LIBSND */
void herc_StopRCnt(CPUState* cpu);

/* Original signature: int StoreImage(struct RECT *rect, unsigned long *p) */
/* Library: LIBGPU */
void herc_StoreImage(CPUState* cpu);

/* Original signature: void SysDeqIntRP() (internal) */
/* Library: LIBAPI */
void herc_SysDeqIntRP(CPUState* cpu);

/* Original signature: void SysEnqIntRP() (internal) */
/* Library: LIBAPI */
void herc_SysEnqIntRP(CPUState* cpu);

/* Original signature: void TermPrim() (internal) */
/* Library: LIBGPU */
void herc_TermPrim(CPUState* cpu);

/* Original signature: long TestEvent(long event) */
/* Library: LIBAPI */
void herc_TestEvent(CPUState* cpu);

/* Original signature: int VSync(int mode) */
/* Library: LIBETC */
void herc_VSync(CPUState* cpu);

/* Original signature: void VSyncCallback() (internal) */
/* Library: LIBETC */
void herc_VSyncCallback(CPUState* cpu);

/* Original signature: void VSyncCallbacks() (internal) */
/* Library: LIBETC */
void herc_VSyncCallbacks(CPUState* cpu);

/* Original signature: void WaitEvent() (internal) */
/* Library: LIBSND */
void herc_WaitEvent(CPUState* cpu);

/* Original signature: void _ExitCard() (internal) */
/* Library: LIBCARD */
void herc__ExitCard(CPUState* cpu);

/* Original signature: void _IsVSync() (internal) */
/* Library: LIBAPI */
void herc__IsVSync(CPUState* cpu);

/* Original signature: void _Pad1() (internal) */
/* Library: LIBAPI */
void herc__Pad1(CPUState* cpu);

/* Original signature: void _SpuDataCallback() (internal) */
/* Library: LIBSPU */
void herc__SpuDataCallback(CPUState* cpu);

/* Original signature: void _SpuInit() (internal) */
/* Library: LIBSPU */
void herc__SpuInit(CPUState* cpu);

/* Original signature: void _SpuIsInAllocateArea() (internal) */
/* Library: LIBSPU */
void herc__SpuIsInAllocateArea(CPUState* cpu);

/* Original signature: void _SpuIsInAllocateArea_() (internal) */
/* Library: LIBSPU */
void herc__SpuIsInAllocateArea_(CPUState* cpu);

/* Original signature: void _SpuSetAnyVoice() (internal) */
/* Library: LIBSND */
void herc__SpuSetAnyVoice(CPUState* cpu);

/* Original signature: void _SsClose() (internal) */
/* Library: LIBSPU */
void herc__SsClose(CPUState* cpu);

/* Original signature: void _SsContBankChange() (internal) */
/* Library: LIBSND */
void herc__SsContBankChange(CPUState* cpu);

/* Original signature: void _SsContDamper() (internal) */
/* Library: LIBSND */
void herc__SsContDamper(CPUState* cpu);

/* Original signature: void _SsContDataEntry() (internal) */
/* Library: LIBSND */
void herc__SsContDataEntry(CPUState* cpu);

/* Original signature: void _SsContExternal() (internal) */
/* Library: LIBSND */
void herc__SsContExternal(CPUState* cpu);

/* Original signature: void _SsContMainVol() (internal) */
/* Library: LIBSND */
void herc__SsContMainVol(CPUState* cpu);

/* Original signature: void _SsContNrpn1() (internal) */
/* Library: LIBSND */
void herc__SsContNrpn1(CPUState* cpu);

/* Original signature: void _SsContNrpn2() (internal) */
/* Library: LIBSND */
void herc__SsContNrpn2(CPUState* cpu);

/* Original signature: void _SsContPanpot() (internal) */
/* Library: LIBSND */
void herc__SsContPanpot(CPUState* cpu);

/* Original signature: void _SsContResetAll() (internal) */
/* Library: LIBSND */
void herc__SsContResetAll(CPUState* cpu);

/* Original signature: void _SsContRpn1() (internal) */
/* Library: LIBSND */
void herc__SsContRpn1(CPUState* cpu);

/* Original signature: void _SsContRpn2() (internal) */
/* Library: LIBSND */
void herc__SsContRpn2(CPUState* cpu);

/* Original signature: void _SsGetMetaEvent() (internal) */
/* Library: LIBSND */
void herc__SsGetMetaEvent(CPUState* cpu);

/* Original signature: void _SsGetSeqData() (internal) */
/* Library: LIBSND */
void herc__SsGetSeqData(CPUState* cpu);

/* Original signature: void _SsInit() (internal) */
/* Library: LIBSND */
void herc__SsInit(CPUState* cpu);

/* Original signature: void _SsInitSoundSeq() (internal) */
/* Library: LIBSND */
void herc__SsInitSoundSeq(CPUState* cpu);

/* Original signature: void _SsNoteOn() (internal) */
/* Library: LIBSND */
void herc__SsNoteOn(CPUState* cpu);

/* Original signature: void _SsReadDeltaValue() (internal) */
/* Library: LIBSND */
void herc__SsReadDeltaValue(CPUState* cpu);

/* Original signature: void _SsSeqCalledTbyT_1per2() (internal) */
/* Library: LIBSND */
void herc__SsSeqCalledTbyT_1per2(CPUState* cpu);

/* Original signature: void _SsSeqGetEof() (internal) */
/* Library: LIBSND */
void herc__SsSeqGetEof(CPUState* cpu);

/* Original signature: void _SsSeqPlay() (internal) */
/* Library: LIBSND */
void herc__SsSeqPlay(CPUState* cpu);

/* Original signature: void _SsSetControlChange() (internal) */
/* Library: LIBSND */
void herc__SsSetControlChange(CPUState* cpu);

/* Original signature: void _SsSetNrpnVabAttr0() (internal) */
/* Library: LIBSND */
void herc__SsSetNrpnVabAttr0(CPUState* cpu);

/* Original signature: void _SsSetNrpnVabAttr1() (internal) */
/* Library: LIBSND */
void herc__SsSetNrpnVabAttr1(CPUState* cpu);

/* Original signature: void _SsSetNrpnVabAttr10() (internal) */
/* Library: LIBSND */
void herc__SsSetNrpnVabAttr10(CPUState* cpu);

/* Original signature: void _SsSetNrpnVabAttr11() (internal) */
/* Library: LIBSND */
void herc__SsSetNrpnVabAttr11(CPUState* cpu);

/* Original signature: void _SsSetNrpnVabAttr12() (internal) */
/* Library: LIBSND */
void herc__SsSetNrpnVabAttr12(CPUState* cpu);

/* Original signature: void _SsSetNrpnVabAttr13() (internal) */
/* Library: LIBSND */
void herc__SsSetNrpnVabAttr13(CPUState* cpu);

/* Original signature: void _SsSetNrpnVabAttr14() (internal) */
/* Library: LIBSND */
void herc__SsSetNrpnVabAttr14(CPUState* cpu);

/* Original signature: void _SsSetNrpnVabAttr16() (internal) */
/* Library: LIBSND */
void herc__SsSetNrpnVabAttr16(CPUState* cpu);

/* Original signature: void _SsSetNrpnVabAttr2() (internal) */
/* Library: LIBSND */
void herc__SsSetNrpnVabAttr2(CPUState* cpu);

/* Original signature: void _SsSetNrpnVabAttr3() (internal) */
/* Library: LIBSND */
void herc__SsSetNrpnVabAttr3(CPUState* cpu);

/* Original signature: void _SsSetNrpnVabAttr4() (internal) */
/* Library: LIBSND */
void herc__SsSetNrpnVabAttr4(CPUState* cpu);

/* Original signature: void _SsSetNrpnVabAttr5() (internal) */
/* Library: LIBSND */
void herc__SsSetNrpnVabAttr5(CPUState* cpu);

/* Original signature: void _SsSetNrpnVabAttr6() (internal) */
/* Library: LIBSND */
void herc__SsSetNrpnVabAttr6(CPUState* cpu);

/* Original signature: void _SsSetNrpnVabAttr7() (internal) */
/* Library: LIBSND */
void herc__SsSetNrpnVabAttr7(CPUState* cpu);

/* Original signature: void _SsSetNrpnVabAttr8() (internal) */
/* Library: LIBSND */
void herc__SsSetNrpnVabAttr8(CPUState* cpu);

/* Original signature: void _SsSetNrpnVabAttr9() (internal) */
/* Library: LIBSND */
void herc__SsSetNrpnVabAttr9(CPUState* cpu);

/* Original signature: void _SsSetPitchBend() (internal) */
/* Library: LIBSND */
void herc__SsSetPitchBend(CPUState* cpu);

/* Original signature: void _SsSetProgramChange() (internal) */
/* Library: LIBSND */
void herc__SsSetProgramChange(CPUState* cpu);

/* Original signature: void _SsSndCrescendo() (internal) */
/* Library: LIBSND */
void herc__SsSndCrescendo(CPUState* cpu);

/* Original signature: void _SsSndDecrescendo() (internal) */
/* Library: LIBSND */
void herc__SsSndDecrescendo(CPUState* cpu);

/* Original signature: void _SsSndNextSep() (internal) */
/* Library: LIBSND */
void herc__SsSndNextSep(CPUState* cpu);

/* Original signature: void _SsSndPause() (internal) */
/* Library: LIBSND */
void herc__SsSndPause(CPUState* cpu);

/* Original signature: void _SsSndReplay() (internal) */
/* Library: LIBSND */
void herc__SsSndReplay(CPUState* cpu);

/* Original signature: void _SsSndSetPauseMode() (internal) */
/* Library: LIBSND */
void herc__SsSndSetPauseMode(CPUState* cpu);

/* Original signature: void _SsSndSetReplayMode() (internal) */
/* Library: LIBAPI */
void herc__SsSndSetReplayMode(CPUState* cpu);

/* Original signature: void _SsSndSetVol() (internal) */
/* Library: LIBSND */
void herc__SsSndSetVol(CPUState* cpu);

/* Original signature: void _SsSndStop() (internal) */
/* Library: LIBSND */
void herc__SsSndStop(CPUState* cpu);

/* Original signature: void _SsSndTempo() (internal) */
/* Library: LIBSND */
void herc__SsSndTempo(CPUState* cpu);

/* Original signature: void _SsStart() (internal) */
/* Library: LIBSND */
void herc__SsStart(CPUState* cpu);

/* Original signature: void _SsTrapIntrVSync() (internal) */
/* Library: LIBSND */
void herc__SsTrapIntrVSync(CPUState* cpu);

/* Original signature: void _SsUtBuildADSR() (internal) */
/* Library: LIBSND */
void herc__SsUtBuildADSR(CPUState* cpu);

/* Original signature: void _SsUtResolveADSR() (internal) */
/* Library: LIBSND */
void herc__SsUtResolveADSR(CPUState* cpu);

/* Original signature: void _SsVmAlloc() (internal) */
/* Library: LIBSND */
void herc__SsVmAlloc(CPUState* cpu);

/* Original signature: void _SsVmDamperOff() (internal) */
/* Library: LIBSND */
void herc__SsVmDamperOff(CPUState* cpu);

/* Original signature: void _SsVmDamperOn() (internal) */
/* Library: LIBSND */
void herc__SsVmDamperOn(CPUState* cpu);

/* Original signature: void _SsVmDoAllocate() (internal) */
/* Library: LIBSND */
void herc__SsVmDoAllocate(CPUState* cpu);

/* Original signature: void _SsVmFlush() (internal) */
/* Library: LIBSND */
void herc__SsVmFlush(CPUState* cpu);

/* Original signature: void _SsVmGetSeqLVol() (internal) */
/* Library: LIBSND */
void herc__SsVmGetSeqLVol(CPUState* cpu);

/* Original signature: void _SsVmGetSeqRVol() (internal) */
/* Library: LIBSND */
void herc__SsVmGetSeqRVol(CPUState* cpu);

/* Original signature: void _SsVmGetSeqVol() (internal) */
/* Library: LIBSND */
void herc__SsVmGetSeqVol(CPUState* cpu);

/* Original signature: void _SsVmInit() (internal) */
/* Library: LIBSND */
void herc__SsVmInit(CPUState* cpu);

/* Original signature: void _SsVmKeyOff() (internal) */
/* Library: LIBSND */
void herc__SsVmKeyOff(CPUState* cpu);

/* Original signature: void _SsVmKeyOffNow() (internal) */
/* Library: LIBSND */
void herc__SsVmKeyOffNow(CPUState* cpu);

/* Original signature: void _SsVmKeyOn() (internal) */
/* Library: LIBSND */
void herc__SsVmKeyOn(CPUState* cpu);

/* Original signature: void _SsVmKeyOnNow() (internal) */
/* Library: LIBSND */
void herc__SsVmKeyOnNow(CPUState* cpu);

/* Original signature: void _SsVmPBVoice() (internal) */
/* Library: LIBSND */
void herc__SsVmPBVoice(CPUState* cpu);

/* Original signature: void _SsVmPitchBend() (internal) */
/* Library: LIBSND */
void herc__SsVmPitchBend(CPUState* cpu);

/* Original signature: void _SsVmSeKeyOff() (internal) */
/* Library: LIBSND */
void herc__SsVmSeKeyOff(CPUState* cpu);

/* Original signature: void _SsVmSeKeyOn() (internal) */
/* Library: LIBSND */
void herc__SsVmSeKeyOn(CPUState* cpu);

/* Original signature: void _SsVmSelectToneAndVag() (internal) */
/* Library: LIBSND */
void herc__SsVmSelectToneAndVag(CPUState* cpu);

/* Original signature: void _SsVmSeqKeyOff() (internal) */
/* Library: LIBSND */
void herc__SsVmSeqKeyOff(CPUState* cpu);

/* Original signature: void _SsVmSetSeqVol() (internal) */
/* Library: LIBSND */
void herc__SsVmSetSeqVol(CPUState* cpu);

/* Original signature: void _SsVmSetVol() (internal) */
/* Library: LIBSND */
void herc__SsVmSetVol(CPUState* cpu);

/* Original signature: void _SsVmVSetUp() (internal) */
/* Library: LIBSND */
void herc__SsVmVSetUp(CPUState* cpu);

/* Original signature: void __adddf3() (internal) */
/* Library: LIBMATH */
void herc___adddf3(CPUState* cpu);

/* Original signature: void __fixdfsi() (internal) */
/* Library: LIBMATH */
void herc___fixdfsi(CPUState* cpu);

/* Original signature: void __floatsidf() (internal) */
/* Library: LIBMATH */
void herc___floatsidf(CPUState* cpu);

/* Original signature: void __main(void) */
/* Library: 2MBYTE.OBJ */
/*
 * In GCC/PsyQ toolchain, __main (0x80013708) is emitted by the compiler at the
 * start of main() to invoke global C++ constructors / static initializers.
 * In Disney's Hercules (pure C codebase), __main is a trivial stub:
 *   0x80013708: jr $ra
 *   0x8001370C: nop
 * In the N64 runtime, herc___main simply returns immediately (no-op).
 */
void herc___main(CPUState* cpu);

/* Original signature: void __muldf3() (internal) */
/* Library: LIBMATH */
void herc___muldf3(CPUState* cpu);

/* Original signature: void _add_mant_d() (internal) */
/* Library: LIBMATH */
void herc__add_mant_d(CPUState* cpu);

/* Original signature: void _addque() (internal) */
/* Library: LIBGPU */
void herc__addque(CPUState* cpu);

/* Original signature: void _addque2() (internal) */
/* Library: LIBGPU */
void herc__addque2(CPUState* cpu);

/* Original signature: void _bu_init(void) */
/* Library: LIBAPI */
void herc__bu_init(CPUState* cpu);

/* Original signature: void _card_clear() (internal) */
/* Library: LIBCARD */
void herc__card_clear(CPUState* cpu);

/* Original signature: void _card_info() (internal) */
/* Library: LIBCARD */
void herc__card_info(CPUState* cpu);

/* Original signature: void _card_load() (internal) */
/* Library: LIBCARD */
void herc__card_load(CPUState* cpu);

/* Original signature: void _card_read() (internal) */
/* Library: LIBCARD */
void herc__card_read(CPUState* cpu);

/* Original signature: void _card_write() (internal) */
/* Library: LIBCARD */
void herc__card_write(CPUState* cpu);

/* Original signature: void _clr() (internal) */
/* Library: LIBGPU */
void herc__clr(CPUState* cpu);

/* Original signature: void _ctl() (internal) */
/* Library: LIBGPU */
void herc__ctl(CPUState* cpu);

/* Original signature: void _cwb() (internal) */
/* Library: LIBGPU */
void herc__cwb(CPUState* cpu);

/* Original signature: void _cwc() (internal) */
/* Library: LIBGPU */
void herc__cwc(CPUState* cpu);

/* Original signature: void _dbl_shift() (internal) */
/* Library: LIBMATH */
void herc__dbl_shift(CPUState* cpu);

/* Original signature: void _dbl_shift_us() (internal) */
/* Library: LIBMATH */
void herc__dbl_shift_us(CPUState* cpu);

/* Original signature: void _drs() (internal) */
/* Library: LIBGPU */
void herc__drs(CPUState* cpu);

/* Original signature: void _dws() (internal) */
/* Library: LIBGPU */
void herc__dws(CPUState* cpu);

/* Original signature: void _err_math() (internal) */
/* Library: LIBMATH */
void herc__err_math(CPUState* cpu);

/* Original signature: void _exeque() (internal) */
/* Library: LIBGPU */
void herc__exeque(CPUState* cpu);

/* Original signature: void _getctl() (internal) */
/* Library: LIBGPU */
void herc__getctl(CPUState* cpu);

/* Original signature: void _mainasu() (internal) */
/* Library: LIBMATH */
void herc__mainasu(CPUState* cpu);

/* Original signature: void _mul_mant_d() (internal) */
/* Library: LIBMATH */
void herc__mul_mant_d(CPUState* cpu);

/* Original signature: void _new_card() (internal) */
/* Library: LIBCARD */
void herc__new_card(CPUState* cpu);

/* Original signature: void _otc() (internal) */
/* Library: LIBGPU */
void herc__otc(CPUState* cpu);

/* Original signature: void _param() (internal) */
/* Library: LIBGPU */
void herc__param(CPUState* cpu);

/* Original signature: void _patch_card() (internal) */
/* Library: LIBCARD */
void herc__patch_card(CPUState* cpu);

/* Original signature: void _patch_card2() (internal) */
/* Library: LIBCARD */
void herc__patch_card2(CPUState* cpu);

/* Original signature: void _patch_gte() (internal) */
/* Library: LIBGTE */
void herc__patch_gte(CPUState* cpu);

/* Original signature: void _patch_pad() (internal) */
/* Library: LIBAPI */
void herc__patch_pad(CPUState* cpu);

/* Original signature: void _reset() (internal) */
/* Library: LIBGPU */
void herc__reset(CPUState* cpu);

/* Original signature: void _spu_FgetRXXa() (internal) */
/* Library: LIBSPU */
void herc__spu_FgetRXXa(CPUState* cpu);

/* Original signature: void _spu_FiDMA() (internal) */
/* Library: LIBSPU */
void herc__spu_FiDMA(CPUState* cpu);

/* Original signature: void _spu_FsetDelayR() (internal) */
/* Library: LIBSPU */
void herc__spu_FsetDelayR(CPUState* cpu);

/* Original signature: void _spu_FsetDelayW() (internal) */
/* Library: LIBSPU */
void herc__spu_FsetDelayW(CPUState* cpu);

/* Original signature: void _spu_FsetPCR() (internal) */
/* Library: LIBSPU */
void herc__spu_FsetPCR(CPUState* cpu);

/* Original signature: void _spu_FsetRXX() (internal) */
/* Library: LIBSPU */
void herc__spu_FsetRXX(CPUState* cpu);

/* Original signature: void _spu_FsetRXXa() (internal) */
/* Library: LIBSPU */
void herc__spu_FsetRXXa(CPUState* cpu);

/* Original signature: void _spu_FwaitFs() (internal) */
/* Library: LIBSPU */
void herc__spu_FwaitFs(CPUState* cpu);

/* Original signature: void _spu_gcSPU() (internal) */
/* Library: LIBSND */
void herc__spu_gcSPU(CPUState* cpu);

/* Original signature: void _spu_getInTransfer() (internal) */
/* Library: LIBSND */
void herc__spu_getInTransfer(CPUState* cpu);

/* Original signature: void _spu_init() (internal) */
/* Library: LIBSPU */
void herc__spu_init(CPUState* cpu);

/* Original signature: void _spu_r_() (internal) */
/* Library: LIBSPU */
void herc__spu_r_(CPUState* cpu);

/* Original signature: void _spu_read() (internal) */
/* Library: LIBSPU */
void herc__spu_read(CPUState* cpu);

/* Original signature: void _spu_setInTransfer() (internal) */
/* Library: LIBSND */
void herc__spu_setInTransfer(CPUState* cpu);

/* Original signature: void _spu_setReverbAttr() (internal) */
/* Library: LIBSND */
void herc__spu_setReverbAttr(CPUState* cpu);

/* Original signature: void _spu_t() (internal) */
/* Library: LIBSPU */
void herc__spu_t(CPUState* cpu);

/* Original signature: void _spu_write() (internal) */
/* Library: LIBSPU */
void herc__spu_write(CPUState* cpu);

/* Original signature: void _spu_writeByIO() (internal) */
/* Library: LIBSPU */
void herc__spu_writeByIO(CPUState* cpu);

/* Original signature: void _status() (internal) */
/* Library: LIBGPU */
void herc__status(CPUState* cpu);

/* Original signature: void _sync() (internal) */
/* Library: LIBGPU */
void herc__sync(CPUState* cpu);

/* Original signature: void _version() (internal) */
/* Library: LIBGPU */
void herc__version(CPUState* cpu);

/* Original signature: void callback() (internal) */
/* Library: LIBCD */
void herc_callback(CPUState* cpu);

/* Original signature: void cb_read() (internal) */
/* Library: LIBCD */
void herc_cb_read(CPUState* cpu);

/* Original signature: void cd_read_retry() (internal) */
/* Library: LIBCD */
void herc_cd_read_retry(CPUState* cpu);

/* Original signature: void checkRECT() (internal) */
/* Library: LIBGPU */
void herc_checkRECT(CPUState* cpu);

/* Original signature: long close(long fd) */
/* Library: LIBAPI */
void herc_close(CPUState* cpu);

/* Original signature: void data_ready_callback() (internal) */
/* Library: LIBCD */
void herc_data_ready_callback(CPUState* cpu);

/* Original signature: void def_cbread() (internal) */
/* Library: LIBCD */
void herc_def_cbread(CPUState* cpu);

/* Original signature: void def_cbready() (internal) */
/* Library: LIBCD */
void herc_def_cbready(CPUState* cpu);

/* Original signature: void def_cbsync() (internal) */
/* Library: LIBCD */
void herc_def_cbsync(CPUState* cpu);

/* Original signature: void dma_execute() (internal) */
/* Library: LIBC */
void herc_dma_execute(CPUState* cpu);

/* Original signature: long erase(char *name) */
/* Library: LIBAPI */
void herc_erase(CPUState* cpu);

/* Original signature: struct DIRENTRY *firstfile(char *name, struct DIRENTRY *dir) */
/* Library: LIBAPI */
void herc_firstfile(CPUState* cpu);

/* Original signature: long format(char *fs) */
/* Library: LIBAPI */
void herc_format(CPUState* cpu);

/* Original signature: void get_alarm() (internal) */
/* Library: LIBGPU */
void herc_get_alarm(CPUState* cpu);

/* Original signature: void get_ce() (internal) */
/* Library: LIBGPU */
void herc_get_ce(CPUState* cpu);

/* Original signature: void get_cs() (internal) */
/* Library: LIBGPU */
void herc_get_cs(CPUState* cpu);

/* Original signature: void get_dx() (internal) */
/* Library: LIBGPU */
void herc_get_dx(CPUState* cpu);

/* Original signature: void get_mode() (internal) */
/* Library: LIBGPU */
void herc_get_mode(CPUState* cpu);

/* Original signature: void get_ofs() (internal) */
/* Library: LIBGPU */
void herc_get_ofs(CPUState* cpu);

/* Original signature: void get_tw() (internal) */
/* Library: LIBGPU */
void herc_get_tw(CPUState* cpu);

/* Original signature: void getintr() (internal) */
/* Library: LIBCD */
void herc_getintr(CPUState* cpu);

/* Original signature: void init_ring_status() (internal) */
/* Library: LIBCD */
void herc_init_ring_status(CPUState* cpu);

/* Original signature: void mem2mem() (internal) */
/* Library: LIBC */
void herc_mem2mem(CPUState* cpu);

/* Original signature: void memclr() (internal) */
/* Library: LIBETC */
void herc_memclr(CPUState* cpu);

/* Original signature: void *memcpy(void *dst, const void *src, size_t n) */
/* Library: LIBC */
void herc_memcpy(CPUState* cpu);

/* Original signature: void *memmove(void *dst, const void *src, size_t n) */
/* Library: LIBC */
void herc_memmove(CPUState* cpu);

/* Original signature: void *memset(void *dst, int c, size_t n) */
/* Library: LIBC */
void herc_memset(CPUState* cpu);

/* Original signature: struct DIRENTRY *nextfile(struct DIRENTRY *dir) */
/* Library: LIBAPI */
void herc_nextfile(CPUState* cpu);

/* Original signature: void note2pitch() (internal) */
/* Library: LIBSND */
void herc_note2pitch(CPUState* cpu);

/* Original signature: void note2pitch2() (internal) */
/* Library: LIBSND */
void herc_note2pitch2(CPUState* cpu);

/* Original signature: long open(char *name, unsigned long access) */
/* Library: LIBAPI */
void herc_open(CPUState* cpu);

/* Original signature: int printf(const char *fmt, ...) */
/* Library: LIBC */
void herc_printf(CPUState* cpu);

/* Original signature: void rand() (internal) */
/* Library: LIBC */
void herc_rand(CPUState* cpu);

/* Original signature: long read(long fd, void *buf, unsigned long n) */
/* Library: LIBAPI */
void herc_read(CPUState* cpu);

/* Original signature: void restartIntr() (internal) */
/* Library: LIBETC */
void herc_restartIntr(CPUState* cpu);

/* Original signature: void setIntr() (internal) */
/* Library: LIBETC */
void herc_setIntr(CPUState* cpu);

/* Original signature: void setIntrDMA() (internal) */
/* Library: LIBETC */
void herc_setIntrDMA(CPUState* cpu);

/* Original signature: void setIntrVSync() (internal) */
/* Library: LIBETC */
void herc_setIntrVSync(CPUState* cpu);

/* Original signature: void set_alarm() (internal) */
/* Library: LIBGPU */
void herc_set_alarm(CPUState* cpu);

/* Original signature: void setjmp() (internal) */
/* Library: LIBAPI */
void herc_setjmp(CPUState* cpu);

/* Original signature: void srand() (internal) */
/* Library: LIBC */
void herc_srand(CPUState* cpu);

/* Original signature: void startIntr() (internal) */
/* Library: LIBETC */
void herc_startIntr(CPUState* cpu);

/* Original signature: void startIntrDMA() (internal) */
/* Library: LIBETC */
void herc_startIntrDMA(CPUState* cpu);

/* Original signature: void startIntrVSync() (internal) */
/* Library: LIBETC */
void herc_startIntrVSync(CPUState* cpu);

/* Original signature: void stopIntr() (internal) */
/* Library: LIBETC */
void herc_stopIntr(CPUState* cpu);

/* Original signature: void strcat() (internal) */
/* Library: LIBC */
void herc_strcat(CPUState* cpu);

/* Original signature: void strlen() (internal) */
/* Library: LIBAPI */
void herc_strlen(CPUState* cpu);

/* Original signature: void strncmp() (internal) */
/* Library: LIBC */
void herc_strncmp(CPUState* cpu);

/* Original signature: void stup0() (internal) */
/* Library: 2MBYTE.OBJ */
void herc_stup0(CPUState* cpu);

/* Original signature: void stup1() (internal) */
/* Library: 2MBYTE.OBJ */
void herc_stup1(CPUState* cpu);

/* Original signature: void stup2() (internal) */
/* Library: 2MBYTE.OBJ */
/*
 * PsyQ Startup Analysis (SCES_008.91 entry_pc = 0x80013710):
 *
 * Execution flow of original binary startup (stup2 / stup1 / __main):
 * 1. Entry PC is 0x80013710 (stup2).
 * 2. stup2 sets up arguments:
 *      $a0 = 0x8002EEE8 (start of BSS section / end of initialized data)
 *      $a1 = 0x80038350 (end of BSS section)
 *    and calls stup1 (0x80013734) to clear BSS:
 *      38,000 bytes (0x9468 bytes) are zeroed word-by-word.
 * 3. stup2 sets up runtime registers:
 *      $sp = 0x80200000 (top of 2 MB PSX RAM)
 *      $fp = 0x80200000
 *      $gp = 0x8002EEE8 (base of small data / start of BSS)
 * 4. stup2 calls InitHeap(0x80038354, 0x001C7C9C):
 *      Heap buffer begins at 0x80038354 and extends near top of RAM (0x801FFFF0).
 * 5. stup2 invokes the game's actual main() function:
 *      jal 0x80011D04 (func_80011D04 in SCES_008.91_full_00.c)
 * 6. If main() returns, stup2 executes 'break 1' to halt.
 *
 * Requirements for N64 runtime startup (Phase 3):
 * - Target Entry Address: func_80011D04 (game main)
 * - Memory preparation before entering func_80011D04:
 *     - Main binary loaded into RAM at 0x80010000 (text and data).
 *     - BSS range [0x8002EEE8, 0x80038350) (38,000 bytes) zeroed out.
 * - CPUState registers before calling func_80011D04:
 *     - cpu->gpr[28] ($gp) = 0x8002EEE8
 *     - cpu->gpr[29] ($sp) = 0x80200000
 *     - cpu->gpr[30] ($fp) = 0x80200000
 *     - cpu->gpr[31] ($ra) = 0x80013728 (or exit trap address)
 *     - cpu->pc            = 0x80011D04
 */
void herc_stup2(CPUState* cpu);

/* Original signature: void timeout() (internal) */
/* Library: LIBPRESS */
void herc_timeout(CPUState* cpu);

/* Original signature: void trapIntr() (internal) */
/* Library: LIBETC */
void herc_trapIntr(CPUState* cpu);

/* Original signature: void trapIntrDMA() (internal) */
/* Library: LIBETC */
void herc_trapIntrDMA(CPUState* cpu);

/* Original signature: void trapIntrVSync() (internal) */
/* Library: LIBETC */
void herc_trapIntrVSync(CPUState* cpu);

/* Original signature: void v_wait() (internal) */
/* Library: LIBETC */
void herc_v_wait(CPUState* cpu);

/* Original signature: void vmNoiseOff() (internal) */
/* Library: LIBSND */
void herc_vmNoiseOff(CPUState* cpu);

/* Original signature: void vmNoiseOn() (internal) */
/* Library: LIBSND */
void herc_vmNoiseOn(CPUState* cpu);

/* Original signature: long write(long fd, void *buf, unsigned long n) */
/* Library: LIBAPI */
void herc_write(CPUState* cpu);

#ifdef __cplusplus
}
#endif

#endif /* HERC_PSYQ_H */

void herc_InitHeap(CPUState* cpu);
