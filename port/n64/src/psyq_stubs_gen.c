/* Auto-generated PsyQ stubs for unimplemented functions (Phase 3b) */
#include <stdio.h>
#include <libdragon.h>
#include "n64_rt.h"
#include "herc_psyq.h"

static void psyq_unimplemented(const char* name, CPUState* cpu) {
    debugf("\n[PSYQ UNIMPLEMENTED] %s\n", name);
    debugf("  $a0=0x%08lX  $a1=0x%08lX  $a2=0x%08lX  $a3=0x%08lX\n",
           (unsigned long)cpu->gpr[4], (unsigned long)cpu->gpr[5],
           (unsigned long)cpu->gpr[6], (unsigned long)cpu->gpr[7]);
    debugf("  $ra=0x%08lX  $sp=0x%08lX  $gp=0x%08lX  $pc=0x%08lX\n",
           (unsigned long)cpu->gpr[31], (unsigned long)cpu->gpr[29],
           (unsigned long)cpu->gpr[28], (unsigned long)cpu->pc);
    printf("\n[PSYQ UNIMPLEMENTED]\n%s\na0: 0x%08lX a1: 0x%08lX\na2: 0x%08lX a3: 0x%08lX\nra: 0x%08lX\n",
           name, (unsigned long)cpu->gpr[4], (unsigned long)cpu->gpr[5],
           (unsigned long)cpu->gpr[6], (unsigned long)cpu->gpr[7], (unsigned long)cpu->gpr[31]);
    while (1) {
        /* halt */
    }
}

void herc_CD_cw(CPUState* cpu) {
    psyq_unimplemented("CD_cw", cpu);
}

void herc_CD_datasync(CPUState* cpu) {
    psyq_unimplemented("CD_datasync", cpu);
}

void herc_CD_flush(CPUState* cpu) {
    psyq_unimplemented("CD_flush", cpu);
}

void herc_CD_getsector(CPUState* cpu) {
    psyq_unimplemented("CD_getsector", cpu);
}

void herc_CD_init(CPUState* cpu) {
    psyq_unimplemented("CD_init", cpu);
}

void herc_CD_initintr(CPUState* cpu) {
    psyq_unimplemented("CD_initintr", cpu);
}

void herc_CD_initvol(CPUState* cpu) {
    psyq_unimplemented("CD_initvol", cpu);
}

void herc_CD_ready(CPUState* cpu) {
    psyq_unimplemented("CD_ready", cpu);
}

void herc_CD_set_test_parmnum(CPUState* cpu) {
    psyq_unimplemented("CD_set_test_parmnum", cpu);
}

void herc_CD_sync(CPUState* cpu) {
    psyq_unimplemented("CD_sync", cpu);
}

void herc_CD_vol(CPUState* cpu) {
    psyq_unimplemented("CD_vol", cpu);
}

void herc_CdComstr(CPUState* cpu) {
    psyq_unimplemented("CdComstr", cpu);
}

void herc_CdDataCallback(CPUState* cpu) {
    psyq_unimplemented("CdDataCallback", cpu);
}

void herc_CdDataSync(CPUState* cpu) {
    psyq_unimplemented("CdDataSync", cpu);
}

void herc_CdFlush(CPUState* cpu) {
    psyq_unimplemented("CdFlush", cpu);
}

void herc_CdGetDiskType(CPUState* cpu) {
    psyq_unimplemented("CdGetDiskType", cpu);
}

void herc_CdGetSector(CPUState* cpu) {
    psyq_unimplemented("CdGetSector", cpu);
}

void herc_CdIntstr(CPUState* cpu) {
    psyq_unimplemented("CdIntstr", cpu);
}

void herc_CdLastCom(CPUState* cpu) {
    psyq_unimplemented("CdLastCom", cpu);
}

void herc_CdLastPos(CPUState* cpu) {
    psyq_unimplemented("CdLastPos", cpu);
}

void herc_CdMix(CPUState* cpu) {
    psyq_unimplemented("CdMix", cpu);
}

void herc_CdMode(CPUState* cpu) {
    psyq_unimplemented("CdMode", cpu);
}

void herc_CdReadBreak(CPUState* cpu) {
    psyq_unimplemented("CdReadBreak", cpu);
}

void herc_CdReady(CPUState* cpu) {
    psyq_unimplemented("CdReady", cpu);
}

void herc_CdReset(CPUState* cpu) {
    psyq_unimplemented("CdReset", cpu);
}

void herc_ChangeClearPAD(CPUState* cpu) {
    psyq_unimplemented("ChangeClearPAD", cpu);
}

void herc_ChangeClearRCnt(CPUState* cpu) {
    psyq_unimplemented("ChangeClearRCnt", cpu);
}

void herc_CheckCallback(CPUState* cpu) {
    psyq_unimplemented("CheckCallback", cpu);
}

void herc_DMACallback(CPUState* cpu) {
    psyq_unimplemented("DMACallback", cpu);
}

void herc_DeliverEvent(CPUState* cpu) {
    psyq_unimplemented("DeliverEvent", cpu);
}

void herc_DesablePAD(CPUState* cpu) {
    psyq_unimplemented("DesablePAD", cpu);
}

void herc_EnablePAD(CPUState* cpu) {
    psyq_unimplemented("EnablePAD", cpu);
}

void herc_GPU_cw(CPUState* cpu) {
    psyq_unimplemented("GPU_cw", cpu);
}

void herc_GetDispEnv(CPUState* cpu) {
    psyq_unimplemented("GetDispEnv", cpu);
}

void herc_GetDrawEnv(CPUState* cpu) {
    psyq_unimplemented("GetDrawEnv", cpu);
}

void herc_GetGraphDebug(CPUState* cpu) {
    psyq_unimplemented("GetGraphDebug", cpu);
}

void herc_GetGraphType(CPUState* cpu) {
    psyq_unimplemented("GetGraphType", cpu);
}

void herc_GetIntrMask(CPUState* cpu) {
    psyq_unimplemented("GetIntrMask", cpu);
}

void herc_GetODE(CPUState* cpu) {
    psyq_unimplemented("GetODE", cpu);
}

void herc_GetRCnt(CPUState* cpu) {
    psyq_unimplemented("GetRCnt", cpu);
}

void herc_HookEntryInt(CPUState* cpu) {
    psyq_unimplemented("HookEntryInt", cpu);
}

void herc_InitPAD2(CPUState* cpu) {
    psyq_unimplemented("InitPAD2", cpu);
}

void herc_InterruptCallback(CPUState* cpu) {
    psyq_unimplemented("InterruptCallback", cpu);
}

void herc_KeyOnCheck(CPUState* cpu) {
    psyq_unimplemented("KeyOnCheck", cpu);
}

void herc_MargePrim(CPUState* cpu) {
    psyq_unimplemented("MargePrim", cpu);
}

void herc_PAD_init(CPUState* cpu) {
    psyq_unimplemented("PAD_init", cpu);
}

void herc_PAD_init2(CPUState* cpu) {
    psyq_unimplemented("PAD_init2", cpu);
}

void herc_ReadInitPadFlag(CPUState* cpu) {
    psyq_unimplemented("ReadInitPadFlag", cpu);
}

void herc_RemovePatchPad(CPUState* cpu) {
    psyq_unimplemented("RemovePatchPad", cpu);
}

void herc_ResetEntryInt(CPUState* cpu) {
    psyq_unimplemented("ResetEntryInt", cpu);
}

void herc_ResetRCnt(CPUState* cpu) {
    psyq_unimplemented("ResetRCnt", cpu);
}

void herc_RestartCallback(CPUState* cpu) {
    psyq_unimplemented("RestartCallback", cpu);
}

void herc_ReturnFromException(CPUState* cpu) {
    psyq_unimplemented("ReturnFromException", cpu);
}

void herc_RotMatrix(CPUState* cpu) {
    psyq_unimplemented("RotMatrix", cpu);
}

void herc_RotMatrixYXZ(CPUState* cpu) {
    psyq_unimplemented("RotMatrixYXZ", cpu);
}

void herc_ScaleMatrix(CPUState* cpu) {
    psyq_unimplemented("ScaleMatrix", cpu);
}

void herc_SetDrawEnv(CPUState* cpu) {
    psyq_unimplemented("SetDrawEnv", cpu);
}

void herc_SetDrawEnv2(CPUState* cpu) {
    psyq_unimplemented("SetDrawEnv2", cpu);
}

void herc_SetDrawLoad(CPUState* cpu) {
    psyq_unimplemented("SetDrawLoad", cpu);
}

void herc_SetGraphQueue(CPUState* cpu) {
    psyq_unimplemented("SetGraphQueue", cpu);
}

void herc_SetGraphReverse(CPUState* cpu) {
    psyq_unimplemented("SetGraphReverse", cpu);
}

void herc_SetInitPadFlag(CPUState* cpu) {
    psyq_unimplemented("SetInitPadFlag", cpu);
}

void herc_SetIntrMask(CPUState* cpu) {
    psyq_unimplemented("SetIntrMask", cpu);
}

void herc_SetLineF2(CPUState* cpu) {
    psyq_unimplemented("SetLineF2", cpu);
}

void herc_SetLineF3(CPUState* cpu) {
    psyq_unimplemented("SetLineF3", cpu);
}

void herc_SetLineF4(CPUState* cpu) {
    psyq_unimplemented("SetLineF4", cpu);
}

void herc_SetLineG2(CPUState* cpu) {
    psyq_unimplemented("SetLineG2", cpu);
}

void herc_SetLineG3(CPUState* cpu) {
    psyq_unimplemented("SetLineG3", cpu);
}

void herc_SetLineG4(CPUState* cpu) {
    psyq_unimplemented("SetLineG4", cpu);
}

void herc_SetPatchPad(CPUState* cpu) {
    psyq_unimplemented("SetPatchPad", cpu);
}

void herc_SetPriority(CPUState* cpu) {
    psyq_unimplemented("SetPriority", cpu);
}

void herc_SetRCnt(CPUState* cpu) {
    psyq_unimplemented("SetRCnt", cpu);
}

void herc_SetTexWindow(CPUState* cpu) {
    psyq_unimplemented("SetTexWindow", cpu);
}

void herc_Snd_SetPlayMode(CPUState* cpu) {
    psyq_unimplemented("Snd_SetPlayMode", cpu);
}

void herc_SsVabFakeHead(CPUState* cpu) {
    psyq_unimplemented("SsVabFakeHead", cpu);
}

void herc_StCdInterrupt(CPUState* cpu) {
    psyq_unimplemented("StCdInterrupt", cpu);
}

void herc_StCdInterrupt2(CPUState* cpu) {
    psyq_unimplemented("StCdInterrupt2", cpu);
}

void herc_StartPAD2(CPUState* cpu) {
    psyq_unimplemented("StartPAD2", cpu);
}

void herc_StartRCnt(CPUState* cpu) {
    psyq_unimplemented("StartRCnt", cpu);
}

void herc_StopCallback(CPUState* cpu) {
    psyq_unimplemented("StopCallback", cpu);
}

void herc_StopPAD2(CPUState* cpu) {
    psyq_unimplemented("StopPAD2", cpu);
}

void herc_StopRCnt(CPUState* cpu) {
    psyq_unimplemented("StopRCnt", cpu);
}

void herc_SysDeqIntRP(CPUState* cpu) {
    psyq_unimplemented("SysDeqIntRP", cpu);
}

void herc_SysEnqIntRP(CPUState* cpu) {
    psyq_unimplemented("SysEnqIntRP", cpu);
}

void herc_VSyncCallbacks(CPUState* cpu) {
    psyq_unimplemented("VSyncCallbacks", cpu);
}

void herc__ExitCard(CPUState* cpu) {
    psyq_unimplemented("_ExitCard", cpu);
}

void herc__IsVSync(CPUState* cpu) {
    psyq_unimplemented("_IsVSync", cpu);
}

void herc__Pad1(CPUState* cpu) {
    psyq_unimplemented("_Pad1", cpu);
}

void herc__SpuDataCallback(CPUState* cpu) {
    psyq_unimplemented("_SpuDataCallback", cpu);
}

void herc__SpuInit(CPUState* cpu) {
    psyq_unimplemented("_SpuInit", cpu);
}

void herc__SpuIsInAllocateArea(CPUState* cpu) {
    psyq_unimplemented("_SpuIsInAllocateArea", cpu);
}

void herc__SpuIsInAllocateArea_(CPUState* cpu) {
    psyq_unimplemented("_SpuIsInAllocateArea_", cpu);
}

void herc__SpuSetAnyVoice(CPUState* cpu) {
    psyq_unimplemented("_SpuSetAnyVoice", cpu);
}

void herc__SsClose(CPUState* cpu) {
    psyq_unimplemented("_SsClose", cpu);
}

void herc__SsContBankChange(CPUState* cpu) {
    psyq_unimplemented("_SsContBankChange", cpu);
}

void herc__SsContDamper(CPUState* cpu) {
    psyq_unimplemented("_SsContDamper", cpu);
}

void herc__SsContDataEntry(CPUState* cpu) {
    psyq_unimplemented("_SsContDataEntry", cpu);
}

void herc__SsContExternal(CPUState* cpu) {
    psyq_unimplemented("_SsContExternal", cpu);
}

void herc__SsContMainVol(CPUState* cpu) {
    psyq_unimplemented("_SsContMainVol", cpu);
}

void herc__SsContNrpn1(CPUState* cpu) {
    psyq_unimplemented("_SsContNrpn1", cpu);
}

void herc__SsContNrpn2(CPUState* cpu) {
    psyq_unimplemented("_SsContNrpn2", cpu);
}

void herc__SsContPanpot(CPUState* cpu) {
    psyq_unimplemented("_SsContPanpot", cpu);
}

void herc__SsContResetAll(CPUState* cpu) {
    psyq_unimplemented("_SsContResetAll", cpu);
}

void herc__SsContRpn1(CPUState* cpu) {
    psyq_unimplemented("_SsContRpn1", cpu);
}

void herc__SsContRpn2(CPUState* cpu) {
    psyq_unimplemented("_SsContRpn2", cpu);
}

void herc__SsGetMetaEvent(CPUState* cpu) {
    psyq_unimplemented("_SsGetMetaEvent", cpu);
}

void herc__SsGetSeqData(CPUState* cpu) {
    psyq_unimplemented("_SsGetSeqData", cpu);
}

void herc__SsInit(CPUState* cpu) {
    psyq_unimplemented("_SsInit", cpu);
}

void herc__SsInitSoundSeq(CPUState* cpu) {
    psyq_unimplemented("_SsInitSoundSeq", cpu);
}

void herc__SsNoteOn(CPUState* cpu) {
    psyq_unimplemented("_SsNoteOn", cpu);
}

void herc__SsReadDeltaValue(CPUState* cpu) {
    psyq_unimplemented("_SsReadDeltaValue", cpu);
}

void herc__SsSeqCalledTbyT_1per2(CPUState* cpu) {
    psyq_unimplemented("_SsSeqCalledTbyT_1per2", cpu);
}

void herc__SsSeqGetEof(CPUState* cpu) {
    psyq_unimplemented("_SsSeqGetEof", cpu);
}

void herc__SsSeqPlay(CPUState* cpu) {
    psyq_unimplemented("_SsSeqPlay", cpu);
}

void herc__SsSetControlChange(CPUState* cpu) {
    psyq_unimplemented("_SsSetControlChange", cpu);
}

void herc__SsSetNrpnVabAttr0(CPUState* cpu) {
    psyq_unimplemented("_SsSetNrpnVabAttr0", cpu);
}

void herc__SsSetNrpnVabAttr1(CPUState* cpu) {
    psyq_unimplemented("_SsSetNrpnVabAttr1", cpu);
}

void herc__SsSetNrpnVabAttr10(CPUState* cpu) {
    psyq_unimplemented("_SsSetNrpnVabAttr10", cpu);
}

void herc__SsSetNrpnVabAttr11(CPUState* cpu) {
    psyq_unimplemented("_SsSetNrpnVabAttr11", cpu);
}

void herc__SsSetNrpnVabAttr12(CPUState* cpu) {
    psyq_unimplemented("_SsSetNrpnVabAttr12", cpu);
}

void herc__SsSetNrpnVabAttr13(CPUState* cpu) {
    psyq_unimplemented("_SsSetNrpnVabAttr13", cpu);
}

void herc__SsSetNrpnVabAttr14(CPUState* cpu) {
    psyq_unimplemented("_SsSetNrpnVabAttr14", cpu);
}

void herc__SsSetNrpnVabAttr16(CPUState* cpu) {
    psyq_unimplemented("_SsSetNrpnVabAttr16", cpu);
}

void herc__SsSetNrpnVabAttr2(CPUState* cpu) {
    psyq_unimplemented("_SsSetNrpnVabAttr2", cpu);
}

void herc__SsSetNrpnVabAttr3(CPUState* cpu) {
    psyq_unimplemented("_SsSetNrpnVabAttr3", cpu);
}

void herc__SsSetNrpnVabAttr4(CPUState* cpu) {
    psyq_unimplemented("_SsSetNrpnVabAttr4", cpu);
}

void herc__SsSetNrpnVabAttr5(CPUState* cpu) {
    psyq_unimplemented("_SsSetNrpnVabAttr5", cpu);
}

void herc__SsSetNrpnVabAttr6(CPUState* cpu) {
    psyq_unimplemented("_SsSetNrpnVabAttr6", cpu);
}

void herc__SsSetNrpnVabAttr7(CPUState* cpu) {
    psyq_unimplemented("_SsSetNrpnVabAttr7", cpu);
}

void herc__SsSetNrpnVabAttr8(CPUState* cpu) {
    psyq_unimplemented("_SsSetNrpnVabAttr8", cpu);
}

void herc__SsSetNrpnVabAttr9(CPUState* cpu) {
    psyq_unimplemented("_SsSetNrpnVabAttr9", cpu);
}

void herc__SsSetPitchBend(CPUState* cpu) {
    psyq_unimplemented("_SsSetPitchBend", cpu);
}

void herc__SsSetProgramChange(CPUState* cpu) {
    psyq_unimplemented("_SsSetProgramChange", cpu);
}

void herc__SsSndCrescendo(CPUState* cpu) {
    psyq_unimplemented("_SsSndCrescendo", cpu);
}

void herc__SsSndDecrescendo(CPUState* cpu) {
    psyq_unimplemented("_SsSndDecrescendo", cpu);
}

void herc__SsSndNextSep(CPUState* cpu) {
    psyq_unimplemented("_SsSndNextSep", cpu);
}

void herc__SsSndPause(CPUState* cpu) {
    psyq_unimplemented("_SsSndPause", cpu);
}

void herc__SsSndReplay(CPUState* cpu) {
    psyq_unimplemented("_SsSndReplay", cpu);
}

void herc__SsSndSetPauseMode(CPUState* cpu) {
    psyq_unimplemented("_SsSndSetPauseMode", cpu);
}

void herc__SsSndSetReplayMode(CPUState* cpu) {
    psyq_unimplemented("_SsSndSetReplayMode", cpu);
}

void herc__SsSndSetVol(CPUState* cpu) {
    psyq_unimplemented("_SsSndSetVol", cpu);
}

void herc__SsSndStop(CPUState* cpu) {
    psyq_unimplemented("_SsSndStop", cpu);
}

void herc__SsSndTempo(CPUState* cpu) {
    psyq_unimplemented("_SsSndTempo", cpu);
}

void herc__SsStart(CPUState* cpu) {
    psyq_unimplemented("_SsStart", cpu);
}

void herc__SsTrapIntrVSync(CPUState* cpu) {
    psyq_unimplemented("_SsTrapIntrVSync", cpu);
}

void herc__SsUtBuildADSR(CPUState* cpu) {
    psyq_unimplemented("_SsUtBuildADSR", cpu);
}

void herc__SsUtResolveADSR(CPUState* cpu) {
    psyq_unimplemented("_SsUtResolveADSR", cpu);
}

void herc__SsVmAlloc(CPUState* cpu) {
    psyq_unimplemented("_SsVmAlloc", cpu);
}

void herc__SsVmDamperOff(CPUState* cpu) {
    psyq_unimplemented("_SsVmDamperOff", cpu);
}

void herc__SsVmDamperOn(CPUState* cpu) {
    psyq_unimplemented("_SsVmDamperOn", cpu);
}

void herc__SsVmDoAllocate(CPUState* cpu) {
    psyq_unimplemented("_SsVmDoAllocate", cpu);
}

void herc__SsVmFlush(CPUState* cpu) {
    psyq_unimplemented("_SsVmFlush", cpu);
}

void herc__SsVmGetSeqLVol(CPUState* cpu) {
    psyq_unimplemented("_SsVmGetSeqLVol", cpu);
}

void herc__SsVmGetSeqRVol(CPUState* cpu) {
    psyq_unimplemented("_SsVmGetSeqRVol", cpu);
}

void herc__SsVmGetSeqVol(CPUState* cpu) {
    psyq_unimplemented("_SsVmGetSeqVol", cpu);
}

void herc__SsVmInit(CPUState* cpu) {
    psyq_unimplemented("_SsVmInit", cpu);
}

void herc__SsVmKeyOff(CPUState* cpu) {
    psyq_unimplemented("_SsVmKeyOff", cpu);
}

void herc__SsVmKeyOffNow(CPUState* cpu) {
    psyq_unimplemented("_SsVmKeyOffNow", cpu);
}

void herc__SsVmKeyOn(CPUState* cpu) {
    psyq_unimplemented("_SsVmKeyOn", cpu);
}

void herc__SsVmKeyOnNow(CPUState* cpu) {
    psyq_unimplemented("_SsVmKeyOnNow", cpu);
}

void herc__SsVmPBVoice(CPUState* cpu) {
    psyq_unimplemented("_SsVmPBVoice", cpu);
}

void herc__SsVmPitchBend(CPUState* cpu) {
    psyq_unimplemented("_SsVmPitchBend", cpu);
}

void herc__SsVmSeKeyOff(CPUState* cpu) {
    psyq_unimplemented("_SsVmSeKeyOff", cpu);
}

void herc__SsVmSeKeyOn(CPUState* cpu) {
    psyq_unimplemented("_SsVmSeKeyOn", cpu);
}

void herc__SsVmSelectToneAndVag(CPUState* cpu) {
    psyq_unimplemented("_SsVmSelectToneAndVag", cpu);
}

void herc__SsVmSeqKeyOff(CPUState* cpu) {
    psyq_unimplemented("_SsVmSeqKeyOff", cpu);
}

void herc__SsVmSetSeqVol(CPUState* cpu) {
    psyq_unimplemented("_SsVmSetSeqVol", cpu);
}

void herc__SsVmSetVol(CPUState* cpu) {
    psyq_unimplemented("_SsVmSetVol", cpu);
}

void herc__SsVmVSetUp(CPUState* cpu) {
    psyq_unimplemented("_SsVmVSetUp", cpu);
}

void herc__add_mant_d(CPUState* cpu) {
    psyq_unimplemented("_add_mant_d", cpu);
}

void herc__addque(CPUState* cpu) {
    psyq_unimplemented("_addque", cpu);
}

void herc__addque2(CPUState* cpu) {
    psyq_unimplemented("_addque2", cpu);
}

void herc__clr(CPUState* cpu) {
    psyq_unimplemented("_clr", cpu);
}

void herc__ctl(CPUState* cpu) {
    psyq_unimplemented("_ctl", cpu);
}

void herc__cwb(CPUState* cpu) {
    psyq_unimplemented("_cwb", cpu);
}

void herc__cwc(CPUState* cpu) {
    psyq_unimplemented("_cwc", cpu);
}

void herc__dbl_shift(CPUState* cpu) {
    psyq_unimplemented("_dbl_shift", cpu);
}

void herc__dbl_shift_us(CPUState* cpu) {
    psyq_unimplemented("_dbl_shift_us", cpu);
}

void herc__drs(CPUState* cpu) {
    psyq_unimplemented("_drs", cpu);
}

void herc__dws(CPUState* cpu) {
    psyq_unimplemented("_dws", cpu);
}

void herc__err_math(CPUState* cpu) {
    psyq_unimplemented("_err_math", cpu);
}

void herc__exeque(CPUState* cpu) {
    psyq_unimplemented("_exeque", cpu);
}

void herc__getctl(CPUState* cpu) {
    psyq_unimplemented("_getctl", cpu);
}

void herc__mainasu(CPUState* cpu) {
    psyq_unimplemented("_mainasu", cpu);
}

void herc__mul_mant_d(CPUState* cpu) {
    psyq_unimplemented("_mul_mant_d", cpu);
}

void herc__otc(CPUState* cpu) {
    psyq_unimplemented("_otc", cpu);
}

void herc__param(CPUState* cpu) {
    psyq_unimplemented("_param", cpu);
}

void herc__patch_card(CPUState* cpu) {
    psyq_unimplemented("_patch_card", cpu);
}

void herc__patch_card2(CPUState* cpu) {
    psyq_unimplemented("_patch_card2", cpu);
}

void herc__patch_pad(CPUState* cpu) {
    psyq_unimplemented("_patch_pad", cpu);
}

void herc__reset(CPUState* cpu) {
    psyq_unimplemented("_reset", cpu);
}

void herc__spu_FgetRXXa(CPUState* cpu) {
    psyq_unimplemented("_spu_FgetRXXa", cpu);
}

void herc__spu_FiDMA(CPUState* cpu) {
    psyq_unimplemented("_spu_FiDMA", cpu);
}

void herc__spu_FsetDelayR(CPUState* cpu) {
    psyq_unimplemented("_spu_FsetDelayR", cpu);
}

void herc__spu_FsetDelayW(CPUState* cpu) {
    psyq_unimplemented("_spu_FsetDelayW", cpu);
}

void herc__spu_FsetPCR(CPUState* cpu) {
    psyq_unimplemented("_spu_FsetPCR", cpu);
}

void herc__spu_FsetRXX(CPUState* cpu) {
    psyq_unimplemented("_spu_FsetRXX", cpu);
}

void herc__spu_FsetRXXa(CPUState* cpu) {
    psyq_unimplemented("_spu_FsetRXXa", cpu);
}

void herc__spu_FwaitFs(CPUState* cpu) {
    psyq_unimplemented("_spu_FwaitFs", cpu);
}

void herc__spu_gcSPU(CPUState* cpu) {
    psyq_unimplemented("_spu_gcSPU", cpu);
}

void herc__spu_getInTransfer(CPUState* cpu) {
    psyq_unimplemented("_spu_getInTransfer", cpu);
}

void herc__spu_init(CPUState* cpu) {
    psyq_unimplemented("_spu_init", cpu);
}

void herc__spu_r_(CPUState* cpu) {
    psyq_unimplemented("_spu_r_", cpu);
}

void herc__spu_read(CPUState* cpu) {
    psyq_unimplemented("_spu_read", cpu);
}

void herc__spu_setInTransfer(CPUState* cpu) {
    psyq_unimplemented("_spu_setInTransfer", cpu);
}

void herc__spu_setReverbAttr(CPUState* cpu) {
    psyq_unimplemented("_spu_setReverbAttr", cpu);
}

void herc__spu_t(CPUState* cpu) {
    psyq_unimplemented("_spu_t", cpu);
}

void herc__spu_write(CPUState* cpu) {
    psyq_unimplemented("_spu_write", cpu);
}

void herc__spu_writeByIO(CPUState* cpu) {
    psyq_unimplemented("_spu_writeByIO", cpu);
}

void herc__status(CPUState* cpu) {
    psyq_unimplemented("_status", cpu);
}

void herc__sync(CPUState* cpu) {
    psyq_unimplemented("_sync", cpu);
}

void herc__version(CPUState* cpu) {
    psyq_unimplemented("_version", cpu);
}

void herc_callback(CPUState* cpu) {
    psyq_unimplemented("callback", cpu);
}

void herc_cb_read(CPUState* cpu) {
    psyq_unimplemented("cb_read", cpu);
}

void herc_cd_read_retry(CPUState* cpu) {
    psyq_unimplemented("cd_read_retry", cpu);
}

void herc_checkRECT(CPUState* cpu) {
    psyq_unimplemented("checkRECT", cpu);
}

void herc_data_ready_callback(CPUState* cpu) {
    psyq_unimplemented("data_ready_callback", cpu);
}

void herc_def_cbread(CPUState* cpu) {
    psyq_unimplemented("def_cbread", cpu);
}

void herc_def_cbready(CPUState* cpu) {
    psyq_unimplemented("def_cbready", cpu);
}

void herc_def_cbsync(CPUState* cpu) {
    psyq_unimplemented("def_cbsync", cpu);
}

void herc_dma_execute(CPUState* cpu) {
    psyq_unimplemented("dma_execute", cpu);
}

void herc_get_alarm(CPUState* cpu) {
    psyq_unimplemented("get_alarm", cpu);
}

void herc_get_ce(CPUState* cpu) {
    psyq_unimplemented("get_ce", cpu);
}

void herc_get_cs(CPUState* cpu) {
    psyq_unimplemented("get_cs", cpu);
}

void herc_get_dx(CPUState* cpu) {
    psyq_unimplemented("get_dx", cpu);
}

void herc_get_mode(CPUState* cpu) {
    psyq_unimplemented("get_mode", cpu);
}

void herc_get_ofs(CPUState* cpu) {
    psyq_unimplemented("get_ofs", cpu);
}

void herc_get_tw(CPUState* cpu) {
    psyq_unimplemented("get_tw", cpu);
}

void herc_getintr(CPUState* cpu) {
    psyq_unimplemented("getintr", cpu);
}

void herc_init_ring_status(CPUState* cpu) {
    psyq_unimplemented("init_ring_status", cpu);
}

void herc_mem2mem(CPUState* cpu) {
    psyq_unimplemented("mem2mem", cpu);
}

void herc_memclr(CPUState* cpu) {
    psyq_unimplemented("memclr", cpu);
}

void herc_note2pitch(CPUState* cpu) {
    psyq_unimplemented("note2pitch", cpu);
}

void herc_note2pitch2(CPUState* cpu) {
    psyq_unimplemented("note2pitch2", cpu);
}

void herc_printf(CPUState* cpu) {
    psyq_unimplemented("printf", cpu);
}

void herc_restartIntr(CPUState* cpu) {
    psyq_unimplemented("restartIntr", cpu);
}

void herc_setIntr(CPUState* cpu) {
    psyq_unimplemented("setIntr", cpu);
}

void herc_setIntrDMA(CPUState* cpu) {
    psyq_unimplemented("setIntrDMA", cpu);
}

void herc_setIntrVSync(CPUState* cpu) {
    psyq_unimplemented("setIntrVSync", cpu);
}

void herc_set_alarm(CPUState* cpu) {
    psyq_unimplemented("set_alarm", cpu);
}

void herc_setjmp(CPUState* cpu) {
    psyq_unimplemented("setjmp", cpu);
}

void herc_startIntr(CPUState* cpu) {
    psyq_unimplemented("startIntr", cpu);
}

void herc_startIntrDMA(CPUState* cpu) {
    psyq_unimplemented("startIntrDMA", cpu);
}

void herc_startIntrVSync(CPUState* cpu) {
    psyq_unimplemented("startIntrVSync", cpu);
}

void herc_stopIntr(CPUState* cpu) {
    psyq_unimplemented("stopIntr", cpu);
}

void herc_strlen(CPUState* cpu) {
    psyq_unimplemented("strlen", cpu);
}

void herc_strncmp(CPUState* cpu) {
    psyq_unimplemented("strncmp", cpu);
}

void herc_timeout(CPUState* cpu) {
    psyq_unimplemented("timeout", cpu);
}

void herc_trapIntr(CPUState* cpu) {
    psyq_unimplemented("trapIntr", cpu);
}

void herc_trapIntrDMA(CPUState* cpu) {
    psyq_unimplemented("trapIntrDMA", cpu);
}

void herc_trapIntrVSync(CPUState* cpu) {
    psyq_unimplemented("trapIntrVSync", cpu);
}

void herc_v_wait(CPUState* cpu) {
    psyq_unimplemented("v_wait", cpu);
}

void herc_vmNoiseOff(CPUState* cpu) {
    psyq_unimplemented("vmNoiseOff", cpu);
}

void herc_vmNoiseOn(CPUState* cpu) {
    psyq_unimplemented("vmNoiseOn", cpu);
}

